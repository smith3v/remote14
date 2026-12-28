#include "controls.hpp"
#include <cstdio>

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
}
