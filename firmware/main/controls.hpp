#pragma once

#include <cstdint>
#include <cstring>

namespace remote14 {
// Require a stable idle state before accepting the first press after boot.
class Switch {
public:
    bool released(bool down, uint32_t now, uint32_t limit_ms)
    {
        if (down != raw_) {
            raw_ = down;
            since_ = now;
        }
        if (now - since_ < 30 || (armed_ && stable_ == down)) return false;
        if (!armed_) {
            armed_ = !down;
            return false;
        }
        stable_ = down;
        if (down) started_ = since_;
        return !down && since_ - started_ <= limit_ms;
    }

private:
    bool raw_ = true, stable_ = false, armed_ = false;
    uint32_t since_ = 0, started_ = 0;
};

enum class Motion { None, Press, Move, Release, Cancel };

class Touch {
public:
    // A bus error, corrupt frame or second finger must never commit a tap.
    Motion update(const uint8_t *frame)
    {
        // A fresh CST9220 reads as ten zero bytes until the first contact.
        // Never turn a blank frame during a gesture into a successful tap.
        constexpr uint8_t blank[10]{};
        if (!seen_report_ && frame && std::memcmp(frame, blank, sizeof(blank)) == 0) {
            blocked_ = false;
            return Motion::None;
        }
        if (!frame || frame[6] != 0xab) return cancel();
        seen_report_ = true;
        const unsigned count = frame[5] & 0x7f;
        if (!count) return release();

        // On this board lift retains one point and its final coordinates.
        // Process it even when blocked so a cancelled gesture can rearm.
        const bool lifted = count == 1 && frame[0] == 0;
        if (blocked_ && !lifted) return Motion::None;
        if (count != 1 || (!lifted && (frame[0] & 15) != 6)) return cancel();
        int raw_y = (frame[1] << 4) | (frame[3] >> 4);
        int raw_x = (frame[2] << 4) | (frame[3] & 15);
        if (raw_x > 480 || raw_y >= 480) return cancel();
        x = raw_x ? 480 - raw_x : 479;
        y = raw_y;
        if (lifted) return release();
        if (active_) return Motion::Move;
        active_ = true;
        return Motion::Press;
    }

    Motion cancel()
    {
        blocked_ = true;
        active_ = false;
        return Motion::Cancel;
    }

    int x = 0, y = 0;

private:
    Motion release()
    {
        blocked_ = false;
        if (!active_) return Motion::None;
        active_ = false;
        return Motion::Release;
    }

    bool active_ = false, blocked_ = false, seen_report_ = false;
};
}
