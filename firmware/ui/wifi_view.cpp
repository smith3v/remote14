#include "widgets.hpp"

namespace remote14 {
using namespace widgets;
namespace {
using wifi::Job;
using wifi::Status;
constexpr Rect back{12, 398, 98, 68}, saved{118, 398, 104, 68};
constexpr Rect more{230, 398, 94, 68}, rescan{332, 398, 136, 68};
constexpr Rect once{119, 398, 154, 68}, remember{282, 398, 186, 68};
constexpr Rect action{28, 228, 424, 72}, remove{28, 312, 424, 66};
constexpr Rect shift{8, 330, 104, 54}, symbols{120, 330, 100, 54};
constexpr Rect space{228, 330, 128, 54}, erase{364, 330, 108, 54};
constexpr Rect row(unsigned i) { return {16, 70 + 79 * int(i), 448, 72}; }
constexpr Rect key(unsigned i) { return {5 + 47 * int(i % 10), 106 + 55 * int(i / 10), 44, 51}; }
constexpr const char *layouts[] = {
    "1234567890qwertyuiopasdfghjkl.zxcvbnm-_@",
    "1234567890QWERTYUIOPASDFGHJKL.ZXCVBNM-_@",
    "1234567890!@#$%^&*()-_=+[]{}\\|;:'\",.<>/?",
    "~`"
};

const char *message(Status status)
{
    switch (status) {
    case Status::Connected: return "Joined Wi-Fi";
    case Status::Saved: return "Joined and saved";
    case Status::Forgotten: return "Profile removed";
    case Status::Disconnected: return "Disconnected";
    case Status::Timeout: return "No IP address. Try again.";
    case Status::Storage: return "Storage unavailable";
    case Status::Full: return "Remove a saved network first";
    case Status::Downgrade: return "Security downgrade blocked";
    case Status::NotSaved: return "Joined but not saved";
    default: return "Could not join. Check Wi-Fi.";
    }
}
}

void View::clear_key()
{
    volatile char *bytes = password_;
    for (unsigned i = 0; i < sizeof(password_); ++i) bytes[i] = 0;
    length_ = layout_ = 0;
}

void View::submit(Job job)
{
    job_ = job;
    results_ = nullptr;
    scanning_ = scanner_->start(job, selected_, {password_, length_});
    clear_key();
    offset_ = 0;
    screen_ = job == Job::Scan ? Screen::Nearby : Screen::Result;
}

bool View::poll_scan()
{
    if (!scanning_) {
        if (scanner_ && network_ != scanner_->connected()) network(scanner_->connected());
        return false;
    }
    if (scan_open_ && pressed_) return false;
    results_ = scanner_->poll();
    if (!results_) return false;
    scanning_ = false;
    network_ = scanner_->connected();
    if (scan_open_) draw();
    else network(network_);
    return true;
}

void View::show_length()
{
    lv_label_set_text_fmt(length_label_, "Password   %u / 63     (8 minimum)", length_);
}

bool View::scan_tap(int x, int y)
{
    const auto hit = [&](Rect r) { return r.contains(x, y); };
    if (!scan_open_) {
        scan_open_ = true;
        if (!scanning_ && !(results_ && results_->shutdown_failed)) submit(Job::Scan);
        return true;
    }
    if (hit(back)) {
        clear_key();
        if (scanning_ || !results_ || results_->shutdown_failed || screen_ == Screen::Nearby)
            scan_open_ = false;
        else if (screen_ == Screen::Forget) screen_ = Screen::Profile;
        else if (screen_ == Screen::Profile) screen_ = Screen::Saved;
        else { screen_ = Screen::Nearby; offset_ = 0; }
        return true;
    }
    if (screen_ == Screen::Password) {
        if (hit(once) || hit(remember)) {
            if (results_->rows[selected_].mode != wifi::Security::Open && length_ < 8) {
                lv_label_set_text(length_label_, "Enter at least 8 characters");
                return false;
            }
            submit(hit(once) ? Job::Once : Job::Remember);
        } else if (hit(shift)) layout_ ^= 1;
        else if (hit(symbols)) layout_ = layout_ >= 2 ? 0 : 2;
        else {
            if (hit(erase)) {
                if (length_) password_[--length_] = 0;
            } else if (length_ < 63) {
                if (hit(space)) password_[length_++] = ' ';
                else for (unsigned i = 0; layouts[layout_][i]; ++i)
                    if (hit(key(i))) { password_[length_++] = layouts[layout_][i]; break; }
            }
            show_length();
            return false;
        }
    } else if (screen_ == Screen::Profile) {
        if (hit(remove)) screen_ = Screen::Forget;
        else submit(Job::Connect);
    } else if (screen_ == Screen::Forget) submit(Job::Forget);
    else if (hit(rescan)) submit(Job::Scan);
    else if (screen_ == Screen::Result && hit(action)) submit(Job::Disconnect);
    else if (screen_ == Screen::Saved && hit(saved)) submit(Job::Disconnect);
    else if (hit(saved)) { offset_ = 0; screen_ = Screen::Saved; }
    else if (hit(more)) {
        const auto count = screen_ == Screen::Saved ? results_->saved_count : results_->count;
        offset_ = offset_ + 4 < count ? offset_ + 4 : 0;
    } else {
        for (unsigned i = 0; i < 4; ++i) {
            if (!hit(row(i))) continue;
            selected_ = offset_ + i;
            screen_ = screen_ == Screen::Saved ? Screen::Profile : Screen::Password;
            break;
        }
    }
    return true;
}

void View::draw_scan()
{
    auto button = [this](Rect bounds, const char *name, unsigned color = slate) {
        auto *object = tile(bounds, color);
        label(object, name, color == slate ? white : night, &lv_font_montserrat_24);
        bind(bounds, object, {}, "Wi-Fi", true);
    };
    auto text = [](const char *msg, int y, unsigned color = white) {
        return label(lv_screen_active(), msg, color, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, y);
    };
    button(back, "Back");
    if (scanning_) {
        text(job_ == Job::Scan ? "Looking for 2.4 GHz networks" : "Please wait...", 192);
        return;
    }
    if (!results_) {
        text("Scan failed", 192);
        button(rescan, "Rescan", mint);
        return;
    }
    if (results_->shutdown_failed) { text("Restart to stop Wi-Fi", 192); return; }
    if (screen_ == Screen::Password) {
        const auto &r = results_->rows[selected_];
        if (r.mode == wifi::Security::Open) {
            text("Join an unencrypted network?", 142, amber);
            text(r.name, 198);
            text("Only join a trusted network.", 265);
        } else {
            length_label_ = text("", 62);
            show_length();
            for (unsigned i = 0; layouts[layout_][i]; ++i) {
                char caption[] = {layouts[layout_][i], 0};
                button(key(i), caption);
            }
            button(shift, layout_ < 2 ? "Shift" : "More", layout_ % 2 ? mint : slate);
            button(symbols, layout_ < 2 ? "#+=" : "ABC");
            button(space, "Space");
            button(erase, "Del");
        }
        button(once, "Use once");
        if (results_->storage) button(remember, "Remember", mint);
        else label(lv_screen_active(), "No storage", amber, LV_FONT_DEFAULT, LV_ALIGN_TOP_LEFT, 310, 426);
        return;
    }
    if (screen_ == Screen::Profile || screen_ == Screen::Forget) {
        const auto &p = results_->saved[selected_];
        text(p.name, 96);
        if (screen_ == Screen::Forget) {
            text("Remove this profile?", 165);
            button(remove, "Confirm removal", amber);
        } else {
            text(p.security, 152, muted);
            button(action, p.mode == wifi::Security::Open ? "Join open network" : "Connect", mint);
            button(remove, "Forget", amber);
        }
        return;
    }
    button(rescan, "Rescan", mint);
    if (screen_ != Screen::Saved) button(saved, "Saved");
    if (screen_ == Screen::Result) {
        text(message(results_->status), 150);
        if (network_) button(action, "Disconnect");
        return;
    }
    const bool stored = screen_ == Screen::Saved;
    if (stored && network_) button(saved, "Off", amber);
    if (stored && !results_->storage) { text("Storage unavailable", 192); return; }
    if (!stored && results_->failed) { text("Scan failed", 192); return; }
    const auto &rows = stored ? results_->saved : results_->rows;
    const unsigned count = stored ? results_->saved_count : results_->count;
    if (!count) text(stored ? "No saved networks" : "No networks found", 192);
    if (count > 4) button(more, "More");
    for (unsigned i = offset_; i < count && i < offset_ + 4; ++i) {
        const auto &r = rows[i];
        auto bounds = row(i - offset_);
        auto *card = tile(bounds, slate);
        if (r.mode) bind(bounds, card, {}, "Network", true);
        auto *name = label(card, r.name, r.mode ? white : muted, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 16, -12);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_width(name, 410);
        auto *info = label(card, "", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 16, 17);
        if (stored) lv_label_set_text_fmt(info, "%s    Saved", r.security);
        else lv_label_set_text_fmt(info, "%s    Ch %u    %d dBm%s", r.security, r.channel,
                                   r.rssi, r.mode ? "" : "    Unsupported");
    }
}
} // namespace remote14
