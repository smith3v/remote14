#include "view.hpp"
#include "widgets.hpp"
#include <initializer_list>
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>

using namespace remote14;
namespace {
View view;
SDL_Renderer *renderer;
SDL_Texture *texture;
bool paused;
unsigned flushed;
alignas(16) std::uint16_t pixels[480 * 32];

void require(bool ok, const char *what)
{
    if (!ok) {
        std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
        std::exit(1);
    }
}

void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    SDL_Rect rect{area->x1, area->y1, lv_area_get_width(area), lv_area_get_height(area)};
    require(rect.w * rect.h <= 480 * 32, "Partial buffer overflow");
    require(SDL_UpdateTexture(texture, &rect, data, rect.w * 2) == 0, "Texture update");
    flushed += rect.w * rect.h;
    lv_display_flush_ready(display);
}

void render()
{
    lv_timer_handler();
    lv_refr_now(nullptr);
    require(SDL_RenderCopy(renderer, texture, nullptr, nullptr) == 0, "Render");
    SDL_RenderPresent(renderer);
}

void key(SDL_Keycode code)
{
    switch (code) {
    case SDLK_RETURN: view.button(Button::Key); break;
    case SDLK_h: view.button(Button::Home); break;
    case SDLK_a: view.button(Button::Away); break;
    case SDLK_j: view.button(Button::MinusHome); break;
    case SDLK_s: view.button(Button::MinusAway); break;
    case SDLK_r: view.button(Button::Reset); break;
    case SDLK_x: view.button(Button::Leave); break;
    case SDLK_ESCAPE: view.button(Button::Cancel); break;
    case SDLK_y: view.button(Button::Confirm); break;
    case SDLK_w: view.network(true); break;
    case SDLK_l: view.button(Button::Power); break;
    case SDLK_1: view.power(Power::Usb); break;
    case SDLK_2: view.power(Power::Unknown); break;
    case SDLK_3: view.power(Power::Battery, 72); break;
    case SDLK_SPACE: paused = !paused; break;
    case SDLK_PERIOD: if (paused) lv_tick_inc(100); break;
    }
}

void event(const SDL_Event &e)
{
    switch (e.type) {
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        if (e.button.button != SDL_BUTTON_LEFT) break;
        if (e.type == SDL_MOUSEBUTTONDOWN) view.press(e.button.x, e.button.y);
        else view.release(e.button.x, e.button.y);
        break;
    case SDL_MOUSEMOTION: view.move(e.motion.x, e.motion.y); break;
    case SDL_KEYDOWN: if (!e.key.repeat) key(e.key.keysym.sym); break;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
            e.window.event == SDL_WINDOWEVENT_LEAVE) view.cancel();
        break;
    }
}

void pointer(Uint32 type, int x, int y)
{
    SDL_Event e{};
    e.type = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    event(e);
}

unsigned count_labels(lv_obj_t *obj, const char *text, bool disabled = false)
{
    if (lv_obj_check_type(obj, &lv_label_class))
        return !std::strcmp(lv_label_get_text(obj), text) &&
               lv_obj_has_state(obj, LV_STATE_DISABLED) == disabled;

    unsigned count = 0;
    for (unsigned i = 0; i < lv_obj_get_child_count(obj); ++i)
        count += count_labels(lv_obj_get_child(obj, i), text, disabled);
    return count;
}

void decision(TapEvent event, const char *what, const char *target = "-")
{
    require(event.decision && !std::strcmp(event.decision, what) &&
            !std::strcmp(event.target, target), what);
}

void check_feedback(int x, int y, const char *name)
{
    auto *root = lv_screen_active();
    lv_obj_t *tile = nullptr;
    for (unsigned i = 0; i < lv_obj_get_child_count(root); ++i) {
        auto *child = lv_obj_get_child(root, i);
        if (lv_obj_get_child_count(child) && x >= lv_obj_get_x(child) && x <= lv_obj_get_x2(child) &&
            y >= lv_obj_get_y(child) && y <= lv_obj_get_y2(child)) tile = child;
    }
    require(tile, "Missing tile");
    const auto normal = lv_obj_get_style_bg_color(tile, LV_PART_MAIN);
    const auto before = view.snapshot();
    flushed = 0;
    decision(view.press(x, y), "pressed", name);
    lv_timer_handler();
    require(flushed && !lv_color_eq(normal, lv_obj_get_style_bg_color(tile, LV_PART_MAIN)),
            "Press must visibly change the tile on the next timer pass");
    const auto held = view.snapshot();
    require(held.page == before.page && held.home == before.home && held.away == before.away &&
            held.locked == before.locked, "Press fired before release");
    decision(view.cancel(), "cancelled", name);
    lv_timer_handler();
    require(lv_color_eq(normal, lv_obj_get_style_bg_color(tile, LV_PART_MAIN)),
            "Cancel must restore tile");
    require(!view.release(x, y).decision, "Cancelled tap committed");
}

