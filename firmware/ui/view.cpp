#include "view.hpp"
#include <cstdlib>

extern "C" { LV_FONT_DECLARE(remote14_score) }

namespace remote14 {
namespace {
constexpr unsigned night = 0x101923, mint = 0x64ecc3, white = 0xf3f7fa;
constexpr unsigned slate = 0x21303f, muted = 0x9cadbd;
constexpr Rect offline{24, 132, 432, 112};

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

namespace {
constexpr Rect home{16, 76, 218, 198}, away{246, 76, 218, 198};
constexpr Rect minus_home{16, 286, 218, 76}, minus_away{246, 286, 218, 76};
constexpr Rect leave{16, 388, 138, 72}, lock{171, 388, 138, 72}, reset{326, 388, 138, 72};
constexpr Rect back{20, 292, 214, 88}, confirm{246, 292, 214, 88};
constexpr unsigned amber = 0xffc478;

void control(Rect rect, const char *text, unsigned color = slate)
{
    label(tile(rect, color), text, color == slate ? white : night, &lv_font_montserrat_24);
}
} // namespace

View::ScoreControls View::team(Rect rect, Rect minus, const char *name, unsigned color, bool locked)
{
    auto *card = tile(rect, locked ? muted : color);
    label(card, name, night, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 9);
    auto *total = label(card, "", night, &remote14_score);
    if (locked) return {total, nullptr, nullptr};

    auto *hint = label(card, "", night, &lv_font_montserrat_24, LV_ALIGN_BOTTOM_MID, 0, -8);
    auto *button = tile(minus, slate);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x18232e), LV_STATE_DISABLED);
    auto *text = label(button, "-1", white, &lv_font_montserrat_24);
    lv_obj_set_style_text_color(text, lv_color_hex(0x647688), LV_STATE_DISABLED);
    return {total, hint, text};
}

void View::ScoreControls::update(unsigned score) const
{
    lv_label_set_text_fmt(total, "%u", score);
    if (!hint) return;
    lv_label_set_text_static(hint, score == max_score ? "MAX" : "+1");
    lv_obj_set_state(minus, LV_STATE_DISABLED, score == 0);
    lv_obj_set_state(lv_obj_get_parent(minus), LV_STATE_DISABLED, score == 0);
}

void View::start() { draw(); }

