// The panel of LilyGO's T-Display-S3, a 170x320 ST7789 on an 8-bit parallel bus, turned to landscape.

#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_st7789.h>
#include "panel.h"
#include "sr_esp32.h"

#define WIDTH 320
#define HEIGHT 170
// The panel is the middle 170 of the controller's 240 columns, which are rows in landscape.
#define GAP 35

#define PIN_POWER 15
#define PIN_BACKLIGHT 38
#define PIN_RESET 5
#define PIN_CS 6
#define PIN_DC 7
#define PIN_WR 8
#define PIN_RD 9

panel_t panel_start(void)
{
    // The panel's power is on, its read strobe idle, as it is only written to, and its backlight off.
    const gpio_config_t pins =
    {
        .pin_bit_mask = BIT64(PIN_POWER) | BIT64(PIN_RD) | BIT64(PIN_BACKLIGHT),
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&pins));
    ESP_ERROR_CHECK(gpio_set_level(PIN_BACKLIGHT, 0));
    ESP_ERROR_CHECK(gpio_set_level(PIN_POWER, 1));
    ESP_ERROR_CHECK(gpio_set_level(PIN_RD, 1));

    esp_lcd_i80_bus_handle_t bus;
    const esp_lcd_i80_bus_config_t bus_config =
    {
        .dc_gpio_num = PIN_DC,
        .wr_gpio_num = PIN_WR,
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .data_gpio_nums = { 39, 40, 41, 42, 45, 46, 47, 48 },
        .bus_width = 8,
        // A band at least: the display sends one at a time.
        .max_transfer_bytes = WIDTH * SR_ESP32_BAND_ROWS * sizeof(sr_pixel_t),
    };
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus_config, &bus));

    panel_t started = { .width = WIDTH, .height = HEIGHT };
    const esp_lcd_panel_io_i80_config_t io_config =
    {
        .cs_gpio_num = PIN_CS,
        // The panel loses bytes at 20 MHz.
        .pclk_hz = 16 * 1000 * 1000,
        .trans_queue_depth = 1,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .dc_levels = { .dc_data_level = 1 },
#if defined(SR_PIXEL_RGB565)
        // The panel takes the high byte of a pixel first, and this format has it second.
        .flags = { .swap_color_bytes = 1 },
#endif
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(bus, &io_config, &started.io));

    const esp_lcd_panel_dev_config_t panel_config =
    {
        .reset_gpio_num = PIN_RESET,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(started.io, &panel_config, &started.panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(started.panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(started.panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(started.panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(started.panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(started.panel, true, false));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(started.panel, 0, GAP));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(started.panel, true));
    ESP_ERROR_CHECK(gpio_set_level(PIN_BACKLIGHT, 1));
    return started;
}
