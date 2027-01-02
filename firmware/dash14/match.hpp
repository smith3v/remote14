#pragma once

#include <cstdint>

namespace remote14::dash14 {
enum class Phase { Planned, Playing, BetweenSets, Finished, Unknown };
enum class Controller { Telegram, Remote, None };
enum class Event : uint8_t { Add, Remove, Start, FinishSet, NextSet, FinishMatch, Swap };
enum class MatchOp : uint8_t { Refresh, Claim, Heartbeat, Event, Release, Retry, DiscardHeld };
enum class MatchStatus { Idle, Ready, NoPairing, NoNetwork, Retry, Denied, Conflict, Rejected, Storage };
enum class MatchHold : uint8_t { None, Conflict, Denied, Rejected, Pairing };

constexpr const char *event_name(Event event)
{
    switch (event) {
    case Event::Add: return "point_added";
    case Event::Remove: return "point_removed";
    case Event::Start: return "start_match";
    case Event::FinishSet: return "finish_set";
    case Event::NextSet: return "start_next_set";
    case Event::FinishMatch: return "finish_match";
    case Event::Swap: return "switch_sides";
    }
    return "";
}

struct Match {
    uint64_t id = 0, revision = 0;
    uint32_t home_score = 0, guest_score = 0;
    unsigned set = 0, home_sets = 0, guest_sets = 0;
    Phase phase = Phase::Unknown;
    Controller controller = Controller::None;
    bool home_left = true, controller_connected = false;
    bool can_remove_home = false, can_remove_guest = false;
    uint8_t actions = 0;
    char home[65]{}, guest[65]{}, session[81]{};

    bool allows(Event event, bool guest_team = false) const {
        return session[0] && (actions & (1u << unsigned(event))) &&
            (event != Event::Remove || (guest_team ? can_remove_guest : can_remove_home));
    }
};

struct MatchCommand {
    MatchOp op = MatchOp::Refresh;
    Event event = Event::Add;
    bool guest = false;
    int battery = -1;
};

// One encrypted NVS record. The original URL suffix and JSON survive a reboot.
struct MatchRequest {
    uint64_t game_id = 0;
    uint8_t version = 2;
    MatchOp op = MatchOp::Refresh;
    char path[48]{}, body[384]{};
    uint8_t pairing[32]{};
    MatchHold hold = MatchHold::None;
};

struct MatchResult {
    MatchStatus status = MatchStatus::Idle;
    bool pending = false, released = false;
    MatchHold hold = MatchHold::None;
    const char *pending_action = "";
    Match game{};
};
}
