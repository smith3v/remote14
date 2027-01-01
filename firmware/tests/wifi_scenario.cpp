#include "auto_join.hpp"
#include "service_probe.hpp"
#include "station.hpp"
#include "profile_record.hpp"
#include <cstdio>

using namespace remote14::wifi;

namespace {
struct FakeStore : Store {
    std::array<std::optional<Profile>, saved_limit> records{};
    std::array<std::string, saved_limit> keys{};
    bool fail = false;
    unsigned writes = 0, fail_at = 0;
    bool read(Slot i, std::optional<Profile> &out) override
    {
        if (fail || i >= saved_limit) return false;
        out = records[i];
        return true;
    }
    bool write(Slot i, const Profile &p, std::string_view key) override
    {
        if (fail || i >= saved_limit) return false;
        if (++writes == fail_at) return false;
        records[i] = p;
        keys[i] = key;
        return true;
    }
    bool erase(Slot i) override
    {
        if (fail || i >= saved_limit) return false;
        records[i].reset();
        keys[i].clear();
        return true;
    }
    bool read_key(Slot i, std::string &out) override
    {
        if (fail || i >= saved_limit || !records[i]) return false;
        out = keys[i];
        return true;
    }
};
}

#define CHECK(test) do { if (!(test)) { std::printf("Wi-Fi check failed at line %d\n", __LINE__); return false; } } while (0)

static bool station_scenario()
{
    unsigned bits = 0;
    auto deliver = [&](station::Update update) {
        bits = (bits & ~update.clear) | update.set;
    };

    // The old lease timer fires while the next connection waits for DHCP.
    deliver(station::lost_ip);
    CHECK(!(bits & station::wake));
    deliver(station::got_ip);
    CHECK(station::connected(bits, "Court"));
    deliver(station::lost_ip);
    CHECK(!station::connected(bits, "Court"));
    deliver(station::got_ip);
    CHECK(station::connected(bits, "Court"));

    // A real disconnect must still end a pending wait.
    deliver(station::link_down);
    CHECK((bits & station::wake) == station::disconnected);
    CHECK(!station::connected(bits, "Court"));

    // The wait timed out before the worker received the address.
    bits = 0;
    deliver(station::got_ip);
    CHECK(bits & station::addressed);
    CHECK(!station::connected(bits, ""));
    return true;
}

static bool auto_join_scenario(FakeStore &store)
{
    using S = Security;
    Profiles profiles(store);
    CHECK(profiles.load());
    AutoJoin session;
    CHECK(session.needs_scan());
    session.begin_scan();
    // The strongest APs need not include the preferred saved network.
    for (unsigned i = 0; i < 20; ++i) session.observe(profiles, {"Other", S::Open, -20});
    session.observe(profiles, {"Guest", S::Open, -20}); // manual only
    session.observe(profiles, {"Phone", S::Wpa3, -45});
    session.observe(profiles, {"Venue", S::Wpa2, -80});
    CHECK(session.next(profiles, 0) == 0);
    session.addressed();
    CHECK(session.linked() == 0 && !session.next(profiles, 30001));
    CHECK(profiles.edit(1, 1, false));
    session.profiles_changed(profiles);
    CHECK(session.linked() == 0);
    session.failed();
    CHECK(!session.needs_scan() && session.next(profiles, 31000) == 0);
    session.failed();
    CHECK(!session.needs_scan() && session.next(profiles, 32000) == 0);
    session.failed();
    CHECK(session.needs_scan());
    session.begin_scan();
    // The hotspot starts during the retries and advertises WPA2/WPA3.
    session.observe(profiles, {"Phone", S::Wpa2, -45}, true);
    session.observe(profiles, {"Venue", S::Wpa2, -25});
    CHECK(!session.needs_scan() && session.next(profiles, 33000) == 1);
    CHECK(profiles.get(1)->security == S::Wpa3);
    session.addressed();
    session.observe(profiles, {"Venue", S::Wpa2, -30});
    CHECK(!session.next(profiles, 90000)); // no preemption
    session.reset();
    CHECK(profiles.put({"Phone", S::Wpa3, false, 5}, "synthetic", false) == Result::Ok);
    session.begin_scan();
    session.observe(profiles, {"Phone", S::Wpa2, -20}); // WPA2 alone cannot satisfy WPA3
    session.observe(profiles, {"Venue", S::Open, -25});
    session.observe(profiles, {"Guest", S::Open, -20});
    CHECK(!session.next(profiles, 100000));
    session.observe(profiles, {"Venue", S::Wpa2, -45});
    CHECK(!session.next(profiles, 129999));
    CHECK(session.next(profiles, 130000) == 0);
    session.failed(true);
    CHECK(!session.linked() && !session.next(profiles, 131000));
    session.reset();
    CHECK(profiles.put({"Hidden", S::Wpa2, true, 1}, "synthetic", false) == Result::Ok);
    CHECK(session.next(profiles, 0) == 3);
    session.reset();
    CHECK(profiles.forget(3));
    session.begin_scan();
    session.observe(profiles, {"Venue", S::Wpa2, -48});
    session.observe(profiles, {"Phone", S::Wpa3, -44});
    CHECK(session.next(profiles, 0) == 0);
    session.report(classify_probe(511, false, ""));
    CHECK(session.next(profiles, 1000) == 1);
    session.addressed();
    CHECK(session.linked() == 1 && !session.next(profiles, 60000));
    return true;
}

