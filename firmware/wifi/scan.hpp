#pragma once

#include "profiles.hpp"

namespace remote14::wifi {
enum class Job { Scan, Once, Remember, Connect, Forget, Disconnect, Update, AutoStart, AutoNext, Load };
enum class Status { None, Connected, Saved, Forgotten, Disconnected, Failed, Timeout,
                    Storage, Full, Downgrade, NotSaved, Updated, Missing, Auth, Waiting, Unavailable,
                    ServiceReady, ServicePortal, ServiceCertificate, ServiceDenied,
                    ServiceUnavailable, ServiceClock };

struct Preferences {
    unsigned position = 0; // 1-based, zero means manual
    bool hidden = false;
};

struct Selection {
    char ssid[33]{};
    Security security = Security::Wpa2;
    Preferences preferences{};
    Slot slot = temporary;
};

struct ScanResults {
    struct Row {
        char name[33]{};
        char ssid[33]{};
        const char *security = "";
        int rssi = 0;
        unsigned channel = 0;
        std::optional<Security> mode;
        Slot slot = temporary;
        Preferences preferences{};
        void identify(std::string_view raw) {
            for (unsigned i = 0; i < raw.size() && i < 32; ++i) {
                ssid[i] = raw[i];
                name[i] = raw[i] >= 32 && raw[i] <= 126 ? raw[i] : '?';
            }
        }
    };
    std::array<Row, 16> rows{};
    std::array<Row, saved_limit> saved{};
    unsigned count = 0, saved_count = 0, automatic_count = 0;
    bool failed = false;
    bool shutdown_failed = false;
    bool storage = false;
    Status status = Status::None;
    Slot attempted = temporary, active = temporary;

    unsigned edit_count(unsigned index) const {
        return automatic_count + (saved[index].preferences.position == 0);
    }

    void add(const unsigned char *ssid, const char *security, int rssi, unsigned channel,
             std::optional<Security> mode = {})
    {
        if (count == rows.size() || !ssid[0]) return;
        auto &row = rows[count++];
        row.identify(reinterpret_cast<const char *>(ssid));
        row.security = security;
        row.rssi = rssi;
        row.channel = channel;
        row.mode = mode;
    }
};

// One outstanding job. The worker copies the key before start returns.
// A completed snapshot stays valid until the next start.
struct Scanner {
    bool (*start)(Job, const Selection &, std::string_view);
    const ScanResults *(*poll)();
    bool (*connected)();
};
}
