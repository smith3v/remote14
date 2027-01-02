#include "dash14_match.hpp"
#include "dash14_http.hpp"
#include "nvs_store.hpp"

#include "cJSON.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

namespace remote14::dash14 {
namespace {
const cJSON *field(const cJSON *object, const char *name)
{
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

std::string_view string(const cJSON *value)
{
    return cJSON_IsString(value) ? value->valuestring : "";
}

template <typename Number>
bool number(const cJSON *value, Number &out, uint64_t limit)
{
    if (!cJSON_IsNumber(value) || value->valuedouble < 0 ||
        value->valuedouble > double(limit)) return false;
    const auto n = static_cast<Number>(value->valuedouble);
    if (double(n) != value->valuedouble) return false;
    out = n;
    return true;
}

bool identifier(std::string_view value)
{
    return !value.empty() && value.size() <= 80 && value.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") == std::string_view::npos;
}

template <std::size_t N>
void copy_name(char (&out)[N], std::string_view name)
{
    auto size = name.size() < N ? name.size() : N - 1;
    while (size < name.size() && (static_cast<unsigned char>(name[size]) & 0xc0) == 0x80) --size;
    memcpy(out, name.data(), size);
}

bool read_game(const cJSON *game, Match &out)
{
    if (cJSON_IsNull(game)) return true;
    if (!cJSON_IsObject(game)) return false;
    constexpr uint64_t exact_json_integer = (uint64_t{1} << 53) - 1;
    if (!number(field(game, "id"), out.id, exact_json_integer) || !out.id ||
        !number(field(game, "revision"), out.revision, exact_json_integer) ||
        !number(field(game, "set_number"), out.set, UINT32_MAX) ||
        !number(field(game, "home_score"), out.home_score, UINT32_MAX) ||
        !number(field(game, "guest_score"), out.guest_score, UINT32_MAX) ||
        !number(field(game, "home_sets"), out.home_sets, UINT32_MAX) ||
        !number(field(game, "guest_sets"), out.guest_sets, UINT32_MAX)) return false;
    const auto phase = string(field(game, "phase"));
    if (phase == "planned") out.phase = Phase::Planned;
    else if (phase == "set_in_progress") out.phase = Phase::Playing;
    else if (phase == "between_sets") out.phase = Phase::BetweenSets;
    else if (phase == "finished") out.phase = Phase::Finished;
    const auto controller = string(field(game, "controller"));
    if (controller == "telegram") out.controller = Controller::Telegram;
    else if (controller == "remote14") out.controller = Controller::Remote;
    else if (controller != "none") return false;
    out.controller_connected = cJSON_IsTrue(field(game, "connected"));
    const auto side = string(field(game, "home_side"));
    if (side != "left" && side != "right") return false;
    out.home_left = side == "left";
    const auto home = field(game, "home"), guest = field(game, "guest");
    if (!cJSON_IsString(home) || !cJSON_IsString(guest)) return false;
    copy_name(out.home, string(home));
    copy_name(out.guest, string(guest));
    const auto *session = field(game, "session_id");
    if (session) {
        const auto id = string(session);
        if (!identifier(id) || out.controller != Controller::Remote) return false;
        memcpy(out.session, id.data(), id.size());
    }
    const auto *actions = field(game, "allowed_actions");
    if (!cJSON_IsArray(actions)) return false;
    for (const auto *action = actions->child; action; action = action->next) {
        if (!cJSON_IsString(action)) return false;
        for (auto event : {Event::Add, Event::Remove, Event::Start, Event::FinishSet,
                           Event::NextSet, Event::FinishMatch, Event::Swap}) {
            if (string(action) == event_name(event)) out.actions |= uint8_t(1u << unsigned(event));
        }
    }
    out.can_remove_home = cJSON_IsTrue(field(game, "can_remove_home"));
    out.can_remove_guest = cJSON_IsTrue(field(game, "can_remove_guest"));
    return true;
}

using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;

Json parse(const char *data, size_t size)
{
    if (memchr(data, '\0', size) || std::string_view(data, size).find("\\u0000") != std::string_view::npos)
        return Json(nullptr, cJSON_Delete);
    return Json(cJSON_ParseWithLengthOpts(data, size + 1, nullptr, true), cJSON_Delete);
}

struct Reply {
    MatchStatus status = MatchStatus::Retry;
    Match game{};
};

struct Credentials {
    Credential token{};
    char authorization[72] = "Bearer ";
    ~Credentials() {
        mbedtls_platform_zeroize(token.data(), token.size());
        mbedtls_platform_zeroize(authorization, sizeof(authorization));
    }
};

bool same_session(const MatchRequest &request, const Match &game)
{
    auto json = parse(request.body, strlen(request.body));
    const auto session = string(field(json.get(), "session_id"));
    return request.game_id == game.id && !session.empty() && session == game.session;
}

Reply send(const char *origin, const char *authorization, const MatchRequest &request)
{
    constexpr size_t capacity = 4097;
    std::unique_ptr<char[]> buffer(new (std::nothrow) char[capacity]);
    if (!buffer) return {};
    const auto url = std::string(origin) + "/api/v1/control" + request.path;
    const auto response = request_https_into(url.c_str(), request.body[0] ? request.body : nullptr,
                                             authorization, buffer.get(), capacity);
    if (!response.json || response.overflow || !response.size) return {};
    auto json = parse(buffer.get(), response.size);
    if (!cJSON_IsObject(json.get())) return {};
    const auto error = string(field(json.get(), "error"));
    if (response.status == 401 && error == "invalid_credentials") return {MatchStatus::NoPairing};
    if (response.status == 403 && error == "forbidden") return {MatchStatus::Denied};
    if (response.status == 409 && error == "control_conflict") return {MatchStatus::Conflict};
    if ((response.status == 422 && error == "illegal_action") ||
        (response.status == 400 && error == "invalid_request")) return {MatchStatus::Rejected};
    Reply reply;
    if (response.status != 200 || !read_game(field(json.get(), "game"), reply.game)) return {};
    if (request.op != MatchOp::Refresh && reply.game.id != request.game_id) return {};
    if (request.op == MatchOp::Claim && !reply.game.session[0]) return {};
    if (request.op == MatchOp::Heartbeat && !same_session(request, reply.game)) return {};
    if (request.op == MatchOp::Release && reply.game.session[0]) return {};
    if (request.op == MatchOp::Event) {
        if (reply.game.phase != Phase::Finished && !same_session(request, reply.game)) return {};
        auto body = parse(request.body, strlen(request.body));
        uint64_t revision = 0, expected = 0;
        if (!number(field(body.get(), "expected_revision"), expected, (uint64_t{1} << 53) - 1) ||
            !number(field(json.get(), "revision"), revision, (uint64_t{1} << 53) - 1) ||
            revision != expected + 1 || revision != reply.game.revision ||
            string(field(body.get(), "event_id")) != string(field(json.get(), "event_id"))) return {};
    }
    reply.status = MatchStatus::Ready;
    return reply;
}

void new_id(char (&id)[33])
{
    unsigned char random[16];
    esp_fill_random(random, sizeof(random));
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < sizeof(random); ++i) {
        id[2 * i] = hex[random[i] >> 4];
        id[2 * i + 1] = hex[random[i] & 15];
    }
    id[32] = 0;
}

MatchRequest refresh_request()
{
    MatchRequest request;
    memcpy(request.path, "/game", sizeof("/game"));
    return request;
}

bool build(MatchRequest &request, const Match &game, MatchCommand command)
{
    request.op = command.op;
    request.game_id = game.id;
    if (!game.id) return false;
    const char *route = nullptr;
    char id[33];
    switch (command.op) {
    case MatchOp::Claim:
        if (game.controller != Controller::Telegram) return false;
        route = "claim";
        new_id(id);
        snprintf(request.body, sizeof(request.body), "{\"claim_id\":\"%s\"}", id);
        break;
    case MatchOp::Heartbeat:
    case MatchOp::Release:
        if (!game.session[0]) return false;
        route = command.op == MatchOp::Heartbeat ? "heartbeat" : "release";
        if (command.op == MatchOp::Heartbeat && command.battery >= 0 && command.battery <= 100)
            snprintf(request.body, sizeof(request.body), "{\"session_id\":\"%s\",\"battery\":%d}",
                     game.session, command.battery);
        else snprintf(request.body, sizeof(request.body), "{\"session_id\":\"%s\"}", game.session);
        break;
    case MatchOp::Event: {
        if (!game.allows(command.event, command.guest)) return false;
        route = "events";
        new_id(id);
        const char *team = "";
        if (command.event == Event::Add || command.event == Event::Remove)
            team = command.guest ? ",\"team\":\"guest\"" : ",\"team\":\"home\"";
        snprintf(request.body, sizeof(request.body),
                 "{\"session_id\":\"%s\",\"event_id\":\"%s\",\"expected_revision\":%" PRIu64
                 ",\"set_number\":%u,\"type\":\"%s\",\"source\":\"remote14\"%s}",
                 game.session, id, game.revision, game.set, event_name(command.event), team);
        break;
    }
    default: return false;
    }
    snprintf(request.path, sizeof(request.path), "/games/%" PRIu64 "/%s", game.id, route);
    return true;
}

const char *describe(const MatchRequest &request)
{
    if (request.op == MatchOp::Claim) return "Take control";
    if (request.op == MatchOp::Release) return "Release control";
    if (request.op != MatchOp::Event) return "";
    const auto body = parse(request.body, strlen(request.body));
    const auto type = string(field(body.get(), "type"));
    const bool guest = string(field(body.get(), "team")) == "guest";
    if (type == event_name(Event::Add)) return guest ? "Away +1" : "Home +1";
    if (type == event_name(Event::Remove)) return guest ? "Away -1" : "Home -1";
    if (type == event_name(Event::Start)) return "Start match";
    if (type == event_name(Event::FinishSet)) return "Finish set";
    if (type == event_name(Event::NextSet)) return "Start next set";
    if (type == event_name(Event::FinishMatch)) return "Finish match";
    if (type == event_name(Event::Swap)) return "Switch sides";
    return "Match action";
}

MatchHold hold_for(MatchStatus status)
{
    switch (status) {
    case MatchStatus::Conflict: return MatchHold::Conflict;
    case MatchStatus::Denied: return MatchHold::Denied;
    case MatchStatus::Rejected: return MatchHold::Rejected;
    case MatchStatus::NoPairing: return MatchHold::Pairing;
    default: return MatchHold::None;
    }
}

void apply(MatchResult &result, const Reply &reply)
{
    result.status = reply.status;
    if (reply.status != MatchStatus::Ready) return;
    if (reply.game.id && reply.game.id == result.game.id && reply.game.revision < result.game.revision) {
        result.status = MatchStatus::Conflict;
        return;
    }
    result.game = reply.game;
}
}

void match_step(MatchResult &result, wifi::NvsStore &store, MatchCommand command,
                bool storage, bool connected)
{
    result.released = false;
    MatchRequest request;
    if (!storage || !store.load_match(request)) {
        result.status = MatchStatus::Storage;
        return;
    }
    if (request.op != MatchOp::Refresh && request.hold == MatchHold::None && result.pending)
        request.hold = result.hold; // Keep a pause in RAM if the NVS update failed.
    auto publish_request = [&] {
        result.pending = request.op != MatchOp::Refresh;
        result.hold = request.hold;
        result.pending_action = describe(request);
    };
    auto pause = [&](MatchHold hold) {
        request.hold = hold;
        result.hold = hold;
        return store.save_match(request);
    };
    auto clear = [&] {
        if (!store.clear_match()) {
            result.status = MatchStatus::Storage;
            return false;
        }
        request = {};
        publish_request();
        return true;
    };
    publish_request();
    if (command.op == MatchOp::DiscardHeld) {
        if (result.hold == MatchHold::None || !clear()) return;
        command.op = MatchOp::Refresh;
    }
    if (result.hold != MatchHold::None && command.op != MatchOp::Refresh) {
        result.status = MatchStatus::Conflict;
        return;
    }
    PairSettings paired;
    Credentials credentials;
    if (!store.paired_settings(paired, &credentials.token)) {
        result.status = MatchStatus::NoPairing;
        if (result.pending && result.hold == MatchHold::None && !pause(MatchHold::Pairing))
            result.status = MatchStatus::Storage;
        return;
    }
    if (!connected) {
        result.status = MatchStatus::NoNetwork;
        return;
    }
    memcpy(credentials.authorization + 7, credentials.token.data(), credentials.token.size());
    auto call = [&](const MatchRequest &outgoing) {
        return send(paired.origin, credentials.authorization, outgoing);
    };
    auto refresh = [&] {
        apply(result, call(refresh_request()));
        if (!result.pending || result.hold != MatchHold::None) return;
        auto hold = hold_for(result.status);
        if (result.status == MatchStatus::Ready && request.op == MatchOp::Event &&
            !same_session(request, result.game)) hold = MatchHold::Conflict;
        if (hold != MatchHold::None && !pause(hold)) result.status = MatchStatus::Storage;
    };
    if (command.op == MatchOp::Refresh) {
        refresh();
        return;
    }
    if (command.op == MatchOp::Heartbeat) {
        if (build(request, result.game, command)) {
            auto reply = call(request);
            if (reply.status == MatchStatus::Conflict || reply.status == MatchStatus::Denied)
                reply = call(refresh_request());
            apply(result, reply);
        }
        return;
    }

    uint8_t binding[32];
    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    const bool bound = mbedtls_sha256_starts(&hash, 0) == 0 &&
                       mbedtls_sha256_update(&hash, reinterpret_cast<const unsigned char *>(paired.origin),
                                             strlen(paired.origin)) == 0 &&
                       mbedtls_sha256_update(&hash, reinterpret_cast<const unsigned char *>(credentials.token.data()),
                                             credentials.token.size()) == 0 &&
                       mbedtls_sha256_finish(&hash, binding) == 0;
    mbedtls_sha256_free(&hash);
    if (!bound) {
        result.status = MatchStatus::Storage;
        return;
    }
    const bool retry = command.op == MatchOp::Retry;
    if (result.pending) {
        if (!retry) {
            result.status = MatchStatus::Conflict;
            return;
        }
        if (memcmp(binding, request.pairing, sizeof(binding)) != 0) {
            result.status = pause(MatchHold::Pairing) ? MatchStatus::NoPairing : MatchStatus::Storage;
            return;
        }
        if (request.op == MatchOp::Event) {
            refresh();
            if (result.status != MatchStatus::Ready || result.hold != MatchHold::None) return;
        }
    } else {
        if (retry || result.status != MatchStatus::Ready || !build(request, result.game, command)) {
            result.status = MatchStatus::Rejected;
            return;
        }
        memcpy(request.pairing, binding, sizeof(binding));
        if (!store.save_match(request)) {
            result.status = MatchStatus::Storage;
            return;
        }
        publish_request();
    }

    const auto operation = request.op;
    auto reply = call(request);
    if (request.op == MatchOp::Release && reply.status == MatchStatus::Conflict) {
        auto current = call(refresh_request());
        if (current.status == MatchStatus::Ready && !same_session(request, current.game)) reply = current;
    }
    const bool rejected_claim = operation == MatchOp::Claim &&
        (reply.status == MatchStatus::Conflict || reply.status == MatchStatus::Rejected);
    if (reply.status != MatchStatus::Ready && !rejected_claim) {
        result.status = reply.status;
        const auto hold = hold_for(reply.status);
        if (hold != MatchHold::None) {
            if (!pause(hold)) {
                result.status = MatchStatus::Storage;
                return;
            }
            if (operation == MatchOp::Event && hold != MatchHold::Pairing) refresh();
        }
        return;
    }
    if (!clear()) return;
    result.released = operation == MatchOp::Release && reply.status == MatchStatus::Ready;
    if (reply.status == MatchStatus::Ready) apply(result, reply);
    if (rejected_claim || (retry && operation != MatchOp::Release)) {
        const bool finished = !rejected_claim && result.game.phase == Phase::Finished;
        auto current = call(refresh_request());
        if (finished && current.status == MatchStatus::Ready && !current.game.id) return;
        apply(result, current);
        if (rejected_claim && result.status == MatchStatus::Ready) result.status = reply.status;
    }
}
}
