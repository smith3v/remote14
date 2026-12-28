#pragma once
#include <cstdint>

namespace wire {
// Both ends are little-endian. Each strip starts with (x,y) and (w,h),
// followed by (run length, RGB565) pairs. No guest framebuffer is needed.
struct Pair { uint16_t a, b; };
constexpr unsigned maxPending = 12;
constexpr uint16_t present = 0xffff, ack = 0xfffe;
enum Kind : uint16_t { Press, Move, Release, Cancel, Key, Power };
struct Input { Kind kind; uint16_t x, y; };
static_assert(sizeof(Pair) == 4 && sizeof(Input) == 6);
}
