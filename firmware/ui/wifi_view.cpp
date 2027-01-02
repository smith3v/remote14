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
constexpr Rect wifi_menu{24, 105, 432, 96}, dash14_menu{24, 225, 432, 96};
constexpr Rect production{24, 80, 432, 83}, development{24, 177, 432, 83};
constexpr Rect custom_address{24, 274, 432, 83};
constexpr char production_origin[] = "https://overlay.heren11.nl";
constexpr char development_origin[] = "https://dash14-dev.smith3v.com";
constexpr Rect pair_again{24, 321, 206, 62}, unpair_device{250, 321, 206, 62};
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
    if (scanning_) {
        screen_ = job_ == Job::Scan ? Screen::Nearby : Screen::Saved;
        return;
    }
    offset_ = 0;
    screen_ = Screen::Saved;
    if (results_ && results_->shutdown_failed) return;
    if (!results_) submit(Job::Load);
    else if (!results_->saved_count) submit(Job::Scan);
}

void View::submit(Job job)
{
    if (wifi::pairing_job(job)) {
        job_ = job;
        scanning_ = scanner_->start(job, selection_, {});
        pair_error_ = !scanning_;
        if (scanning_) results_ = nullptr;
        return;
    }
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
    if (screen_ == Screen::Settings && scan_open_ && (job == Job::AutoStart || job == Job::AutoNext)) return;
    if (job == Job::Scan) screen_ = Screen::Nearby;
    else if (job == Job::AutoStart || job == Job::AutoNext || job == Job::Load)
        screen_ = Screen::Saved;
    else screen_ = Screen::Result;
}

