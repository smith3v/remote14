#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
// Only a verified, expected HTTPS response qualifies as Healthy.
enum class Outcome { LinkLost, InvalidKey, Portal, CertificateError, Unauthorized, Outage, Healthy };

struct Attempt {
    Slot slot;
    std::uint64_t id;
};

// Keep one policy per coordinator. Pass the original attempt to every callback,
// including link loss. Call reset() before changing profile slots.
class Failover {
public:
    void reset()
    {
        // Invalidate outstanding callbacks without reusing their IDs.
        const auto id = sequence_;
        *this = Failover{};
        sequence_ = id;
    }

    std::optional<Attempt> poll(const Profiles &profiles, const Signal *scan, unsigned count,
                                std::uint32_t now_ms)
    {
        if (blocked_ || current_) return {};
        if (paused_) {
            if (now_ms - paused_at_ < 30000) return {};
            paused_ = false;
            tried_ = 0;
        }
        std::optional<Slot> slot;
        if (retries_) {
            --retries_;
            slot = previous_;
        } else {
            slot = profiles.next(scan, count, tried_);
        }
        if (slot) {
            current_ = Attempt{*slot, ++sequence_};
            tried_ |= 1u << *slot;
        } else {
            paused_ = true;
            paused_at_ = now_ms;
        }
        return current_;
    }

    void report(Attempt attempt, Outcome result)
    {
        if (!current_ || current_->id != attempt.id || current_->slot != attempt.slot) return;
        last_ = result;
        if (result == Outcome::Healthy) {
            tried_ = 1u << current_->slot;
            previous_ = current_->slot;
            retries_ = 2;
            return;
        }
        if (result != Outcome::LinkLost) retries_ = 0;
        blocked_ = result == Outcome::Unauthorized || result == Outcome::CertificateError;
        current_.reset();
    }

    std::optional<Outcome> last() const { return last_; }

private:
    std::uint64_t sequence_ = 0;
    std::optional<Attempt> current_;
    std::optional<Outcome> last_;
    Slot previous_ = 0;
    unsigned retries_ = 0;
    std::uint32_t tried_ = 0, paused_at_ = 0;
    bool paused_ = false, blocked_ = false;
};
}
