#include "board.hpp"
#include "controls.hpp"
#ifdef REMOTE14_TOUCH_TRACE
#include "touch_trace.hpp"
#endif
#include "startup.hpp"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#ifdef REMOTE14_SELFTEST
#include "../selftest/device.hpp"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace remote14 {
namespace {
constexpr char tag[] = "board";
constexpr auto key = GPIO_NUM_10, pwr = GPIO_NUM_18;
constexpr auto reset = GPIO_NUM_11, sd_cs = GPIO_NUM_6;
i2c_master_dev_handle_t axp, cst;

esp_err_t read_axp(uint8_t reg, uint8_t &value)
{
    return i2c_master_transmit_receive(axp, &reg, 1, &value, 1, 30);
}

struct Hardware {
    i2c_master_bus_handle_t bus;
    lv_display_t *display;

    bool read(uint8_t reg, uint8_t &value)
    {
        auto err = read_axp(reg, value);
        if (err != ESP_OK)
            ESP_LOGE(tag, "AXP2101 read 0x%02x: %s", reg, esp_err_to_name(err));
        return err == ESP_OK;
    }

    bool write(uint8_t reg, uint8_t value)
    {
        const uint8_t bytes[] = {reg, value};
        auto err = i2c_master_transmit(axp, bytes, sizeof(bytes), 30);
        if (err != ESP_OK)
            ESP_LOGE(tag, "AXP2101 write 0x%02x: %s", reg, esp_err_to_name(err));
        return err == ESP_OK;
    }

    void mismatch(uint8_t reg, uint8_t expected, uint8_t actual)
    {
        ESP_LOGE(tag, "AXP2101 0x%02x expected 0x%02x, got 0x%02x", reg, expected, actual);
    }

    void delay_ms(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

    bool configure_qspi()
    {
        ESP_LOGI(tag, "AXP2101 ID verified, configuring QSPI at 40 MHz");
        if (configure_panel_io(display) != ESP_OK) return false;
        ESP_LOGI(tag, "QSPI ready, resetting CO5300 via ALDO3");
        return true;
    }

    bool start_display()
    {
        ESP_LOGI(tag, "ALDO3 3000 mV and reset registers verified");
        return start_panel(display) == ESP_OK;
    }

    bool start_touch()
    {
        ESP_LOGI(tag, "CST9220 reset and probe (0x5a), reports at 400 kHz");
        for (int level : {1, 0, 1}) {
            if (gpio_set_level(reset, level) != ESP_OK) {
                ESP_LOGE(tag, "CST9220 reset failed");
                return false;
            }
            delay_ms(200);
        }
        i2c_device_config_t dev{};
        dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dev.scl_speed_hz = 400000;
        dev.device_address = 0x5a;
        auto err = i2c_master_probe(bus, dev.device_address, 100);
        if (err == ESP_OK) err = i2c_master_bus_add_device(bus, &dev, &cst);
        if (err != ESP_OK) {
            ESP_LOGE(tag, "CST9220 probe or registration failed: %s", esp_err_to_name(err));
            return false;
        }
        ESP_LOGI(tag, "CST9220 detected");
#ifdef REMOTE14_TOUCH_TRACE
        ESP_LOGI("CST9220", "USB touch trace enabled (0xd000, 10 bytes)");
#endif
        return true;
    }
};
}

esp_err_t start_board(lv_display_t *display)
{
    ESP_LOGI(tag, "Configuring GPIO and I2C");
    gpio_config_t pins{};
    pins.mode = GPIO_MODE_INPUT;
    pins.pin_bit_mask = (1ULL << key) | (1ULL << pwr);
    ESP_RETURN_ON_ERROR(gpio_config(&pins), tag, "buttons");
    ESP_RETURN_ON_ERROR(gpio_set_level(sd_cs, 1), tag, "SD deselect");
    pins.mode = GPIO_MODE_OUTPUT;
    pins.pin_bit_mask = (1ULL << reset) | (1ULL << sd_cs);
    ESP_RETURN_ON_ERROR(gpio_config(&pins), tag, "reset and SD CS");

    i2c_master_bus_config_t bus{};
    bus.i2c_port = I2C_NUM_0;
    bus.sda_io_num = GPIO_NUM_8;
    bus.scl_io_num = GPIO_NUM_7;
    bus.clk_source = I2C_CLK_SRC_DEFAULT;
    bus.glitch_ignore_cnt = 7;
    bus.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t handle;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus, &handle), tag, "I2C");
    i2c_device_config_t dev{};
    dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev.scl_speed_hz = 100000;
    dev.device_address = 0x34;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(handle, &dev, &axp), tag, "AXP2101");
    ESP_LOGI(tag, "Checking AXP2101 (0x34) at 100 kHz");
    Hardware hw{handle, display};
    return start_peripherals(hw) ? ESP_OK : ESP_FAIL;
}

