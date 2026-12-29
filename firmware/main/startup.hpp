#pragma once

#include <cstdint>
#include <initializer_list>

namespace remote14 {
// Keep the board sequence independent of ESP-IDF so host tests can inject
// failed transactions and incorrect readbacks at every step.
template<class Hardware>
bool start_peripherals(Hardware &hw)
{
    constexpr uint8_t enables = 0x90, voltage = 0x94, aldo3 = 1u << 2;
    auto expect = [&](uint8_t reg, uint8_t expected) {
        uint8_t actual;
        if (!hw.read(reg, actual)) return false;
        if (actual == expected) return true;
        hw.mismatch(reg, expected, actual);
        return false;
    };
    auto checked_write = [&](uint8_t reg, uint8_t value) {
        return hw.write(reg, value) && expect(reg, value);
    };

    if (!expect(0x03, 0x4a) || !hw.configure_qspi()) return false;
    uint8_t rails, level;
    if (!hw.read(enables, rails) || !hw.read(voltage, level)) return false;
    // R16 connects ALDO3 to LCD_RESET. 500 mV + 25 * 100 mV = 3 V.
    if (!checked_write(voltage, (level & 0xe0) | 25)) return false;
    for (bool high : {true, false, true}) {
        if (!checked_write(enables, high ? rails | aldo3 : rails & ~aldo3)) return false;
        hw.delay_ms(100);
    }
    return hw.start_display() && hw.start_touch();
}
}