void check_score_layout()
{
    auto *screen = lv_screen_active();
    for (unsigned score = 0; score <= max_score; ++score) {
        if (score) {
            key(SDLK_h);
            key(SDLK_a);
        }
        render();
        char expected[4];
        std::snprintf(expected, sizeof expected, "%u", score);
        unsigned checked = 0;
        for (unsigned i = 0; i < lv_obj_get_child_count(screen); ++i) {
            auto *card = lv_obj_get_child(screen, i);
            if (!count_labels(card, expected)) continue;
            auto *name = lv_obj_get_child(card, 0);
            auto *total = lv_obj_get_child(card, 1);
            auto *hint = lv_obj_get_child(card, 2);
            require(name && total && hint && count_labels(total, expected), "Score labels");
            require(lv_obj_get_height(total) >= 90 &&
                    lv_obj_get_x(total) >= 16 && lv_obj_get_x2(total) <= lv_obj_get_width(card) - 16 &&
                    lv_obj_get_y2(name) + 10 <= lv_obj_get_y(total) &&
                    lv_obj_get_y2(total) + 10 <= lv_obj_get_y(hint), "Score size and clearance");
            ++checked;
        }
        require(checked == 2, "Both scores visible");
    }
}

void scan_scenario()
{
    static wifi::ScanResults results;
    static bool ready = false, start_ok = true;
    static unsigned starts = 0;
    static wifi::Job last;
    static wifi::Selection selected;
    static bool linked = false;
    const wifi::Scanner scanner{
        [](wifi::Job job, const wifi::Selection &selection, std::string_view key) {
            selected = selection;
            ++starts;
            last = job;
            if (job == wifi::Job::Remember)
                require(key == "12345678", "Keyboard submission");
            else require(key.empty(), "Unexpected credential");
            return start_ok;
        },
        []() -> const wifi::ScanResults * { return ready ? &results : nullptr; },
        [] { return linked; }
    };
    View device(&scanner);
    device.start();
    auto *root = lv_screen_active();
    auto tap = [&](int x, int y) {
        device.press(x, y);
        device.release(x, y);
        render();
    };
    auto check_choice = [&](const char *active, const char *inactive) {
        unsigned found = 0;
        for (unsigned i = 0; i < lv_obj_get_child_count(root); ++i) {
            auto *tile = lv_obj_get_child(root, i);
            const auto color = lv_obj_get_style_bg_color(tile, LV_PART_MAIN);
            if (count_labels(tile, active) && lv_color_eq(color, lv_color_hex(widgets::mint))) ++found;
            if (count_labels(tile, inactive) && lv_color_eq(color, lv_color_hex(widgets::slate))) ++found;
        }
        require(found == 2, "Wrong Wi-Fi choice highlight");
    };
    require(!starts, "Unexpected scan on boot");
    device.load_profiles();
    ready = true;
    require(device.poll_scan() && starts == 1 && last == wifi::Job::Load,
            "Empty device started radio on boot");
    ready = false;
    tap(100, 400);
    require(starts == 1 && count_labels(root, "Wi-Fi settings") && count_labels(root, "Dash14 pairing"),
            "Settings root must not start a scan");
    tap(100, 150);
    require(starts == 2 && count_labels(root, "Scanning..."), "Scan did not start");
    tap(90, 425);
    tap(100, 150);
    require(starts == 2 && !device.poll_scan(), "Duplicate scan");
    const unsigned char hidden[] = {0};
    const unsigned char first[] = "Court";
    const unsigned char unsafe[] = {'A', 10, 255, 0};
    results.add(hidden, "Open", -70, 1);
    results.add(first, "WPA2", -48, 6, wifi::Security::Wpa2);
    for (unsigned i = 0; i < 20; ++i) results.add(unsafe, "Other", -55, 11);
    ready = true;
    require(results.count == 16 && device.poll_scan(), "Scan result bound");
    render();
    require(count_labels(root, "Court") && count_labels(root, "WPA2    Ch 6    -48 dBm"),
            "Missing scan result");
    tap(230, 425);
    require(!count_labels(root, "Court") && count_labels(root, "A??") == 4, "Scan page");
    for (int i = 0; i < 3; ++i) tap(230, 425);
    require(count_labels(root, "Court"), "Scan wrap");
    results.storage = true;
    tap(100, 100);
    tap(360, 430);
    require(starts == 2, "Short key submitted");
    for (int i = 0; i < 8; ++i) tap(25 + 47 * i, 130);
    require(!count_labels(root, "12345678"), "Password echoed");
    tap(360, 430);
    require(last == wifi::Job::Remember && !std::strcmp(selected.ssid, "Court"), "Missing save request");
    results.status = wifi::Status::Saved;
    results.saved_count = 3;
    results.automatic_count = 2;
    results.saved[1] = results.rows[0];
    results.saved[1].preferences.position = 2;
    results.saved[2] = results.rows[0];
    results.saved[2].mode = wifi::Security::Open;
    results.saved[2].security = "Open";
    results.saved[0] = results.rows[0];
    results.active = results.saved[0].slot = 7;
    results.saved[0].preferences.position = 1;
    linked = true;
    require(device.poll_scan() && count_labels(root, "Joined and saved"), "Missing save result");
    tap(150, 425);
    const auto saved_starts = starts;
    tap(50, 425);
    tap(100, 150);
    require(starts == saved_starts && count_labels(root, "+ Add network") &&
            count_labels(root, LV_SYMBOL_OK) == 1, "Saved must open without a scan and show the link");
    tap(350, 425);
    require(last == wifi::Job::Scan && device.poll_scan() && count_labels(root, "Manual"),
            "Add network should scan");
    tap(50, 425);
    require(starts == saved_starts + 1 && count_labels(root, "1.") && count_labels(root, "2.") && !count_labels(root, "3.") &&
            count_labels(root, "Open   Manual") && count_labels(root, LV_SYMBOL_PAUSE) == 1,
            "Missing connection order or manual indicator");
    tap(350, 425);
    tap(50, 425);
    require(device.poll_scan() && device.in_settings() && count_labels(root, "+ Add network")
            && starts == saved_starts + 2, "Back during search must return to Saved");
    tap(100, 265);
    tap(220, 170);
    require(count_labels(root, "Manual only") && count_labels(root, "Auto-connect to open Wi-Fi"),
            "Open network must require an explicit Auto preference");
    check_choice("Off", "On");
    tap(120, 245);
    require(count_labels(root, "3 of 3"), "Manual network should append");
    tap(50, 425);
    tap(50, 425);
    tap(100, 100);
    tap(220, 170);
    require(count_labels(root, "1 of 2") && !count_labels(root, LV_SYMBOL_UP), "Order start");
    check_choice("On", "Off");
    check_choice("Visible", "Hidden");
    tap(410, 135);
    require(count_labels(root, "2 of 2") && !count_labels(root, LV_SYMBOL_DOWN), "Order end");
    tap(70, 135);
    require(count_labels(root, "1 of 2"), "Move up");
    tap(350, 245);
    require(count_labels(root, "Manual only"), "Manual rank visible");
    tap(120, 245);
    require(count_labels(root, "2 of 2"), "Re-enable at end");
    tap(350, 245);
    tap(350, 345);
    check_choice("Off", "On");
    check_choice("Hidden", "Visible");
    tap(370, 430);
    require(last == wifi::Job::Update && selected.slot == 7 &&
            selected.preferences.position == 0 &&
            selected.preferences.hidden, "Profile edit did not preserve slot or preferences");
    results.status = wifi::Status::Updated;
    require(device.poll_scan() && count_labels(root, "Settings saved"), "Missing edit result");
    tap(150, 425);
    tap(100, 100);
    tap(220, 260);
    require(last == wifi::Job::Connect && device.poll_scan(), "Missing saved connection");
    tap(150, 425);
    tap(100, 100);
    tap(220, 340);
    require(last == wifi::Job::Connect, "Forgot without confirmation");
    tap(220, 340);
    require(last == wifi::Job::Forget && device.poll_scan(), "Missing forget request");
    tap(50, 425);
    tap(350, 425);
    results.rows[0].mode = wifi::Security::Open;
    require(device.poll_scan(), "Missing add scan");
    tap(100, 100);
    require(count_labels(root, "Join an unencrypted network?"), "Open approval missing");
    tap(165, 425);
    require(last == wifi::Job::Once && device.poll_scan(), "Open join");
    tap(50, 425);
    tap(350, 425);
    require(device.poll_scan(), "Manual entry scan");
    tap(150, 425);
    tap(360, 430);
    require(count_labels(root, "Enter network name (SSID)"), "Empty SSID accepted");
    tap(25, 130);
    tap(72, 130);
    tap(360, 430);
    tap(400, 200);
    check_choice("Visible", "Hidden");
    tap(350, 345);
    tap(350, 345);
    check_choice("Hidden", "Visible");
    tap(130, 345);
    check_choice("Visible", "Hidden");
    tap(350, 345);
    tap(360, 430);
    for (int i = 0; i < 8; ++i) tap(25 + 47 * i, 130);
    tap(360, 430);
    require(last == wifi::Job::Remember && !std::strcmp(selected.ssid, "12") &&
            selected.security == wifi::Security::Wpa3 && selected.preferences.hidden,
            "Manual hidden network");
    results.status = wifi::Status::Missing;
    linked = false;
    require(device.poll_scan() && count_labels(root, "Retry"), "Missing hotspot retry");
    const unsigned before_retry = starts;
    tap(220, 260);
    require(starts == before_retry + 1 && last == wifi::Job::Remember &&
            !std::strcmp(selected.ssid, "12") && selected.preferences.hidden, "Retry lost draft");
    results.status = wifi::Status::Auth;
    require(device.poll_scan() && count_labels(root, "Retry"), "Authentication retry");
    lv_tick_inc(120000);
    device.poll_scan();
    require(!count_labels(root, "Retry") && count_labels(root, "+ Add network"), "Retry draft expired");
    tap(350, 425);
    require(device.poll_scan(), "Missing scan after timeout");
    tap(150, 425);
    tap(25, 130);
    tap(360, 430);
    tap(50, 210);
    tap(360, 430);
    require(count_labels(root, "Join an unencrypted network?"), "Manual open approval");
    tap(50, 425);
    tap(150, 425);
    tap(25, 130);
    tap(360, 430);
    tap(360, 430);
    for (int i = 0; i < 8; ++i) tap(25 + 47 * i, 130);
    lv_tick_inc(120000);
    device.poll_scan();
    require(count_labels(root, "+ Add network"), "Keyboard draft expired");
    require(count_labels(root, "Auto"), "No automatic connection action");
    tap(150, 425);
    require(last == wifi::Job::AutoStart, "Auto did not start");
    results.status = wifi::Status::Waiting;
    require(device.poll_scan() && count_labels(root, "Auto: wait 30s"), "Missing backoff");
    const auto waiting = starts;
    tap(50, 425);
    tap(50, 425);
    lv_tick_inc(29999);
    device.poll_scan();
    require(!device.in_settings() && starts == waiting, "Backoff ended early");
    lv_tick_inc(1);
    device.poll_scan();
    require(starts == waiting + 1 && last == wifi::Job::AutoStart, "Missing automatic rescan");
    linked = true;
    results.status = wifi::Status::Connected;
    require(device.poll_scan() && count_labels(root, "Auto connected"), "Auto link missing");
    lv_tick_inc(60000);
    device.poll_scan();
    require(starts == waiting + 1, "Working network interrupted");
    linked = false;
    device.poll_scan();
    require(last == wifi::Job::AutoNext, "Lost link ignored");
    tap(100, 400);
    tap(100, 150);
    tap(200, 345);
    require(count_labels(root, "Stopping after this attempt"), "Off while joining");
    linked = true;
    require(device.poll_scan() && last == wifi::Job::Disconnect, "Late join overrode Off");
    linked = false;
    results.status = wifi::Status::Disconnected;
    require(device.poll_scan(), "Missing disconnect");
    lv_tick_inc(60000);
    device.poll_scan();
    require(last == wifi::Job::Disconnect, "Auto resumed after Off");
    tap(50, 425);
    tap(50, 425);
    tap(100, 150);
    require(last == wifi::Job::Disconnect && count_labels(root, "Auto"), "Settings restarted Auto");
    start_ok = false;
    tap(390, 425);
    require(count_labels(root, "Scan failed"), "Missing worker failure");
    start_ok = true;
    tap(390, 425);
    results = {};
    require(device.poll_scan() && count_labels(root, "No networks found"), "Empty scan");
    tap(390, 425);
    results.failed = true;
    require(device.poll_scan() && count_labels(root, "Scan failed"), "Driver failure");
    tap(390, 425);
    tap(90, 425);
    tap(90, 425);
    tap(100, 180);
    device.press(120, 150);
    require(device.poll_scan(), "Missing background completion");
    device.release(120, 150);
    require(device.snapshot().home == 1, "Late scan interrupted scoring");

    results = {};
    results.storage = true;
    results.saved_count = 1;
    results.saved[0].mode = wifi::Security::Wpa2;
    results.saved[0].slot = 3;
    View manual_only(&scanner);
    manual_only.start();
    manual_only.load_profiles();
    require(manual_only.poll_scan() && last == wifi::Job::Load, "Manual profile started Auto");
    manual_only.press(100, 400);
    manual_only.release(100, 400);
    manual_only.press(100, 150);
    manual_only.release(100, 150);
    require(last == wifi::Job::Load && count_labels(root, LV_SYMBOL_PAUSE) &&
            !count_labels(root, "Auto"), "Manual-only settings started a scan");

    results.automatic_count = results.saved[0].preferences.position = 1;
    View reboot(&scanner);
    reboot.start();
    reboot.load_profiles();
    reboot.button(Button::Key);
    reboot.press(120, 150);
    require(reboot.poll_scan() && last == wifi::Job::AutoStart && !reboot.in_settings(),
            "Boot did not start Auto in the background");
    linked = true;
    results.active = 3;
    results.status = wifi::Status::Connected;
    require(reboot.poll_scan(), "Missing boot connection");
    reboot.release(120, 150);
    require(reboot.snapshot().home == 1, "Boot join interrupted Offline scoring");

    linked = false;
    results.status = wifi::Status::None;
    View failed_radio(&scanner);
    failed_radio.start();
    failed_radio.load_profiles();
    require(failed_radio.poll_scan() && last == wifi::Job::AutoStart, "Missing startup Auto");
    failed_radio.press(100, 400);
    failed_radio.release(100, 400);
    results.status = wifi::Status::Unavailable;
    require(failed_radio.poll_scan() && count_labels(root, "Restart to use Wi-Fi"),
            "Missing permanent station error");
    const auto stopped = starts;
    lv_tick_inc(60000);
    failed_radio.poll_scan();
    require(starts == stopped, "Auto retried permanent station error");

    results = {};
    View temporary_link(&scanner);
    temporary_link.start();
    auto touch = [&](int x, int y) {
        temporary_link.press(x, y);
        temporary_link.release(x, y);
    };
    touch(100, 400);
    touch(100, 150);
    require(temporary_link.poll_scan() && last == wifi::Job::Scan, "Missing first scan");
    results.add(reinterpret_cast<const unsigned char *>("Guest"), "Open", -55, 1,
                wifi::Security::Open);
    require(temporary_link.poll_scan(), "Missing scan results");
    touch(100, 100);
    touch(165, 425);
    linked = true;
    results.status = wifi::Status::Connected;
    require(last == wifi::Job::Once && temporary_link.poll_scan(), "Missing temporary link");
    temporary_link.button(Button::Key);
    touch(100, 400);
    touch(100, 150);
    require(last == wifi::Job::Scan && temporary_link.poll_scan() && count_labels(root, "Off"),
            "Temporary connection has no Off action after reopening Settings");
    touch(320, 425);
    require(last == wifi::Job::Disconnect, "Off did not disconnect the temporary link");

    // Enter a synthetic server and name, then approve without exposing a token.
    results.storage = true;
    results.saved_count = 1;
    linked = true;
    View pairing_device(&scanner);
    pairing_device.start();
    pairing_device.load_profiles();
    require(pairing_device.poll_scan(), "Missing saved profiles for pairing");
    auto pair_touch = [&](int x, int y) {
        pairing_device.press(x, y);
        pairing_device.release(x, y);
        render();
    };
    pair_touch(100, 400);
    pair_touch(220, 260);
    pair_touch(220, 260);
    require(count_labels(root, "Production") && count_labels(root, "Test") &&
            count_labels(root, "Custom address") && count_labels(root, "https://overlay.heren11.nl") &&
            count_labels(root, "https://dash14-dev.smith3v.com"), "Missing server choices");
    const auto before_choice = starts;
    pair_touch(220, 120);
    pair_touch(25, 238); // a
    pair_touch(360, 430);
    require(count_labels(root, "https://overlay.heren11.nl") && starts == before_choice,
            "Production must go to confirmation before sending");
    pair_touch(50, 425);
    pair_touch(50, 425);
    pair_touch(220, 220);
    pair_touch(360, 430);
    require(count_labels(root, "https://dash14-dev.smith3v.com") && starts == before_choice,
            "Test preset lost the address or sent a request early");
    pair_touch(50, 425);
    pair_touch(50, 425);
    pair_touch(220, 310);
    pair_touch(360, 430);
    require(count_labels(root, "Enter an HTTPS hostname"), "Empty server accepted");
    pair_touch(25, 238); // a
    pair_touch(360, 430);
    pair_touch(360, 430);
    require(count_labels(root, "https://a") && count_labels(root, "Request code"),
            "Server identity missing before request");
    pair_touch(360, 430);
    require(last == wifi::Job::PairBegin && !std::strcmp(selected.pair.origin, "https://a") &&
            !std::strcmp(selected.pair.name, "a"), "Pairing request lost settings");
    using dash14::PairStatus;
    results.pairing = PairStatus::AwaitingApproval;
    results.pair_started = lv_tick_get();
    std::strcpy(results.pair_code, "01234");
    require(pairing_device.poll_scan() && count_labels(root, "/pair 01234"),
            "Missing Telegram approval instruction");
    pair_touch(360, 430);
    require(last == wifi::Job::PairComplete, "Approval action did not redeem");
    require(pairing_device.poll_scan() && count_labels(root, "01234"),
            "Pending approval should preserve the code");
    pair_touch(360, 430);
    results.paired = selected.pair;
    results.pairing = PairStatus::Paired;
    results.pair_code[0] = 0;
    require(pairing_device.poll_scan() && count_labels(root, "Paired"), "Missing paired result");
    pair_touch(50, 425);
    results.pairing = PairStatus::Idle;
    require(last == wifi::Job::PairDeviceInfo, "Missing saved device lookup");
    using dash14::DeviceStatus;
    results.device_access.status = DeviceStatus::Ready;
    std::strcpy(results.device_access.id, "42");
    require(pairing_device.poll_scan() && count_labels(root, "Pairing saved") &&
            count_labels(root, "/unpair 42"), "Missing bot unpair command");
    results.match.pending = true;
    pair_touch(50, 425);
    require(pairing_device.poll_scan(), "Did not return to settings");
    pair_touch(100, 250);
    require(pairing_device.poll_scan(), "Did not reload pairing settings");
    require(count_labels(root, "Resolve the saved request in Online") &&
            !count_labels(root, "Pair again") && !count_labels(root, "Unpair device"),
            "Pairing settings allow replacing the credentials for a pending request");
    results.match.pending = false;
    pair_touch(50, 425);
    require(pairing_device.poll_scan(), "Did not return from guarded pairing settings");
    pair_touch(100, 250);
    require(pairing_device.poll_scan(), "Did not reload pairing settings for unpair");
    const unsigned before_unpair = starts;
    pair_touch(350, 350);
    require(count_labels(root, "Remove this pairing?") && starts == before_unpair,
            "Unpair must ask for confirmation");
    pair_touch(50, 425);
    require(starts == before_unpair && count_labels(root, "/unpair 42"), "Cancel unpair sent a request");
    pair_touch(350, 350);
    pair_touch(360, 430);
    require(last == wifi::Job::PairUnpair, "Missing device unpair request");
    results.device_access = {DeviceStatus::Retry};
    require(pairing_device.poll_scan() && count_labels(root, "Pair again") &&
            count_labels(root, "Could not check Dash14"), "Failed unpair discarded the saved pairing");
    pair_touch(350, 350);
    pair_touch(360, 430);
    results.device_access = {DeviceStatus::Unpaired};
    results.paired = {};
    require(pairing_device.poll_scan() && count_labels(root, "Device unpaired") &&
            count_labels(root, "Set up pairing"), "Unpair result did not return to setup");
}