void View::draw()
{
    const auto s = snapshot();
    auto *root = lv_screen_active();
    lv_obj_clean(root);
    lv_obj_set_style_bg_color(root, lv_color_hex(night), 0);
    label(root, s.page == Page::Menu ? "REMOTE 14" : "OFFLINE", mint,
          &lv_font_montserrat_24, LV_ALIGN_TOP_LEFT, 20, 20);
    wifi_ = label(root, "", muted, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 26);
    status_ = label(root, "", white, LV_FONT_DEFAULT, LV_ALIGN_TOP_RIGHT, -20, 26);
    power(power_, percent_);
    network(network_);
    if (s.page == Page::Menu) {
        label(root, "Choose a mode", white, &lv_font_montserrat_24, LV_ALIGN_TOP_LEFT, 24, 78);
        auto *card = tile(offline, mint);
        label(card, "Offline", night, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24, -12);
        label(card, "Standalone counter", night, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
        label(card, LV_SYMBOL_RIGHT, night, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -26);
        for (int i = 0; i < 2; ++i) {
            auto *row = tile({24, 260 + 98 * i, 432, 82}, slate);
            label(row, i ? "Settings" : "Online", muted, &lv_font_montserrat_24,
                  LV_ALIGN_LEFT_MID, 24, i ? 0 : -12);
            if (!i) label(row, "Connected match", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
            label(row, "Unavailable", muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -24);
        }
    } else if (s.page == Page::Counter) {
        home_ = team(home, minus_home, "Home", mint, s.locked);
        away_ = team(away, minus_away, "Away", amber, s.locked);
        home_.update(s.home);
        away_.update(s.away);
        if (s.locked) {
            label(root, "Touch locked", white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 310);
            control(lock, "Unlock", mint);
        } else {
            control(leave, "Exit");
            control(lock, "Lock");
            control(reset, "Reset");
        }
    } else {
        const bool exiting = s.page == Page::Leave;
        label(root, exiting ? "Exit Offline?" : "Reset scores?", white,
              &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 110);
        auto *summary = label(root, "", mint, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 170);
        lv_label_set_text_fmt(summary, "Home  %u     /     Away  %u", s.home, s.away);
        label(root, exiting ? "Both scores will be discarded." : "Both scores will return to zero.",
              white, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 222);
        control(back, "Cancel");
        control(confirm, exiting ? "Discard" : "Reset", amber);
    }
}

void View::power(Power source, unsigned percent)
{
    power_ = source;
    percent_ = percent;
    if (source == Power::Battery && percent <= 100)
        lv_label_set_text_fmt(status_, "Battery %u%%", percent);
    else
        lv_label_set_text(status_, source == Power::Usb ? "USB only" : "Power unknown");
}

void View::network(bool available)
{
    network_ = available;
    lv_label_set_text(wifi_, available ? "Wi-Fi available" : "Wi-Fi off");
}

void View::dispatch(Input input)
{
    const auto before = snapshot();
    const auto score = input.team == Team::Home ? before.home : before.away;
    if ((input.action == Action::Add && score == max_score) ||
        (input.action == Action::Subtract && score == 0)) return;

    // This view owns the queue and drains it after every logical input.
    if (!offline_.post(input)) return;
    offline_.drain(lv_tick_get());
    const auto after = snapshot();
    if (before.page != after.page || before.locked != after.locked) draw();
    else if (before.home != after.home) home_.update(after.home);
    else if (before.away != after.away) away_.update(after.away);
}

void View::press(int x, int y)
{
    dragged_ = false;
    pressed_ = true;
    x_ = x;
    y_ = y;
}

void View::move(int x, int y)
{
    if (!pressed_) return;
    if (std::abs(x - x_) > 12 || std::abs(y - y_) > 12) dragged_ = true;
    if (!dragged_) return;
    if (snapshot().page != Page::Counter) return cancel();
    // Allow a downward correction only while staying on the same score.
    if ((home.contains(x_, y_) && home.contains(x, y)) ||
        (away.contains(x_, y_) && away.contains(x, y))) {
        if (y >= y_ - 12 && std::abs(x - x_) <= 32) return;
    }
    cancel();
}

void View::release(int x, int y)
{
    move(x, y);
    if (!pressed_) return;
    cancel();
    auto hit = [&](Rect r) { return r.contains(x_, y_) && r.contains(x, y); };
    const auto s = snapshot();
    if (s.page == Page::Menu) {
        if (hit(offline)) dispatch({Action::Start});
    } else if (s.page != Page::Counter) {
        if (hit(back)) dispatch({Action::Cancel});
        else if (hit(confirm)) dispatch({Action::Confirm});
    } else if (hit(lock)) {
        dispatch({Action::ToggleLock});
    } else if (!s.locked) {
        if (hit(home) || hit(away)) {
            const Team side = hit(home) ? Team::Home : Team::Away;
            if (y - y_ >= 48) dispatch({Action::Subtract, side});
            else if (!dragged_)
                dispatch({Action::Add, side});
        } else if (hit(minus_home)) dispatch({Action::Subtract});
        else if (hit(minus_away)) dispatch({Action::Subtract, Team::Away});
        else if (hit(leave)) dispatch({Action::Leave});
        else if (hit(reset)) dispatch({Action::Reset});
    }
}

void View::button(Button button)
{
    cancel();
    switch (button) {
    case Button::Key: dispatch({snapshot().page == Page::Menu ? Action::Start : Action::Undo}); break;
    case Button::Power: dispatch({Action::ToggleLock}); break;
    case Button::Home: dispatch({Action::Add}); break;
    case Button::Away: dispatch({Action::Add, Team::Away}); break;
    case Button::MinusHome: dispatch({Action::Subtract}); break;
    case Button::MinusAway: dispatch({Action::Subtract, Team::Away}); break;
    case Button::Reset: dispatch({Action::Reset}); break;
    case Button::Leave: dispatch({Action::Leave}); break;
    case Button::Cancel: dispatch({Action::Cancel}); break;
    case Button::Confirm: dispatch({Action::Confirm}); break;
    }
}
} // namespace remote14
