#include "board.hpp"
#include "../../selftest/device.hpp"

namespace remote14 {
static unsigned strips;

esp_err_t start_board(lv_display_t *display)
{
    lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) {
        ++strips;
        lv_display_flush_ready(d);
    });
    return ESP_OK;
}

void read_controls(View &, uint32_t) {}
void read_power(View &view) { view.power(Power::Usb); }
unsigned selftest::finish_display() { return strips; }
}