void online_scenario()
{
    using namespace dash14;
    static wifi::ScanResults results;
    static MatchCommand request;
    static unsigned sends;
    static bool ready;
    const wifi::Scanner scanner{
        [](wifi::Job job, const wifi::Selection &selection, std::string_view) {
            require(job == wifi::Job::Match, "Unexpected Online worker job");
            request = selection.match;
            ready = false;
            ++sends;
            return true;
        },
        []() -> const wifi::ScanResults * { return ready ? &results : nullptr; },
        [] { return true; }
    };
    View device(&scanner);
    device.start();
    auto *root = lv_screen_active();
    auto tap = [&](int x, int y) {
        device.press(x, y);
        device.release(x, y);
        render();
    };
    auto reply = [&] {
        ready = true;
        require(device.poll_scan(), "Missing Online reply");
    };
    auto &result = results.match;
    auto &game = result.game;
    tap(100, 300);
    require(request.op == MatchOp::Refresh && count_labels(root, "ONLINE"), "Online did not request a preview");
    result.status = MatchStatus::Ready;
    reply();
    require(count_labels(root, "No match. Plan one in Telegram."), "Missing Telegram planning prompt");
    tap(320, 439);
    require(request.op == MatchOp::Refresh, "Refresh control did not request preview");
    game.id = 7;
    game.set = 1;
    game.controller = Controller::Telegram;
    game.phase = Phase::Planned;
    std::strcpy(game.home, "Falcons");
    std::strcpy(game.guest, "Comets");
    reply();
    require(count_labels(root, "Take control") && count_labels(root, "Telegram has control"),
            "Missing match preview or claim");
    const auto before_claim = sends;
    tap(90, 190);
    require(sends == before_claim, "Scoring before claim");
    tap(350, 425);
    require(request.op == MatchOp::Claim, "Missing claim");
    std::strcpy(game.session, "fixture-session");
    game.controller = Controller::Remote;
    auto actions = [&](std::initializer_list<Event> allowed) {
        game.actions = 0;
        for (auto action : allowed) game.actions |= uint8_t(1u << unsigned(action));
    };
    actions({Event::Start, Event::Swap});
    reply();
    tap(365, 420);
    require(count_labels(root, "Confirm") && request.op == MatchOp::Claim, "Start requires confirmation");
    tap(365, 336);
    require(request.op == MatchOp::Event && request.event == Event::Start, "Missing start event");
    game.phase = Phase::Playing;
    game.home_score = 25;
    game.guest_score = 24;
    game.home_left = false;
    actions({Event::Add, Event::Remove, Event::Swap});
    game.can_remove_home = true;
    reply();
    require(count_labels(root, "-1") == 1, "Corrections must follow server flags");
    tap(360, 180);
    require(request.event == Event::Add && !request.guest && count_labels(root, "25") &&
            count_labels(root, "Waiting for Dash14"), "Swapped Home point or pending score incorrect");
    const auto count = sends;
    tap(120, 170);
    require(sends == count, "Accepted a second action before confirmation");
    result.status = MatchStatus::Retry;
    result.pending = true;
    reply();
    require(count_labels(root, "25") && count_labels(root, "Retry saved request"),
            "Timeout changed confirmed score or hid retry");
    lv_tick_inc(15000);
    device.poll_scan();
    require(request.op == MatchOp::Heartbeat, "A pending request stopped the heartbeat");
    reply();
    require(count_labels(root, "Retry saved request"), "Heartbeat cleared the retry control");
    tap(360, 430);
    require(request.op == MatchOp::Retry, "Retry did not use the saved request");
    game.home_score = 26;
    actions({Event::Remove, Event::FinishSet, Event::Swap});
    result.status = MatchStatus::Ready;
    result.pending = false;
    reply();
    require(count_labels(root, "26") && count_labels(root, "Finish set"),
            "Receipt did not apply the server's next state");
    const auto before_finish = sends;
    tap(360, 180);
    require(sends == before_finish, "Offered +1 after the server disabled it");
    tap(365, 420);
    tap(365, 335);
    require(request.event == Event::FinishSet, "Missing set finish");
    game.phase = Phase::BetweenSets;
    game.home_sets = 1;
    actions({Event::NextSet, Event::Swap});
    reply();
    require(count_labels(root, "Start next set"), "Missing server-authorized next set");
    const auto before_heartbeat = sends;
    device.press(365, 420);
    lv_tick_inc(15000);
    device.poll_scan();
    require(sends == before_heartbeat, "Heartbeat interrupted an active touch");
    device.release(365, 420);
    require(count_labels(root, "Confirm"), "Touch spanning the heartbeat deadline was lost");
    tap(100, 335);
    device.poll_scan();
    require(request.op == MatchOp::Heartbeat, "Missing periodic heartbeat");
    reply();
    tap(50, 420);
    tap(365, 335);
    require(request.op == MatchOp::Release, "Missing release");
    game.session[0] = 0;
    game.controller = Controller::Telegram;
    result.released = true;
    reply();
    require(count_labels(root, "Telegram has control"), "Missing released controller");
    tap(350, 425);
    result.released = false;
    game.controller = Controller::Remote;
    std::strcpy(game.session, "replacement-session");
    reply();
    lv_tick_inc(15000);
    device.poll_scan();
    game.session[0] = 0;
    game.controller = Controller::Telegram;
    reply();
    const auto after_loss = sends;
    tap(360, 180);
    require(count_labels(root, "Control lost") && sends == after_loss,
            "The former controller can still send actions after takeover");
    tap(50, 420);
    tap(100, 300);
    result.pending = true;
    result.hold = MatchHold::Rejected;
    result.pending_action = "Home +1";
    reply();
    lv_tick_inc(60000);
    device.poll_scan();
    require(request.op == MatchOp::Refresh && count_labels(root, "Review saved request") &&
            !count_labels(root, "Retry saved request"), "Reopening Online replayed a held request");
    tap(365, 425);
    require(count_labels(root, "Home +1") && count_labels(root, "Clear request"),
            "The saved action must be visible before clearing");
    tap(100, 340);
    require(request.op == MatchOp::Refresh && count_labels(root, "Review saved request"),
            "Cancel cleared the saved request");
    tap(365, 425);
    tap(365, 335);
    require(request.op == MatchOp::DiscardHeld, "Clearing a reviewed request needs confirmation");
    result.pending = false;
    result.hold = MatchHold::None;
    reply();
    require(count_labels(root, "Take control"), "A reconciled request still blocks a new claim");
    tap(50, 420);
    tap(120, 170);
    require(device.snapshot().page == Page::Counter && device.snapshot().home == 0,
            "Online match changed the Offline counter");
}

