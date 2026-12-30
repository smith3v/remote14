#include "board.hpp"
#include "memory.hpp"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#ifdef REMOTE14_SELFTEST
#include "../selftest/device.hpp"
#endif
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace remote14 {
namespace {
constexpr char tag[] = "CO5300";
esp_lcd_panel_io_handle_t io;
#ifdef REMOTE14_SELFTEST
unsigned strips;
#endif

esp_err_t command(int reg, const void *data = nullptr, size_t len = 0)
{
    return esp_lcd_panel_io_tx_param(io, 0x02000000 | (reg << 8), data, len);
}

esp_err_t window(const lv_area_t &area)
{
    const uint8_t x[] = {uint8_t(area.x1 >> 8), uint8_t(area.x1),
                         uint8_t(area.x2 >> 8), uint8_t(area.x2)};
    const uint8_t y[] = {uint8_t(area.y1 >> 8), uint8_t(area.y1),
                         uint8_t(area.y2 >> 8), uint8_t(area.y2)};
    ESP_RETURN_ON_ERROR(command(0x2a, x, sizeof(x)), tag, "columns");
    return command(0x2b, y, sizeof(y));
}

void align_area(lv_event_t *event)
{
    auto *a = static_cast<lv_area_t *>(lv_event_get_param(event));
    a->x1 &= ~1;
    a->y1 &= ~1;
    a->x2 |= 1;
    a->y2 |= 1;
}

void flush(lv_display_t *, const lv_area_t *area, uint8_t *pixels)
{
#ifdef REMOTE14_SELFTEST
    ++strips;
#endif
    // Do not recycle a DMA strip until the final SPI transaction completes.
    size_t count = lv_area_get_size(area);
    lv_draw_sw_rgb565_swap(pixels, count);
    ESP_ERROR_CHECK(window(*area));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(io, 0x32002c00, pixels, count * 2));
}

bool sent(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *context)
{
    lv_display_flush_ready(static_cast<lv_display_t *>(context));
    return false;
}
}

#ifdef REMOTE14_SELFTEST
unsigned selftest::finish_display()
{
    // ESP-IDF 5.4.2 SPI IO drains all queued transfers before a parameter
    // transaction. A negative command with no payload sends nothing.
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(io, -1, nullptr, 0));
    return strips;
}
#endif

esp_err_t configure_panel_io(lv_display_t *display)
{
    spi_bus_config_t bus{};
    bus.sclk_io_num = 0;
    bus.data0_io_num = 1;
    bus.data1_io_num = 2;
    bus.data2_io_num = 3;
    bus.data3_io_num = 4;
    bus.max_transfer_sz = strip_bytes;
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), tag, "SPI2");
    esp_lcd_panel_io_spi_config_t cfg{};
    cfg.cs_gpio_num = 15;
    cfg.dc_gpio_num = -1;
    cfg.pclk_hz = 40000000;
    cfg.trans_queue_depth = 2;
    cfg.lcd_cmd_bits = 32;
    cfg.lcd_param_bits = 8;
    cfg.flags.quad_mode = true;
    cfg.on_color_trans_done = sent;
    cfg.user_ctx = display;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI2_HOST, &cfg, &io), tag, "QSPI");
    return ESP_OK;
}

esp_err_t start_panel(lv_display_t *display)
{
    ESP_LOGI(tag, "Sending sleep out");

    ESP_RETURN_ON_ERROR(command(0x11), tag, "sleep out");
    vTaskDelay(pdMS_TO_TICKS(600));
    // Waveshare C6 sequence, RGB565, rotated to match the touch transform.
    constexpr uint8_t init[][2] = {
        {0xfe, 0x20}, {0x19, 0x10}, {0x1c, 0xa0}, {0xfe, 0}, {0xc4, 0x80},
        {0x3a, 0x55}, {0x35, 0}, {0x36, 0x30}, {0x53, 0x20}, {0x51, 0x60}, {0x63, 0xff}
    };
    for (const auto &pair : init)
        ESP_RETURN_ON_ERROR(command(pair[0], &pair[1], 1), tag, "register %x", pair[0]);
    ESP_RETURN_ON_ERROR(window({0, 0, 479, 479}), tag, "window");
    ESP_RETURN_ON_ERROR(command(0x29), tag, "display on");
    vTaskDelay(pdMS_TO_TICKS(100));
    ESP_LOGI(tag, "Display on command sent (480x480 RGB565, brightness 0x60)");
    lv_display_add_event_cb(display, align_area, LV_EVENT_INVALIDATE_AREA, nullptr);
    lv_display_set_flush_cb(display, flush);
    return ESP_OK;
}
}
