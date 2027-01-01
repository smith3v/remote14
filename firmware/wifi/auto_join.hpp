#pragma once

#include "failover.hpp"

namespace remote14::wifi {
// Only the station worker touches this state.
// Track matching saved networks even when the display list is full.
class AutoJoin {
public:
    void reset() { *this = {}; }

    void profiles_changed(const Profiles &profiles)
    {
        const auto slot = linked();
        const auto *profile = slot ? profiles.get(*slot) : nullptr;
        if (!profile || !profile->automatic) {
            reset();
            return;
        }
        // Profile edits can invalidate borrowed SSID views. Keep the current
        // attempt and its retry budget while discarding scan observations.
        begin_scan();
        stale_ = true;
    }

    // Retry the old station directly. Discover alternatives only when we
    // are about to use them, including hotspots started during the retries.
    bool needs_scan() const { return stale_ && !attempt_ && !policy_.retrying(); }

    void begin_scan()
    {
        visible_ = {};
        seen_ = 0;
        stale_ = false;
    }

    const char *eligibility(Slot slot, const Profile &p) const
    {
        if (!p.automatic) return "manual";
        if (policy_.tried(slot)) return "tried";
        if (p.hidden) return "hidden";
        if (!visible_[slot].ssid.empty()) return "visible";
        return seen_ & (1u << slot) ? "security-mismatch" : "not-seen";
    }

    void observe(const Profiles &profiles, Signal signal, bool transition = false)
    {
        for (Slot i = 0; i < saved_limit; ++i) {
            const auto *p = profiles.get(i);
            if (!p || !p->automatic || p->ssid != signal.ssid) continue;
            seen_ |= 1u << i;
            // WPA2/WPA3 transition APs advertise both. Keep the saved mode
            // for the driver so WPA3 still requires SAE and PMF.
            const bool also_wpa3 = transition && signal.security == Security::Wpa2 &&
                                   p->security == Security::Wpa3;
            if (p->security != signal.security && !also_wpa3) continue;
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
        stale_ = true;
    }

    void report(Outcome outcome)
    {
        if (!attempt_) return;
        policy_.report(*attempt_, outcome);
        attempt_.reset();
        addressed_ = false;
    }

    void failed(bool invalid_key = false)
    {
        report(invalid_key ? Outcome::InvalidKey : Outcome::LinkLost);
    }

    std::optional<Slot> linked() const
    {
        if (!addressed_) return {};
        return attempt_->slot;
    }

private:
    Failover policy_;
    bool addressed_ = false, stale_ = true;
    uint32_t seen_ = 0;
    std::optional<Attempt> attempt_;
    std::array<Signal, saved_limit> visible_{};
};
}
