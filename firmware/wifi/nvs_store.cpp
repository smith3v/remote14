#include "nvs_store.hpp"
#include "profile_record.hpp"
#include <cstddef>
#include <cstring>
#include "mbedtls/platform_util.h"

namespace remote14::wifi {
namespace {
constexpr char partition[] = "settings";
constexpr char slots[] = "abcdefghijklmnop";
static_assert(sizeof(slots) == saved_limit + 1);

// One versioned blob per slot keeps profile and credential together.
// Byte fields only. Priority is little endian, strings are length-prefixed.
struct Record {
    uint8_t version, security, flags, priority[4], name_size, key_size;
    char name[32], key[64];
    ~Record() { mbedtls_platform_zeroize(key, sizeof(key)); }
};
static_assert(sizeof(Record) == 105);

struct PairRecord {
    uint8_t version = 1;
    char origin[268]{}, name[33]{}, token[64]{};
    ~PairRecord() { mbedtls_platform_zeroize(token, sizeof(token)); }
};
}

bool NvsStore::open(nvs_sec_cfg_t &keys)
{
    return nvs_flash_secure_init_partition(partition, &keys) == ESP_OK &&
           nvs_open_from_partition(partition, "wifi", NVS_READWRITE, &handle_) == ESP_OK;
}

bool NvsStore::save(std::string_view origin, std::string_view name, std::string_view token)
{
    PairRecord record;
    if (origin.empty() || origin.size() >= sizeof(record.origin) ||
        name.empty() || name.size() >= sizeof(record.name) ||
        token.size() != sizeof(record.token)) return false;
    memcpy(record.origin, origin.data(), origin.size());
    memcpy(record.name, name.data(), name.size());
    memcpy(record.token, token.data(), token.size());
    return nvs_set_blob(handle_, "dash14", &record, sizeof(record)) == ESP_OK &&
           nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::paired_settings(dash14::PairSettings &settings, dash14::Credential *token)
{
    PairRecord record;
    size_t size = sizeof(record);
    if (nvs_get_blob(handle_, "dash14", &record, &size) != ESP_OK ||
        size != sizeof(record) || record.version != 1 ||
        record.origin[sizeof(record.origin) - 1] || record.name[sizeof(record.name) - 1] ||
        !dash14::valid_pair_settings(record.origin, record.name)) return false;
    if (token) {
        for (char c : record.token)
            if (!((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9'))) return false;
        memcpy(token->data(), record.token, token->size());
    }
    memcpy(settings.origin, record.origin, sizeof(settings.origin));
    memcpy(settings.name, record.name, sizeof(settings.name));
    return true;
}

bool NvsStore::clear_pairing()
{
    const auto result = nvs_erase_key(handle_, "dash14");
    return (result == ESP_OK || result == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::load_match(dash14::MatchRequest &request)
{
    size_t size = sizeof(request);
    const auto error = nvs_get_blob(handle_, "match_request", &request, &size);
    if (error == ESP_ERR_NVS_NOT_FOUND) {
        request = {};
        return true;
    }
    // Version 1 ended at pairing. Its alignment padding now contains hold.
    constexpr auto hold_offset = offsetof(dash14::MatchRequest, hold);
    constexpr auto alignment = alignof(dash14::MatchRequest);
    static_assert(sizeof(request) == (hold_offset + alignment - 1) / alignment * alignment);
    if (error == ESP_OK && size == sizeof(request) && request.version == 1) {
        request.version = 2;
        request.hold = dash14::MatchHold::None;
    }
    return error == ESP_OK && size == sizeof(request) && request.version == 2 && request.game_id &&
           request.hold <= dash14::MatchHold::Pairing &&
           (request.op == dash14::MatchOp::Claim || request.op == dash14::MatchOp::Event ||
            request.op == dash14::MatchOp::Release) &&
           request.path[0] == '/' && !request.path[sizeof(request.path) - 1] &&
           request.body[0] == '{' && !request.body[sizeof(request.body) - 1];
}

bool NvsStore::save_match(const dash14::MatchRequest &request)
{
    return nvs_set_blob(handle_, "match_request", &request, sizeof(request)) == ESP_OK &&
           nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::clear_match()
{
    const auto error = nvs_erase_key(handle_, "match_request");
    return (error == ESP_OK || error == ESP_ERR_NVS_NOT_FOUND) && nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::seeded(bool &done)
{
    uint8_t value = 0;
    auto err = nvs_get_u8(handle_, "seeded", &value);
    done = err == ESP_OK && value == 1;
    return done || err == ESP_ERR_NVS_NOT_FOUND;
}

bool NvsStore::mark_seeded()
{
    return nvs_set_u8(handle_, "seeded", 1) == ESP_OK && nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::fetch(Slot i, std::optional<Profile> &out, std::string *key)
{
    if (i >= saved_limit) return false;
    const char name[] = {slots[i], 0};
    Record r{};
    size_t size = sizeof(r);
    auto err = nvs_get_blob(handle_, name, &r, &size);
    out.reset();
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK || size != sizeof(r) || r.version != 1 ||
        r.security > 2 || r.flags > 3 || !r.name_size || r.name_size > sizeof(r.name) ||
        r.key_size > sizeof(r.key) || (r.security == 0) != (r.key_size == 0) ||
        memchr(r.name, 0, r.name_size) || memchr(r.key, 0, r.key_size)) return false;
    unsigned priority = 0;
    for (unsigned j = 0; j < 4; ++j) priority |= unsigned(r.priority[j]) << (8 * j);
    out = Profile{std::string(r.name, r.name_size), Security(r.security),
                  bool(r.flags & 1), priority, stored_automatic(Security(r.security), r.flags, r.key[0])};
    if (key) key->assign(r.key, r.key_size);
    return true;
}

bool NvsStore::read(Slot i, std::optional<Profile> &out)
{
    return fetch(i, out, nullptr);
}

bool NvsStore::read_key(Slot i, std::string &key)
{
    std::optional<Profile> p;
    return fetch(i, p, &key) && p.has_value();
}

bool NvsStore::write(Slot i, const Profile &p, std::string_view key)
{
    Record r{};
    if (i >= saved_limit || !valid_credentials(p, key) ||
        p.ssid.size() > sizeof(r.name) || key.size() > sizeof(r.key)) return false;
    r.version = 1;
    r.security = uint8_t(p.security);
    r.flags = p.hidden | (p.automatic << 1);
    for (unsigned j = 0; j < 4; ++j) r.priority[j] = p.priority >> (8 * j);
    r.name_size = p.ssid.size();
    r.key_size = key.size();
    memcpy(r.name, p.ssid.data(), r.name_size);
    if (!key.empty()) memcpy(r.key, key.data(), r.key_size);
    else if (p.security == Security::Open && p.automatic) r.key[0] = open_auto_approval;
    const char name[] = {slots[i], 0};
    return nvs_set_blob(handle_, name, &r, sizeof(r)) == ESP_OK && nvs_commit(handle_) == ESP_OK;
}

bool NvsStore::erase(Slot i)
{
    if (i >= saved_limit) return false;
    const char name[] = {slots[i], 0};
    return nvs_erase_key(handle_, name) == ESP_OK && nvs_commit(handle_) == ESP_OK;
}
}
