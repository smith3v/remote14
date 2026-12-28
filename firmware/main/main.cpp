#include "memory.hpp"
#include "esp_log.h"
#include "lvgl.h"

static_assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 2 && LVGL_VERSION_PATCH == 2);
static_assert(LV_COLOR_DEPTH == 16);

extern "C" void app_main()
{
    remote14::monitor_allocations();
    remote14::sample_memory("startup");
    lv_init();
    if (!remote14::partial_display()) {
        ESP_LOGE("remote14", "Display allocation failed");
        return;
    }
    remote14::sample_memory("display");
    ESP_LOGI("remote14", "LVGL initialized. Display and input unavailable.");
}
