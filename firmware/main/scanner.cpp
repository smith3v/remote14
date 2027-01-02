#include "scan.hpp"
#include "auto_join.hpp"
#include "service_probe.hpp"
#include "dash14_pairing.hpp"
#include "dash14_match.hpp"
#include "esp_timer.h"
#include "station.hpp"
#include "nvs_store.hpp"
#include "esp_efuse.h"
#include "nvs_sec_provider.h"
#include "mbedtls/platform_util.h"
#include <cstring>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include <atomic>

namespace remote14::wifi {
namespace {
ScanResults results;
std::atomic<bool> ready{false};
constexpr char tag[] = "scan";

const char *security(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN: return "Open";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "Enterprise";
    case WIFI_AUTH_OWE: return "OWE";
    default: return "Other";
    }
}

std::optional<Security> supported(wifi_auth_mode_t mode)
{
    switch (mode) {
    case WIFI_AUTH_OPEN: return Security::Open;
    case WIFI_AUTH_WPA2_PSK:
    case WIFI_AUTH_WPA_WPA2_PSK:
    case WIFI_AUTH_WPA2_WPA3_PSK: return Security::Wpa2;
    case WIFI_AUTH_WPA3_PSK: return Security::Wpa3;
    default: return {};
    }
}

NvsStore store;
Profiles profiles(store);
AutoJoin auto_join;

esp_err_t scan(bool automatic = false)
{
    wifi_scan_config_t config{};
    config.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    config.scan_time.passive = 150;
    constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    ESP_LOGI(tag, "active free=%u largest=%u", unsigned(heap_caps_get_free_size(caps)),
             unsigned(heap_caps_get_largest_free_block(caps)));
    auto err = esp_wifi_scan_start(&config, true);
    uint16_t count = 0;
    if (err == ESP_OK) err = esp_wifi_scan_get_ap_num(&count);
    for (unsigned i = 0; err == ESP_OK && i < count && (automatic || results.count < results.rows.size()); ++i) {
        wifi_ap_record_t ap{};
        err = esp_wifi_scan_get_ap_record(&ap);
        if (err != ESP_OK) break;
        const auto mode = supported(ap.authmode);
        if (!automatic) results.add(ap.ssid, security(ap.authmode), ap.rssi, ap.primary, mode);
        else if (mode && ap.ssid[0])
            auto_join.observe(profiles, {reinterpret_cast<const char *>(ap.ssid), *mode, ap.rssi},
                              ap.authmode == WIFI_AUTH_WPA2_WPA3_PSK);
    }
    esp_wifi_clear_ap_list();
    return err;
}

bool open_profiles()
{
    // Provisioning is a separate, owner-authorized operation. Never generate keys here.
    if (esp_efuse_get_key_purpose(EFUSE_BLK_KEY4) != ESP_EFUSE_KEY_PURPOSE_HMAC_UP ||
        !esp_efuse_get_key_dis_read(EFUSE_BLK_KEY4) ||
        !esp_efuse_get_key_dis_write(EFUSE_BLK_KEY4)) return false;
    nvs_sec_config_hmac_t config{HMAC_KEY4};
    nvs_sec_scheme_t *scheme = nullptr;
    if (nvs_sec_provider_register_hmac(&config, &scheme) != ESP_OK) return false;
    nvs_sec_cfg_t keys{};
    bool ok = nvs_flash_read_security_cfg_v2(scheme, &keys) == ESP_OK && store.open(keys);
    mbedtls_platform_zeroize(&keys, sizeof(keys));
    return ok && profiles.load();
}

std::string active_ssid;

void publish_profiles()
{
    const auto list = profiles.order();
    results.active = temporary;
    results.saved_count = list.count;
    results.automatic_count = list.automatic;
    for (unsigned i = 0; i < list.count; ++i) {
        const auto slot = list.slots[i];
        const auto *p = profiles.get(slot);
        auto &row = results.saved[i];
        row = {};
        row.identify(p->ssid);
        row.mode = p->security;
        row.security = p->security == Security::Open ? "Open" :
                       p->security == Security::Wpa3 ? "WPA3" : "WPA2";
        row.slot = slot;
        if (p->ssid == active_ssid) results.active = slot;
        row.preferences = {list.position(slot), p->hidden};
    }
}

EventGroupHandle_t events;
bool initialized = false, running = false;

std::atomic<int> disconnect_reason{0};

void on_event(void *, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && data)
        disconnect_reason = static_cast<wifi_event_sta_disconnected_t *>(data)->reason;
    const auto update = base == WIFI_EVENT ? station::link_down :
                        id == IP_EVENT_STA_GOT_IP ? station::got_ip : station::lost_ip;
    if (update.clear) xEventGroupClearBits(events, update.clear);
    if (update.set) xEventGroupSetBits(events, update.set);
}

