#pragma once

#include "failover.hpp"

namespace remote14::wifi {
// Only the station worker touches this state. Reset before editing profiles.
// Track matching saved networks even when the display list is full.
class AutoJoin {
public:
    void reset() { *this = {}; }

    void begin_scan() { visible_ = {}; }

    void observe(const Profiles &profiles, Signal signal)
    {
        for (Slot i = 0; i < saved_limit; ++i) {
            const auto *p = profiles.get(i);
            if (!p || !p->automatic || p->security != signal.security || p->ssid != signal.ssid) continue;
            // Keep the profile's stable string, never the driver's scan buffer.
            visible_[i] = {p->ssid, p->security, signal.rssi};
        }
    }

    std::optional<Slot> next(const Profiles &profiles, uint32_t now)
    {
        if (attempt_) return {};
        attempt_ = policy_.poll(profiles, visible_.data(), visible_.size(), now);
        if (!attempt_) return {};
        return attempt_->slot;
    }

    void addressed()
    {
        if (!attempt_) return;
        policy_.addressed(*attempt_);
        addressed_ = true;
    }

    void failed(bool invalid_key = false)
    {
        if (!attempt_) return;
        policy_.report(*attempt_, invalid_key ? Outcome::InvalidKey : Outcome::LinkLost);
        attempt_.reset();
        addressed_ = false;
    }

    std::optional<Slot> linked() const
    {
        if (!addressed_) return {};
        return attempt_->slot;
    }

private:
    Failover policy_;
    bool addressed_ = false;
    std::optional<Attempt> attempt_;
    std::array<Signal, saved_limit> visible_{};
};
}