bool View::poll_scan()
{
    if (!scanning_) {
        if (scan_open_ && !pressed_ && screen_ == Screen::PairResult &&
            results_ && results_->pair_code[0] && !pair_expired_ &&
            lv_tick_elaps(results_->pair_started) >= dash14::pair_lifetime_ms) {
            pair_expired_ = true;
            submit(Job::PairCancel);
            draw();
        }
        if (scanner_ && !(scan_open_ && pressed_)) {
            const bool connected = scanner_->connected();
            if (network_ != connected) {
                network(connected);
                if (online_ || (scan_open_ && (screen_ == Screen::Saved || screen_ == Screen::Result))) draw();
            }
        }
        // Never replace a form, a scan or a pending touch with a background retry.
        if (auto_active_ && !network_ && (!scan_open_ || (!pressed_ && (screen_ == Screen::Saved || screen_ == Screen::Settings)))) {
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
        if (online_ && !scanning_) poll_online();
        return false;
    }
    if ((scan_open_ || online_) && pressed_) return false;
    results_ = scanner_->poll();
    if (!results_) return false;
    scanning_ = false;
    network_ = scanner_->connected();
    const auto status = results_->status;
    const bool loaded_pending = job_ == Job::Load && results_->match.pending;
    if (job_ == Job::Match) {
        accept_online();
        if (online_) draw();
        return true;
    }
    if (wifi::pairing_job(job_)) {
        if (scan_open_) draw();
        else network(network_);
        return true;
    }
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
        } else if (scan_open_ && screen_ != Screen::Settings && !results_->saved_count) submit(Job::Scan);
    } else if (auto_stopping_) {
        auto_stopping_ = false;
        submit(Job::Disconnect);
    } else if (auto_active_) {
        if (job_ != Job::Scan) {
            auto_finished_ = lv_tick_get();
            auto_waiting_ = status == Status::Waiting;
        }
        if (status == Status::Unavailable) {
            auto_active_ = false;
            screen_ = Screen::Result;
        } else if (!results_->automatic_count ||
                   (status == Status::Storage && (job_ == Job::AutoStart || job_ == Job::AutoNext))) {
            auto_active_ = false;
        }
    }
    if (scan_open_ || online_ || loaded_pending || job_ == Job::Load) draw();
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
        screen_ = Screen::Settings;
        return true;
    }
    if (pairing_screen()) return pair_tap(x, y);
    if (screen_ == Screen::Settings) {
        if (hit(back)) scan_open_ = false;
        else if (hit(wifi_menu)) open_networks();
        else if (!scanning_ && hit(dash14_menu)) {
            clear_draft();
            pair_error_ = pair_expired_ = false;
            screen_ = Screen::PairMenu;
            if (results_ && results_->paired.origin[0]) submit(Job::PairDeviceInfo);
        }
        return true;
    }
    if (hit(back)) {
        clear_draft();
        if (scanning_ && scan_from_saved_ && screen_ == Screen::Nearby) {
            screen_ = Screen::Saved;
            return true;
        }
        if (scanning_ || !results_ || results_->shutdown_failed || screen_ == Screen::Saved ||
            (screen_ == Screen::Nearby && !results_->saved_count)) screen_ = Screen::Settings;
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
        } else {
            auto *buffer = ssid ? selection_.ssid : password_;
            if (edit_text(x, y, buffer, ssid ? 32u : 63u)) return true;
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

bool View::edit_text(int x, int y, char *buffer, unsigned limit, unsigned minimum)
{
    const auto hit = [&](Rect r) { return r.contains(x, y); };
    if (hit(shift)) {
        layout_ ^= 1;
        return true;
    }
    if (hit(symbols)) {
        layout_ = layout_ >= 2 ? 0 : 2;
        return true;
    }
    if (hit(erase)) {
        if (length_ > minimum) buffer[--length_] = 0;
    } else if (length_ < limit) {
        if (hit(space) && !pairing_screen()) buffer[length_++] = ' ';
        else for (unsigned i = 0; layouts[layout_][i]; ++i)
            if (hit(key(i))) { buffer[length_++] = layouts[layout_][i]; break; }
        buffer[length_] = 0;
    }
    return false;
}

bool View::pairing_screen() const
{
    return screen_ >= Screen::PairMenu;
}

void View::leave_pairing()
{
    clear_draft();
    screen_ = Screen::Settings;
    submit(Job::PairCancel);
}

void View::show_pair_input()
{
    const char *value = screen_ == Screen::PairOrigin ? selection_.pair.origin : selection_.pair.name;
    // Keep the end visible as characters are appended on the small screen.
    const auto size = std::strlen(value);
    lv_label_set_text(length_label_, size == 0 ? "Device name" : size > 35 ? value + size - 35 : value);
}

bool View::pair_tap(int x, int y)
{
    using dash14::PairStatus;
    const auto hit = [&](Rect r) { return r.contains(x, y); };
    if (scanning_) return false;
    auto &draft = selection_.pair;
    if (hit(back)) {
        if (screen_ == Screen::PairMenu) leave_pairing();
        else if (screen_ == Screen::PairOrigin || screen_ == Screen::PairName) {
            screen_ = Screen::PairServer;
        } else if (screen_ == Screen::PairConfirm) {
            screen_ = Screen::PairName;
            length_ = std::strlen(draft.name);
            layout_ = 0;
        } else {
            if (screen_ == Screen::PairResult)
                submit(results_ && results_->paired.origin[0] ? Job::PairDeviceInfo : Job::PairCancel);
            screen_ = Screen::PairMenu;
        }
        return true;
    }
    const bool paired = results_ && results_->paired.origin[0];
    if (screen_ == Screen::PairMenu && results_ && results_->match.pending) return false;
    if (screen_ == Screen::PairMenu && paired && hit(unpair_device)) {
        screen_ = Screen::UnpairConfirm;
    } else if (screen_ == Screen::UnpairConfirm && paired && hit(remember)) {
        screen_ = Screen::PairMenu;
        submit(Job::PairUnpair);
    } else if (screen_ == Screen::PairMenu && hit(paired ? pair_again : action) &&
               results_ && results_->storage) {
        draft = results_->paired;
        screen_ = Screen::PairServer;
        pair_error_ = pair_expired_ = false;
    } else if (screen_ == Screen::PairServer) {
        if (hit(production) || hit(development)) {
            std::strcpy(draft.origin, hit(production) ? production_origin : development_origin);
            length_ = std::strlen(draft.name);
            screen_ = Screen::PairName;
        } else if (hit(custom_address)) {
            const std::string_view current(draft.origin);
            if (current.empty() || current == production_origin || current == development_origin)
                std::strcpy(draft.origin, "https://");
            length_ = std::strlen(draft.origin);
            screen_ = Screen::PairOrigin;
        }
        layout_ = 0;
    } else if (screen_ == Screen::PairOrigin || screen_ == Screen::PairName) {
        const bool origin = screen_ == Screen::PairOrigin;
        if (hit(remember)) {
            if (origin && !dash14::valid_pair_settings(draft.origin, "device")) {
                lv_label_set_text(length_label_, "Enter an HTTPS hostname");
                return false;
            }
            if (!origin && !dash14::valid_pair_settings(draft.origin, draft.name)) {
                lv_label_set_text(length_label_, "Use letters, digits, - or _");
                return false;
            }
            screen_ = origin ? Screen::PairName : Screen::PairConfirm;
            length_ = std::strlen(draft.name);
            layout_ = 0;
        } else {
            if (edit_text(x, y, origin ? draft.origin : draft.name,
                          origin ? sizeof(draft.origin) - 1 : sizeof(draft.name) - 1,
                          origin ? 8u : 0u)) return true;
            show_pair_input();
            return false;
        }
    } else if (screen_ == Screen::PairConfirm && hit(remember)) {
        screen_ = Screen::PairResult;
        submit(Job::PairBegin);
    } else if (screen_ == Screen::PairResult && hit(remember)) {
        const auto status = results_ ? results_->pairing : PairStatus::Idle;
        if (status == PairStatus::Paired && !pair_error_) return false;
        if (pair_error_) submit(job_);
        else if (!pair_expired_ && results_ &&
                 (results_->pair_code[0] || (status == PairStatus::StorageFailed && job_ == Job::PairComplete)))
            submit(Job::PairComplete);
        else {
            pair_expired_ = false;
            submit(Job::PairBegin);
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
    auto keyboard = [&](bool allow_space) {
        for (unsigned i = 0; layouts[layout_][i]; ++i) {
            char caption[] = {layouts[layout_][i], 0};
            button(key(i), caption);
        }
        button(shift, layout_ < 2 ? "Shift" : "More", layout_ % 2 ? mint : slate);
        button(symbols, layout_ < 2 ? "#+=" : "ABC");
        if (allow_space) button(space, "Space");
        button(erase, "Del");
    };
    if (screen_ == Screen::Settings) {
        button(wifi_menu, "Wi-Fi settings");
        if (!scanning_) button(dash14_menu, "Dash14 pairing");
        else text("Wi-Fi operation in progress", 256, muted);
        button(back, "Back");
        return;
    }
    if (pairing_screen()) {
        using dash14::PairStatus;
        if (scanning_) {
            text("Contacting Dash14...", 186);
            return;
        }
        button(back, "Back");
        if (screen_ == Screen::PairServer) {
            auto preset = [&](Rect bounds, const char *name, const char *origin) {
                auto *card = tile(bounds, slate);
                label(card, name, white, &lv_font_montserrat_24, LV_ALIGN_LEFT_MID, 18, -14);
                label(card, origin, muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 18, 19);
                bind(bounds, card, {}, "Wi-Fi", true);
            };
            preset(production, "Production", production_origin);
            preset(development, "Test", development_origin);
            button(custom_address, "Custom address");
            return;
        }
        if (screen_ == Screen::PairOrigin || screen_ == Screen::PairName) {
            length_label_ = centered("", 62);
            show_pair_input();
            keyboard(false);
            button(remember, "Next", mint);
            return;
        }
        auto identity = [&](const dash14::PairSettings &settings) {
            text(settings.name, 69);
            auto *host = label(lv_screen_active(), settings.origin, white, LV_FONT_DEFAULT,
                               LV_ALIGN_TOP_MID, 0, 105);
            lv_obj_set_width(host, 440);
            lv_obj_set_style_text_align(host, LV_TEXT_ALIGN_CENTER, 0);
        };
        if (screen_ == Screen::PairMenu) {
            using dash14::DeviceStatus;
            const auto state = results_ ? results_->device_access.status : DeviceStatus::Idle;
            if (results_ && results_->paired.origin[0]) {
                identity(results_->paired);
                const auto &access = results_->device_access;
                const char *line = "Pairing saved";
                if (state == DeviceStatus::Revoked) line = "Access already revoked";
                if (state == DeviceStatus::NoNetwork) line = "Connect to Wi-Fi to unpair";
                if (state == DeviceStatus::StorageFailed) line = "Could not update saved pairing";
                if (state == DeviceStatus::Retry || pair_error_) line = "Could not check Dash14";
                text(line, 182, state == DeviceStatus::Ready ? mint : white);
                if (access.id[0]) {
                    text("Send to the bot in private", 222, muted);
                    auto *command = text("", 257);
                    lv_label_set_text_fmt(command, "/unpair %s", access.id);
                } else if (state != DeviceStatus::Revoked) {
                    text("In the bot, send /devices", 222, muted);
                    text("Then send /unpair ID", 257, muted);
                }
                if (results_->match.pending) text("Resolve the saved request in Online", 345, amber);
                else {
                    button(pair_again, "Pair again");
                    button(unpair_device, state == DeviceStatus::Revoked ? "Clear pairing" : "Unpair device", amber);
                }
            } else {
                const bool unpaired = state == DeviceStatus::Unpaired || state == DeviceStatus::Revoked ||
                                      state == DeviceStatus::NoticeFailed;
                text(unpaired ? "Device unpaired" : "Pair with a Dash14 server", 130);
                if (state == DeviceStatus::NoticeFailed) text("Telegram notice failed", 174, amber);
                if (!results_ || !results_->storage) text("Secure storage unavailable", 315, amber);
                else if (results_->match.pending) text("Resolve the saved request in Online", 345, amber);
                else button(action, "Set up pairing", mint);
            }
        } else if (screen_ == Screen::UnpairConfirm) {
            if (results_) identity(results_->paired);
            text("Remove this pairing?", 230);
            text("Any match control is released.", 268, muted);
            button(remember, "Unpair", amber);
        } else if (screen_ == Screen::PairConfirm) {
            identity(selection_.pair);
            text("Request a code from this server?", 245);
            button(remember, "Request code", mint);
        } else {
            identity(selection_.pair);
            const auto status = results_ ? results_->pairing : PairStatus::Idle;
            const bool code_available = !pair_expired_ && results_ && results_->pair_code[0];
            if (code_available) {
                text(results_->pair_code, 224, mint);
                text("Send to the bot in private", 260);
                auto *instruction = text("", 298);
                lv_label_set_text_fmt(instruction, "/pair %s", results_->pair_code);
                lv_obj_set_style_text_font(instruction, LV_FONT_DEFAULT, 0);
            }
            const char *line = "Try again";
            switch (status) {
            case PairStatus::AwaitingApproval: line = "Approve in Telegram"; break;
            case PairStatus::Paired: line = "Paired"; break;
            case PairStatus::Expired: line = "Code expired"; break;
            case PairStatus::Rejected: line = "Request rejected or expired"; break;
            case PairStatus::RateLimited: line = "Wait a minute and retry"; break;
            case PairStatus::StorageFailed: line = "Could not save pairing"; break;
            case PairStatus::InvalidSettings: line = "Check server and device name"; break;
            case PairStatus::InvalidResponse: line = "Unexpected Dash14 response"; break;
            case PairStatus::NoNetwork: line = "Connect to Wi-Fi first"; break;
            case PairStatus::Retry: line = "Dash14 could not be reached"; break;
            default: break;
            }
            if (pair_expired_) line = "Code expired";
            if (pair_error_) line = "Could not start request";
            text(line, code_available ? 344 : 248);
            if (status != PairStatus::Paired || pair_error_)
                button(remember, code_available ? "Check approval" : "Retry", mint);
        }
        return;
    }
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
            keyboard(true);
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
