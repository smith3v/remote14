#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
// Only a verified, expected HTTPS response qualifies as Healthy.
enum class Outcome { LinkLost, InvalidKey, Portal, CertificateError, Unauthorized, Outage, Healthy };

inline constexpr std::uint32_t rescan_delay_ms = 30000;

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
            if (now_ms - paused_at_ < rescan_delay_ms) return {};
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

    // An IP address is enough to retry this station on loss. Only an HTTPS
    // probe can report Healthy. Keep the attempt open for the probe.
    void addressed(Attempt attempt)
    {
        if (!current_ || current_->id != attempt.id || current_->slot != attempt.slot) return;
        tried_ = 1u << current_->slot;
        previous_ = current_->slot;
        retries_ = 2;
    }

    void report(Attempt attempt, Outcome result)
    {
        if (!current_ || current_->id != attempt.id || current_->slot != attempt.slot) return;
        last_ = result;
        if (result == Outcome::Healthy) {
            addressed(attempt);
            return;
        }
        if (result != Outcome::LinkLost) retries_ = 0;
        blocked_ = result == Outcome::Unauthorized || result == Outcome::CertificateError;
        current_.reset();
    }

    bool retrying() const { return retries_ != 0; }
    bool tried(Slot slot) const { return (tried_ & (1u << slot)) != 0; }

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
