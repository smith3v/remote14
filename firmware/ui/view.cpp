#include "widgets.hpp"
#ifdef REMOTE14_WIFI_DEMO
#include "wifi_demo.hpp"
#endif
#include <cstdlib>

extern "C" { LV_FONT_DECLARE(remote14_score) }

namespace remote14 {
namespace widgets {
lv_obj_t *tile(Rect r, unsigned color)
{
    auto *obj = lv_obj_create(lv_screen_active());
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, r.w, r.h);
    lv_obj_set_pos(obj, r.x, r.y);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    const auto feedback = color == slate ? lv_color_lighten(lv_color_hex(color), 55)
                                            : lv_color_darken(lv_color_hex(color), 55);
    lv_obj_set_style_bg_color(obj, feedback, LV_STATE_PRESSED);
    lv_obj_set_style_radius(obj, 18, 0);
    return obj;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, unsigned color,
                const lv_font_t *font, lv_align_t align,
                int x, int y)
{
    auto *obj = lv_label_create(parent);
    lv_label_set_text(obj, text);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_align(obj, align, x, y);
    return obj;
}
} // namespace widgets
using namespace widgets;

namespace {
constexpr int tap_tolerance = 24;
constexpr Rect offline{24, 132, 432, 112};
constexpr Rect unavailable[] = {{24, 260, 432, 82}, {24, 358, 432, 82}};

bool at_limit(const Snapshot &s, Input input)
{
    const auto score = input.team == Team::Home ? s.home : s.away;
    return (input.action == Action::Add && score == max_score) ||
           (input.action == Action::Subtract && score == 0);
}


constexpr Rect home{16, 76, 218, 198}, away{246, 76, 218, 198};
constexpr Rect minus_home{16, 286, 218, 76}, minus_away{246, 286, 218, 76};
constexpr Rect leave{16, 388, 138, 72}, lock{171, 388, 138, 72}, reset{326, 388, 138, 72};
constexpr Rect back{20, 292, 214, 88}, confirm{246, 292, 214, 88};
} // namespace

void View::bind(Rect bounds, lv_obj_t *object, Input input, const char *name, bool settings, bool online)
{
    if (target_count_ >= targets_.size()) std::abort();
    targets_[target_count_++] = {bounds, object, input, name, settings, online};
}

void View::control(Rect rect, const char *text, Action action, unsigned color)
{
    auto *object = tile(rect, color);
    label(object, text, color == slate ? white : night, &lv_font_montserrat_24);
    bind(rect, object, {action}, text);
}

View::ScoreControls View::team(Rect rect, Rect minus, Team side, const char *name, unsigned color, bool locked)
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
    bind(rect, card, {Action::Add, side}, name);
    bind(minus, button, {Action::Subtract, side}, side == Team::Home ? "Home-1" : "Away-1");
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
    cancel();
    target_count_ = 0;
    lv_obj_clean(root);
    lv_obj_set_style_bg_color(root, lv_color_hex(night), 0);
    const char *title = s.page == Page::Menu ? "REMOTE 14" : "OFFLINE";
#ifdef REMOTE14_WIFI_DEMO
    if (demo::active()) title = "Wi-Fi demo";
#endif
    if (online_) title = "ONLINE";
    if (scan_open_) title = pairing_screen() ? "Dash14" :
                            screen_ == Screen::Settings ? "Settings" : screen_ == Screen::Saved ? "Saved" :
                            screen_ == Screen::Nearby ? "Nearby" : "Wi-Fi";
    label(root, title, mint,
          &lv_font_montserrat_24, LV_ALIGN_TOP_LEFT, 20, 20);
    wifi_ = label(root, "", muted, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 26);
    status_ = label(root, "", white, LV_FONT_DEFAULT, LV_ALIGN_TOP_RIGHT, -20, 26);
    power(power_, percent_);
    network(network_);
    if (scan_open_) return draw_scan();
    if (online_) return draw_online();
