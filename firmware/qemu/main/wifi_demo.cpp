#include "wifi_demo.hpp"
#include "setup.hpp"
#include "setup_request.hpp"
#include "hal/uart_ll.h"
#include <cstdio>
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
constexpr Signal scan[] = {
    {"Gym", Security::Wpa2, -48}, {"Phone", Security::Wpa3, -62},
    {"Guest", Security::Open, -55}, {"Borrowed", Security::Wpa2, -72}
};
constexpr unsigned visible = std::size(scan);
Signal networks[visible + saved_limit + 1];
unsigned count = 0, offset = 0;
constexpr Rect next_page{352, 398, 108, 64}, auto_page{268, 398, 76, 64};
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

void send_scan()
{
    // The scan fixtures are public. Never send saved profiles or keys.
    for (const auto &s : scan)
        std::printf("R14 SCAN %u %d %s\n", unsigned(s.security), s.rssi, s.ssid.data());
    std::printf("R14 NETWORKS %llu\n", static_cast<unsigned long long>(session));
}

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
    send_scan();
}

void end_setup()
{
    std::puts("R14 END");
    setup.close();
    mbedtls_platform_zeroize(payload, sizeof(payload));
    page = Page::List;
}

constexpr Rect left{20, 218, 214, 70}, right{246, 218, 214, 70};
constexpr Rect remove_button{20, 304, 440, 70};
constexpr Rect row(unsigned i) { return {20, 92 + int(i) * 75, 440, 66}; }

// Rebuild views after mutations, including replacing or forgetting a temporary profile.
void refresh()
{
    std::copy_n(scan, visible, networks);
    count = visible;
    for (Slot i = temporary + 1; i-- > 0;) {
        const auto *p = profiles.get(i);
        if (!p) continue;
        unsigned j = 0;
        while (j < count && networks[j].ssid != p->ssid) ++j;
        if (j == count) networks[count++] = {p->ssid, p->security, 0};
    }
    if (offset >= count) offset = 0;
}

std::optional<Slot> find(unsigned index)
{
    for (Slot i = temporary + 1; i-- > 0;)
        if (auto *p = profiles.get(i); p && p->ssid == networks[index].ssid) return i;
    return {};
}

bool put(Profile p, bool use_once)
{
    const bool open = p.security == Security::Open;
    std::string password = open ? "" : key;
    // Editing metadata must preserve credentials supplied through the web form.
    for (Slot i = 0; !use_once && i < saved_limit; ++i) {
        auto *old = profiles.get(i);
        if (old && old->ssid == p.ssid && !store.read_key(i, password)) {
            notice = "Cannot read profile";
            page = Page::List;
            return false;
        }
    }
    if (profiles.put(p, password, use_once, open) == Result::Ok) return true;
    notice = "Profile update failed";
    page = Page::List;
    return false;
}

Outcome join(Slot slot)
{
    if (!profiles.signal(slot, scan, visible)) return Outcome::LinkLost;
    if (!profiles.connect(slot, [](const Profile &p, std::string_view k) {
        return p.security == Security::Open ? k.empty() : k == key;
    })) return Outcome::InvalidKey;
    return profiles.get(slot)->ssid == "Gym" ? Outcome::Portal : Outcome::Healthy;
}

Outcome connect(std::optional<Slot> manual)
{
    page = Page::List;
    Failover policy;
    link.reset();
    bool portal = false;
    notice = "No eligible networks";
    for (;;) {
        auto attempt = manual ? std::optional<Attempt>{} : policy.poll(profiles, scan, visible, 0);
        if (!manual && !attempt) return Outcome::LinkLost;
        const Slot slot = manual ? *manual : attempt->slot;
        const auto result = join(slot);
        if (result == Outcome::Healthy) {
            link = slot;
            notice = portal ? "Gym needs login - switched network" : "Simulated networks";
            return result;
        }
        portal |= result == Outcome::Portal;
        notice = portal ? "Gym - login required" :
                 result == Outcome::LinkLost ? "Waiting for hotspot" : "Check password";
        if (manual) return result;
        policy.report(*attempt, result);
    }
}

