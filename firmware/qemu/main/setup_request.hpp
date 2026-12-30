#pragma once
#include <cstdint>

namespace remote14::demo {
// One little-endian bridge request fits the 128-byte UART0 FIFO. Only the
// local bridge writes this channel. UART1 remains dedicated to the display.
struct SetupRequest {
    uint64_t session;
    uint32_t id;
    uint8_t security, flags, name_length, key_length;
    char name[32], key[64];
    enum : uint8_t { Once = 1, Hidden = 2, ApproveOpen = 4, Cancel = 8, Scan = 16 };
};
static_assert(sizeof(SetupRequest) == 112);
bool receive_setup();
}