void read_power(View &view)
{
    uint8_t status, flags, percent;
    if (read_axp(0, status) == ESP_OK && read_axp(1, flags) == ESP_OK) {
        if ((status & 32) && !(flags & 8) && !(status & 8)) return view.power(Power::Usb);
#ifdef REMOTE14_SELFTEST
        selftest::stop("usb-only-required");
#endif
        if ((status & 8) && read_axp(0xa4, percent) == ESP_OK && percent <= 100)
            return view.power(Power::Battery, percent);
    }
#ifdef REMOTE14_SELFTEST
    selftest::stop("power-status");
#endif
    view.power(Power::Unknown);
}

void read_controls(View &view, uint32_t now)
{
    static Switch undo, lock;
    static Touch touch;
    bool key_up = undo.released(!gpio_get_level(key), now, UINT32_MAX);
    bool power_up = lock.released(gpio_get_level(pwr), now, 800);
#ifdef REMOTE14_SELFTEST
    // Exercise the real bus and switches, but never mix their input with scripted taps.
    if (key_up || power_up) selftest::stop("physical-button");
#else
    if (key_up || power_up) {
        touch.cancel();
        [[maybe_unused]] const auto interrupted = view.cancel();
#ifdef REMOTE14_TOUCH_TRACE
        if (interrupted.decision)
            ESP_LOGI("tap", "button target=%s", interrupted.target);
#endif
        view.button(power_up ? Button::Power : Button::Key);
    }
#endif
    const uint8_t reg[] = {0xd0, 0};
    uint8_t frame[10];
    const auto err = i2c_master_transmit_receive(cst, reg, sizeof(reg), frame, sizeof(frame), 30);
    const auto *report = err == ESP_OK ? frame : nullptr;
    const auto motion = touch.update(report);
#ifdef REMOTE14_TOUCH_TRACE
    static TouchTrace trace;
    if (trace.sample(now, report, err, motion, touch))
        ESP_LOGI("CST9220", "%s %s", esp_err_to_name(err), trace.line);
#endif
#ifdef REMOTE14_SELFTEST
    if (err != ESP_OK) selftest::stop("touch-i2c");
    if (motion != Motion::None) selftest::stop("touch-report");
#else
    [[maybe_unused]] TapEvent event;
    switch (motion) {
    case Motion::Press: event = view.press(touch.x, touch.y); break;
    case Motion::Move: event = view.move(touch.x, touch.y); break;
    case Motion::Release: event = view.release(touch.x, touch.y); break;
    case Motion::Cancel: event = view.cancel(); break;
    case Motion::None: break;
    }
#ifdef REMOTE14_TOUCH_TRACE
    if (event.decision) {
        const auto s = view.snapshot();
        ESP_LOGI("tap", "%s target=%s xy=%d,%d score=%u-%u",
                 motion == Motion::Cancel ? "report-error" : event.decision,
                 event.target, motion == Motion::Cancel ? -1 : touch.x,
                 motion == Motion::Cancel ? -1 : touch.y, s.home, s.away);
    }
#endif
#endif
}
}