static bool order_scenario(FakeStore &store)
{
    using S = Security;
    Profiles p(store);
    CHECK(p.load());
    CHECK(!stored_automatic(S::Open, 3, 0)); // Legacy profile
    CHECK(!stored_automatic(S::Open, 1, open_auto_approval));
    CHECK(stored_automatic(S::Open, 2, open_auto_approval));
    CHECK(stored_automatic(S::Wpa2, 2, 'x'));
    CHECK(p.append({"Public", S::Open}, "", false) == Result::ApprovalRequired);
    CHECK(p.append({"Public", S::Open}, "", true) == Result::Ok);
    const Signal open{"Public", S::Open, -40};
    CHECK(p.load() && p.order().automatic == 0 && !p.next(&open, 1, 0));
    CHECK(p.edit(0, 1, false) && p.load() && p.next(&open, 1, 0) == 0);
    CHECK(p.edit(0, 0, false) && p.load() && !p.next(&open, 1, 0));
    CHECK(p.forget(0));
    for (Slot i = 0; i < saved_limit; ++i)
        CHECK(p.put({std::to_string(i), S::Wpa2, true, i == 2 ? 2u : 1u, i != 1},
                    "synthetic" + std::to_string(i), false) == Result::Ok);
    // Existing ties keep their original slot order. No migration on read.
    auto list = p.order();
    CHECK(list.count == 16 && list.automatic == 15 && list.slots[0] == 2 &&
          list.slots[1] == 0 && list.slots[15] == 1 && list.position(1) == 0);
    CHECK(!p.edit(0, 16, true) && !p.edit(temporary, 1, true));
    // Interrupt a move between tied keys and reload the partially spaced list.
    store.fail_at = store.writes + 4;
    CHECK(!p.edit(15, 3, true) && p.load() && p.order().slots == list.slots);
    CHECK(p.edit(15, 3, true) && p.load() && p.order().position(15) == 3);
    CHECK(p.edit(15, 1, true) && p.load() && p.next(nullptr, 0, 0) == 15);
    CHECK(p.edit(15, 0, false) && p.load() && !p.get(15)->automatic && !p.get(15)->hidden);
    CHECK(p.next(nullptr, 0, 0) == 2 && p.order().position(0) == 2);
    CHECK(p.edit(1, 15, true) && p.order().position(1) == 15);
    CHECK(p.edit(2, 15, true) && p.order().position(2) == 15);
    CHECK(p.forget(0) && p.append({"New", S::Wpa2, true}, "new-password", false) == Result::Ok);
    CHECK(p.load() && p.order().position(0) == 15 && store.keys[0] == "new-password");
    for (Slot i = 1; i < saved_limit; ++i)
        CHECK(store.keys[i] == "synthetic" + std::to_string(i));
    for (Slot i = 0; i < saved_limit; ++i) CHECK(p.forget(i));
    store.writes = store.fail_at = 0;
    return true;
}

