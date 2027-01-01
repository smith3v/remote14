#include "widgets.hpp"
#include "../wifi/failover.hpp"
#include <cstring>

namespace remote14 {
using namespace widgets;
namespace {
using wifi::Job;
using wifi::Status;
constexpr Rect back{6, 398, 88, 68}, saved{99, 398, 94, 68};
constexpr Rect more{198, 398, 83, 68}, rescan{365, 398, 110, 68};
constexpr Rect add{286, 398, 189, 68}, manual{99, 398, 94, 68};
constexpr Rect nearby_off{286, 398, 74, 68};
constexpr Rect options{28, 146, 424, 66};
constexpr Rect up{28, 102, 106, 64}, down{346, 102, 106, 64};
constexpr Rect auto_on{28, 210, 206, 62}, auto_off{246, 210, 206, 62};
constexpr Rect visible{28, 318, 206, 62}, hidden{246, 318, 206, 62};
constexpr Rect mode(unsigned i) { return {16 + int(i) * 152, 186, 144, 72}; }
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
    case Status::Waiting: return "Retrying in 30 seconds";
    case Status::Updated: return "Settings saved";
    case Status::Missing: return "Not found. Check hotspot.";
    case Status::Auth: return "Check password and security.";
    case Status::Connected: return "Joined Wi-Fi";
    case Status::Saved: return "Joined and saved";
    case Status::Forgotten: return "Profile removed";
    case Status::Disconnected: return "Disconnected";
    case Status::Timeout: return "No IP address. Try again.";
    case Status::Unavailable: return "Restart to use Wi-Fi";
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

void View::clear_draft()
{
    clear_key();
    selection_ = {};
    retry_ = false;
}

void View::load_profiles()
{
    submit(Job::Load);
    boot_pending_ = scanning_;
}

void View::open_networks()
{
    if (scanning_) return;
    offset_ = 0;
    screen_ = Screen::Saved;
    if (results_ && results_->shutdown_failed) return;
    if (!results_) submit(Job::Load);
    else if (!results_->saved_count) submit(Job::Scan);
}

void View::submit(Job job)
{
    if (job == Job::Connect || job == Job::Once || job == Job::Remember || job == Job::Disconnect)
        auto_active_ = false;
    scan_from_saved_ = job == Job::Scan && results_ && results_->saved_count;
    job_ = job;
    results_ = nullptr;
    scanning_ = scanner_->start(job, selection_, {password_, length_});
    if (!scanning_) auto_active_ = false;
    retry_ = scanning_ && (job == Job::Once || job == Job::Remember || job == Job::Connect);
    if (!retry_) clear_draft();
    offset_ = 0;
    if (job == Job::Scan) screen_ = Screen::Nearby;
    else if (job == Job::AutoStart || job == Job::AutoNext || job == Job::Load)
        screen_ = Screen::Saved;
    else screen_ = Screen::Result;
}

bool View::poll_scan()
{
    if (!scanning_) {
        if (scanner_ && !(scan_open_ && pressed_)) {
            const bool connected = scanner_->connected();
            if (network_ != connected) {
                network(connected);
                if (scan_open_ && (screen_ == Screen::Saved || screen_ == Screen::Result)) draw();
            }
        }
        // Never replace a form, a scan or a pending touch with a background retry.
        if (auto_active_ && !network_ && (!scan_open_ || (screen_ == Screen::Saved && !pressed_))) {
            const auto delay = auto_waiting_ ? wifi::rescan_delay_ms : 1000u;
            if (lv_tick_elaps(auto_finished_) >= delay) {
                submit(auto_waiting_ ? Job::AutoStart : Job::AutoNext);
                if (scan_open_) draw();
                else network(false);
            }
        }
        if (scan_open_ && (retry_ || screen_ == Screen::Ssid || screen_ == Screen::Security ||
                           screen_ == Screen::Password || screen_ == Screen::Edit) &&
            lv_tick_elaps(last_input_) >= 120000) {
            clear_draft();
            screen_ = results_->saved_count ? Screen::Saved : Screen::Nearby;
            offset_ = 0;
            draw();
        }
        return false;
    }
    if (scan_open_ && pressed_) return false;
    results_ = scanner_->poll();
    if (!results_) return false;
    scanning_ = false;
    network_ = scanner_->connected();
    const auto status = results_->status;
    if (results_->shutdown_failed || (status != Status::Failed && status != Status::Missing &&
        status != Status::Auth && status != Status::Timeout)) clear_draft();
    if (results_->shutdown_failed) {
        auto_active_ = auto_stopping_ = false;
    } else if (job_ == Job::Load) {
        const bool start_auto = boot_pending_ && results_->automatic_count;
        boot_pending_ = false;
        if (start_auto) {
            auto_active_ = true;
            submit(Job::AutoStart);
        } else if (scan_open_ && !results_->saved_count) submit(Job::Scan);
    } else if (auto_stopping_) {
        auto_stopping_ = false;
        submit(Job::Disconnect);
    } else if (auto_active_) {
        if (job_ != Job::Scan) {
            auto_finished_ = lv_tick_get();
            auto_waiting_ = status == Status::Waiting;
        }
        if (status == Status::ServiceCertificate || status == Status::ServiceDenied) {
            auto_active_ = false;
        } else if (status == Status::Unavailable) {
            auto_active_ = false;
            screen_ = Screen::Result;
        } else if (!results_->automatic_count ||
                   (status == Status::Storage && (job_ == Job::AutoStart || job_ == Job::AutoNext))) {
            auto_active_ = false;
        }
    }
    if (scan_open_) draw();
    else network(network_);
    return true;
}

void View::show_length()
{
    if (screen_ == Screen::Ssid)
        lv_label_set_text(length_label_, length_ ? selection_.ssid : "Enter network name (SSID)");
    else
        lv_label_set_text_fmt(length_label_, "Password   %u / 63     (8 minimum)", length_);
}

bool View::scan_tap(int x, int y)
{
    last_input_ = lv_tick_get();
    const auto hit = [&](Rect r) { return r.contains(x, y); };
    if (!scan_open_) {
        scan_open_ = true;
        open_networks();
        return true;
    }
    if (hit(back)) {
        clear_draft();
        if (scanning_ && scan_from_saved_ && screen_ == Screen::Nearby) {
            screen_ = Screen::Saved;
            return true;
        }
        if (scanning_ || !results_ || results_->shutdown_failed || screen_ == Screen::Saved ||
            (screen_ == Screen::Nearby && !results_->saved_count)) scan_open_ = false;
        else if (screen_ == Screen::Forget || screen_ == Screen::Edit) screen_ = Screen::Profile;
        else if (screen_ == Screen::Profile) screen_ = Screen::Saved;
        else {
            const bool entry = screen_ == Screen::Password || screen_ == Screen::Security ||
                               screen_ == Screen::Ssid;
            screen_ = entry || !results_->saved_count ? Screen::Nearby : Screen::Saved;
            offset_ = 0;
        }
        return true;
    }
    if (auto_active_ && scanning_ && hit(remove)) {
        auto_stopping_ = true;
        return true;
    }
    auto &prefs = selection_.preferences;
    if (screen_ == Screen::Ssid || screen_ == Screen::Password) {
        const bool ssid = screen_ == Screen::Ssid;
        if (ssid && hit(remember)) {
            if (!length_) return false;
            length_ = layout_ = 0;
            screen_ = Screen::Security;
        } else if (hit(once) || hit(remember)) {
            if (selection_.security != wifi::Security::Open && length_ < 8) {
                lv_label_set_text(length_label_, "Enter at least 8 characters");
                return false;
            }
            submit(hit(once) ? Job::Once : Job::Remember);
        } else if (hit(shift)) layout_ ^= 1;
        else if (hit(symbols)) layout_ = layout_ >= 2 ? 0 : 2;
        else {
            auto *buffer = ssid ? selection_.ssid : password_;
            if (hit(erase)) {
                if (length_) buffer[--length_] = 0;
            } else if (length_ < (ssid ? 32u : 63u)) {
                if (hit(space)) buffer[length_++] = ' ';
                else for (unsigned i = 0; layouts[layout_][i]; ++i)
                    if (hit(key(i))) { buffer[length_++] = layouts[layout_][i]; break; }
            }
            show_length();
            return false;
        }
    } else if ((screen_ == Screen::Security || screen_ == Screen::Edit) &&
               (hit(visible) || hit(hidden))) {
        prefs.hidden = hit(hidden);
    } else if (screen_ == Screen::Security) {
        if (hit(remember)) screen_ = Screen::Password;
        else for (unsigned i = 0; i < 3; ++i)
            if (hit(mode(i))) selection_.security = wifi::Security(i);
    } else if (screen_ == Screen::Edit) {
        const unsigned total = results_->edit_count(selected_);
        if (hit(up) && prefs.position > 1) --prefs.position;
        if (hit(down) && prefs.position && prefs.position < total) ++prefs.position;
        if (hit(auto_on) && !prefs.position) prefs.position = total;
        if (hit(auto_off)) prefs.position = 0;
        if (hit(remember)) submit(Job::Update);
    } else if (screen_ == Screen::Profile) {
        const auto &row = results_->saved[selected_];
        selection_.slot = row.slot;
        prefs = row.preferences;
        if (hit(options)) screen_ = Screen::Edit;
        else if (hit(remove)) screen_ = Screen::Forget;
        else submit(Job::Connect);
    } else if (screen_ == Screen::Forget) submit(Job::Forget);
    else if ((screen_ != Screen::Saved && hit(rescan)) ||
             (screen_ == Screen::Saved && hit(add))) { clear_draft(); submit(Job::Scan); }
    else if (screen_ == Screen::Result && hit(action)) submit(retry_ ? job_ : Job::Disconnect);
    else if (screen_ == Screen::Saved && hit(saved)) {
        if (auto_active_ || network_) submit(Job::Disconnect);
        else {
            auto_active_ = true;
            submit(Job::AutoStart);
        }
    } else if (screen_ == Screen::Nearby && hit(nearby_off)) submit(Job::Disconnect);
    else if (screen_ == Screen::Nearby && hit(manual)) { clear_draft(); screen_ = Screen::Ssid; }
    else if (hit(saved)) { clear_draft(); offset_ = 0; screen_ = Screen::Saved; }
    else if (hit(more)) {
        const auto count = screen_ == Screen::Saved ? results_->saved_count : results_->count;
        offset_ = offset_ + 4 < count ? offset_ + 4 : 0;
    } else {
        for (unsigned i = 0; i < 4; ++i) {
            if (!hit(row(i))) continue;
            selected_ = offset_ + i;
            if (screen_ == Screen::Saved) screen_ = Screen::Profile;
            else {
                const auto &r = results_->rows[selected_];
                std::memcpy(selection_.ssid, r.ssid, sizeof(selection_.ssid));
                selection_.security = *r.mode;
                screen_ = Screen::Password;
            }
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
    auto centered = [&](const char *value, int y) {
        auto *obj = text(value, y);
        lv_obj_set_width(obj, 448);
        lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
        return obj;
    };
    button(back, "Back");
    if (auto_active_ && scanning_ && (job_ == Job::AutoStart || job_ == Job::AutoNext)) {
        text("Auto-connect", 78, mint);
        if (auto_stopping_) {
            text("Stopping after this attempt", 180);
            return;
        }
        text("Trying saved networks...", 146);
        text("Back keeps Auto running", 258, muted);
        button(remove, "Off", amber);
        return;
    }
    if (scanning_) {
        text(job_ == Job::Scan && screen_ == Screen::Nearby ? "Looking for 2.4 GHz networks" :
             retry_ ? "Joining and waiting for IP..." : "Please wait...", 192);
        return;
    }
    if (!results_) {
        text(job_ == Job::Scan ? "Scan failed" : "Cannot start. Rescan to retry.", 192);
        button(rescan, "Rescan", mint);
        return;
    }
    if (results_->shutdown_failed) { text("Restart to stop Wi-Fi", 192); return; }
    const auto &prefs = selection_.preferences;
    if (screen_ == Screen::Security || screen_ == Screen::Edit) {
        if (screen_ == Screen::Security) {
            centered(selection_.ssid, 76);
            text("Security", 134, muted);
            constexpr const char *names[] = {"Open", "WPA2", "WPA3"};
            for (unsigned i = 0; i < 3; ++i)
                button(mode(i), names[i], selection_.security == wifi::Security(i) ? mint : slate);
            button(remember, "Next", mint);
        } else {
            text("Connection order", 64, muted);
            if (prefs.position) {
                const unsigned total = results_->edit_count(selected_);
                lv_label_set_text_fmt(text("", 120), "%u of %u", prefs.position, total);
                if (prefs.position > 1) button(up, LV_SYMBOL_UP);
                if (prefs.position < total) button(down, LV_SYMBOL_DOWN);
            } else text("Manual only", 120, muted);
            if (results_->saved[selected_].mode == wifi::Security::Open)
                text("Auto-connect to open Wi-Fi", 174, amber);
            else text("Auto-connect", 174, muted);
            button(auto_on, "On", prefs.position ? mint : slate);
            button(auto_off, "Off", prefs.position ? slate : mint);
            button(remember, "Save", mint);
        }
        text("Network visibility", 282, muted);
        button(visible, "Visible", prefs.hidden ? slate : mint);
        button(hidden, "Hidden", prefs.hidden ? mint : slate);
        return;
    }
    if (screen_ == Screen::Password || screen_ == Screen::Ssid) {
        if (selection_.security == wifi::Security::Open) {
            text("Join an unencrypted network?", 142, amber);
            wifi::ScanResults::Row display;
            display.identify(selection_.ssid);
            centered(display.name, 198);
            text("Only join a trusted network.", 265);
        } else {
            length_label_ = centered("", 62);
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
        if (screen_ == Screen::Ssid) {
            button(remember, "Next", mint);
            return;
        }
        button(once, "Use once");
        if (results_->storage) button(remember, "Remember", mint);
        else label(lv_screen_active(), "No storage", amber, LV_FONT_DEFAULT, LV_ALIGN_TOP_LEFT, 310, 426);
        return;
    }
    if (screen_ == Screen::Profile || screen_ == Screen::Forget) {
        const auto &p = results_->saved[selected_];
        centered(p.name, 62);
        if (screen_ == Screen::Forget) {
            text("Remove this profile?", 165);
            button(remove, "Confirm removal", amber);
        } else {
            text(p.security, 102, muted);
            button(options, "Preferences");
            button(action, p.mode == wifi::Security::Open ? "Join open network" : "Connect", mint);
            button(remove, "Forget", amber);
        }
        return;
    }
    if (screen_ == Screen::Result) {
        if (results_->saved_count) button(saved, "Saved");
        if (!results_->saved_count || retry_) button(rescan, "Rescan", mint);
        text(message(results_->status), 150);
        if (retry_) button(action, "Retry", mint);
        else if (network_) button(action, "Disconnect");
        return;
    }
    const bool stored = screen_ == Screen::Saved;
    if (stored) {
        button(add, "+ Add network", mint);
        if (auto_active_ || network_) button(saved, "Off", amber);
        else if (results_->automatic_count) button(saved, "Auto");
    } else {
        button(manual, "Manual");
        if (network_) button(nearby_off, "Off", amber);
        button(rescan, "Rescan", mint);
    }
    if (stored && !results_->storage) { text("Storage unavailable", 192); return; }
    if (!stored && results_->failed) { text("Scan failed", 192); return; }
    const auto &rows = stored ? results_->saved : results_->rows;
    const unsigned count = stored ? results_->saved_count : results_->count;
    if (!count) text(stored ? "No saved networks" : "No networks found", 192);
    if (count > 4) button(more, "More");
    for (unsigned i = offset_; i < count && i < offset_ + 4; ++i) {
        const auto &r = rows[i];
        auto bounds = row(i - offset_);
        const bool manual = stored && !r.preferences.position;
        auto *card = tile(bounds, manual ? night : slate);
        if (r.mode) bind(bounds, card, {}, "Network", true);
        if (manual) {
            lv_obj_set_style_border_width(card, 2, 0);
            lv_obj_set_style_border_color(card, lv_color_hex(muted), 0);
            lv_obj_set_style_bg_color(card, lv_color_hex(slate), LV_STATE_PRESSED);
            label(card, LV_SYMBOL_PAUSE, amber, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 19, 0);
        } else if (stored) {
            auto *number = label(card, "", mint, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 14, 0);
            lv_label_set_text_fmt(number, "%u.", r.preferences.position);
        }
        const int inset = stored ? 62 : 16;
        auto *name = label(card, r.name, r.mode ? white : muted, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, inset, -12);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        const bool current = stored && network_ && results_->active != wifi::temporary &&
                             results_->active == r.slot;
        lv_obj_set_width(name, (current ? 380 : 428) - inset);
        if (current) label(card, LV_SYMBOL_OK, mint, &lv_font_montserrat_24, LV_ALIGN_RIGHT_MID, -16, 0);
        auto *info = label(card, "", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, inset, 17);
        if (stored) lv_label_set_text_fmt(info, "%s   %s%s", r.security,
            r.preferences.position ? "Auto" : "Manual",
            r.preferences.hidden ? "   Hidden" : "");
        else lv_label_set_text_fmt(info, "%s    Ch %u    %d dBm%s", r.security, r.channel,
                                   r.rssi, r.mode ? "" : "    Unsupported");
    }
}
} // namespace remote14
