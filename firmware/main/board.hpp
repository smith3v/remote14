#pragma once

#include "view.hpp"
#include "esp_err.h"

namespace remote14 {
esp_err_t start_board(lv_display_t *display);
esp_err_t configure_panel_io(lv_display_t *display);
esp_err_t start_panel(lv_display_t *display);
void read_controls(View &view, uint32_t now);
void read_power(View &view);
}
