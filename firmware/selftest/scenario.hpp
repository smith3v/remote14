#pragma once

#include "view.hpp"

namespace remote14::selftest {
// Run against the same view in SDL, accelerated QEMU and on the board.
// The driver services the display and peripherals between contact phases.
template<class Driver>
int cycle(View &view, Driver &driver, unsigned number)
{
    auto state = [&](Page page, unsigned home, unsigned away, bool locked = false) {
        const auto s = view.snapshot();
        return s.page == page && s.home == home && s.away == away && s.locked == locked;
    };
    constexpr auto counter = Page::Counter;
    auto tap = [&](int x, int y, bool score = false, int drag = 0) {
        const auto before = view.snapshot();
        view.press(x, y);
        driver.hold();
        if (drag) view.move(x, y + drag);
        if (!state(before.page, before.home, before.away, before.locked)) return false;
        driver.release(x, y, score);
        return driver.ok();
    };
#define VERIFY(condition) do { if (!(condition)) return __LINE__; } while (0)
    VERIFY(state(Page::Menu, 0, 0));
    VERIFY(tap(180, 180) && state(counter, 0, 0));
    for (unsigned i = 1; i <= 100; ++i) {
        VERIFY(tap(i % 2 ? 110 : 350, 160, true));
        VERIFY(state(counter, (i + 1) / 2, i / 2));
        if (i == 50) driver.sample("active");
    }
    view.button(Button::Key);
    VERIFY(state(counter, 50, 49));
    view.button(Button::Key);
    VERIFY(state(counter, 50, 49));
    VERIFY(tap(110, 320) && state(counter, 49, 49));
    view.button(Button::Key);
    VERIFY(state(counter, 50, 49));
    VERIFY(tap(110, 320) && state(counter, 49, 49));
    VERIFY(tap(240, 420) && state(counter, 49, 49, true));
    VERIFY(tap(110, 160) && state(counter, 49, 49, true));
    VERIFY(tap(240, 420) && state(counter, 49, 49));
    VERIFY(tap(110, 160, false, 80) && state(counter, 49, 49));
    VERIFY(tap(390, 420) && state(Page::Reset, 49, 49));
    VERIFY(tap(110, 330) && state(counter, 49, 49));
    if (number == 1) {
        for (unsigned i = 50; i <= 99; ++i)
            VERIFY(tap(110, 160) && state(counter, i, 49));
        VERIFY(tap(110, 160) && state(counter, 99, 49));
    }
    VERIFY(tap(390, 420) && state(Page::Reset, number == 1 ? 99 : 49, 49));
    driver.sample("reset");
    VERIFY(tap(350, 330) && state(counter, 0, 0));
    VERIFY(tap(110, 320) && state(counter, 0, 0));
    VERIFY(tap(80, 420) && state(Page::Leave, 0, 0));
    VERIFY(tap(110, 330) && state(counter, 0, 0));
    VERIFY(tap(350, 160) && state(counter, 0, 1));
    VERIFY(tap(80, 420) && state(Page::Leave, 0, 1));
    VERIFY(tap(350, 330) && state(Page::Menu, 0, 0));
    VERIFY(tap(180, 180) && state(counter, 0, 0));
    VERIFY(tap(80, 420) && state(Page::Leave, 0, 0));
    VERIFY(tap(350, 330) && state(Page::Menu, 0, 0));
    driver.sample("menu");
    driver.idle();
    VERIFY(driver.ok() && state(Page::Menu, 0, 0));
    driver.sample("idle");
#undef VERIFY
    return 0;
}
}
