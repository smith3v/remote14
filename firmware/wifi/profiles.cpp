#include "profiles.hpp"
#include <limits>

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

SavedOrder Profiles::order() const
{
    SavedOrder list;
    for (Slot i = 0; i < saved_limit; ++i) {
        const auto *p = get(i);
        if (!p) continue;
        unsigned at = list.count++;
        if (p->automatic) {
            ++list.automatic;
            while (at) {
                const auto *prev = get(list.slots[at - 1]);
                if (prev->automatic && prev->priority >= p->priority) break;
                list.slots[at] = list.slots[at - 1];
                --at;
            }
        }
        list.slots[at] = i;
    }
    return list;
}

bool Profiles::rewrite(Slot slot, const Profile &edited)
{
    std::string key;
    if (!store_.read_key(slot, key)) return false;
    const bool ok = store_.write(slot, edited, key);
    volatile char *bytes = key.data();
    for (unsigned i = 0; i < key.size(); ++i) bytes[i] = 0;
    if (ok) profiles_[slot] = edited;
    return ok;
}

// Keep the existing NVS sort keys. Normally only the moved slot is written.
// If adjacent keys tie or have no gap, spread them without ever changing
// their relative order, even if power is lost between writes.
std::optional<unsigned> Profiles::insertion_key(Slot moving, unsigned position)
{
    const auto list = order();
    constexpr unsigned top = std::numeric_limits<unsigned>::max();
    auto gap = [&]() -> std::optional<unsigned> {
        unsigned upper = top, lower = 0, index = 1;
        for (unsigned i = 0; i < list.automatic; ++i) {
            const Slot slot = list.slots[i];
            if (slot == moving) continue;
            const auto key = get(slot)->priority;
            if (index == position) { lower = key; break; }
            upper = key;
            ++index;
        }
        if (upper - lower < 2) return {};
        return lower + (upper - lower) / 2;
    };
    if (auto key = gap()) return key;
    // Increase from the front first, then decrease from the back.
    for (bool raise : {true, false}) {
        for (unsigned j = 0; j < list.automatic; ++j) {
            const unsigned i = raise ? j : list.automatic - 1 - j;
            const auto slot = list.slots[i];
            const unsigned target = (saved_limit - i) * (top / (saved_limit + 1));
            Profile p = *get(slot);
            if (target == p.priority || (target > p.priority) != raise) continue;
            p.priority = target;
            if (!rewrite(slot, p)) return {};
        }
    }
    return gap();
}

bool Profiles::edit(Slot slot, unsigned position, bool hidden)
{
    if (slot >= saved_limit || !get(slot)) return false;
    const auto list = order();
    const auto old = list.position(slot);
    if (position > list.automatic + (old == 0)) return false;
    if (old == position && get(slot)->hidden == hidden) return true;
    Profile p = *get(slot);
    if (position && position != old) {
        const auto key = insertion_key(slot, position);
        if (!key) return false;
        p.priority = *key;
    }
    p.automatic = position != 0;
    p.hidden = hidden;
    return rewrite(slot, p);
}

Result Profiles::append(Profile p, std::string_view key, bool approve_open)
{
    const auto list = order();
    if (list.count == saved_limit) return Result::Full;
    // Remember approves this join. Only Preferences can enable future
    // automatic connections for a newly saved open network.
    if (p.security == Security::Open) {
        p.automatic = false;
        return put(p, key, false, approve_open);
    }
    const auto priority = insertion_key(temporary, list.automatic + 1);
    if (!priority) return Result::StorageError;
    p.priority = *priority;
    return put(p, key, false, approve_open);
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
