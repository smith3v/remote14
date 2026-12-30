#include "profiles.hpp"

namespace remote14::wifi {
bool valid_credentials(const Profile &p, std::string_view key)
{
    if (p.ssid.empty() || p.ssid.size() > 32 || p.ssid.find('\0') != std::string::npos ||
        key.size() > 64 || key.find('\0') != std::string_view::npos) return false;
    switch (p.security) {
    case Security::Open: return key.empty();
    case Security::Wpa2:
        // A 64-byte WPA2 key must encode a raw PSK in hexadecimal.
        if (key.size() == 64)
            return key.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos;
        return key.size() >= 8;
    case Security::Wpa3: return !key.empty();
    }
    return false;
}

bool Profiles::load()
{
    ready_ = false;
    for (Slot i = 0; i < saved_limit; ++i)
        if (!store_.read(i, profiles_[i])) return false;
    ready_ = true;
    return true;
}

const Profile *Profiles::get(Slot i) const
{
    return ready_ && i <= temporary && profiles_[i] ? &*profiles_[i] : nullptr;
}

Result Profiles::put(const Profile &p, std::string_view key, bool once, bool approve_open)
{
    if (!ready_) return Result::StorageError;
    if (!valid_credentials(p, key)) return Result::Invalid;
    const bool open = p.security == Security::Open;
    if (open && !approve_open) return Result::ApprovalRequired;

    Slot target = temporary;
    for (Slot i = 0; i <= temporary; ++i) {
        const auto *old = get(i);
        if (!old) {
            if (!once && target == temporary) target = i;
        } else if (old->ssid == p.ssid) {
            if ((open && old->security != Security::Open) ||
                (p.security == Security::Wpa2 && old->security == Security::Wpa3))
                return Result::Downgrade;
            if (!once && i != temporary) target = i;
        }
    }
    if (once) {
        once_key_ = key;
    } else {
        if (target == temporary) return Result::Full;
        if (!store_.write(target, p, key)) return Result::StorageError;
    }
    profiles_[target] = p;
    if (!once && get(temporary) && get(temporary)->ssid == p.ssid) forget(temporary);
    return Result::Ok;
}

Result Profiles::remember_temporary(bool approve_open)
{
    if (!get(temporary)) return Result::Invalid;
    auto saved = *get(temporary);
    saved.automatic = true;
    return put(saved, once_key_, false, approve_open);
}

bool Profiles::forget(Slot i)
{
    if (!get(i)) return false;
    if (i == temporary) once_key_.clear();
    else if (!store_.erase(i)) return false;
    profiles_[i].reset();
    return true;
}

std::optional<int> Profiles::signal(Slot i, const Signal *scan, unsigned count) const
{
    const auto *p = get(i);
    std::optional<int> best;
    if (!p) return best;
    for (unsigned j = 0; j < count; ++j) {
        const auto &s = scan[j];
        if (p->ssid == s.ssid && p->security == s.security && (!best || s.rssi > *best))
            best = s.rssi;
    }
    return best;
}

std::optional<Slot> Profiles::next(const Signal *scan, unsigned count, std::uint32_t tried) const
{
    std::optional<Slot> best;
    for (Slot i = 0; i <= temporary; ++i) {
        const auto *p = get(i);
        if (!p || !p->automatic || (tried & (1u << i))) continue;
        if (i != temporary && get(temporary) && get(temporary)->ssid == p->ssid) continue;
        if (!p->hidden && !signal(i, scan, count)) continue;
        if (!best || p->priority > get(*best)->priority) best = i;
    }
    return best;
}

bool Profiles::connect(Slot i, bool (*join_ram)(const Profile &, std::string_view)) const
{
    const auto *p = get(i);
    if (!p) return false;
    if (i == temporary) return join_ram(*p, once_key_);
    std::string key;
    return store_.read_key(i, key) && join_ram(*p, key);
}
}
