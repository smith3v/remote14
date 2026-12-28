#include "board.hpp"
#include <cstdio>
#include <cstdlib>
#include <iterator>

bool wifi_scenario();

namespace remote14 {
namespace {
unsigned flushes;

struct Tap {
    int x, y;
    Page page;
    unsigned home, away;
};

// Touch coordinates exercise the same hit testing and coordinator as the board.
constexpr Tap scenario[] = {
    {100, 180, Page::Counter, 0, 0}, // Start Offline
    {100, 180, Page::Counter, 1, 0}, // Home
    {350, 180, Page::Counter, 1, 1}, // Away
    {400, 420, Page::Reset,   1, 1},
    {100, 320, Page::Counter, 1, 1}, // Cancel
    {400, 420, Page::Reset,   1, 1},
    {350, 320, Page::Counter, 0, 0}, // Confirm
};
}

esp_err_t start_board(lv_display_t *display)
{
    puts("REMOTE14_QEMU_START");
    if (!wifi_scenario()) {
        puts("REMOTE14_QEMU_FAIL");
        abort();
    }
    puts("REMOTE14_WIFI_PASS");
    lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) {
        ++flushes;
        lv_display_flush_ready(d);
    });
    return ESP_OK;
}

void read_power(View &view) { view.power(Power::Usb); }

void read_controls(View &view, uint32_t)
{
    static unsigned step;
    if (step == std::size(scenario)) return;
    const auto &tap = scenario[step++];
    const auto before = flushes;
    view.press(tap.x, tap.y);
    view.release(tap.x, tap.y);
    lv_refr_now(nullptr);
    const auto s = view.snapshot();
    printf("STEP %u page=%u score=%u-%u flushes=%u\n", step, unsigned(s.page),
           s.home, s.away, flushes);
    if (s.page != tap.page || s.home != tap.home || s.away != tap.away || flushes == before) {
        puts("REMOTE14_QEMU_FAIL");
        abort();
    }
    if (step == std::size(scenario)) puts("REMOTE14_QEMU_PASS");
}
}
