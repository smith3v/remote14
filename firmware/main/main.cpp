#include "board.hpp"
#include "memory.hpp"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static_assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 2 && LVGL_VERSION_PATCH == 2);
static_assert(LV_COLOR_DEPTH == 16);

#ifdef REMOTE14_DEVICE_SCAN
namespace remote14::wifi { extern const Scanner device_scanner; }
#endif

extern "C" void app_main()
{
    using namespace remote14;
    monitor_allocations();
    sample_memory("startup");
    lv_init();
    lv_tick_set_cb([] { return uint32_t(esp_timer_get_time() / 1000); });
    auto *display = partial_display();
    if (!display) {
        ESP_LOGE("remote14", "Display allocation failed");
        return;
    }
    sample_memory("display");
    ESP_LOGI("remote14", "Starting board");
    if (start_board(display) != ESP_OK) {
        ESP_LOGE("remote14", "Board initialization failed. Offline unavailable");
        sample_memory("failed");
        return;
    }
#ifdef REMOTE14_DEVICE_SCAN
    static View view(&wifi::device_scanner);
#else
    View view;
#endif
    view.start();
    read_power(view);
    lv_timer_handler();
    ESP_LOGI("remote14", "Offline ready. Radios off");
    sample_memory("menu");
#ifdef REMOTE14_DEVICE_SCAN
    view.load_profiles();
#endif
    uint32_t power_at = lv_tick_get(), sampled = power_at;
    while (true) {
        vTaskDelay(1);
        uint32_t now = lv_tick_get();
        auto before = view.snapshot();
        read_controls(view, now);
#ifdef REMOTE14_DEVICE_SCAN
        if (view.poll_scan()) sample_memory("wifi_done");
#endif
        if (now - power_at >= 2000) {
            read_power(view);
            power_at = now;
        }
        lv_timer_handler();
        auto after = view.snapshot();
        bool changed = before.home != after.home || before.away != after.away;
        if (after.page != before.page || (changed && now - sampled >= 500) || now - sampled >= 5000) {
            sample_memory(after.page == Page::Reset || before.page == Page::Reset ? "reset" :
                          after.page != before.page ? "navigation" : changed ? "score" : "periodic");
            sampled = now;
        }
    }
}