bool connected()
{
    return events && station::connected(xEventGroupGetBits(events), active_ssid);
}

bool setup()
{
    // The application owns the only station and never enables Wi-Fi by default.
    esp_log_level_set("wifi", ESP_LOG_NONE);
    if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK) return false;
    events = xEventGroupCreate();
    if (!events) return false;
    return esp_netif_create_default_wifi_sta() &&
        esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, nullptr) == ESP_OK &&
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, nullptr) == ESP_OK &&
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_event, nullptr) == ESP_OK;
}

void stop()
{
    if (!initialized) return;
    if (running && esp_wifi_stop() != ESP_OK) results.shutdown_failed = true;
    if (esp_wifi_deinit() != ESP_OK) results.shutdown_failed = true;
    initialized = running = false;
    active_ssid.clear();
    xEventGroupClearBits(events, station::wake);
}

bool radio()
{
    if (running) return true;
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    initialized = esp_wifi_init(&config) == ESP_OK;
    running = initialized && esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK &&
              esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK && esp_wifi_start() == ESP_OK;
    return running;
}

Status join(const Profile &p, std::string_view password, unsigned timeout_ms = 16000)
{
    if (!valid_credentials(p, password)) return Status::Failed;
    stop();
    if (results.shutdown_failed || !radio()) return Status::Failed;
    wifi_config_t config{};
    auto &sta = config.sta;
    memcpy(sta.ssid, p.ssid.data(), p.ssid.size());
    if (!password.empty()) memcpy(sta.password, password.data(), password.size());
    sta.threshold.authmode = p.security == Security::Open ? WIFI_AUTH_OPEN :
                             p.security == Security::Wpa3 ? WIFI_AUTH_WPA3_PSK : WIFI_AUTH_WPA2_PSK;
    sta.pmf_cfg.capable = true;
    sta.pmf_cfg.required = p.security == Security::Wpa3;
    sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    auto err = esp_wifi_set_config(WIFI_IF_STA, &config);
    mbedtls_platform_zeroize(&config, sizeof(config));
    xEventGroupClearBits(events, station::wake);
    disconnect_reason = 0;
    if (err != ESP_OK || esp_wifi_connect() != ESP_OK) return Status::Failed;
    auto bits = xEventGroupWaitBits(events, station::wake, pdFALSE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if (bits & station::disconnected) {
        switch (disconnect_reason.load()) {
        case WIFI_REASON_NO_AP_FOUND: return Status::Missing;
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT: return Status::Auth;
        default: return Status::Failed;
        }
    }
    if (!(bits & station::addressed)) return Status::Timeout;
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK ||
        p.ssid != reinterpret_cast<const char *>(ap.ssid)) return Status::Failed;
    active_ssid = p.ssid;
    return Status::Connected;
}

