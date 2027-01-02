#include "match_client.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iostream>
#include <string>

using namespace remote14::dash14;

namespace {
void require(bool condition, const char *message)
{
    if (condition) return;
    std::cerr << message << '\n';
    std::exit(1);
}

std::string game(int revision, int score, const char *session = "session-a")
{
    return "{\"id\":7,\"revision\":" + std::to_string(revision) +
           ",\"phase\":\"set_in_progress\",\"home\":\"Home\",\"guest\":\"Away\","
           "\"home_side\":\"right\",\"home_sets\":0,\"guest_sets\":0,\"set_number\":1,"
           "\"guest_score\":0,\"home_score\":" + std::to_string(score) +
           (session ? ",\"controller\":\"remote14\",\"session_id\":\"" + std::string(session) +
                          "\",\"allowed_actions\":[\"point_added\",\"point_removed\"],\"can_remove_home\":true}"
                    : ",\"controller\":\"telegram\",\"allowed_actions\":[]}");
}

class Fixture final : public MatchIo {
public:
    bool load(MatchRequest &request) override { request = stored; return true; }
    bool save(const MatchRequest &request) override {
        if (fail_save) return false;
        stored = request;
        return true;
    }
    bool clear() override { stored = {}; return true; }

    MatchStatus pairing(uint8_t (&binding)[32]) override {
        std::fill(std::begin(binding), std::end(binding), identity);
        return MatchStatus::Ready;
    }

    void random(uint8_t (&bytes)[16]) override {
        std::fill(std::begin(bytes), std::end(bytes), next_id++);
    }

    MatchHttpResponse request(const char *path, const char *body, char *response, size_t capacity) override {
        require(!replies.empty(), "Unexpected request");
        auto reply = std::move(replies.front());
        replies.pop_front();
        require(reply.path == path, "Unexpected route");
        if (reply.path == "/games/7/events") {
            require(body && stored.op == MatchOp::Event && stored.hold == MatchHold::None &&
                    std::strcmp(stored.body, body) == 0, "Sent an event without a matching durable record");
            if (!reply.expected_body.empty()) require(reply.expected_body == body, "Retry changed the event");
            last_event = body;
        }
        require(reply.json.size() < capacity, "Fixture body overflow");
        std::memcpy(response, reply.json.c_str(), reply.json.size() + 1);
        return {reply.json.size(), reply.status, true, false};
    }

    void refresh(int revision, int score, const char *session = "session-a") {
        replies.push_back({"/game", 200, "{\"game\":" + game(revision, score, session) + "}", {}});
    }
    void run(MatchResult &result, MatchOp op) { match_step(result, *this, {op}, true, true); }

    struct Exchange { std::string path; int status; std::string json, expected_body; };
    std::deque<Exchange> replies;
    MatchRequest stored{};
    std::string last_event;
    uint8_t identity = 1, next_id = 1;
    bool fail_save = false;
};

void retry_and_reconcile()
{
    Fixture f;
    MatchResult result;
    f.refresh(12, 4);
    f.run(result, MatchOp::Refresh);
    require(result.status == MatchStatus::Ready && !result.game.home_left && result.game.home_score == 4,
            "The confirmed snapshot did not drive the client");

    f.fail_save = true;
    f.run(result, MatchOp::Event);
    require(result.status == MatchStatus::Storage && f.stored.op == MatchOp::Refresh,
            "A storage failure must prevent sending");
    f.fail_save = false;
    f.refresh(12, 4);
    f.run(result, MatchOp::Refresh);

    f.replies.push_back({"/games/7/events", 0, {}, {}});
    f.run(result, MatchOp::Event);
    require(result.pending && result.game.home_score == 4 && f.stored.hold == MatchHold::None,
            "An unanswered event changed the confirmed score");
    const auto body = f.last_event;
    // The failed save consumed 0x01 locally. The first transmitted ID uses 0x02.
    std::string event_id;
    for (unsigned i = 0; i < 16; ++i) event_id += "02";
    require(body.find("\"expected_revision\":12") != std::string::npos &&
            body.find("\"team\":\"home\"") != std::string::npos &&
            body.find(event_id) != std::string::npos, "Wrong event payload");

    result = {};
    f.refresh(13, 5);
    f.run(result, MatchOp::Refresh);
    f.replies.push_back({"/games/7/heartbeat", 200, "{\"game\":" + game(13, 5) + "}", {}});
    f.run(result, MatchOp::Heartbeat);
    require(result.pending && f.stored.body == body, "Heartbeat replaced the restored request");

    f.refresh(13, 5);
    f.replies.push_back({"/games/7/events", 200, "{\"event_id\":\"" + event_id +
                          "\",\"revision\":13,\"game\":" + game(13, 5) + "}", body});
    f.refresh(13, 5);
    f.run(result, MatchOp::Retry);
    require(!result.pending && result.game.home_score == 5 && f.stored.op == MatchOp::Refresh &&
            f.replies.empty(), "A matching receipt did not retire the saved request");
}

void rejected_and_lost_control()
{
    Fixture f;
    MatchResult result;
    f.refresh(12, 4);
    f.run(result, MatchOp::Refresh);
    f.replies.push_back({"/games/7/events", 422, "{\"error\":\"illegal_action\"}", {}});
    f.refresh(12, 4);
    f.run(result, MatchOp::Event);
    require(result.pending && f.stored.hold == MatchHold::Rejected, "HTTP 422 erased the saved input");

    result = {};
    f.refresh(12, 4);
    f.run(result, MatchOp::Refresh);
    f.run(result, MatchOp::Retry);
    require(result.hold == MatchHold::Rejected, "Restart unpaused a rejected input");
    f.replies.push_back({"/games/7/heartbeat", 200, "{\"game\":" + game(12, 4) + "}", {}});
    f.run(result, MatchOp::Heartbeat);
    require(result.pending && f.stored.hold == MatchHold::Rejected && f.replies.empty(),
            "Heartbeat changed the durable pause");
    match_step(result, f, {MatchOp::DiscardHeld}, true, false);
    require(!result.pending && f.stored.op == MatchOp::Refresh, "Confirmed offline clear failed");

    f.refresh(12, 4);
    f.run(result, MatchOp::Refresh);
    f.replies.push_back({"/games/7/events", 0, {}, {}});
    f.run(result, MatchOp::Event);
    result = {};
    f.refresh(12, 4, nullptr);
    f.run(result, MatchOp::Retry);
    require(result.pending && f.stored.hold == MatchHold::Conflict && f.replies.empty(),
            "A previous session posted an event after handover");
}
}

int main()
{
    retry_and_reconcile();
    rejected_and_lost_control();
}
