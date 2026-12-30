#pragma once

#include <string_view>

namespace remote14::wifi::station {
// FreeRTOS waits for either an address or a station disconnect. ESP-IDF
// can report a delayed IP loss from a previous connection during DHCP.
constexpr unsigned addressed = 1, disconnected = 2;
constexpr unsigned wake = addressed | disconnected;

struct Update {
    unsigned clear, set;
};
constexpr Update got_ip{0, addressed};
constexpr Update lost_ip{addressed, 0};
constexpr Update link_down{addressed, disconnected};

// Only join() can confirm the SSID after a successful wait. An IP event
// arriving after the timeout cannot by itself keep the station running.
constexpr bool connected(unsigned bits, std::string_view confirmed_ssid)
{
    return !confirmed_ssid.empty() && (bits & wake) == addressed;
}
}
