#pragma once

#include <array>

namespace remote14::wifi {
// Display-only data. Never use a sanitized name as a connection identifier.
struct ScanResults {
    struct Row {
        char name[33]{};
        const char *security;
        int rssi;
        unsigned channel;
    };
    std::array<Row, 16> rows{};
    unsigned count = 0;
    bool failed = false;
    bool shutdown_failed = false;

    void add(const unsigned char *ssid, const char *security, int rssi, unsigned channel)
    {
        if (count == rows.size() || !ssid[0]) return;
        auto &row = rows[count++];
        for (unsigned i = 0; i < 32 && ssid[i]; ++i) {
            const auto c = ssid[i];
            row.name[i] = c >= 32 && c <= 126 ? char(c) : '?';
        }
        row.security = security;
        row.rssi = rssi;
        row.channel = channel;
    }
};

// One outstanding scan. A completed snapshot stays valid until the next start.
struct Scanner {
    bool (*start)();
    const ScanResults *(*poll)();
};
}
