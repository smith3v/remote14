#include "service_probe.hpp"
#include "../wifi/service_probe.hpp"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>
#include <ctime>
#include <strings.h>

namespace remote14::wifi {
namespace {
constexpr char origin[] = REMOTE14_DASH14_ORIGIN;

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

struct Response {
    char body[96]{};
    size_t size = 0;
    bool overflow = false, json = false, html = false;
};

bool media_type(const char *value, std::string_view type)
{
    return strncasecmp(value, type.data(), type.size()) == 0 &&
           (value[type.size()] == '\0' || value[type.size()] == ';');
}

esp_err_t on_event(esp_http_client_event_t *event)
{
    auto &response = *static_cast<Response *>(event->user_data);
    if (event->event_id == HTTP_EVENT_ON_HEADER &&
        strcasecmp(event->header_key, "Content-Type") == 0) {
        response.json = media_type(event->header_value, "application/json");
        response.html = media_type(event->header_value, "text/html");
    }
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        const auto size = size_t(event->data_len);
        if (size > sizeof(response.body) - response.size) response.overflow = true;
        else if (!response.overflow) {
            memcpy(response.body + response.size, event->data, size);
            response.size += size;
        }
    }
    return ESP_OK;
}
}

Status probe_service()
{
    if (!origin[0]) return Status::Connected;
    if (!sync_clock()) return Status::ServiceClock;

    Response response;
    esp_http_client_config_t config{};
    config.url = REMOTE14_DASH14_ORIGIN "/api/v1/control/game";
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.timeout_ms = 3000;
    config.is_async = true;
    config.disable_auto_redirect = true;
    config.max_authorization_retries = -1;
    config.event_handler = on_event;
    config.user_data = &response;
    auto client = esp_http_client_init(&config);
    if (!client) return Status::ServiceUnavailable;

    esp_err_t error;
    const auto deadline = esp_timer_get_time() + 3000000;
    do {
        error = esp_http_client_perform(client);
        if (error == ESP_ERR_HTTP_EAGAIN) vTaskDelay(1);
    } while (error == ESP_ERR_HTTP_EAGAIN && esp_timer_get_time() < deadline);
    const int status = esp_http_client_get_status_code(client);
    int flags = 0;
    esp_http_client_get_and_clear_last_tls_error(client, nullptr, &flags);
    const bool complete = error == ESP_OK && esp_http_client_is_complete_data_received(client);
    esp_http_client_cleanup(client);

    if (flags) return Status::ServiceCertificate;
    const std::string_view body = complete && !response.overflow
        ? std::string_view(response.body, response.size) : std::string_view{};
    switch (classify_probe(status, response.json, response.html, body)) {
    case Outcome::Healthy: return Status::ServiceReady;
    case Outcome::Portal: return Status::ServicePortal;
    case Outcome::Unauthorized: return Status::ServiceDenied;
    default: return Status::ServiceUnavailable;
    }
}
}
