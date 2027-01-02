#include "dash14_http.hpp"
#include "sdkconfig.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/platform_util.h"
#include <cstring>
#include <ctime>
#include <strings.h>

#if !CONFIG_MBEDTLS_HAVE_TIME_DATE
#error "Dash14 HTTPS requires CONFIG_MBEDTLS_HAVE_TIME_DATE=y"
#endif

namespace remote14::dash14 {
namespace {
bool sync_clock()
{
    // Reject the unset epoch. TLS still verifies the actual validity dates.
    constexpr std::time_t earliest = 1767225600; // 2026-01-01 UTC
    if (std::time(nullptr) >= earliest) return true;
    // ESP-IDF can delay the first SNTP request by up to five seconds.
    constexpr const char *servers[] = {"time.cloudflare.com", "time.google.com"};
    for (const char *server : servers) {
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(server);
        if (esp_netif_sntp_init(&config) != ESP_OK) return false;
        esp_netif_sntp_sync_wait(pdMS_TO_TICKS(7000));
        esp_netif_sntp_deinit();
        if (std::time(nullptr) >= earliest) return true;
    }
    return false;
}

bool media_type(const char *value, std::string_view type)
{
    return strncasecmp(value, type.data(), type.size()) == 0 &&
           (value[type.size()] == '\0' || value[type.size()] == ';');
}

struct Capture {
    HttpResult &response;
    char *buffer;
    std::size_t capacity;
};

esp_err_t on_event(esp_http_client_event_t *event)
{
    const auto &capture = *static_cast<Capture *>(event->user_data);
    auto &response = capture.response;
    if (event->event_id == HTTP_EVENT_ON_HEADER &&
        strcasecmp(event->header_key, "Content-Type") == 0) {
        response.json = media_type(event->header_value, "application/json");
    }
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        const auto size = size_t(event->data_len);
        if (size > capture.capacity - 1 - response.size) response.overflow = true;
        else if (!response.overflow) {
            memcpy(capture.buffer + response.size, event->data, size);
            response.size += size;
        }
    }
    return ESP_OK;
}
}

HttpResponse::~HttpResponse()
{
    mbedtls_platform_zeroize(body, sizeof(body));
}

HttpResult request_https_into(const char *url, const char *json, const char *authorization,
                              char *buffer, std::size_t capacity)
{
    HttpResult response;
    Capture capture{response, buffer, capacity};
    if (strncmp(url, "https://", 8) != 0) return response;
    if (!sync_clock()) {
        response.clock_error = true;
        return response;
    }
    esp_http_client_config_t config{};
    config.url = url;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.timeout_ms = 3000;
    config.is_async = true;
    config.disable_auto_redirect = true;
    config.max_authorization_retries = -1;
    config.event_handler = on_event;
    config.user_data = &capture;
    auto client = esp_http_client_init(&config);
    if (!client) return response;
    if (authorization && esp_http_client_set_header(client, "Authorization", authorization) != ESP_OK) {
        esp_http_client_cleanup(client);
        return response;
    }
    if (json && (esp_http_client_set_method(client, HTTP_METHOD_POST) != ESP_OK ||
                 esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK ||
                 esp_http_client_set_post_field(client, json, int(strlen(json))) != ESP_OK)) {
        esp_http_client_cleanup(client);
        return response;
    }

    esp_err_t error;
    const auto deadline = esp_timer_get_time() + 3000000;
    do {
        error = esp_http_client_perform(client);
        if (error == ESP_ERR_HTTP_EAGAIN) vTaskDelay(1);
    } while (error == ESP_ERR_HTTP_EAGAIN && esp_timer_get_time() < deadline);
    response.status = esp_http_client_get_status_code(client);
    int flags = 0;
    esp_http_client_get_and_clear_last_tls_error(client, nullptr, &flags);
    const bool complete = error == ESP_OK && esp_http_client_is_complete_data_received(client);
    esp_http_client_cleanup(client);
    response.certificate_error = flags != 0;
    if (!complete) {
        response.status = 0;
        response.size = 0;
    }
    buffer[response.size] = '\0';
    return response;
}

HttpResponse request_https(const char *url, const char *json, const char *authorization)
{
    HttpResponse response;
    static_cast<HttpResult &>(response) = request_https_into(url, json, authorization,
                                                            response.body, sizeof(response.body));
    return response;
}
}
