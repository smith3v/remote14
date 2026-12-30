#include "device.hpp"
#include "scenario.hpp"
#include "memory.hpp"
#include "board.hpp"
#include "esp_timer.h"
#include "esp_system.h"
#ifndef REMOTE14_EMULATED
#include "esp_app_desc.h"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <cstdio>

namespace remote14::selftest {
[[noreturn]] void stop(const char *reason)
{
    printf("R14ST FAIL %s\n", reason);
    fflush(stdout);
    while (true) vTaskDelay(pdMS_TO_TICKS(1000));
}

namespace {
struct Driver {
    View &view;
    unsigned taps = 0, max_action = 0, max_frame = 0;
    uint32_t power_at = 0;

    void service(unsigned ms)
    {
#ifdef REMOTE14_EMULATED
        vTaskDelay(1);
        ms = 0;
#endif
        const auto start = lv_tick_get();
        do {
            const auto now = lv_tick_get();
            read_controls(view, now);
            if (now - power_at >= 2000) {
                read_power(view);
                power_at = now;
            }
            lv_timer_handler();
            if (!ms) break;
            vTaskDelay(1);
        } while (lv_tick_get() - start < ms);
        if (!allocations_ok()) stop("allocation");
    }

    void hold()
    {
        lv_refr_now(nullptr);
        finish_display();
        service(60);
    }

    void release(int x, int y, bool score)
    {
        const unsigned before = finish_display();
        const auto start = esp_timer_get_time();
        view.release(x, y);
        const auto action = esp_timer_get_time();
        lv_refr_now(nullptr);
        const unsigned after = finish_display();
        const auto end = esp_timer_get_time();
        if (score) {
            if (after == before) stop("no-score-flush");
            ++taps;
            max_action = std::max(max_action, unsigned(action - start));
            max_frame = std::max(max_frame, unsigned(end - start));
        }
        service(90);
    }

    bool ok() const { return allocations_ok(); }
    void sample(const char *phase) { sample_memory(phase); }
    void idle() { service(30000); }
};
}

void begin()
{
#ifdef REMOTE14_EMULATED
    puts("R14ST EMULATED");
#else
    // Allow USB enumeration and attachment before emitting the first sample.
    vTaskDelay(pdMS_TO_TICKS(8000));
    if (esp_reset_reason() != ESP_RST_POWERON) stop("power-cycle-required");
    const auto *app = esp_app_get_description();
    printf("R14ST BEGIN %s ", app->version);
    for (auto byte : app->app_elf_sha256) printf("%02x", byte);
    puts("");
#endif
}

void run(View &view)
{
    finish_display();
    Driver baseline{view};
    baseline.idle();
    baseline.sample("baseline");
    for (unsigned i = 1; i <= 5; ++i) {
        Driver driver{view};
        if (int line = cycle(view, driver, i)) {
            printf("R14ST FAIL cycle-%u-line-%d\n", i, line);
            stop("scenario");
        }
        if (!driver.ok() || driver.taps != 100) stop("counters");
        printf("R14ST CYCLE %u %u %u %u\n", i, driver.taps, driver.max_action, driver.max_frame);
    }
    puts("R14ST DONE");
    fflush(stdout);
    // Keep the view and display buffers alive until power is removed.
    while (true) vTaskDelay(pdMS_TO_TICKS(1000));
}
}
