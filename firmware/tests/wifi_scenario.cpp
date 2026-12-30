#include "failover.hpp"
#include "setup.hpp"
#include <cstdio>

using namespace remote14::wifi;

namespace {
struct FakeStore : Store {
    std::array<std::optional<Profile>, saved_limit> records{};
    std::array<std::string, saved_limit> keys{};
    bool fail = false;
    unsigned writes = 0;
    bool read(Slot i, std::optional<Profile> &out) override
    {
        if (fail || i >= saved_limit) return false;
        out = records[i];
        return true;
    }
    bool write(Slot i, const Profile &p, std::string_view key) override
    {
        if (fail || i >= saved_limit) return false;
        ++writes;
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

static bool setup_scenario()
{
    static FakeStore store;
    Profiles profiles(store);
    CHECK(profiles.load());
    Setup setup;
    constexpr auto key = "synthetic";
    const Profile phone{"Absent phone", Security::Wpa2};
    const Profile hidden{"Hidden", Security::Wpa3, true};
    CHECK(!setup.submit(0, 0, profiles, phone, key, false));
    auto cancelled = setup.start(10);
    setup.close();
    CHECK(!setup.submit(cancelled, 11, profiles, phone, key, false));
    auto current = setup.start(20);
    CHECK(!setup.submit(cancelled, 30, profiles, phone, key, false));
    CHECK(!store.writes);
    store.fail = true;
    CHECK(setup.submit(current, 40, profiles, phone, key, false) == Result::StorageError);
    store.fail = false;
    CHECK(setup.submit(current, 50, profiles, phone, key, false) == Result::Ok);
    CHECK(!setup.submit(current, 51, profiles, hidden, key, false));
    CHECK(!profiles.next(nullptr, 0, 0));
    const Signal scan[] = {{"Absent phone", Security::Wpa2, -60}};
    CHECK(profiles.next(scan, 1, 0) == 0);

    auto transient = setup.start(60);
    CHECK(setup.submit(transient, 70, profiles, hidden, key, true) == Result::Ok);
    CHECK(profiles.next(nullptr, 0, 0) == temporary && store.writes == 1);
    CHECK(profiles.forget(temporary));
    auto open = setup.start(80);
    CHECK(setup.submit(open, 90, profiles, {"Guest", Security::Open}, "", false)
          == Result::ApprovalRequired);
    CHECK(!setup.submit(open, 90 + Setup::idle_ms, profiles, phone, key, false));

    constexpr std::uint32_t start = UINT32_MAX - 100;
    auto timed = setup.start(start);
    CHECK(setup.activity(timed, start + Setup::idle_ms - 1));
    CHECK(!setup.expire(start + 2 * Setup::idle_ms - 2));
    CHECK(setup.expire(start + 2 * Setup::idle_ms - 1));
    CHECK(!setup.activity(timed, start + 2 * Setup::idle_ms));
    CHECK(store.writes == 1);

    // Updating the password through setup must keep preferences set on the remote.
    Profile edited = phone;
    edited.priority = 5;
    edited.automatic = false;
    CHECK(profiles.put(edited, key, false) == Result::Ok);
    auto update = setup.start(100);
    Profile form = phone;
    form.hidden = true;
    form.priority = 1;
    CHECK(setup.submit(update, 110, profiles, form, "replacement", false) == Result::Ok);
    CHECK(profiles.load());
    const auto *saved = profiles.get(0);
    CHECK(saved && saved->priority == 5 && !saved->automatic && saved->hidden);
    CHECK(store.keys[0] == "replacement" && !profiles.next(scan, 1, 0));
    return true;
}

bool wifi_scenario()
{
    CHECK(setup_scenario());
    using S = Security;
    using R = Result;
    static FakeStore store;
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
