#include "wifi_demo.hpp"
#include "widgets.hpp"
#include "failover.hpp"
#include <iterator>

namespace remote14::demo {
using namespace wifi;
using namespace widgets;
namespace {
constexpr Signal networks[] = {
    {"Gym", Security::Wpa2, -48}, {"Phone", Security::Wpa3, -62},
    {"Guest", Security::Open, -55}, {"Borrowed", Security::Wpa2, -72}
};
constexpr auto count = std::size(networks);
constexpr auto key = "synthetic";

// Only the four fixtures exist in this session. No credentials touch flash.
struct Session : Store {
    std::array<std::optional<Profile>, saved_limit> records{};
    bool read(Slot i, std::optional<Profile> &out) override { out = records[i]; return true; }
    bool write(Slot i, const Profile &p, std::string_view) override { records[i] = p; return true; }
    bool erase(Slot i) override { records[i].reset(); return true; }
    bool read_key(Slot i, std::string &out) override {
        out = records[i]->security == Security::Open ? "" : key;
        return true;
    }
} store;
Profiles profiles(store);
enum class Page { Closed, List, Details, Forget, Open };
Page page = Page::Closed;
unsigned selected = 0;
std::optional<Slot> link;
bool once = false;
const char *notice = "Simulated networks";
constexpr Rect back{20, 398, 150, 64}, action{182, 398, 278, 64};
constexpr Rect left{20, 218, 214, 70}, right{246, 218, 214, 70};
constexpr Rect remove_button{20, 304, 440, 70};
constexpr Rect row(unsigned i) { return {20, 92 + int(i) * 75, 440, 66}; }

std::optional<Slot> find(unsigned index)
{
    for (Slot i = 0; i <= temporary; ++i)
        if (auto *p = profiles.get(i); p && p->ssid == networks[index].ssid) return i;
    return {};
}

bool put(Profile p, bool use_once)
{
    const bool open = p.security == Security::Open;
    if (profiles.put(p, open ? "" : key, use_once, open) == Result::Ok) return true;
    notice = "Profile update failed";
    page = Page::List;
    return false;
}

Outcome join(Slot slot)
{
    if (!profiles.connect(slot, [](const Profile &p, std::string_view k) {
        return p.security == Security::Open ? k.empty() : k == key;
    })) return Outcome::InvalidKey;
    return profiles.get(slot)->ssid == "Gym" ? Outcome::Portal : Outcome::Healthy;
}

void connect(std::optional<Slot> manual)
{
    page = Page::List;
    Failover policy;
    link.reset();
    bool portal = false;
    notice = "No eligible networks";
    while (auto slot = manual ? manual : policy.poll(profiles, networks, count, 0)) {
        const auto result = join(*slot);
        if (result == Outcome::Healthy) {
            link = slot;
            notice = portal ? "Gym needs login - switched network" : "Simulated networks";
            return;
        }
        portal |= result == Outcome::Portal;
        notice = portal ? "Gym - login required" : "Check password";
        if (manual) return;
        policy.report(result);
    }
}

void add()
{
    const auto &s = networks[selected];
    if (put({std::string(s.ssid), s.security, false, 1, !once}, once))
        connect(find(selected));
}

const char *security(Security s)
{
    return s == Security::Open ? "Open" : s == Security::Wpa2 ? "WPA2" : "WPA3";
}
}

bool active() { return page != Page::Closed; }
bool connected() { return link.has_value(); }

void draw()
{
    auto *root = lv_screen_active();
    auto text = [root](const char *msg, int y, unsigned color = white) {
        return label(root, msg, color, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, y);
    };
    if (page == Page::List) {
        text(notice, 60, mint);
        for (unsigned i = 0; i < count; ++i) {
            const auto &s = networks[i];
            auto slot = find(i);
            bool joined = slot && slot == link;
            auto *card = tile(row(i), slate);
            label(card, s.ssid.data(), joined ? mint : white, &lv_font_montserrat_24,
                  LV_ALIGN_LEFT_MID, 18, -10);
            auto *info = label(card, "", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 18, 17);
            lv_label_set_text_fmt(info, "%s    %d dBm", security(s.security), s.rssi);
            label(card, joined ? "Connected" : !slot ? "Join" : *slot == temporary ? "Use once" : "Saved",
                  joined ? mint : muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -20);
        }
        control(back, "Back");
        control(action, "Auto-connect", mint);
        return;
    }
    const auto &s = networks[selected];
    auto slot = find(selected);
    label(root, s.ssid.data(), white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 94);
    lv_label_set_text_fmt(text("", 138, muted), "%s    %d dBm", security(s.security), s.rssi);
    if (page == Page::Forget || page == Page::Open) {
        bool forget = page == Page::Forget;
        text(forget ? "Remove this profile from the session?" : "This network has no encryption.", 212, amber);
        if (!forget) text(once ? "Join for this session only?" : "Allow automatic connections to Guest?", 250);
        control(back, "Cancel");
        control(action, forget ? "Forget" : once ? "Join once" : "Allow and save", amber);
        return;
    }
    control(back, "Back");
    if (!slot) {
        text(s.security == Security::Open ? "Approval required" : "Simulated password supplied", 182);
        control(left, "Use once");
        control(right, "Save and join", mint);
        text("Saved profiles last until QEMU closes.", 325, muted);
        if (profiles.get(temporary)) text("Use once replaces the temporary profile.", 350, amber);
        return;
    }
    if (*slot == temporary) {
        text("Temporary profile", 180, muted);
        control(right, "Save", mint);
    } else {
        const auto &p = *profiles.get(*slot);
        text("Tap priority to cycle from 1 to 5. Higher wins.", 180, muted);
        control(left, p.automatic ? "Auto: on" : "Auto: off");
        auto *priority = label(tile(right, slate), "", white, &lv_font_montserrat_24);
        lv_label_set_text_fmt(priority, "Priority: %u", p.priority);
    }
    control(remove_button, "Forget", amber);
    control(action, link == slot ? "Disconnect" : "Connect", mint);
}

void tap(int x0, int y0, int x, int y)
{
    auto hit = [&](Rect r) { return r.contains(x0, y0) && r.contains(x, y); };
    if (page == Page::Closed) {
        static bool initialized = false;
        if (!initialized) {
            profiles.load();
            put({"Gym", Security::Wpa2, false, 3}, false);
            put({"Phone", Security::Wpa3, false, 2}, false);
            initialized = true;
        }
        page = Page::List;
        return;
    }
    if (page == Page::List) {
        if (hit(back)) page = Page::Closed;
        else if (hit(action)) connect({});
        else for (unsigned i = 0; i < count; ++i)
            if (hit(row(i))) { selected = i; page = Page::Details; }
        return;
    }
    auto slot = find(selected);
    if (hit(back)) {
        page = page == Page::Details ? Page::List : Page::Details;
    } else if (page == Page::Open) {
        if (hit(action)) {
            if (slot && *slot != temporary) {
                auto p = *profiles.get(*slot);
                p.automatic = true;
                if (put(p, false)) page = Page::Details;
            } else add();
        }
    } else if (page == Page::Forget) {
        if (hit(action) && slot && profiles.forget(*slot)) {
            if (link == slot) link.reset();
            page = Page::List;
            notice = "Profile removed";
        }
    } else if (!slot || (*slot == temporary && hit(right))) {
        if (hit(left) || hit(right)) {
            once = hit(left);
            if (networks[selected].security == Security::Open) page = Page::Open;
            else add();
        }
    } else if (hit(remove_button)) page = Page::Forget;
    else if (hit(action)) {
        if (link == slot) { link.reset(); notice = "Disconnected"; page = Page::List; }
        else connect(slot);
    } else if (*slot != temporary && (hit(left) || hit(right))) {
        auto p = *profiles.get(*slot);
        if (hit(left)) p.automatic = !p.automatic;
        else p.priority = p.priority % 5 + 1;
        if (p.security == Security::Open && p.automatic && hit(left)) {
            page = Page::Open;
            once = false;
        } else put(p, false);
    }
}
}
