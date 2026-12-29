#include "wifi_demo.hpp"
#include "setup.hpp"
#include "esp_random.h"
#include "esp_timer.h"
#include "memory.hpp"
#include "widgets.hpp"
#include "failover.hpp"
#include <algorithm>
#include <iterator>
#include "nvs_store.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "mbedtls/platform_util.h"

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

NvsStore store;
Profiles profiles(store);
enum class Page { Closed, Error, List, Details, Forget, Open, SetupQr };
Page page = Page::Closed;
unsigned selected = 0;
std::optional<Slot> link;
bool once = false;
const char *notice = "Simulated networks";
constexpr Rect back{20, 398, 150, 64}, action{182, 398, 278, 64};
constexpr Rect done{20, 398, 104, 64}, setup_button{134, 398, 124, 64};
constexpr Rect automatic{268, 398, 192, 64};
constexpr Rect cancel_setup{20, 398, 440, 64};
Setup setup;
Setup::Session session;
constexpr char prefix[] = "WIFI:T:WPA;S:Remote14-QEMU;P:";
constexpr size_t password_length = 20;
char payload[sizeof(prefix) - 1 + password_length + 3];

void begin_setup()
{
    // Demo credentials only. The physical board needs a unique device suffix
    // and an entropy source that is ready before the access point starts.
    constexpr char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    static_assert(sizeof(alphabet) == 33);
    uint8_t random[password_length];
    esp_fill_random(random, sizeof(random));
    auto *out = std::copy_n(prefix, sizeof(prefix) - 1, payload);
    for (auto byte : random) *out++ = alphabet[byte & 31];
    std::copy_n(";;", 3, out);
    mbedtls_platform_zeroize(random, sizeof(random));
    session = setup.start(uint32_t(esp_timer_get_time() / 1000));
    page = Page::SetupQr;
}

void end_setup()
{
    setup.close();
    mbedtls_platform_zeroize(payload, sizeof(payload));
    page = Page::List;
}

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
    for (;;) {
        auto attempt = manual ? std::optional<Attempt>{} : policy.poll(profiles, networks, count, 0);
        if (!manual && !attempt) return;
        const Slot slot = manual ? *manual : attempt->slot;
        const auto result = join(slot);
        if (result == Outcome::Healthy) {
            link = slot;
            notice = portal ? "Gym needs login - switched network" : "Simulated networks";
            return;
        }
        portal |= result == Outcome::Portal;
        notice = portal ? "Gym - login required" : "Check password";
        if (manual) return;
        policy.report(*attempt, result);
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

bool expire_setup(uint32_t now)
{
    if (page != Page::SetupQr || !setup.expire(now)) return false;
    end_setup();
    notice = "Setup timed out";
    return true;
}

bool active() { return page != Page::Closed; }
bool connected() { return link.has_value(); }

void draw(View &view)
{
    auto button = [&view](Rect bounds, unsigned color) {
        auto *object = tile(bounds, color);
        view.bind_settings(bounds, object);
        return object;
    };
    auto control = [&](Rect bounds, const char *caption, unsigned color = slate) {
        label(button(bounds, color), caption, color == slate ? white : night, &lv_font_montserrat_24);
    };
    auto *root = lv_screen_active();
    auto text = [root](const char *msg, int y, unsigned color = white) {
        return label(root, msg, color, LV_FONT_DEFAULT, LV_ALIGN_TOP_MID, 0, y);
    };
    if (page == Page::SetupQr) {
        auto *paper = tile({117, 62, 246, 246}, 0xffffff);
        lv_obj_set_style_radius(paper, 0, 0);
        auto *qr = lv_qrcode_create(paper);
        lv_qrcode_set_size(qr, 198);
        lv_obj_center(qr);
        if (lv_qrcode_update(qr, payload, sizeof(payload) - 1) != LV_RESULT_OK) {
            lv_obj_delete(qr);
            label(paper, "QR unavailable", night, LV_FONT_DEFAULT);
        }
        text("Remote14-QEMU   /   Simulated access point", 322);
        lv_label_set_text_fmt(text("", 352, muted), "http://%s   /   5 min idle timeout",
                              Setup::ap_address);
        control(cancel_setup, "Cancel setup");
        sample_memory("setup_qr");
        return;
    }
    if (page == Page::Error) {
        text("Wi-Fi storage unavailable", 180, amber);
        control(back, "Back");
        return;
    }
    if (page == Page::List) {
        text(notice, 60, mint);
        for (unsigned i = 0; i < count; ++i) {
            const auto &s = networks[i];
            auto slot = find(i);
            bool joined = slot && slot == link;
            auto *card = button(row(i), slate);
            label(card, s.ssid.data(), joined ? mint : white, &lv_font_montserrat_24,
                  LV_ALIGN_LEFT_MID, 18, -10);
            auto *info = label(card, "", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 18, 17);
            lv_label_set_text_fmt(info, "%s    %d dBm", security(s.security), s.rssi);
            label(card, joined ? "Connected" : !slot ? "Join" : *slot == temporary ? "Use once" : "Saved",
                  joined ? mint : muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -20);
        }
        control(done, "Back");
        control(setup_button, "Setup");
        control(automatic, "Auto-connect", mint);
        sample_memory("wifi_list");
        return;
    }
    const auto &s = networks[selected];
    auto slot = find(selected);
    label(root, s.ssid.data(), white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 94);
    lv_label_set_text_fmt(text("", 138, muted), "%s    %d dBm", security(s.security), s.rssi);
    if (page == Page::Forget || page == Page::Open) {
        bool forget = page == Page::Forget;
        text(forget ? "Forget this network?" : "This network has no encryption.", 212, amber);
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
        text("Saved profiles survive a restart.", 325, muted);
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
        auto *priority = label(button(right, slate), "", white, &lv_font_montserrat_24);
        lv_label_set_text_fmt(priority, "Priority: %u", p.priority);
    }
    control(remove_button, "Forget", amber);
    control(action, link == slot ? "Disconnect" : "Connect", mint);
}

namespace {
bool blank(const esp_partition_t *part)
{
    if (!part) return false;
    uint8_t bytes[256];
    for (size_t offset = 0; offset < part->size; offset += sizeof(bytes)) {
        if (esp_partition_read_raw(part, offset, bytes, sizeof(bytes)) != ESP_OK ||
            std::any_of(std::begin(bytes), std::end(bytes), [](uint8_t b) { return b != 0xff; }))
            return false;
    }
    return true;
}

bool initialize()
{
    // QEMU only. No flash encryption or eFuse writes. Never use real credentials.
    auto *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                          ESP_PARTITION_SUBTYPE_DATA_NVS_KEYS, "nvs_keys");
    if (!part) return false;
    nvs_sec_cfg_t keys{};
    auto err = nvs_flash_read_security_cfg(part, &keys);
    if (err == ESP_ERR_NVS_KEYS_NOT_INITIALIZED) {
        // Never replace missing keys over a populated settings partition.
        auto *settings = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                  ESP_PARTITION_SUBTYPE_DATA_NVS, "settings");
        if (blank(part) && blank(settings)) err = nvs_flash_generate_keys(part, &keys);
    }
    bool opened = err == ESP_OK && store.open(keys);
    mbedtls_platform_zeroize(&keys, sizeof(keys));
    bool seeded = false;
    if (!opened || !profiles.load() || !store.seeded(seeded)) return false;
    return seeded || (put({"Gym", Security::Wpa2, false, 3}, false) &&
                      put({"Phone", Security::Wpa3, false, 2}, false) && store.mark_seeded());
}

