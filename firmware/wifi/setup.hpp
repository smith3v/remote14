#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
// Owned by the coordinator. A session number rejects late work from a previous
// setup. It is local bookkeeping, never a browser credential.
class Setup {
public:
    using Session = std::uint64_t;
    static constexpr char ap_address[] = "192.168.14.14";
    static constexpr std::uint32_t idle_ms = 5 * 60 * 1000;

    Session start(std::uint32_t now)
    {
        last_activity_ = now;
        active_ = true;
        return ++generation_;
    }

    void close() { active_ = false; }

    bool expire(std::uint32_t now)
    {
        if (!active_ || now - last_activity_ < idle_ms) return false;
        close();
        return true;
    }

    bool activity(Session session, std::uint32_t now)
    {
        expire(now);
        if (!active_ || session != generation_) return false;
        last_activity_ = now;
        return true;
    }

    // Only the setup adapter may submit. Do not require a matching scan:
    // the phone serving the form may still need to turn on its hotspot.
    std::optional<Result> submit(Session session, std::uint32_t now, Profiles &profiles,
                                 Profile profile, std::string_view key,
                                 bool once, bool approve_open = false)
    {
        if (!activity(session, now)) return {};
        // The form edits credentials and visibility, not local connection preferences.
        if (!once) {
            for (Slot i = 0; i < saved_limit; ++i) {
                const auto *saved = profiles.get(i);
                if (!saved || saved->ssid != profile.ssid) continue;
                profile.priority = saved->priority;
                profile.automatic = saved->automatic;
                break;
            }
        }
        auto result = profiles.put(profile, key, once, approve_open);
        if (result == Result::Ok) close();
        return result;
    }

private:
    Session generation_ = 0;
    std::uint32_t last_activity_ = 0;
    bool active_ = false;
};
}
