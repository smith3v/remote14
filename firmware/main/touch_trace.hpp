#pragma once

#include "controls.hpp"
#include <cstdio>
#include <cstring>

namespace remote14 {
// Observe the actual decoder result. No extra reads or acknowledgements on I2C.
class TouchTrace {
public:
    // On a failed transfer frame must be null. Never print partial or stale bytes.
    bool sample(uint32_t now, const uint8_t *frame, int error, Motion motion, const Touch &touch)
    {
        if (now - window_ >= 1000) {
            window_ = now;
            lines_ = 0;
        }
        const char *event = describe(frame, motion);
        const bool changed = frame && std::memcmp(previous_, frame, sizeof(previous_)) != 0;
        const bool edge = motion == Motion::Press || motion == Motion::Release;
        if (lines_ >= 20 || (!edge && last_ && error == error_ && !std::strcmp(last_, event) &&
                             now - logged_ < (changed ? 100u : 2000u))) {
            ++skipped_;
            return false;
        }
        if (!frame) {
            std::snprintf(line, sizeof(line), "i2c-error skipped=%u", skipped_);
        } else {
            std::memcpy(previous_, frame, sizeof(previous_));
            const bool point = edge || motion == Motion::Move;
            std::snprintf(line, sizeof(line),
                "%s raw=%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x n=%u code=%x xy=%d,%d skipped=%u",
                event, frame[0], frame[1], frame[2], frame[3], frame[4], frame[5],
                frame[6], frame[7], frame[8], frame[9], frame[5] & 0x7fu, frame[0] & 15u,
                point ? touch.x : -1, point ? touch.y : -1, skipped_);
        }
        ++lines_;
        logged_ = now;
        error_ = error;
        last_ = event;
        skipped_ = 0;
        return true;
    }

    char line[128]{};

private:
    static const char *describe(const uint8_t *frame, Motion motion)
    {
        if (!frame) return "i2c-error";
        switch (motion) {
        case Motion::Press: return "press";
        case Motion::Move: return "move";
        case Motion::Release: return "release";
        case Motion::None:
            if (!(frame[5] & 0x7f) || ((frame[5] & 0x7f) == 1 && frame[0] == 0)) return "idle";
            return "blocked";
        case Motion::Cancel:
            if (frame[6] != 0xab) return "cancel-marker";
            if ((frame[5] & 0x7f) != 1) return "cancel-count";
            if ((frame[0] & 15) != 6) return "cancel-code";
            return "cancel-range";
        }
        return "unknown";
    }

    uint8_t previous_[10]{};
    const char *last_ = nullptr;
    int error_ = 0;
    uint32_t logged_ = 0, window_ = 0;
    unsigned lines_ = 0, skipped_ = 0;
};
}
