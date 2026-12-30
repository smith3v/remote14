#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace remote14::wifi {
enum class Security { Open = 0, Wpa2 = 1, Wpa3 = 2 };
struct Profile {
    std::string ssid;
    Security security;
    bool hidden = false;
    unsigned priority = 0; // Higher first, then stable slot order.
    bool automatic = true;
};

// Shared by the profile manager and the persistence boundary.
bool valid_credentials(const Profile &, std::string_view key);

struct Signal {
    std::string_view ssid;
    Security security;
    int rssi;
};

using Slot = unsigned;
inline constexpr Slot saved_limit = 16;
inline constexpr Slot temporary = saved_limit;

// Device implementations must commit metadata and key atomically in encrypted
// storage. An empty slot is distinct from a failed read.
struct Store {
    virtual bool read(Slot, std::optional<Profile> &) = 0;
    virtual bool write(Slot, const Profile &, std::string_view key) = 0;
    virtual bool erase(Slot) = 0;
    virtual bool read_key(Slot, std::string &key) = 0;
protected:
    ~Store() = default;
};

enum class Result { Ok, Invalid, Full, StorageError, ApprovalRequired, Downgrade };

struct SavedOrder {
    std::array<Slot, saved_limit> slots{};
    unsigned count = 0, automatic = 0;

    unsigned position(Slot slot) const {
        for (unsigned i = 0; i < automatic; ++i)
            if (slots[i] == slot) return i + 1;
        return 0; // Manual or absent
    }
};

class Profiles {
public:
    explicit Profiles(Store &store) : store_(store) {}
    bool load();
    Result put(const Profile &, std::string_view key, bool once, bool approve_open = false);
    Result remember_temporary(bool approve_open);
    SavedOrder order() const;
    bool edit(Slot, unsigned position, bool hidden);
    Result append(Profile, std::string_view key, bool approve_open);
    bool forget(Slot);
    const Profile *get(Slot) const;
    std::optional<int> signal(Slot, const Signal *, unsigned count) const;
    std::optional<Slot> next(const Signal *, unsigned count, std::uint32_t tried) const;
    bool connect(Slot, bool (*join_ram)(const Profile &, std::string_view)) const;

private:
    bool rewrite(Slot, const Profile &);
    std::optional<unsigned> insertion_key(Slot, unsigned position);
    Store &store_;
    std::array<std::optional<Profile>, saved_limit + 1> profiles_{};
    std::string once_key_;
    bool ready_ = false;
};
}
