#include "view.hpp"

namespace remote14 {
namespace {
constexpr unsigned night = 0x101923, mint = 0x64ecc3, white = 0xf3f7fa;
constexpr unsigned slate = 0x21303f, muted = 0x9cadbd;
constexpr Rect local{24, 132, 432, 112};

lv_obj_t *tile(Rect r, unsigned color)
{
    auto *obj = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, r.w, r.h);
    lv_obj_set_pos(obj, r.x, r.y);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, 18, 0);
    return obj;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, unsigned color,
                const lv_font_t *font, lv_align_t align = LV_ALIGN_CENTER,
                int x = 0, int y = 0)
{
    auto *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_align(obj, align, x, y);
    return obj;
}
} // namespace

void View::start()
{
    auto *root = lv_screen_active();
    lv_obj_set_style_bg_color(root, lv_color_hex(night), 0);
    label(root, "REMOTE 14", mint, LV_FONT_DEFAULT, LV_ALIGN_TOP_LEFT, 26, 26);
    status_ = label(root, "Power unknown", white, LV_FONT_DEFAULT, LV_ALIGN_TOP_RIGHT, -26, 26);
    label(root, "Choose a mode", white, &lv_font_montserrat_24, LV_ALIGN_TOP_LEFT, 24, 78);
    auto *card = tile(local, mint);
    title_ = label(card, "Local", night, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24, -12);
    label(card, "Standalone counter", night, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
    label(card, LV_SYMBOL_RIGHT, night, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -26);
    for (int i = 0; i < 2; ++i) {
        auto *row = tile({24, 260 + 98 * i, 432, 82}, slate);
        label(row, i ? "Settings" : "Dash14", muted, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24);
        label(row, "Unavailable", muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -24);
    }
}

void View::power(Power source)
{
    lv_label_set_text(status_, source == Power::Usb ? "USB only" :
                      source == Power::Battery ? "Battery 72%" : "Power unknown");
}

void View::press(int x, int y) { pressed_ = local.contains(x, y); }
void View::move(int x, int y) { pressed_ &= local.contains(x, y); }
void View::release(int x, int y)
{
    move(x, y);
    if (pressed_) select();
    cancel();
}
void View::button(Button button)
{
    cancel();
    if (button == Button::Key) select();
}
void View::select()
{
    selected_ = !selected_;
    lv_label_set_text(title_, selected_ ? "Local selected" : "Local");
}
} // namespace remote14
