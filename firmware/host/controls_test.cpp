#include "controls.hpp"
#include "touch_trace.hpp"
#include <cstdio>
#include <initializer_list>

using namespace remote14;
#define CHECK(test) do { if (!(test)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #test); return 1; } } while (0)

int main()
{
    Switch button;
    auto edge = [&](bool down, uint32_t ms) { return button.released(down, ms, 800); };
    CHECK(!edge(true, 100) && !edge(false, 200) && !edge(false, 230));
    CHECK(!edge(true, 300) && !edge(false, 305) && !edge(false, 340));
    CHECK(!edge(true, 400) && !edge(true, 430));
    CHECK(!edge(false, 450) && !edge(true, 455) && !edge(false, 460));
    CHECK(edge(false, 490) && !edge(false, 500));
    CHECK(!edge(true, 600) && !edge(true, 640));
    CHECK(!edge(false, 1500) && !edge(false, 1600));
    CHECK(!edge(true, UINT32_MAX - 20) && !edge(true, 15));
    CHECK(!edge(false, 40) && edge(false, 70));

    Touch touch;
    uint8_t frame[10] = {6, 29, 0, 0xf0, 0, 1, 0xab};
    uint8_t idle[10] = {0, 0, 0, 0, 0, 0, 0xab};
    CHECK(touch.update(frame) == Motion::Press && touch.x == 479 && touch.y == 479);
    frame[1] = frame[3] = 0;
    frame[2] = 30;
    CHECK(touch.update(frame) == Motion::Move && touch.x == 0 && touch.y == 0);
    CHECK(touch.update(idle) == Motion::Release && touch.update(idle) == Motion::None);
    for (int fault = 0; fault < 5; ++fault) {
        CHECK(touch.update(frame) == Motion::Press);
        uint8_t bad[10] = {6, 0, 0, 0, 0, 1, 0xab};
        if (fault == 1) bad[5] = 2;
        if (fault == 2) bad[6] = 0;
        if (fault == 3) bad[0] = 1;
        if (fault == 4) bad[2] = 31;
        CHECK(touch.update(fault ? bad : nullptr) == Motion::Cancel);
        CHECK(touch.update(frame) == Motion::None && touch.update(idle) == Motion::None);
    }

    // Reports captured on the C6 AMOLED 2.16. Contact count stays at one on lift.
    Touch board;
    const uint8_t blank[10]{};
    const uint8_t down[10] = {6, 0x0a, 0x12, 0xfc, 0, 1, 0xab};
    const uint8_t up[10] = {0, 0x0a, 0x12, 0xfc, 0, 1, 0xab};
    CHECK(board.update(blank) == Motion::None);
    board.cancel(); // KEY before the first touch
    CHECK(board.update(blank) == Motion::None);
    CHECK(board.update(down) == Motion::Press && board.x == 180 && board.y == 175);
    CHECK(board.update(down) == Motion::Move);
    CHECK(board.update(up) == Motion::Release && board.x == 180 && board.y == 175);
    CHECK(board.update(up) == Motion::None);
    const uint8_t swipe[10] = {6, 7, 10, 0x20, 0, 1, 0xab};
    const uint8_t end[10] = {0, 0x1b, 9, 0xc4, 0, 1, 0xab};
    CHECK(board.update(swipe) == Motion::Press);
    CHECK(board.update(end) == Motion::Release && board.x == 332 && board.y == 444);
    const uint8_t invalid[10] = {0, 31, 0, 0, 0, 1, 0xab};
    for (const uint8_t *bad : {blank, invalid, static_cast<const uint8_t *>(nullptr)}) {
        CHECK(board.update(down) == Motion::Press);
        CHECK(board.update(bad) == Motion::Cancel);
        CHECK(board.update(down) == Motion::None);
        CHECK(board.update(up) == Motion::None);
    }

    Touch decoder;
    TouchTrace trace;
    auto log = [&](uint32_t time, const uint8_t *packet) {
        auto motion = decoder.update(packet);
        return trace.sample(time, packet, packet ? 0 : -1, motion, decoder);
    };
    auto has = [&](const char *text) { return std::strstr(trace.line, text) != nullptr; };
    CHECK(log(0, idle) && has("idle"));
    CHECK(!log(1999, idle));
    CHECK(log(2000, idle) && has("skipped=1"));
    uint8_t tap[10] = {6, 11, 15, 0x40, 0, 1, 0xab, 0, 0, 0};
    CHECK(log(2010, tap) && has("press raw=060b0f400001ab000000 n=1 code=6 xy=240,180"));
    CHECK(log(2020, tap) && has("move"));
    tap[3]++;
    CHECK(!log(2030, tap));
    CHECK(log(2120, tap) && has("xy=239,180"));
    CHECK(log(2130, idle) && has("release") && has("xy=239,180"));
    CHECK(log(2140, nullptr) && has("i2c-error") && !has("raw="));
    CHECK(log(2150, tap) && has("blocked") && has("xy=-1,-1"));
    CHECK(log(2160, idle) && has("idle"));
    for (int fault = 0; fault < 4; ++fault) {
        uint8_t bad[10] = {6, 11, 15, 0x40, 0, 1, 0xab};
        const char *reasons[] = {"cancel-marker", "cancel-count", "cancel-code", "cancel-range"};
        if (fault == 0) bad[6] = 0;
        if (fault == 1) bad[5] = 2;
        if (fault == 2) bad[0] = 1;
        if (fault == 3) bad[1] = 30;
        unsigned now = 3000 + 1000 * fault;
        CHECK(log(now, tap) && has("press"));
        CHECK(log(now + 10, bad) && has(reasons[fault]));
        CHECK(log(now + 20, idle) && has("idle"));
    }
    unsigned lines = 0;
    for (unsigned i = 0; i < 100; ++i)
        if (log(7000 + i * 10, i % 2 ? idle : tap)) ++lines;
    CHECK(lines == 20);
    CHECK(log(8000, tap) && has("skipped=80"));
}