void handle(int x0, int y0, int x, int y)
{
    auto hit = [&](Rect r) { return r.contains(x0, y0) && r.contains(x, y); };
    if (page == Page::Closed) {
        static const bool ready = initialize();
        page = ready ? Page::List : Page::Error;
        return;
    }
    if (page == Page::Error) {
        if (hit(back)) page = Page::Closed;
        return;
    }
    if (page == Page::SetupQr) {
        if (hit(cancel_setup) || !setup.activity(session, uint32_t(esp_timer_get_time() / 1000)))
            end_setup();
        return;
    }
    if (page == Page::List) {
        if (hit(done)) page = Page::Closed;
        else if (hit(setup_button)) begin_setup();
        else if (hit(automatic)) connect({});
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
        if (hit(action) && slot) {
            if (!profiles.forget(*slot)) {
                notice = "Could not remove profile";
                page = Page::List;
                return;
            }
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

struct Tap { int x0, y0, x, y; };
QueueHandle_t requests;
QueueHandle_t replies;
bool pending = false;

void worker(void *)
{
    Tap input;
    for (;;) {
        xQueueReceive(requests, &input, portMAX_DELAY);
        handle(input.x0, input.y0, input.x, input.y);
        bool done = true;
        xQueueSend(replies, &done, portMAX_DELAY);
    }
}
}

// The display loop yields ownership of demo state until the reply arrives.
void tap(int x0, int y0, int x, int y)
{
    static const bool started = [] {
        requests = xQueueCreate(1, sizeof(Tap));
        replies = xQueueCreate(1, sizeof(bool));
        return requests && replies &&
               xTaskCreate(worker, "wifi_store", 6144, nullptr, 2, nullptr) == pdPASS;
    }();
    Tap input{x0, y0, x, y};
    pending = started && xQueueSend(requests, &input, 0) == pdTRUE;
    if (!pending) page = page == Page::Error ? Page::Closed : Page::Error;
}

bool busy() { return pending; }

bool complete()
{
    bool done;
    if (!pending || xQueueReceive(replies, &done, 0) != pdTRUE) return false;
    pending = false;
    return true;
}
}
