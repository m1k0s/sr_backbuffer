#if defined(LCD_ST7789)

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "lcd.h"

// The LilyGO T-Display-S3's 1.9" 170x320 IPS panel: an ST7789 on an 8-bit parallel (Intel
// 8080) bus, sent to through the ESP32-S3's LCD peripheral (ESP-IDF's esp_lcd I80 panel IO,
// which sends by DMA). The initialisation is LilyGO's (the lv_demos example in
// https://github.com/Xinyuan-LilyGO/T-Display-S3, MIT License, Copyright (c) 2022
// Xinyuan-LilyGO), for the newer of the board's two panels, which the older takes too.

// The panel's write clock. esp_lcd divides 80 MHz (the 160 MHz source, halved) by a whole
// number, rounding the divider down, so the clocks it gives are 40, 26.7, 20, 16, 13.3 MHz
// and so on. Each pixel takes two cycles: a whole frame takes 6.9 ms at 16 MHz. The ST7789's
// datasheet allows 15 (a 66 ns write cycle); 16 is clean, 13.3 would be within it. LilyGO's
// esp_lcd examples use 6.5 MHz. Tried: at 20 MHz (5.5 ms a frame) the panel now and then lost
// a byte, in bursts of about 250 ms every few seconds (the frame rate beating against the
// panel's refresh, probably), and the rest of each frame came out with its pixels' bytes
// swapped: the right shapes in the wrong colours. At 40 MHz it stopped taking frames after a
// while, and after a reset didn't come on at all.
#ifndef LCD_PCLK_HZ
#define LCD_PCLK_HZ (16 * 1000 * 1000)
#endif

#define LCD_WIDTH 170
#define LCD_HEIGHT 320
// The panel's columns are the middle 170 of the controller's 240 (35 on either side).
#define LCD_GAP 35
// A frame is sent as one transaction.
#define LCD_MAX_TRANSFER_BYTES (LCD_WIDTH * LCD_HEIGHT * 2)

#define LCD_POWER_GPIO GPIO_NUM_15
#define LCD_BACKLIGHT_GPIO GPIO_NUM_38
#define LCD_RES_GPIO GPIO_NUM_5
#define LCD_CS_GPIO GPIO_NUM_6
#define LCD_DC_GPIO GPIO_NUM_7
#define LCD_WR_GPIO GPIO_NUM_8
#define LCD_RD_GPIO GPIO_NUM_9
#define LCD_DATA0_GPIO GPIO_NUM_39
#define LCD_DATA1_GPIO GPIO_NUM_40
#define LCD_DATA2_GPIO GPIO_NUM_41
#define LCD_DATA3_GPIO GPIO_NUM_42
#define LCD_DATA4_GPIO GPIO_NUM_45
#define LCD_DATA5_GPIO GPIO_NUM_46
#define LCD_DATA6_GPIO GPIO_NUM_47
#define LCD_DATA7_GPIO GPIO_NUM_48

#define LCD_MADCTL 0x36
#define LCD_MAD_MY 0x80
#define LCD_MAD_MX 0x40
#define LCD_MAD_MV 0x20

typedef struct
{
    uint8_t command;
    uint8_t data[14];
    uint8_t length;
} lcd_command_t;

static esp_lcd_panel_io_handle_t s_io;
static bool s_initialized;
// Given by the LCD peripheral's interrupt as each transfer of lcd_push_colors_async ends.
static SemaphoreHandle_t s_transfer_done;
static uint32_t s_transfers_pending = 0;
// Set by lcd_set_rotation: whether the panel's columns run along y (and so does the gap).
static bool s_exchanged;

static bool lcd_transfer_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_transfer_done, &woken);
    return woken == pdTRUE;
}

static void lcd_send_command(uint8_t command, const uint8_t *data, size_t length)
{
    // The panel IO waits for queued transfers before it sends a command, but lcd_wait has
    // to see them end.
    lcd_wait();
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_io, command, length > 0 ? data : NULL, length));
}

static void lcd_send_address(uint8_t command, uint16_t start, uint16_t end)
{
    const uint8_t data[] = {
        (uint8_t)(start >> 8), (uint8_t)start,
        (uint8_t)(end >> 8), (uint8_t)end,
    };
    lcd_send_command(command, data, sizeof(data));
}

