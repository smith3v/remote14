#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace remote14::dash14 {
using PairCode = std::array<char, 5>;
using Credential = std::array<char, 64>;
inline constexpr std::uint32_t pair_lifetime_ms = 300000;

enum class DeviceStatus { Idle, Ready, NoNetwork, Retry, Revoked, Unpaired, NoticeFailed, StorageFailed };
struct DeviceAccess {
    DeviceStatus status = DeviceStatus::Idle;
    char id[21]{};
};

struct PairSettings {
    char origin[268]{}, name[33]{};
};

bool valid_pair_settings(std::string_view origin, std::string_view name);

enum class PairStatus {
    Idle, AwaitingApproval, Paired, InvalidSettings, Expired, Rejected,
    RateLimited, Retry, StorageFailed, InvalidResponse, NoNetwork
};

// Implementations validate HTTPS peers and never follow redirects. They decode
// the exact response field lengths before returning success.
class PairTransport {
public:
    virtual int begin(std::string_view origin, std::string_view name,
                      PairCode &code, Credential &secret) = 0;
    virtual int redeem(std::string_view origin, std::string_view code,
                       std::string_view secret, Credential &token) = 0;
protected:
    ~PairTransport() = default;
};

class PairStore {
public:
    // Commit origin, name and token as one encrypted record.
    virtual bool save(std::string_view origin, std::string_view name,
                      std::string_view token) = 0;
protected:
    ~PairStore() = default;
};

// Owned by the network worker. Only the displayed code and the status need
// to cross into the UI snapshot.
class Pairing {
public:
    Pairing() = default;
    Pairing(const Pairing &) = delete;
    Pairing &operator=(const Pairing &) = delete;
    ~Pairing() { cancel(); }

    PairStatus start(PairTransport &, std::string_view origin, std::string_view name,
                     std::uint32_t now_ms);
    PairStatus complete(PairTransport &, PairStore &, std::uint32_t now_ms);
    void cancel();
    std::string_view code(std::uint32_t now_ms) const;

private:
    bool expired(std::uint32_t now_ms) const { return now_ms - started_ >= pair_lifetime_ms; }
    PairStatus save(PairStore &);
    std::string origin_, name_;
    PairCode code_{};
    Credential secret_{}, token_{};
    std::uint32_t started_ = 0;
    bool pending_ = false, redeemed_ = false;
};
}