#ifdef REMOTE14_WIFI_DEMO
    if (demo::active()) return demo::draw(*this);
    constexpr bool has_settings = true;
#else
    const bool has_settings = scanner_ != nullptr;
#endif
    if (s.page == Page::Menu) {
        label(root, "Choose a mode", white, &lv_font_montserrat_24, LV_ALIGN_TOP_LEFT, 24, 78);
        auto *card = tile(offline, mint);
        bind(offline, card, {Action::Start}, "Offline");
        label(card, "Offline", night, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24, -12);
        label(card, "Standalone counter", night, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
        label(card, LV_SYMBOL_RIGHT, night, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -26);
        for (int i = 0; i < 2; ++i) {
            auto *row = tile(unavailable[i], slate);
            if (!i && scanner_) {
                bind(unavailable[i], row, {}, "Online", false, true);
                label(row, "Online", white, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24, -12);
                const bool pending = results_ && results_->match.pending;
                label(row, pending ? "Saved action to recover" : "Connected match", muted,
                      LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
                label(row, LV_SYMBOL_RIGHT, mint, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -24);
                continue;
            }
            if (i && has_settings) {
                bind(unavailable[i], row, {}, "Settings", true);
                label(row, "Settings", white, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 24);
                label(row, LV_SYMBOL_RIGHT, mint, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -24);
                continue;
            }
            label(row, i ? "Settings" : "Online", muted, &lv_font_montserrat_24,
                  LV_ALIGN_LEFT_MID, 24, i ? 0 : -12);
            if (!i) label(row, "Connected match", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 24, 18);
            label(row, "Unavailable", muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -24);
        }
    } else if (s.page == Page::Counter) {
        home_ = team(home, minus_home, Team::Home, "Home", mint, s.locked);
        away_ = team(away, minus_away, Team::Away, "Away", amber, s.locked);
        home_.update(s.home);
        away_.update(s.away);
        if (s.locked) {
            label(root, "Touch locked", white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 310);
            control(lock, "Unlock", Action::ToggleLock, mint);
        } else {
            control(leave, "Exit", Action::Leave, slate);
            control(lock, "Lock", Action::ToggleLock, slate);
            control(reset, "Reset", Action::Reset, slate);
        }
    } else {
        const bool exiting = s.page == Page::Leave;
        label(root, exiting ? "Exit Offline?" : "Reset scores?", white,
              &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 110);
        auto *summary = label(root, "", mint, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 170);
        lv_label_set_text_fmt(summary, "Home  %u     /     Away  %u", s.home, s.away);
        label(root, exiting ? "Both scores will be discarded." : "Both scores will return to zero.",
              white, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, 222);
        control(back, "Cancel", Action::Cancel, slate);
        control(confirm, exiting ? "Discard" : "Reset", Action::Confirm, amber);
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
    if (scanning_ && job_ == wifi::Job::Scan) return lv_label_set_text(wifi_, "Scanning...");
    if (!scanning_ && results_) {
        const char *probe = nullptr;
        switch (results_->status) {
        case wifi::Status::ServiceReady:
            if (available) probe = "Dash14 reachable";
            break;
        case wifi::Status::ServiceCertificate: probe = "Certificate error"; break;
        case wifi::Status::ServiceDenied: probe = "Access denied"; break;
        case wifi::Status::ServiceUnavailable: probe = "Dash14 unavailable"; break;
        case wifi::Status::ServiceClock: probe = "Clock unavailable"; break;
        default: break;
        }
        if (probe) return lv_label_set_text(wifi_, probe);
    }
    if (auto_active_) {
        const char *state = auto_stopping_ ? "Stopping..." : scanning_ ? "Connecting..." :
            available ? "Auto connected" :
            auto_waiting_ ? "Auto: wait 30s" : "Auto waiting";
        return lv_label_set_text(wifi_, state);
    }
    if (scanning_) return lv_label_set_text(wifi_, "Working...");
    if (results_ && results_->shutdown_failed) return lv_label_set_text(wifi_, "Radio error");
#ifdef REMOTE14_WIFI_DEMO
    if (demo::active()) return lv_label_set_text(wifi_, available ? "Connected" : "Disconnected");
    if (available) return lv_label_set_text(wifi_, "Wi-Fi demo on");
#endif
    if (scanner_) return lv_label_set_text(wifi_, available ? "Connected" : "Not connected");
    lv_label_set_text(wifi_, available ? "Wi-Fi available" : "Wi-Fi off");
}

bool View::dispatch(Input input)
{
    const auto before = snapshot();
    if (at_limit(before, input)) return false;

    // This view owns the queue and drains it after every logical input.
    if (!offline_.post(input)) return false;
    offline_.drain(lv_tick_get());
    const auto after = snapshot();
    if (before.page != after.page || before.locked != after.locked) draw();
    else if (before.home != after.home) home_.update(after.home);
    else if (before.away != after.away) away_.update(after.away);
    else return false;
    return true;
}

TapEvent View::press(int x, int y)
{
    cancel();
    const auto s = snapshot();
    for (unsigned i = 0; i < target_count_; ++i) {
        auto &target = targets_[i];
        if (!target.bounds.contains(x, y)) continue;
        if (at_limit(s, target.input)) return {"limit", target.name};
        pressed_ = &target;
        x_ = x;
        y_ = y;
        lv_obj_add_state(target.object, LV_STATE_PRESSED);
        lv_timer_ready(lv_display_get_refr_timer(lv_display_get_default()));
        return {"pressed", target.name};
    }
    if (s.locked) return {"locked"};
    if (s.page == Page::Menu) {
        for (auto row : unavailable)
            if (row.contains(x, y)) return {"unavailable"};
    }
    return {"miss"};
}

TapEvent View::cancel()
{
    if (!pressed_) return {};
    const auto *target = pressed_;
    pressed_ = nullptr;
    lv_obj_remove_state(target->object, LV_STATE_PRESSED);
    lv_timer_ready(lv_display_get_refr_timer(lv_display_get_default()));
    return {"cancelled", target->name};
}

TapEvent View::move(int x, int y)
{
    if (!pressed_) return {};
    // Leaving the target or exceeding the tolerance permanently cancels this contact.
    if (std::abs(x - x_) > tap_tolerance || std::abs(y - y_) > tap_tolerance)
        return {"movement", cancel().target};
    if (!pressed_->bounds.contains(x, y)) return {"outside", cancel().target};
    return {};
}

TapEvent View::release(int x, int y)
{
    auto event = move(x, y);
    if (!pressed_) return event;
#ifdef REMOTE14_WIFI_DEMO
    if (pressed_->settings) {
        const auto *name = cancel().target;
        demo::tap(x_, y_, x, y);
        if (demo::busy()) return {"accepted", name};
        network_ = demo::connected();
        draw();
        return {"accepted", name};
    }
#endif
    if (pressed_->settings && scanner_) {
        const auto *name = cancel().target;
        if (scan_tap(x, y)) draw();
        return {"accepted", name};
    }
    if (pressed_->online) {
        const auto *name = cancel().target;
        if (online_tap(x, y)) draw();
        return {"accepted", name};
    }
    const auto input = pressed_->input;
    const auto *name = cancel().target;
    return {dispatch(input) ? "accepted" : "rejected", name};
}

void View::button(Button button)
{
    cancel();
#ifdef REMOTE14_WIFI_DEMO
    if (demo::active()) return;
#endif
    if (online_) {
        if (button == Button::Power) {
            online_locked_ = !online_locked_;
            online_confirm_ = false;
            draw();
        }
        return;
    }
    if (scan_open_) {
        if (button == Button::Key || button == Button::Cancel) {
            if (pairing_screen()) {
                if (!scanning_) {
                    leave_pairing();
                    draw();
                }
                return;
            }
            clear_draft();
            scan_open_ = false;
            draw();
        }
        return;
    }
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
