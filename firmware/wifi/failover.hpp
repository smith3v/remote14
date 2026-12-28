#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
// Only a verified, expected HTTPS response qualifies as Healthy.
enum class Outcome { LinkLost, InvalidKey, Portal, CertificateError, Unauthorized, Outage, Healthy };

// One coordinator owns this policy. Reset it before changing profile slots.
// Report one result per attempt and report link loss after a healthy connection.
class Failover {
public:
    std::optional<Slot> poll(const Profiles &profiles, const Signal *scan, unsigned count,
                             std::uint32_t now_ms)
    {
        if (blocked_ || current_) return {};
        if (paused_) {
            if (now_ms - paused_at_ < 30000) return {};
            paused_ = false;
            tried_ = 0;
        }
        if (retries_) {
            --retries_;
            current_ = previous_;
        } else {
            current_ = profiles.next(scan, count, tried_);
        }
        if (current_) tried_ |= 1u << *current_;
        else {
            paused_ = true;
            paused_at_ = now_ms;
        }
        return current_;
    }

    void report(Outcome result)
    {
        if (!current_) return;
        last_ = result;
        if (result == Outcome::Healthy) {
            tried_ = 1u << *current_;
            previous_ = *current_;
            retries_ = 2;
            return;
        }
        if (result != Outcome::LinkLost) retries_ = 0;
        blocked_ = result == Outcome::Unauthorized || result == Outcome::CertificateError;
        current_.reset();
    }

    std::optional<Outcome> last() const { return last_; }

private:
    std::optional<Slot> current_;
    std::optional<Outcome> last_;
    Slot previous_ = 0;
    unsigned retries_ = 0;
    std::uint32_t tried_ = 0, paused_at_ = 0;
    bool paused_ = false, blocked_ = false;
};
}
