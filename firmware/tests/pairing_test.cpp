#include "pairing.hpp"

#include <algorithm>
#include <cstdio>

using namespace remote14::dash14;

#define CHECK(test) do { if (!(test)) { std::printf("Pairing check failed at line %d\n", __LINE__); return 1; } } while (0)

namespace {
struct Transport final : PairTransport {
    int begin_status = 200, redeem_status = 409;
    unsigned began = 0, redeemed = 0;
    bool valid = true, malformed_token = false;
    std::string last_origin;
    int begin(std::string_view origin, std::string_view name, PairCode &code,
              Credential &secret) override
    {
        ++began;
        last_origin = origin;
        valid &= name == "court_1";
        code.fill('1');
        secret.fill('a');
        return begin_status;
    }
    int redeem(std::string_view origin, std::string_view code, std::string_view secret,
               Credential &token) override
    {
        ++redeemed;
        valid &= origin == last_origin && code == "1111111111" &&
                 secret.size() == 64 && secret.find_first_not_of('a') == std::string_view::npos;
        token.fill(malformed_token ? 'Z' : 'b');
        return redeem_status;
    }
};

struct Store final : PairStore {
    bool writable = true, valid = true;
    unsigned writes = 0;
    std::string origin;
    bool save(std::string_view target, std::string_view name, std::string_view token) override
    {
        ++writes;
        valid &= name == "court_1" && token.size() == 64 &&
                 token.find_first_not_of('b') == std::string_view::npos;
        if (!writable) return false;
        origin = target;
        return true;
    }
};
}

int main()
{
    using S = PairStatus;
    constexpr auto origin = "https://dash14.test";
    constexpr auto alternate = "https://dash14-other.test:8443";
    Pairing pairing;
    Transport transport;
    Store store;
    CHECK(pairing.complete(transport, store, 0) == S::Idle);
    for (auto invalid : {"http://dash14.test", "https://user@dash14.test", "https://dash14.test/",
                         "https://dash14.test?x", "https://dash14.test:0", "https://dash14.test:65536",
                         "https://dash14..test", "https://dash14.test\\other.test"})
        CHECK(pairing.start(transport, invalid, "court_1", 0) == S::InvalidSettings);
    CHECK(pairing.start(transport, origin, "court 1", 0) == S::InvalidSettings);
    CHECK(transport.began == 0);

    CHECK(pairing.start(transport, origin, "court_1", 100) == S::AwaitingApproval);
    CHECK(pairing.code(100) == "1111111111");
    CHECK(pairing.complete(transport, store, 110) == S::AwaitingApproval);
    CHECK(store.writes == 0);
    transport.redeem_status = 429;
    CHECK(pairing.complete(transport, store, 120) == S::RateLimited);
    transport.redeem_status = 503;
    CHECK(pairing.complete(transport, store, 130) == S::Retry);
    CHECK(pairing.code(300100).empty());
    CHECK(pairing.complete(transport, store, 300100) == S::Expired && transport.redeemed == 3);

    CHECK(pairing.start(transport, origin, "court_1", 0xfffffff0) == S::AwaitingApproval);
    transport.redeem_status = 401;
    CHECK(pairing.complete(transport, store, 1000) == S::Rejected);
    CHECK(pairing.complete(transport, store, 1001) == S::Idle);
    CHECK(store.writes == 0);

    CHECK(pairing.start(transport, alternate, "court_1", 1002) == S::AwaitingApproval);
    transport.redeem_status = 200;
    store.writable = false;
    CHECK(pairing.complete(transport, store, 1003) == S::StorageFailed);
    CHECK(pairing.code(1003).empty());
    const unsigned calls = transport.redeemed;
    store.writable = true;
    CHECK(pairing.complete(transport, store, 1004) == S::Paired);
    CHECK(transport.valid && store.valid && store.origin == alternate && store.writes == 2);
    CHECK(transport.redeemed == calls);

    CHECK(pairing.start(transport, origin, "court_1", 1005) == S::AwaitingApproval);
    transport.malformed_token = true;
    CHECK(pairing.complete(transport, store, 1006) == S::InvalidResponse && store.writes == 2);
    CHECK(pairing.start(transport, origin, "court_1", 1007) == S::AwaitingApproval);
    pairing.cancel();
    CHECK(pairing.code(1007).empty() && pairing.complete(transport, store, 1008) == S::Idle);
}
