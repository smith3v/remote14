#pragma once
#include "view.hpp"

namespace remote14::widgets {
constexpr unsigned night = 0x101923, mint = 0x64ecc3, white = 0xf3f7fa;
constexpr unsigned slate = 0x21303f, muted = 0x9cadbd, amber = 0xffc478;
lv_obj_t *tile(Rect r, unsigned color);
lv_obj_t *label(lv_obj_t *parent, const char *text, unsigned color,
                const lv_font_t *font, lv_align_t align = LV_ALIGN_CENTER,
                int x = 0, int y = 0);
void control(Rect rect, const char *text, unsigned color = slate);
}