static void lcd_output(gpio_num_t gpio, uint32_t level)
{
    const gpio_config_t config = {
        .pin_bit_mask = (uint64_t)1 << gpio,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    ESP_ERROR_CHECK(gpio_set_level(gpio, level));
}

// The backlight's driver (an AW9364) has 16 levels, which pulses on its pin step through: on,
// it starts at the brightest (16), and each low pulse (0.5 to 500 us) steps it one dimmer, from
// 1 back to 16. Low for over 2.5 ms turns it off. As LilyGO's factory example sets it.
#define LCD_BACKLIGHT_LEVELS 16
// The level lcd_set_brightness asked for, 0 for off, which lcd_wake turns the backlight on at.
static uint32_t s_backlight_level = LCD_BACKLIGHT_LEVELS;
// The level the backlight is at now, 0 while it is off.
static uint32_t s_backlight_now = 0;

// Turns the backlight to a level, 0 for off.
static void lcd_backlight(uint32_t level)
{
    if (level == 0)
    {
        ESP_ERROR_CHECK(gpio_set_level(LCD_BACKLIGHT_GPIO, 0));
        esp_rom_delay_us(3000);
        s_backlight_now = 0;
        return;
    }
    if (s_backlight_now == 0)
    {
        ESP_ERROR_CHECK(gpio_set_level(LCD_BACKLIGHT_GPIO, 1));
        esp_rom_delay_us(30);
        s_backlight_now = LCD_BACKLIGHT_LEVELS;
    }
    const uint32_t pulses = (s_backlight_now + LCD_BACKLIGHT_LEVELS - level) % LCD_BACKLIGHT_LEVELS;
    // No interrupt between: a pulse held low too long turns the backlight off.
    static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    taskENTER_CRITICAL(&mux);
    for (uint32_t i = 0; i < pulses; ++i)
    {
        gpio_set_level(LCD_BACKLIGHT_GPIO, 0);
        esp_rom_delay_us(1);
        gpio_set_level(LCD_BACKLIGHT_GPIO, 1);
        esp_rom_delay_us(1);
    }
    taskEXIT_CRITICAL(&mux);
    s_backlight_now = level;
}

void lcd_init(void)
{
    if (s_initialized)
    {
        return;
    }

    // The panel's power (needed on battery) and read strobe (idle high: only written to).
    lcd_output(LCD_POWER_GPIO, 1);
    lcd_output(LCD_RD_GPIO, 1);
    lcd_output(LCD_BACKLIGHT_GPIO, 0);

    s_transfer_done = xSemaphoreCreateCounting(1, 0);
    assert(s_transfer_done != NULL);

    esp_lcd_i80_bus_handle_t bus = NULL;
    const esp_lcd_i80_bus_config_t bus_config = {
        .dc_gpio_num = LCD_DC_GPIO,
        .wr_gpio_num = LCD_WR_GPIO,
        .clk_src = LCD_CLK_SRC_PLL160M,
        .data_gpio_nums = {
            LCD_DATA0_GPIO, LCD_DATA1_GPIO, LCD_DATA2_GPIO, LCD_DATA3_GPIO,
            LCD_DATA4_GPIO, LCD_DATA5_GPIO, LCD_DATA6_GPIO, LCD_DATA7_GPIO,
        },
        .bus_width = 8,
        .max_transfer_bytes = LCD_MAX_TRANSFER_BYTES,
    };
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus_config, &bus));

    const esp_lcd_panel_io_i80_config_t io_config = {
        .cs_gpio_num = LCD_CS_GPIO,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 1,
        .on_color_trans_done = &lcd_transfer_done,
        .user_ctx = NULL,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .dc_levels = {
            .dc_idle_level = 0,
            .dc_cmd_level = 0,
            .dc_dummy_level = 0,
            .dc_data_level = 1,
        },
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(bus, &io_config, &s_io));

    lcd_output(LCD_RES_GPIO, 0);
    esp_rom_delay_us(10000);
    ESP_ERROR_CHECK(gpio_set_level(LCD_RES_GPIO, 1));
    esp_rom_delay_us(120000);

    static const lcd_command_t st7789_init[] = {
        { 0x3A, { 0x55 }, 1 }, // Interface pixel format: 16 bits a pixel
        { 0xB2, { 0x0B, 0x0B, 0x00, 0x33, 0x33 }, 5 }, // Porch setting
        { 0xB7, { 0x75 }, 1 }, // Gate control
        { 0xBB, { 0x28 }, 1 }, // VCOM setting
        { 0xC0, { 0x2C }, 1 }, // LCM control
        { 0xC2, { 0x01 }, 1 }, // VDV and VRH command enable
        { 0xC3, { 0x1F }, 1 }, // VRH set
        { 0xC6, { 0x13 }, 1 }, // Frame rate control in normal mode
        { 0xD0, { 0xA7 }, 1 }, // Power control 1 (as LilyGO's, which sends both)
        { 0xD0, { 0xA4, 0xA1 }, 2 },
        { 0xD6, { 0xA1 }, 1 },
        { 0xE0, { 0xF0, 0x05, 0x0A, 0x06, 0x06, 0x03, 0x2B, 0x32, 0x43, 0x36, 0x11, 0x10, 0x2B, 0x32 }, 14 }, // Positive gamma
        { 0xE1, { 0xF0, 0x08, 0x0C, 0x0B, 0x09, 0x24, 0x2B, 0x22, 0x43, 0x38, 0x15, 0x16, 0x2F, 0x37 }, 14 }, // Negative gamma
        { 0x21, { 0 }, 0 }, // Display inversion on: the IPS panel shows inverted colours
    };

    lcd_send_command(0x11, NULL, 0); // Sleep out
    esp_rom_delay_us(120000);
    for (uint32_t i = 0; i < sizeof(st7789_init) / sizeof(st7789_init[0]); i++)
    {
        lcd_send_command(st7789_init[i].command, st7789_init[i].data, st7789_init[i].length);
    }

    s_initialized = true;
    lcd_set_rotation(LCD_ROTATION_0, NULL, NULL);
    lcd_send_command(0x29, NULL, 0); // Display on
    lcd_backlight(s_backlight_level);
}

