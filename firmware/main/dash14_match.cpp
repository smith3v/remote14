#include "dash14_match.hpp"
#include "dash14_http.hpp"
#include "../dash14/match_client.hpp"
#include "nvs_store.hpp"

#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include <cstring>

namespace remote14::dash14 {
namespace {
class DeviceMatchIo final : public MatchIo {
public:
    explicit DeviceMatchIo(wifi::NvsStore &store) : store_(store) {}
    ~DeviceMatchIo() override {
        mbedtls_platform_zeroize(authorization_, sizeof(authorization_));
    }

    bool load(MatchRequest &record) override { return store_.load_match(record); }
    bool save(const MatchRequest &record) override { return store_.save_match(record); }
    bool clear() override { return store_.clear_match(); }

    MatchStatus pairing(uint8_t (&binding)[32]) override {
        Credential token{};
        if (!store_.paired_settings(paired_, &token)) return MatchStatus::NoPairing;
        memcpy(authorization_ + 7, token.data(), token.size());
        mbedtls_sha256_context hash;
        mbedtls_sha256_init(&hash);
        const bool bound = mbedtls_sha256_starts(&hash, 0) == 0 &&
            mbedtls_sha256_update(&hash, reinterpret_cast<const unsigned char *>(paired_.origin),
                                  strlen(paired_.origin)) == 0 &&
            mbedtls_sha256_update(&hash, reinterpret_cast<const unsigned char *>(token.data()), token.size()) == 0 &&
            mbedtls_sha256_finish(&hash, binding) == 0;
        mbedtls_sha256_free(&hash);
        mbedtls_platform_zeroize(token.data(), token.size());
        return bound ? MatchStatus::Ready : MatchStatus::Storage;
    }

    MatchHttpResponse request(const char *path, const char *body, char *response, size_t capacity) override {
        const auto url = std::string(paired_.origin) + "/api/v1/control" + path;
        const auto reply = request_https_into(url.c_str(), body, authorization_, response, capacity);
        return {reply.size, reply.status, reply.json, reply.overflow};
    }

    void random(uint8_t (&bytes)[16]) override { esp_fill_random(bytes, sizeof(bytes)); }

private:
    wifi::NvsStore &store_;
    PairSettings paired_{};
    char authorization_[72] = "Bearer ";
};
}

void match_step(MatchResult &result, wifi::NvsStore &store, MatchCommand command,
                bool storage, bool connected)
{
    DeviceMatchIo io(store);
    match_step(result, io, command, storage, connected);
}
}
