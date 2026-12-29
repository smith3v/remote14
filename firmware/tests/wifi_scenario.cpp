#include "failover.hpp"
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

bool wifi_scenario()
{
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
        CHECK(link.poll(p, scan, 5, 0) == 0);
        link.report(Outcome::Portal);
        CHECK(link.last() == Outcome::Portal && link.poll(p, scan, 3, 10) == 1);
        link.report(Outcome::Healthy);
        CHECK(!link.poll(p, scan, 5, 100));
        link.report(Outcome::LinkLost);
        for (unsigned i = 0; i < 2; ++i) {
            CHECK(link.poll(p, scan, 5, 101 + i) == 1);
            link.report(Outcome::LinkLost);
        }
        CHECK(link.poll(p, scan, 5, 110) == 0);
        link.report(Outcome::InvalidKey);
        CHECK(!link.poll(p, scan, 5, 120));
        CHECK(!link.poll(p, scan, 5, 30119));
        CHECK(!link.poll(p, nullptr, 0, 30120));
        CHECK(link.poll(p, scan, 5, 60120) == 0);
        link.report(Outcome::Unauthorized);
        CHECK(!link.poll(p, scan, 5, 100000));
        Failover blocked;
        CHECK(blocked.poll(p, scan, 5, 0) == 0);
        blocked.report(Outcome::CertificateError);
        CHECK(!blocked.poll(p, scan, 5, 1));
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
    return true;
}

#ifndef ESP_PLATFORM
int main() { return wifi_scenario() ? 0 : 1; }
#endif