bool wifi_scenario()
{
    CHECK(station_scenario());
    CHECK(classify_probe(401, true, "{\"error\":\"invalid_credentials\"}\n") == Outcome::Healthy);
    CHECK(classify_probe(401, true, "{}") == Outcome::Unauthorized);
    CHECK(classify_probe(403, true, "{}") == Outcome::Unauthorized);
    CHECK(classify_probe(302, false, "") == Outcome::Outage);
    CHECK(classify_probe(511, false, "") == Outcome::Outage);
    CHECK(classify_probe(200, false, "<html>") == Outcome::Outage);
    CHECK(classify_probe(200, true, "{}") == Outcome::Outage);
    CHECK(classify_probe(503, false, "") == Outcome::Outage);
    using S = Security;
    using R = Result;
    static FakeStore store;
    CHECK(order_scenario(store));
    constexpr auto key = "synthetic";
    const Profile venue{"Venue", S::Wpa2, false, 10};
    const Profile phone{"Phone", S::Wpa3, false, 5};
    const Profile guest{"Guest", S::Open, false, 20, false};
    const Signal scan[] = {{"Venue", S::Open, -20}, {"Phone", S::Wpa3, -60},
                           {"Guest", S::Open, -30}, {"Venue", S::Wpa2, -80},
                           {"Venue", S::Wpa2, -70}};
    {
        Profiles p(store);
        CHECK(p.load() && !p.next(scan, 5, 0));
        CHECK(p.put(venue, key, false) == R::Ok);
        CHECK(p.put(phone, key, false) == R::Ok);
        CHECK(p.put(guest, "", false) == R::ApprovalRequired);
        CHECK(p.put(guest, "", false, true) == R::Ok);
        CHECK(p.connect(2, [](const Profile &v, std::string_view k) {
            return v.ssid == "Guest" && k.empty();
        }));
        CHECK(p.put({"Venue", S::Open}, "", true, true) == R::Downgrade);
        CHECK(p.put({"Phone", S::Wpa2}, key, false) == R::Downgrade);
        CHECK(p.put({"", S::Wpa2}, key, false) == R::Invalid);
        CHECK(p.put(venue, "", false) == R::Invalid);
        CHECK(p.put(venue, "x", false) == R::Invalid);
        CHECK(p.put(venue, "1234567", true) == R::Invalid);
        CHECK(p.put(venue, std::string(64, 'z'), false) == R::Invalid);
        CHECK(store.keys[0] == key && !p.get(temporary));
        CHECK(valid_credentials(venue, "12345678"));
        CHECK(valid_credentials(venue, std::string(63, 'z')));
        CHECK(valid_credentials(venue, std::string(64, 'A')));
        // Unknown mode codes must never replace a readable record, even if
        // narrowing the code to a byte would produce a known mode.
        for (int code : {3, 256, 257}) {
            const Profile invalid{"Phone", static_cast<S>(code)};
            CHECK(p.put(invalid, key, false) == R::Invalid);
            CHECK(p.put(invalid, key, true) == R::Invalid);
        }
        CHECK(store.writes == 3 && !p.get(temporary));
        CHECK(p.load() && p.get(1) && p.get(1)->security == S::Wpa3);
        CHECK(!p.signal(0, scan, 3) && p.next(scan, 3, 0) == 1);
        CHECK(p.signal(0, scan, 5) == -70 && p.next(scan, 5, 0) == 0);
        CHECK(p.next(scan, 5, 1) == 1 && !p.next(scan, 5, 3));
        Failover link;
        auto first = link.poll(p, scan, 5, 0);
        CHECK(first && first->slot == 0);
        link.report(*first, Outcome::Portal);
        auto hotspot = link.poll(p, scan, 3, 10);
        CHECK(link.last() == Outcome::Portal && hotspot && hotspot->slot == 1);
        // A delayed duplicate from the venue must not consume the phone's reply.
        link.report(*first, Outcome::Portal);
        link.report(*hotspot, Outcome::Healthy);
        CHECK(link.last() == Outcome::Healthy && !link.poll(p, scan, 5, 100));
        link.report(*hotspot, Outcome::LinkLost);
        for (unsigned i = 0; i < 2; ++i) {
            auto retry = link.poll(p, scan, 5, 101 + i);
            CHECK(retry && retry->slot == 1);
            link.report(*hotspot, Outcome::Unauthorized);
            CHECK(link.last() == Outcome::LinkLost);
            link.report(*retry, Outcome::LinkLost);
        }
        auto venue_retry = link.poll(p, scan, 5, 110);
        CHECK(venue_retry && venue_retry->slot == 0);
        link.report(*venue_retry, Outcome::InvalidKey);
        CHECK(!link.poll(p, scan, 5, 120));
        CHECK(!link.poll(p, scan, 5, 30119));
        CHECK(!link.poll(p, nullptr, 0, 30120));
        auto resumed = link.poll(p, scan, 5, 60120);
        CHECK(resumed && resumed->slot == 0);
        link.report(*resumed, Outcome::Unauthorized);
        CHECK(!link.poll(p, scan, 5, 100000));
        link.reset();
        auto fresh = link.poll(p, scan, 5, 100001);
        CHECK(fresh && fresh->slot == 0);
        link.report(*first, Outcome::Healthy);
        CHECK(!link.last());
        link.report(*fresh, Outcome::CertificateError);
        CHECK(link.last() == Outcome::CertificateError && !link.poll(p, scan, 5, 100002));
        CHECK(p.put(venue, "temporary", true) == R::Ok);
        CHECK(p.next(scan, 5, 0) == temporary && store.keys[0] == key);
        CHECK(p.forget(temporary) && p.next(scan, 5, 0) == 0);
        CHECK(p.put({"Borrowed", S::Wpa2, true}, "temporary", true) == R::Ok);
        CHECK(p.next(nullptr, 0, 0) == temporary && store.writes == 3);
        CHECK(p.connect(temporary, [](const Profile &v, std::string_view k) {
            return v.ssid == "Borrowed" && k == "temporary";
        }));
    }
    CHECK(auto_join_scenario(store));
    Profiles reboot(store);
    store.fail = true;
    CHECK(!reboot.load() && !reboot.get(0));
    store.fail = false;
    CHECK(reboot.load() && !reboot.get(temporary) && !reboot.get(3));
    for (unsigned i = 3; i < saved_limit; ++i)
        CHECK(reboot.put({std::to_string(i), S::Wpa2}, key, false) == R::Ok);
    CHECK(reboot.put({"Extra", S::Wpa2}, key, false) == R::Full);
    store.fail = true;
    CHECK(reboot.put(phone, "replacement", false) == R::StorageError);
    CHECK(!reboot.forget(1) && reboot.get(1) && store.keys[1] == key);
    store.fail = false;
    CHECK(reboot.put(phone, "replacement", false) == R::Ok);
    CHECK(reboot.connect(1, [](const Profile &, std::string_view k) { return k == "replacement"; }));
    Profile edited = *reboot.get(1);
    edited.priority = 16;
    edited.hidden = true;
    edited.automatic = false;
    CHECK(reboot.put(edited, store.keys[1], false) == R::Ok);
    CHECK(reboot.load() && reboot.get(1) && reboot.get(1)->priority == 16 &&
          reboot.get(1)->hidden && !reboot.get(1)->automatic && store.keys[1] == "replacement");
    CHECK(reboot.forget(1) && store.keys[1].empty());
    CHECK(reboot.load() && !reboot.get(1));
    CHECK(reboot.put({"Extra", S::Wpa2}, key, false) == R::Ok);
    CHECK(reboot.put({"Extra", S::Wpa2, true}, "new-temporary", true) == R::Ok);
    store.fail = true;
    CHECK(reboot.remember_temporary(false) == R::StorageError && reboot.get(temporary));
    store.fail = false;
    CHECK(reboot.remember_temporary(false) == R::Ok && !reboot.get(temporary));
    CHECK(reboot.load() && reboot.get(1)->hidden && store.keys[1] == "new-temporary");
    return true;
}

#ifndef ESP_PLATFORM
int main() { return wifi_scenario() ? 0 : 1; }
#endif
