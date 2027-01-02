#pragma once

#include "offline.hpp"
#include "../wifi/scan.hpp"
#include <array>
#include <lvgl.h>

namespace remote14 {
enum class Power { Usb, Unknown, Battery };
enum class Button { Key, Power, Home, Away, MinusHome, MinusAway, Reset, Leave, Cancel, Confirm };

struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

struct TapEvent {
    const char *decision = nullptr;
    const char *target = "-";
};

// Owned by the display loop. Adapters deliver logical coordinates in pixels.
class View {
public:
    explicit View(const wifi::Scanner *scanner = nullptr) : scanner_(scanner) {}
    void start();
    void load_profiles();
    bool poll_scan();
    bool in_settings() const { return scan_open_; }
#ifdef REMOTE14_WIFI_DEMO
    void bind_settings(Rect bounds, lv_obj_t *object) {
        bind(bounds, object, {}, "Wi-Fi", true);
    }
#endif
    void power(Power source, unsigned percent = 0);
    void network(bool available);
    TapEvent press(int x, int y);
    TapEvent move(int x, int y);
    TapEvent release(int x, int y);
    TapEvent cancel();
    void button(Button button);
    Snapshot snapshot() const { return offline_.snapshot(); }

private:
    void draw();
    void draw_scan();
    void draw_online();
    bool online_tap(int x, int y);
    void submit_online(dash14::MatchCommand);
    void accept_online();
    void poll_online();
    bool online_writable() const;
    bool scan_tap(int x, int y);
    void submit(wifi::Job job);
    void open_networks();
    void clear_key();
    void clear_draft();
    void show_length();
    bool pairing_screen() const;
    bool pair_tap(int x, int y);
    void leave_pairing();
    void show_pair_input();
    bool edit_text(int x, int y, char *buffer, unsigned limit, unsigned minimum = 0);

    enum class Screen { Settings, Nearby, Saved, Ssid, Security, Password, Profile, Edit, Forget, Result, PairMenu, PairServer, PairOrigin, PairName, PairConfirm, PairResult, UnpairConfirm };
    bool online_ = false, online_due_ = false, online_locked_ = false, online_lost_ = false;
    bool online_confirm_ = false, online_has_result_ = false;
    uint32_t online_at_ = 0, online_contact_at_ = 0;
    dash14::MatchCommand online_command_{}, online_confirmation_{};
    dash14::MatchResult online_result_{};
    Screen screen_ = Screen::Nearby;
    unsigned selected_ = 0, layout_ = 0, length_ = 0;
    wifi::Selection selection_{};
    uint32_t last_input_ = 0;
    bool retry_ = false, scan_from_saved_ = false;
    bool pair_error_ = false, pair_expired_ = false;
    bool boot_pending_ = false, auto_waiting_ = false;
    bool auto_active_ = false, auto_stopping_ = false;
    uint32_t auto_finished_ = 0;
    char password_[65]{};
    lv_obj_t *length_label_ = nullptr;
    wifi::Job job_ = wifi::Job::Scan;
    const wifi::Scanner *scanner_;
    const wifi::ScanResults *results_ = nullptr;
    bool scan_open_ = false, scanning_ = false;
    unsigned offset_ = 0;
    struct ScoreControls {
        lv_obj_t *total;
        lv_obj_t *hint;
        lv_obj_t *minus;
        void update(unsigned score) const;
    };
    ScoreControls team(Rect card, Rect minus, Team side, const char *name, unsigned color, bool locked);
    struct Target {
        Rect bounds;
        lv_obj_t *object;
        Input input;
        const char *name;
        bool settings;
        bool online;
    };
    void bind(Rect bounds, lv_obj_t *object, Input input, const char *name, bool settings = false, bool online = false);
    void control(Rect bounds, const char *text, Action action, unsigned color);
#if defined(ESP_PLATFORM) && !defined(REMOTE14_DEVICE_SCAN)
    std::array<Target, 8> targets_{};
#else
    std::array<Target, 48> targets_{}; // Keyboard, modifiers and actions.
#endif
    unsigned target_count_ = 0;
    Target *pressed_ = nullptr;
    bool dispatch(Input input);
    Offline offline_;
    Power power_ = Power::Unknown;
    unsigned percent_ = 0;
    bool network_ = false;
    lv_obj_t *status_ = nullptr;
    lv_obj_t *wifi_ = nullptr;
    ScoreControls home_{};
    ScoreControls away_{};
    int x_ = 0, y_ = 0;
};
} // namespace remote14
