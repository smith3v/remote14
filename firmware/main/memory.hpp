#pragma once

#include <lvgl.h>
#include <cstddef>

namespace remote14 {
inline constexpr size_t strip_bytes = 480 * 32 * sizeof(uint16_t);
void monitor_allocations();
void sample_memory(const char *phase);
lv_display_t *partial_display();
}