void smoke()
{
    render();
    require(flushed >= 480 * 480, "Initial frame");
    auto tap = [](int x, int y) {
        pointer(SDL_MOUSEBUTTONDOWN, x, y);
        pointer(SDL_MOUSEBUTTONUP, x, y);
    };
    auto check = [](unsigned home, unsigned away) {
        auto s = view.snapshot();
        require(s.page == Page::Counter && s.home == home && s.away == away, "Offline totals");
    };
    auto *screen = lv_screen_active();
    require(count_labels(screen, "Offline") == 1 && count_labels(screen, "Standalone counter") == 1,
            "Offline menu entry");
    require(count_labels(screen, "Online") == 1 && count_labels(screen, "Connected match") == 1 &&
            count_labels(screen, "Settings") == 1 && count_labels(screen, "Unavailable") == 2,
            "Unavailable Online and Settings entries");
    check_feedback(140, 180, "Offline");
    decision(view.press(140, 300), "unavailable");
    decision(view.press(5, 5), "miss");
    tap(140, 300);
    require(view.snapshot().page == Page::Menu, "Disabled mode");
    tap(180, 180);
    check(0, 0);
    render();
    require(count_labels(screen, "OFFLINE") == 1, "Offline header");
    require(count_labels(screen, "-1", true) == 2, "Both corrections disabled at zero");
    decision(view.press(100, 320), "limit", "Home-1");
    check_feedback(110, 150, "Home");
    check_feedback(350, 150, "Away");
    check_feedback(240, 420, "Lock");
    decision(view.press(230, 150), "pressed", "Home");
    decision(view.move(235, 150), "outside", "Home");
    require(!view.release(230, 150).decision, "Leaving and returning restored tap");
    decision(view.press(110, 150), "pressed", "Home");
    decision(view.move(85, 150), "movement", "Home");
    require(!view.release(110, 150).decision, "Movement cancellation lost");
    decision(view.press(110, 150), "pressed", "Home");
    decision(view.release(110, 175), "movement", "Home");
    check(0, 0);
    render();
    flushed = 0;
    decision(view.press(110, 150), "pressed", "Home");
    decision(view.release(86, 126), "accepted", "Home");
    pointer(SDL_MOUSEBUTTONUP, 110, 150);
    check(1, 0);
    render();
    require(flushed && flushed < 480 * 480, "Partial pointer redraw");
    require(count_labels(screen, "-1", true) == 1, "Independent correction controls");
    check_feedback(100, 320, "Home-1");
    decision(view.press(350, 150), "pressed", "Away");
    key(SDLK_RETURN);
    require(!view.release(350, 150).decision, "KEY did not cancel held tap");
    check(0, 0);
    decision(view.press(110, 150), "pressed", "Home");
    key(SDLK_l);
    require(view.snapshot().locked, "Power did not lock during tap");
    key(SDLK_l);
    require(!view.release(110, 150).decision, "Power did not cancel held tap");
    check(0, 0);
    SDL_Event repeat{};
    repeat.type = SDL_KEYDOWN;
    repeat.key.keysym.sym = SDLK_h;
    event(repeat);
    repeat.key.repeat = 1;
    event(repeat);
    key(SDLK_a);
    check(1, 1);
    auto stroke = [&](int x, int y, int mid_x, int mid_y, int end_x, int end_y) {
        const auto before = view.snapshot();
        pointer(SDL_MOUSEBUTTONDOWN, x, y);
        SDL_Event motion{};
        motion.type = SDL_MOUSEMOTION;
        motion.motion.x = mid_x;
        motion.motion.y = mid_y;
        event(motion);
        pointer(SDL_MOUSEBUTTONUP, end_x, end_y);
        const auto after = view.snapshot();
        require(before.page == after.page && before.locked == after.locked &&
                before.home == after.home && before.away == after.away, "Drag changed state");
    };
    // Include real C6 paths, a return to the start, and drags inside one control.
    stroke(405, 144, 397, 203, 422, 340);
    stroke(327, 139, 368, 263, 404, 441);
    stroke(138, 70, 139, 132, 204, 461);
    stroke(330, 13, 329, 45, 384, 448);
    stroke(180, 60, 192, 125, 363, 441);
    stroke(110, 110, 110, 170, 110, 110);
    stroke(110, 110, 110, 135, 110, 200);
    stroke(110, 210, 110, 170, 110, 120);
    stroke(110, 110, 170, 110, 210, 110);
    stroke(350, 300, 350, 325, 350, 350);
    stroke(110, 110, 110, 135, 110, 110);
    // A lift can be the only sample showing displacement.
    pointer(SDL_MOUSEBUTTONDOWN, 110, 110);
    pointer(SDL_MOUSEBUTTONUP, 110, 200);
    check(1, 1);
    key(SDLK_RETURN);
    check(1, 0);
    pointer(SDL_MOUSEBUTTONDOWN, 350, 110);
    pointer(SDL_MOUSEBUTTONUP, 374, 134);
    check(1, 1);
    tap(100, 320);
    check(0, 1);
    tap(100, 320);
    key(SDLK_j);
    key(SDLK_RETURN);
    check(1, 1);
    key(SDLK_RETURN);
    check(1, 1);
    tap(100, 320);
    tap(350, 320);
    check(0, 0);
    for (unsigned i = 0; i < 100; ++i) {
        const int x = i % 2 ? 350 : 100;
        pointer(SDL_MOUSEBUTTONDOWN, x, 160);
        check((i + 1) / 2, i / 2);
        render();
        flushed = 0;
        pointer(SDL_MOUSEBUTTONUP, x, 160);
        check((i + 2) / 2, (i + 1) / 2);
        render();
        require(flushed && flushed < 480 * 480, "Partial redraw after scoring");
    }
    for (int i = 50; i < 99; ++i) tap(100, 160);
    render();
    check(99, 50);
    require(count_labels(screen, "MAX") == 1 && count_labels(screen, "+1") == 1,
            "Only Home is at the limit");
    decision(view.press(100, 160), "limit", "Home");
    tap(100, 160);
    key(SDLK_h);
    check(99, 50);
    key(SDLK_RETURN);
    check(98, 50);
    require(count_labels(screen, "+1") == 2, "Undo enables addition");
    key(SDLK_h);
    for (int i = 50; i < 100; ++i) key(SDLK_a);
    render();
    check(99, 99);
    require(count_labels(screen, "MAX") == 2, "Both teams capped");
    pointer(SDL_MOUSEBUTTONDOWN, 350, 110);
    pointer(SDL_MOUSEBUTTONUP, 350, 200);
    check(99, 99);
    tap(350, 320);
    check(99, 98);
    tap(100, 160);
    key(SDLK_RETURN);
    check(99, 99);
    require(count_labels(screen, "MAX") == 2, "Undo restores the limit");
    key(SDLK_j);
    key(SDLK_s);
    key(SDLK_w);
    check(98, 98);
    require(count_labels(screen, "OFFLINE") == 1 &&
            count_labels(screen, "Wi-Fi available") == 1, "Wi-Fi does not change mode");
    tap(240, 420);
    require(view.snapshot().locked, "Lock");
    render();
    decision(view.press(110, 150), "locked");
    check_feedback(240, 420, "Unlock");
    stroke(405, 144, 397, 203, 422, 340);
    check(98, 98);
    tap(100, 160);
    key(SDLK_a);
    key(SDLK_r);
    check(98, 98);
    key(SDLK_l);
    tap(390, 420);
    require(view.snapshot().page == Page::Reset, "Reset prompt");
    render();
    tap(100, 330);
    check(98, 98);
    tap(80, 420);
    require(view.snapshot().page == Page::Leave, "Exit prompt");
    require(count_labels(screen, "Exit Offline?") == 1, "Offline exit warning");
    key(SDLK_ESCAPE);
    check(98, 98);
    key(SDLK_r);
    key(SDLK_y);
    check(0, 0);
    key(SDLK_h);
    key(SDLK_x);
    tap(330, 330);
    require(view.snapshot().page == Page::Menu, "Exit");
    key(SDLK_RETURN);
    check(0, 0);
    render();
    key(SDLK_SPACE);
    const auto now = lv_tick_get();
    key(SDLK_PERIOD);
    require(lv_tick_get() - now == 100, "Clock");
    for (auto k : {SDLK_2, SDLK_3, SDLK_1}) {
        flushed = 0;
        key(k);
        render();
        require(flushed > 0, "Power redraw");
    }
}
} // namespace

int main(int argc, char **argv)
{
    const bool test = argc == 2 && !std::strcmp(argv[1], "--test");
    require(SDL_Init(SDL_INIT_VIDEO) == 0, "SDL");
    auto *window = SDL_CreateWindow("Remote14", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    480, 480, test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    require(window, "Window");
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    require(renderer, "Renderer");
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 480, 480);
    require(texture, "Texture");
    lv_init();
    auto *display = lv_display_create(480, 480);
    require(display, "LVGL display");
    lv_display_set_buffers(display, pixels, nullptr, sizeof pixels, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    if (test) {
        scan_scenario();
        online_scenario();
    }
    view.start();
    view.power(Power::Usb);
    if (test) {
        smoke();
        check_score_layout();
    } else {
        auto last = SDL_GetTicks();
        bool running = true;
        while (running) {
            const auto now = SDL_GetTicks();
            if (!paused) lv_tick_inc(now - last);
            last = now;
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) running = false;
                event(e);
            }
            render();
            SDL_Delay(16);
        }
    }
    lv_display_delete(display);
    lv_deinit();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
