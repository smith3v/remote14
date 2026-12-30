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
    bool poll_scan();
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
    void scan_tap(int x, int y);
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
    };
    void bind(Rect bounds, lv_obj_t *object, Input input, const char *name, bool settings = false);
    void control(Rect bounds, const char *text, Action action, unsigned color);
#ifdef REMOTE14_WIFI_DEMO
    std::array<Target, 8> targets_{}; // Four network rows and four footer buttons.
#else
    std::array<Target, 7> targets_{}; // Two scores, two corrections and three footer buttons.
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