void add()
{
    const auto &s = networks[selected];
    if (find(selected) == temporary && !once) {
        std::string name(s.ssid);
        if (profiles.remember_temporary(true) == Result::Ok) {
            refresh();
            for (unsigned i = 0; i < count; ++i) {
                if (networks[i].ssid != name) continue;
                offset = (i / 4) * 4;
                connect(find(i));
                break;
            }
        } else {
            page = Page::List;
            notice = "Profile update failed";
        }
        return;
    }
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
        text("Mac   /   http://127.0.0.1:1414", 322, mint);
        lv_label_set_text_fmt(text("", 352, muted), "Device   /   http://%s   /   5 min idle",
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
        for (unsigned i = offset; i < std::min(offset + 4, count); ++i) {
            const auto &s = networks[i];
            auto slot = find(i);
            bool joined = slot && slot == link;
            auto *card = button(row(i - offset), slate);
            auto *name = label(card, s.ssid.data(), joined ? mint : white, &lv_font_montserrat_24,
                               LV_ALIGN_LEFT_MID, 18, -10);
            lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
            lv_obj_set_width(name, 285);
            auto *info = label(card, "", muted, LV_FONT_DEFAULT, LV_ALIGN_LEFT_MID, 18, 17);
            if (i < visible) lv_label_set_text_fmt(info, "%s    %d dBm", security(s.security), s.rssi);
            else lv_label_set_text_fmt(info, "%s    Not in scan", security(s.security));
            label(card, joined ? "Connected" : !slot ? "Join" : *slot == temporary ? "Use once" : "Saved",
                  joined ? mint : muted, LV_FONT_DEFAULT, LV_ALIGN_RIGHT_MID, -20);
        }
        control(done, "Back");
        control(setup_button, "Setup");
        if (count > 4) {
            control(auto_page, "Auto", mint);
            control(next_page, "More");
        } else control(automatic, "Auto-connect", mint);
        sample_memory("wifi_list");
        return;
    }
    const auto &s = networks[selected];
    auto slot = find(selected);
    auto *name = label(root, s.ssid.data(), white, &lv_font_montserrat_24, LV_ALIGN_TOP_MID, 0, 94);
    lv_obj_set_style_max_width(name, 432, 0);
    lv_label_set_long_mode(name, LV_LABEL_LONG_SCROLL_CIRCULAR);
    if (selected < visible)
        lv_label_set_text_fmt(text("", 138, muted), "%s    %d dBm", security(s.security), s.rssi);
    else lv_label_set_text_fmt(text("", 138, muted), "%s    Not in scan", security(s.security));
    if (page == Page::Forget || page == Page::Open) {
        bool forget = page == Page::Forget;
        text(forget ? "Forget this network?" : "This network has no encryption.", 212, amber);
        if (!forget) text(once ? "Join for this session only?" : "Allow automatic connections?", 250);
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
        else if (count > 4 && hit(next_page)) offset = offset + 4 < count ? offset + 4 : 0;
        else if (hit(count > 4 ? auto_page : automatic)) connect({});
        else for (unsigned i = offset; i < std::min(offset + 4, count); ++i)
            if (hit(row(i - offset))) { selected = i; page = Page::Details; }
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

// Only one request may be outstanding. Keep key material out of queue storage.
SetupRequest request{};
const char *submit(const SetupRequest &r)
{
    const auto now = uint32_t(esp_timer_get_time() / 1000);
    if (page != Page::SetupQr || session != r.session || expire_setup(now)) return "closed";
    if (r.flags == SetupRequest::Scan) {
        setup.activity(session, now);
        send_scan();
        return "scanned";
    }
    if (r.flags == SetupRequest::Cancel) {
        end_setup();
        return "cancelled";
    }
    if (r.flags > 7 || r.security > 2 || !r.name_length || r.name_length > sizeof(r.name)
        || r.key_length > 63 || (r.security && r.key_length < 8)) return "invalid";
    Profile p{std::string(r.name, r.name_length), Security(r.security),
              bool(r.flags & SetupRequest::Hidden), 1, true};
    for (const auto &s : scan)
        if (p.ssid == s.ssid && p.security != s.security) return "security";
    const bool transient = r.flags & SetupRequest::Once;
    auto result = setup.submit(r.session, now, profiles, p, {r.key, r.key_length},
                               transient, r.flags & SetupRequest::ApproveOpen);
    if (!result) return "closed";
    switch (*result) {
    case Result::Invalid: return "invalid";
    case Result::ApprovalRequired: return "approval";
    case Result::Downgrade: return "security";
    case Result::Full: return "full";
    case Result::StorageError: return "storage";
    case Result::Ok: break;
    }
    end_setup();
    refresh();
    for (unsigned i = 0; i < count; ++i) {
        if (networks[i].ssid != p.ssid) continue;
        offset = (i / 4) * 4;
        switch (connect(find(i))) {
        case Outcome::Healthy: return "connected";
        case Outcome::LinkLost: return "waiting";
        case Outcome::Portal: return "portal";
        default: return "rejected";
        }
    }
    return "storage";
}

struct Tap { int x0, y0, x, y; bool web = false; };
QueueHandle_t requests;
QueueHandle_t replies;
bool pending = false;

void worker(void *)
{
    Tap input;
    for (;;) {
        xQueueReceive(requests, &input, portMAX_DELAY);
        if (input.web) {
            const char *result = submit(request);
            std::printf("R14 RESULT %u %s\n", unsigned(request.id), result);
            mbedtls_platform_zeroize(&request, sizeof(request));
        } else {
            handle(input.x0, input.y0, input.x, input.y);
        }
        if (page == Page::List) refresh();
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

bool receive_setup()
{
    auto *port = UART_LL_GET_HW(UART_NUM_0);
    if (uart_ll_get_rxfifo_len(port) < sizeof(request)) return false;
    uart_ll_read_rxfifo(port, reinterpret_cast<uint8_t *>(&request), sizeof(request));
    Tap work{0, 0, 0, 0, true};
    if (page == Page::SetupQr && xQueueSend(requests, &work, 0) == pdTRUE) {
        pending = true;
        return true;
    }
    std::printf("R14 RESULT %u closed\n", unsigned(request.id));
    mbedtls_platform_zeroize(&request, sizeof(request));
    return false;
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
