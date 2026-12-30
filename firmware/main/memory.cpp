#include "memory.hpp"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#ifdef REMOTE14_SELFTEST
#include "../selftest/device.hpp"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef REMOTE14_SELFTEST
#include <atomic>
#include <cstdio>
#endif

namespace remote14 {
#ifdef REMOTE14_SELFTEST
static std::atomic<bool> failed{false};
bool selftest::allocations_ok() { return !failed.load(); }
#endif
namespace {
constexpr unsigned internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
constexpr unsigned dma = internal | MALLOC_CAP_DMA;
static_assert(LV_USE_STDLIB_MALLOC == LV_STDLIB_CLIB);

void IRAM_ATTR allocation_failed(size_t bytes, uint32_t, const char *)
{
#ifdef REMOTE14_SELFTEST
    failed.store(true);
#endif
    esp_rom_printf(DRAM_STR("remote14 allocation failed bytes=%u\n"), unsigned(bytes));
}
}

void monitor_allocations()
{
    // May run in interrupt context or just before a fatal LVGL assertion.
    ESP_ERROR_CHECK(heap_caps_register_failed_alloc_callback(allocation_failed));
}

void sample_memory(const char *phase)
{
    multi_heap_info_t heap{}, buffers{};
    heap_caps_get_info(&heap, internal);
    heap_caps_get_info(&buffers, dma);
#ifdef REMOTE14_SELFTEST
    printf("R14ST MEM %s %u %u %u %u %u %u %u\n",
#else
    ESP_LOGI("memory", "%s bytes internal_free=%u min=%u largest=%u "
             "dma_free=%u min=%u largest=%u main_stack_min_free=%u",
#endif
             phase, unsigned(heap.total_free_bytes), unsigned(heap.minimum_free_bytes),
             unsigned(heap.largest_free_block), unsigned(buffers.total_free_bytes),
             unsigned(buffers.minimum_free_bytes), unsigned(buffers.largest_free_block),
             unsigned(uxTaskGetStackHighWaterMark(nullptr)));
}

lv_display_t *partial_display()
{
    auto *first = heap_caps_aligned_alloc(16, strip_bytes, dma);
    auto *second = heap_caps_aligned_alloc(16, strip_bytes, dma);
    auto *display = first && second ? lv_display_create(480, 480) : nullptr;
    if (!display) {
        heap_caps_free(first);
        heap_caps_free(second);
        return nullptr;
    }
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, first, second, strip_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    return display;
}
}
