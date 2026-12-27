#pragma once

#include "local.hpp"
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

// Owned by the display loop. Adapters deliver logical coordinates in pixels.
class View {
public:
    void start();
    void power(Power source, unsigned percent = 0);
    void network(bool available);
    void press(int x, int y);
    void move(int x, int y);
    void release(int x, int y);
    void cancel() { pressed_ = false; }
    void button(Button button);
    Snapshot snapshot() const { return local_.snapshot(); }

private:
    void draw();
    void scores();
    void dispatch(Input input);
    Local local_;
    Power power_ = Power::Unknown;
    unsigned percent_ = 0;
    bool dragged_ = false;
    bool network_ = false;
    lv_obj_t *status_ = nullptr;
    lv_obj_t *wifi_ = nullptr;
    lv_obj_t *home_ = nullptr;
    lv_obj_t *away_ = nullptr;
    bool pressed_ = false;
    int x_ = 0, y_ = 0;
};
} // namespace remote14
