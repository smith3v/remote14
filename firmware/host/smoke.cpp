#include "lvgl.h"

static_assert(LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR == 2 && LVGL_VERSION_PATCH == 2);
static_assert(LV_COLOR_DEPTH == 16);

int main()
{
    lv_init();
    auto *display = lv_display_create(480, 480);
    if (!display) return 1;

    const bool ready = lv_display_get_screen_active(display) != nullptr &&
                       lv_display_get_color_format(display) == LV_COLOR_FORMAT_RGB565;
    lv_display_delete(display);
    lv_deinit();
    return ready ? 0 : 1;
}
