#pragma once

#include <lvgl.h>
#include <cstdint>

namespace remote14 {
enum class Power { Usb, Unknown, Battery };
enum class Button { Key, Power };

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
    void power(Power source);
    void press(int x, int y);
    void move(int x, int y);
    void release(int x, int y);
    void cancel() { pressed_ = false; }
    void button(Button button);
    bool selected() const { return selected_; }

private:
    void select();
    lv_obj_t *status_ = nullptr;
    lv_obj_t *title_ = nullptr;
    bool pressed_ = false;
    bool selected_ = false;
};
} // namespace remote14
