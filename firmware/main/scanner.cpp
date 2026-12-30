#include "scan.hpp"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>

namespace remote14::wifi {
namespace {
ScanResults results;
std::atomic<bool> ready{false};
constexpr char tag[] = "scan";

const char *security(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN: return "Open";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "Enterprise";
    case WIFI_AUTH_OWE: return "OWE";
    default: return "Other";
    }
}

esp_err_t scan()
{
    wifi_scan_config_t config{};
    config.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    config.scan_time.passive = 150;
    constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    ESP_LOGI(tag, "active free=%u largest=%u", unsigned(heap_caps_get_free_size(caps)),
             unsigned(heap_caps_get_largest_free_block(caps)));
    auto err = esp_wifi_scan_start(&config, true);
    uint16_t count = 0;
    if (err == ESP_OK) err = esp_wifi_scan_get_ap_num(&count);
    for (unsigned i = 0; err == ESP_OK && i < count && results.count < results.rows.size(); ++i) {
        wifi_ap_record_t ap{};
        err = esp_wifi_scan_get_ap_record(&ap);
        if (err == ESP_OK)
            results.add(ap.ssid, security(ap.authmode), ap.rssi, ap.primary);
    }
    esp_wifi_clear_ap_list();
    return err;
}

esp_err_t run()
{
    // Keep the process-wide event loop and TCP/IP stack across scans.
    static bool net = false, events = false;
    if (!net) net = esp_netif_init() == ESP_OK;
    if (!net) return ESP_FAIL;
    if (!events) events = esp_event_loop_create_default() == ESP_OK;
    if (!events) return ESP_FAIL;

    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    auto err = esp_wifi_init(&config);
    if (err != ESP_OK) return err;
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err == ESP_OK) {
        err = scan();
        if (esp_wifi_stop() != ESP_OK) results.shutdown_failed = true;
    }
    if (esp_wifi_deinit() != ESP_OK) results.shutdown_failed = true;
    return err;
}

void worker(void *)
{
    results = {};
    auto err = run();
    results.failed = err != ESP_OK;
    ESP_LOGI(tag, "result=%s rows=%u shutdown=%s worker_stack_min_free=%u",
             esp_err_to_name(err), results.count, results.shutdown_failed ? "failed" : "ok",
             unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    ready.store(true, std::memory_order_release);
    vTaskDelete(nullptr);
}

bool start()
{
    ready.store(false, std::memory_order_relaxed);
    return xTaskCreate(worker, "wifi_scan", 6144, nullptr, 1, nullptr) == pdPASS;
}

const ScanResults *poll()
{
    return ready.load(std::memory_order_acquire) ? &results : nullptr;
}
}

extern const Scanner device_scanner{start, poll};
}
