#include "pairing.hpp"
#include <algorithm>
#include <utility>

namespace remote14::dash14 {
namespace {
bool letter(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool digit(char c) { return c >= '0' && c <= '9'; }

bool valid_name(std::string_view name)
{
    if (name.empty() || name.size() > 32) return false;
    for (char c : name)
        if (!letter(c) && !digit(c) && c != '_' && c != '-') return false;
    return true;
}

bool valid_origin(std::string_view origin)
{
    if (origin.size() > 267 || origin.substr(0, 8) != "https://") return false;
    origin.remove_prefix(8);
    const auto colon = origin.find(':');
    auto hostname = origin.substr(0, colon);
    if (hostname.empty() || hostname.size() > 253 || hostname.back() == '.') return false;
    while (!hostname.empty()) {
        const auto dot = hostname.find('.');
        const auto label = hostname.substr(0, dot);
        if (label.empty() || label.size() > 63 ||
            label.front() == '-' || label.back() == '-') return false;
        for (char c : label)
            if (!letter(c) && !digit(c) && c != '-') return false;
        if (dot == std::string_view::npos) break;
        hostname.remove_prefix(dot + 1);
    }
    if (colon == std::string_view::npos) return true;
    const auto port = origin.substr(colon + 1);
    if (port.empty() || port.size() > 5) return false;
    unsigned number = 0;
    for (char c : port) {
        if (!digit(c)) return false;
        number = number * 10 + unsigned(c - '0');
    }
    return number && number <= 65535;
}

template <std::size_t N>
bool hexadecimal(const std::array<char, N> &value)
{
    for (char c : value)
        if (!digit(c) && !(c >= 'a' && c <= 'f')) return false;
    return true;
}

template <std::size_t N>
void wipe(std::array<char, N> &value)
{
    volatile char *bytes = value.data();
    for (std::size_t i = 0; i < N; ++i) bytes[i] = 0;
}

PairStatus failure(int http)
{
    if (http == 429) return PairStatus::RateLimited;
    if (http == 0 || http >= 500) return PairStatus::Retry;
    if (http == 400 || http == 401 || http == 403) return PairStatus::Rejected;
    return PairStatus::InvalidResponse;
}
}

bool valid_pair_settings(std::string_view origin, std::string_view name)
{
    return valid_origin(origin) && valid_name(name);
}

void Pairing::cancel()
{
    pending_ = redeemed_ = false;
    code_.fill(0);
    wipe(secret_);
    wipe(token_);
    origin_.clear();
    name_.clear();
}

std::string_view Pairing::code(std::uint32_t now_ms) const
{
    if (!pending_ || expired(now_ms)) return {};
    return {code_.data(), code_.size()};
}

PairStatus Pairing::start(PairTransport &transport, std::string_view origin,
                          std::string_view name, std::uint32_t now_ms)
{
    // Copy inputs before clearing state so callers may reuse their buffers.
    if (!valid_pair_settings(origin, name)) {
        cancel();
        return PairStatus::InvalidSettings;
    }
    std::string target(origin), device(name);
    cancel();
    origin_ = std::move(target);
    name_ = std::move(device);
    const int http = transport.begin(origin_, name_, code_, secret_);
    if (http != 200 || code_.end() != std::find_if_not(code_.begin(), code_.end(), digit) || !hexadecimal(secret_)) {
        cancel();
        return http == 200 ? PairStatus::InvalidResponse : failure(http);
    }

    started_ = now_ms;
    pending_ = true;
    return PairStatus::AwaitingApproval;
}

PairStatus Pairing::save(PairStore &store)
{
    if (!store.save(origin_, name_, {token_.data(), token_.size()}))
        return PairStatus::StorageFailed;
    cancel();
    return PairStatus::Paired;
}

PairStatus Pairing::complete(PairTransport &transport, PairStore &store, std::uint32_t now_ms)
{
    if (redeemed_) return save(store);
    if (!pending_) return PairStatus::Idle;
    if (expired(now_ms)) {
        cancel();
        return PairStatus::Expired;
    }
    const int http = transport.redeem(origin_, code(now_ms), {secret_.data(), secret_.size()}, token_);
    if (http == 200 && hexadecimal(token_)) {
        pending_ = false;
        redeemed_ = true;
        code_.fill(0);
        wipe(secret_);
        return save(store);
    }
    wipe(token_);
    if (http == 409) return PairStatus::AwaitingApproval;
    const auto status = http == 200 ? PairStatus::InvalidResponse : failure(http);
    if (status != PairStatus::Retry && status != PairStatus::RateLimited) cancel();
    return status;
}
}
