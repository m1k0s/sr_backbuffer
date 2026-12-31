// A 240x320 panel with an ST7789 on SPI. Set the pins to how yours is wired, and the size, the gap,
// the inversion and the colour order to what your panel needs.

#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_err.h>
#include <esp_lcd_io_spi.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_st7789.h>
#include "panel.h"
#include "sr_esp32.h"

#if defined(SR_PIXEL_RGB565)
#error "SPI sends a pixel's low byte first in this format, and the panel takes the high one first: choose RGB565, high byte first, in menuconfig"
#endif

#define WIDTH 240
#define HEIGHT 320

#define PIN_CLOCK 6
#define PIN_DATA 7
#define PIN_CS 10
#define PIN_DC 3
#define PIN_RESET 4
#define PIN_BACKLIGHT 5

panel_t panel_start(void)
{
    const gpio_config_t backlight = { .pin_bit_mask = BIT64(PIN_BACKLIGHT), .mode = GPIO_MODE_OUTPUT };
    ESP_ERROR_CHECK(gpio_config(&backlight));
    ESP_ERROR_CHECK(gpio_set_level(PIN_BACKLIGHT, 0));

    const spi_bus_config_t bus_config =
    {
        .sclk_io_num = PIN_CLOCK,
        .mosi_io_num = PIN_DATA,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        // A band: the display sends one at a time.
        .max_transfer_sz = WIDTH * SR_ESP32_BAND_ROWS * sizeof(sr_pixel_t),
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus_config, SPI_DMA_CH_AUTO));

    panel_t started = { .width = WIDTH, .height = HEIGHT };
    const esp_lcd_panel_io_spi_config_t io_config =
    {
        .cs_gpio_num = PIN_CS,
        .dc_gpio_num = PIN_DC,
        .pclk_hz = 40 * 1000 * 1000,
        // A band over 32 KB, as a wider panel's would be, is sent in parts, each a place in the queue.
        .trans_queue_depth = 4,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_config, &started.io));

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
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(started.panel, true));
    ESP_ERROR_CHECK(gpio_set_level(PIN_BACKLIGHT, 1));
    return started;
}