Status auto_step(bool start)
{
    if (!results.storage) return Status::Storage;
    if (start) auto_join.reset();
    if (auto linked = auto_join.linked()) {
        if (connected()) {
            results.attempted = *linked;
            return Status::Connected;
        }
        auto_join.failed();
    }
    if (auto_join.needs_scan()) {
        stop();
        auto_join.begin_scan();
        if (results.shutdown_failed || !radio() || scan(true) != ESP_OK) {
            ESP_LOGW(tag, "auto scan failed");
            return Status::Waiting;
        }
        const auto list = profiles.order();
        for (Slot i = 0; i < saved_limit; ++i) {
            if (const auto *p = profiles.get(i))
                ESP_LOGI(tag, "auto slot=%u order=%u state=%s", i, list.position(i),
                         auto_join.eligibility(i, *p));
        }
    }
    const auto slot = auto_join.next(profiles, uint32_t(esp_timer_get_time() / 1000));
    if (!slot) return Status::Waiting;
    results.attempted = *slot;
    const auto *p = profiles.get(*slot);
    std::string key;
    if (!p || !p->automatic || !store.read_key(*slot, key)) return Status::Storage;
    ESP_LOGI(tag, "auto join slot=%u order=%u", *slot, profiles.order().position(*slot));
    const auto status = join(*p, key, 8000);
    mbedtls_platform_zeroize(key.data(), key.size());
    if (status != Status::Connected) {
        auto_join.failed(status == Status::Auth);
        return status;
    }
    const auto service = probe_service(results.paired.origin);
    ESP_LOGI(tag, "auto probe order=%u status=%u", profiles.order().position(*slot), unsigned(service));
    if (!connected()) {
        auto_join.failed();
        return Status::Failed;
    }
    if (service == Status::ServiceReady || service == Status::Connected) {
        auto_join.addressed();
    } else {
        auto_join.report(Outcome::Outage);
        stop();
    }
    return service;
}

struct Request {
    Job job;
    Selection selection;
    char password[65];
};
Request request{};

dash14::Pairing pairing;
dash14::HttpsPairTransport pair_transport;

void device_step(bool unpair)
{
    using dash14::DeviceStatus;
    results.device_access = {};
    if (!results.storage) {
        results.device_access.status = DeviceStatus::StorageFailed;
        return;
    }
    if (!connected()) {
        results.device_access.status = DeviceStatus::NoNetwork;
        return;
    }

    dash14::PairSettings paired;
    dash14::Credential token{};
    if (store.paired_settings(paired, &token))
        results.device_access = dash14::request_device_access(paired.origin, token, unpair);
    else results.device_access.status = DeviceStatus::StorageFailed;
    mbedtls_platform_zeroize(token.data(), token.size());

    const auto status = results.device_access.status;
    if (unpair && (status == DeviceStatus::Revoked || status == DeviceStatus::Unpaired ||
                   status == DeviceStatus::NoticeFailed)) {
        if (store.clear_pairing()) {
            results.paired = {};
            results.match.game = {};
        }
        else results.device_access.status = DeviceStatus::StorageFailed;
    }
}

Status pair_step(Job job)
{
    const auto now = uint32_t(esp_timer_get_time() / 1000);
    using dash14::PairStatus;
    if (job == Job::PairBegin || job == Job::PairComplete || job == Job::PairUnpair) {
        dash14::MatchRequest pending;
        if (!results.storage || !store.load_match(pending) || pending.op != dash14::MatchOp::Refresh) {
            pairing.cancel();
            results.pair_code[0] = 0;
            results.pairing = PairStatus::StorageFailed;
            results.device_access.status = dash14::DeviceStatus::StorageFailed;
            return Status::None;
        }
    }
    if (job == Job::PairDeviceInfo || job == Job::PairUnpair) {
        pairing.cancel();
        device_step(job == Job::PairUnpair);
        results.pairing = PairStatus::Idle;
    } else if (job == Job::PairCancel) {
        pairing.cancel();
        results.pairing = PairStatus::Idle;
    } else if (job == Job::PairBegin) {
        pairing.cancel();
        if (!results.storage) results.pairing = PairStatus::StorageFailed;
        else if (!connected()) results.pairing = PairStatus::NoNetwork;
        else {
            const auto &settings = request.selection.pair;
            results.pair_started = now;
            results.pairing = pairing.start(pair_transport, settings.origin, settings.name, now);
        }
    } else {
        results.pairing = pairing.complete(pair_transport, store, now);
    }
    memset(results.pair_code, 0, sizeof(results.pair_code));
    const auto code = pairing.code(uint32_t(esp_timer_get_time() / 1000));
    if (!code.empty()) memcpy(results.pair_code, code.data(), code.size());
    if (results.pairing == PairStatus::Paired) {
        results.device_access = {};
        results.match.game = {};
        store.paired_settings(results.paired);
    }
    return Status::None;
}

