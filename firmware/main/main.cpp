#include "esp_log.h"
#include "lvgl.h"

static_assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 2 && LVGL_VERSION_PATCH == 2);
static_assert(LV_COLOR_DEPTH == 16);

extern "C" void app_main()
{
    lv_init();
    ESP_LOGI("remote14", "LVGL initialized. Display and input unavailable.");
}
