#include "board.hpp"
#include "controls.hpp"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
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

esp_err_t write_axp(uint8_t reg, uint8_t value)
{
    const uint8_t bytes[] = {reg, value};
    return i2c_master_transmit(axp, bytes, sizeof(bytes), 30);
}

esp_err_t panel_reset()
{
    uint8_t id, enables, voltage;
    ESP_RETURN_ON_ERROR(read_axp(3, id), tag, "AXP2101 ID");
    ESP_RETURN_ON_FALSE(id == 0x4a, ESP_ERR_INVALID_RESPONSE, tag, "Unexpected PMIC");
    ESP_RETURN_ON_ERROR(read_axp(0x90, enables), tag, "LDO enables");
    ESP_RETURN_ON_ERROR(read_axp(0x94, voltage), tag, "ALDO3 voltage");
    // R16 connects ALDO3 to LCD_RESET. Use the schematic's 3 V setting.
    ESP_RETURN_ON_ERROR(write_axp(0x94, (voltage & 0xe0) | 25), tag, "ALDO3 voltage");
    for (bool high : {true, false, true}) {
        ESP_RETURN_ON_ERROR(write_axp(0x90, high ? enables | 4 : enables & ~4), tag, "ALDO3");
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return ESP_OK;
}
}

esp_err_t start_board()
{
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
    dev.scl_speed_hz = 400000;
    dev.device_address = 0x34;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(handle, &dev, &axp), tag, "AXP2101");
    ESP_RETURN_ON_ERROR(panel_reset(), tag, "panel reset");

    for (int level : {1, 0, 1}) {
        ESP_RETURN_ON_ERROR(gpio_set_level(reset, level), tag, "touch reset");
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    dev.device_address = 0x5a;
    ESP_RETURN_ON_ERROR(i2c_master_probe(handle, dev.device_address, 100), tag, "CST9220");
    return i2c_master_bus_add_device(handle, &dev, &cst);
}

void read_power(View &view)
{
    uint8_t status, flags, percent;
    if (read_axp(0, status) == ESP_OK && read_axp(1, flags) == ESP_OK) {
        if ((status & 32) && !(flags & 8) && !(status & 8)) return view.power(Power::Usb);
        if ((status & 8) && read_axp(0xa4, percent) == ESP_OK && percent <= 100)
            return view.power(Power::Battery, percent);
    }
    view.power(Power::Unknown);
}

void read_controls(View &view, uint32_t now)
{
    static Switch undo, lock;
    static Touch touch;
    bool key_up = undo.released(!gpio_get_level(key), now, UINT32_MAX);
    bool power_up = lock.released(gpio_get_level(pwr), now, 800);
    if (key_up || power_up) {
        touch.cancel();
        view.cancel();
        view.button(power_up ? Button::Power : Button::Key);
    }
    const uint8_t reg[] = {0xd0, 0};
    uint8_t frame[10];
    bool ok = i2c_master_transmit_receive(cst, reg, sizeof(reg), frame, sizeof(frame), 30) == ESP_OK;
    switch (touch.update(ok ? frame : nullptr)) {
    case Motion::Press: view.press(touch.x, touch.y); break;
    case Motion::Move: view.move(touch.x, touch.y); break;
    case Motion::Release: view.release(touch.x, touch.y); break;
    case Motion::Cancel: view.cancel(); break;
    case Motion::None: break;
    }
}
}