Status execute()
{
    const auto job = request.job;
    static const bool storage = open_profiles();
    results.storage = storage;
    results.attempted = temporary;
    if (job == Job::Load) {
        if (storage) {
            store.paired_settings(results.paired);
            dash14::MatchRequest pending;
            results.match.pending = !store.load_match(pending) || pending.op != dash14::MatchOp::Refresh;
        }
        return Status::None;
    }
    if (pairing_job(job)) return pair_step(job);
    if (job == Job::Match) {
        dash14::match_step(results.match, store, request.selection.match, storage, connected());
        ESP_LOGI(tag, "match operation=%u status=%u pending=%u",
                 unsigned(request.selection.match.op), unsigned(results.match.status),
                 unsigned(results.match.pending));
        return Status::None;
    }
    if (job != Job::Update && job != Job::Forget) {
        static const bool available = setup();
        if (!available) {
            if (job == Job::Scan) results.failed = true;
            return Status::Unavailable;
        }
    }
    if (job == Job::AutoStart || job == Job::AutoNext) return auto_step(job == Job::AutoStart);
    if (job != Job::Scan && job != Job::Update && job != Job::Forget) auto_join.reset();
    const auto &selection = request.selection;
    const auto &prefs = selection.preferences;
    if (job == Job::Scan) {
        results.count = 0;
        results.rows = {};
        results.failed = !radio() || scan() != ESP_OK;
        return Status::None;
    }
    if (job == Job::Disconnect) {
        stop();
        return Status::Disconnected;
    }
    if (job == Job::Forget || job == Job::Connect || job == Job::Update) {
        const auto slot = selection.slot;
        if (slot >= saved_limit) return Status::Storage;
        const auto *p = profiles.get(slot);
        if (!p) return Status::Storage;
        if (job == Job::Forget) {
            const bool current = active_ssid == p->ssid;
            if (!profiles.forget(slot)) return Status::Storage;
            auto_join.profiles_changed(profiles);
            if (current) stop();
            return Status::Forgotten;
        }
        if (job == Job::Update) {
            const bool updated = profiles.edit(slot, prefs.position, prefs.hidden);
            // Even a failed edit can rewrite sort keys while spacing them.
            auto_join.profiles_changed(profiles);
            return updated ? Status::Updated : Status::Storage;
        }
        std::string key;
        if (!store.read_key(slot, key)) return Status::Storage;
        const auto status = join(*p, key);
        mbedtls_platform_zeroize(key.data(), key.size());
        return status;
    }
    Profile p{selection.ssid, selection.security, prefs.hidden, 0, true};
    bool replacing = false;
    for (Slot slot = 0; slot < saved_limit; ++slot) {
        auto *old = profiles.get(slot);
        if (!old || old->ssid != p.ssid) continue;
        if (int(old->security) > int(p.security)) return Status::Downgrade;
        p.priority = old->priority;
        p.automatic = old->automatic;
        replacing = true;
    }
    if (job == Job::Remember) {
        if (!results.storage) return Status::Storage;
        if (!replacing && results.saved_count == saved_limit) return Status::Full;
    }
    auto status = join(p, request.password);
    if (status != Status::Connected || job == Job::Once) return status;
    // Do not change the stored password until the station has received an IP.
    const bool approved = p.security == Security::Open;
    const auto saved = replacing ? profiles.put(p, request.password, false, approved)
                                 : profiles.append(p, request.password, approved);
    return saved == Result::Ok ? Status::Saved : Status::NotSaved;
}

void worker(void *)
{
    results.status = execute();
    mbedtls_platform_zeroize(&request, sizeof(request));
    if (!connected()) stop();
    publish_profiles();
    ESP_LOGI(tag, "result=%u rows=%u storage=%u linked=%u worker_stack_min_free=%u",
             unsigned(results.status), results.count, unsigned(results.storage), unsigned(connected()),
             unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    ready.store(true, std::memory_order_release);
    vTaskDelete(nullptr);
}

bool start(Job job, const Selection &selection, std::string_view password)
{
    if (password.size() > 64) return false;
    ready.store(false, std::memory_order_relaxed);
    request = {job, selection, {}};
    if (!password.empty()) memcpy(request.password, password.data(), password.size());
    if (xTaskCreate(worker, "wifi_work", 8192, nullptr, 1, nullptr) == pdPASS) return true;
    mbedtls_platform_zeroize(&request, sizeof(request));
    return false;
}

const ScanResults *poll()
{
    return ready.load(std::memory_order_acquire) ? &results : nullptr;
}
}

extern const Scanner device_scanner{start, poll, connected};
}