lcd_rotation_t lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height)
{
    uint8_t madctl = 0;
    switch (r & 3)
    {
    case LCD_ROTATION_90:
        madctl = LCD_MAD_MX | LCD_MAD_MV;
        break;
    case LCD_ROTATION_180:
        madctl = LCD_MAD_MX | LCD_MAD_MY;
        break;
    case LCD_ROTATION_270:
        madctl = LCD_MAD_MY | LCD_MAD_MV;
        break;
    default:
        break;
    }
    s_exchanged = (madctl & LCD_MAD_MV) != 0;
    lcd_send_command(LCD_MADCTL, &madctl, 1);

    if (width != NULL)
    {
        *width = s_exchanged ? LCD_HEIGHT : LCD_WIDTH;
    }
    if (height != NULL)
    {
        *height = s_exchanged ? LCD_WIDTH : LCD_HEIGHT;
    }
    return (lcd_rotation_t)(r & 3);
}

void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    const uint16_t x_gap = s_exchanged ? 0 : LCD_GAP;
    const uint16_t y_gap = s_exchanged ? LCD_GAP : 0;
    lcd_send_address(0x2A, x1 + x_gap, x2 + x_gap);
    lcd_send_address(0x2B, y1 + y_gap, y2 + y_gap);
}

// Sends the pixels with the memory write command (0x2C) as one DMA transfer straight from
// data, which must be DMA capable and already in the panel's byte order (SR_PIXEL_RGB565_SWAPPED:
// the bus sends bytes in memory order and the panel takes the high one first).
void lcd_push_colors_async(uint16_t *data, uint32_t len)
{
    lcd_wait();
    if (data == NULL || len == 0)
    {
        return;
    }
    assert(len * 2 <= LCD_MAX_TRANSFER_BYTES);
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(s_io, 0x2C, data, len * 2));
    ++s_transfers_pending;
}

void lcd_push_colors(uint16_t *data, uint32_t len)
{
    lcd_push_colors_async(data, len);
    lcd_wait();
}

int32_t lcd_te_pin(void)
{
    // LilyGO's T-Display-S3 doesn't wire the panel's TE.
    return -1;
}

void lcd_wait(void)
{
    for (; s_transfers_pending > 0; --s_transfers_pending)
    {
        xSemaphoreTake(s_transfer_done, portMAX_DELAY);
    }
}

void lcd_sleep(void)
{
    if (!s_initialized)
    {
        return;
    }

    lcd_send_command(0x28, NULL, 0); // Display off
    lcd_send_command(0x10, NULL, 0); // Sleep in
    esp_rom_delay_us(120000);
    lcd_backlight(0);
}

void lcd_wake(void)
{
    if (!s_initialized)
    {
        return;
    }

    lcd_send_command(0x11, NULL, 0); // Sleep out
    esp_rom_delay_us(120000);
    lcd_send_command(0x29, NULL, 0); // Display on
    lcd_backlight(s_backlight_level);
}

// 1 to 255 spread over the backlight's levels 1 to 16.
void lcd_set_brightness(int32_t level)
{
    assert(level <= 255);
    s_backlight_level = level < 0 ? LCD_BACKLIGHT_LEVELS
        : level == 0 ? 0
        : 1 + (uint32_t)(level - 1) * (LCD_BACKLIGHT_LEVELS - 1) / 254;
    if (s_initialized)
    {
        lcd_backlight(s_backlight_level);
    }
}

// The panel exchanges rows and columns (lcd_set_rotation gives every rotation): no column
// windows.
uint16_t lcd_column_window_width(void)
{
    return 0;
}

void lcd_columns_begin(void)
{
    assert(false);
}

void lcd_columns_end(void)
{
    assert(false);
}

uint16_t *lcd_columns_buffer(void)
{
    assert(false);
    return NULL;
}

void lcd_columns_push(uint16_t)
{
    assert(false);
}

#endif
