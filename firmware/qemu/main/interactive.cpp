#include "board.hpp"
#include "wifi_demo.hpp"
#include "setup_request.hpp"
#include "../wire.hpp"
#include "hal/uart_ll.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace remote14 {
namespace {
auto *const port = UART_LL_GET_HW(UART_NUM_1);

void send(uint16_t a, uint16_t b)
{
    const wire::Pair pair{a, b};
    while (uart_ll_get_txfifo_len(port) < sizeof(pair)) vTaskDelay(1);
    uart_ll_write_txfifo(port, reinterpret_cast<const uint8_t *>(&pair), sizeof(pair));
}

void flush(lv_display_t *display, const lv_area_t *area, uint8_t *data)
{
    send(area->x1, area->y1);
    send(lv_area_get_width(area), lv_area_get_height(area));
    auto *pixels = reinterpret_cast<const uint16_t *>(data);
    const auto count = lv_area_get_size(area);
    for (unsigned i = 0; i < count;) {
        const auto start = i++;
        while (i < count && pixels[i] == pixels[start]) ++i;
        send(i - start, pixels[start]);
    }
    if (lv_display_flush_is_last(display)) send(wire::present, 0);
    lv_display_flush_ready(display);
}
}

esp_err_t start_board(lv_display_t *display)
{
    lv_display_set_flush_cb(display, flush);
    return ESP_OK;
}

void read_power(View &view) { view.power(Power::Usb); }

void read_controls(View &view, uint32_t now)
{
    static bool web = false;
    if (demo::busy()) {
        if (!demo::complete()) return;
        view.network(demo::connected());
        view.start();
        lv_refr_now(nullptr);
        if (!web) send(wire::ack, 0); // Only a pointer event needs an SDL acknowledgment.
        web = false;
    } else if (demo::expire_setup(now)) {
        view.cancel();
        view.start();
    }
    if (demo::receive_setup()) {
        web = true;
        view.cancel();
        return;
    }
    wire::Input input;
    for (unsigned i = 0; i < wire::maxPending && uart_ll_get_rxfifo_len(port) >= sizeof(input); ++i) {
        uart_ll_read_rxfifo(port, reinterpret_cast<uint8_t *>(&input), sizeof(input));
        switch (input.kind) {
        case wire::Press: view.press(input.x, input.y); break;
        case wire::Move: view.move(input.x, input.y); break;
        case wire::Release: view.release(input.x, input.y); break;
        case wire::Cancel: view.cancel(); break;
        case wire::Key: view.button(Button::Key); break;
        case wire::Power: view.button(Button::Power); break;
        }
        if (demo::busy()) return;
        lv_refr_now(nullptr);
        auto state = view.snapshot();
        send(wire::ack, state.home * 100 + state.away);
    }
}
}
