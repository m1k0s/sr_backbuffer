#if defined(ESP_PLATFORM)

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_err.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_st7789.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>

#include "panel_driver.h"
#include "sr_esp32.h"

// The LilyGO T-Display-S3's 1.9" 170x320 IPS panel: an ST7789 on an 8-bit parallel (Intel
// 8080) bus, sent to through the ESP32-S3's LCD peripheral (ESP-IDF's esp_lcd I80 panel IO,
// which sends by DMA). ESP-IDF's own ST7789 driver, on that IO, turns the picture and takes the
// display's bitmaps (sr_esp32_display_create). The initialisation is LilyGO's (the lv_demos
// example in https://github.com/Xinyuan-LilyGO/T-Display-S3, MIT License, Copyright (c) 2022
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

typedef struct
{
    uint8_t command;
    uint8_t data[14];
    uint8_t length;
} lcd_command_t;

static const char TAG[] = "panel_st7789";
static esp_lcd_panel_io_handle_t s_io;
static esp_lcd_panel_handle_t s_panel;
// Set by st7789_start once the panel is on, though it can be asleep since.
static bool s_started;

// Sends a command once the pixels being sent have been. Returns a failure having logged it.
static esp_err_t st7789_send_command(uint8_t command, const uint8_t *data, size_t length)
{
    const esp_err_t error = esp_lcd_panel_io_tx_param(s_io, command, length > 0 ? data : NULL, length);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "command 0x%02x wasn't sent (%s)", command, esp_err_to_name(error));
    }
    return error;
}

static esp_err_t st7789_output(gpio_num_t gpio, uint32_t level)
{
    const gpio_config_t config = {
        .pin_bit_mask = (uint64_t)1 << gpio,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    const esp_err_t error = gpio_config(&config);
    return error != ESP_OK ? error : gpio_set_level(gpio, level);
}

// The backlight's driver (an AW9364) has 16 levels, which pulses on its pin step through: on,
// it starts at the brightest (16), and each low pulse (0.5 to 500 us) steps it one dimmer, from
// 1 back to 16. Low for over 2.5 ms turns it off. As LilyGO's factory example sets it.
#define LCD_BACKLIGHT_LEVELS 16
// The level st7789_set_brightness asked for, 0 for off, which st7789_set_on turns the backlight on at.
static uint32_t s_backlight_level = LCD_BACKLIGHT_LEVELS;
// The level the backlight is at now, 0 while it is off.
static uint32_t s_backlight_now = 0;

// Turns the backlight to a level, 0 for off.
static void st7789_backlight(uint32_t level)
{
    if (level == 0)
    {
        gpio_set_level(LCD_BACKLIGHT_GPIO, 0);
        esp_rom_delay_us(3000);
        s_backlight_now = 0;
        return;
    }
    if (s_backlight_now == 0)
    {
        gpio_set_level(LCD_BACKLIGHT_GPIO, 1);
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

static esp_err_t st7789_turn(sr_display_rotation_t rotation)
{
    const bool exchanged = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_270;
    const bool mirror_x = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_180;
    const bool mirror_y = rotation == sr_display_rotation_180 || rotation == sr_display_rotation_270;
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(s_panel, exchanged), TAG, "the panel's rows and columns can't be exchanged");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(s_panel, mirror_x, mirror_y), TAG, "the panel can't be mirrored");
    return esp_lcd_panel_set_gap(s_panel, exchanged ? 0 : LCD_GAP, exchanged ? LCD_GAP : 0);
}

static sr_display_t *st7789_create_display(uint16_t width, uint16_t height, uint16_t band_rows, sr_allocator_t allocator)
{
    // One core: the platform starts the worker thread, whichever panel it has.
    return sr_esp32_display_create(s_io, s_panel, width, height, .band_rows = band_rows != 0 ? band_rows : height, .one_core = true, .allocator = allocator);
}

static void st7789_set_on(bool on)
{
    if (!on)
    {
        st7789_send_command(0x28, NULL, 0); // Display off
        st7789_send_command(0x10, NULL, 0); // Sleep in
        esp_rom_delay_us(120000);
        st7789_backlight(0);
        return;
    }
    st7789_send_command(0x11, NULL, 0); // Sleep out
    esp_rom_delay_us(120000);
    st7789_send_command(0x29, NULL, 0); // Display on
    st7789_backlight(s_backlight_level);
}

// 1 to 255 spread over the backlight's levels 1 to 16.
static void st7789_set_brightness(int32_t level)
{
    assert(level <= 255);
    s_backlight_level = level < 0 ? LCD_BACKLIGHT_LEVELS
        : level == 0 ? 0
        : 1 + (uint32_t)(level - 1) * (LCD_BACKLIGHT_LEVELS - 1) / 254;
    st7789_backlight(s_backlight_level);
}

static esp_err_t st7789_start(bool landscape)
{
    SR_UNUSED(landscape);
    if (s_started)
    {
        st7789_set_on(true);
        return ESP_OK;
    }

    // The panel's power (needed on battery) and read strobe (idle high: only written to).
    ESP_RETURN_ON_ERROR(st7789_output(LCD_POWER_GPIO, 1), TAG, "the panel's power can't be turned on");
    ESP_RETURN_ON_ERROR(st7789_output(LCD_RD_GPIO, 1), TAG, "the panel's RD can't be an output");
    ESP_RETURN_ON_ERROR(st7789_output(LCD_BACKLIGHT_GPIO, 0), TAG, "the backlight's pin can't be an output");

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
    ESP_RETURN_ON_ERROR(esp_lcd_new_i80_bus(&bus_config, &bus), TAG, "the parallel bus can't be started");

    const esp_lcd_panel_io_i80_config_t io_config = {
        .cs_gpio_num = LCD_CS_GPIO,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 1,
        .on_color_trans_done = NULL,    // The display's (sr_esp32_display_create).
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
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i80(bus, &io_config, &s_io), TAG, "the parallel bus can't take the panel");

    // The panel is reset and initialised below rather than by ESP-IDF's driver, which waits less
    // after the reset than the datasheet asks and doesn't send LilyGO's settings.
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .data_endian = LCD_RGB_DATA_ENDIAN_BIG,
        .bits_per_pixel = 16,
        .flags = { .reset_active_high = 0 },
        .vendor_config = NULL,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(s_io, &panel_config, &s_panel), TAG, "no memory for the panel");

    ESP_RETURN_ON_ERROR(st7789_output(LCD_RES_GPIO, 0), TAG, "the panel can't be reset");
    esp_rom_delay_us(10000);
    gpio_set_level(LCD_RES_GPIO, 1);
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

    esp_err_t error = st7789_send_command(0x11, NULL, 0); // Sleep out
    esp_rom_delay_us(120000);
    for (uint32_t i = 0; error == ESP_OK && i < sizeof(st7789_init) / sizeof(st7789_init[0]); i++)
    {
        error = st7789_send_command(st7789_init[i].command, st7789_init[i].data, st7789_init[i].length);
    }
    if (error == ESP_OK) { error = st7789_turn(sr_display_rotation_0); }
    if (error == ESP_OK) { error = st7789_send_command(0x29, NULL, 0); } // Display on
    if (error != ESP_OK)
    {
        return error;
    }
    st7789_backlight(s_backlight_level);
    s_started = true;
    return ESP_OK;
}

const panel_driver_t sr_esp32_panel_st7789 = {
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .te_pin = -1,   // LilyGO's T-Display-S3 doesn't wire the panel's TE.
    .start = &st7789_start,
    .turn = &st7789_turn,
    .create_display = &st7789_create_display,
    .send = NULL,
    .wait = NULL,
    .set_on = &st7789_set_on,
    .set_brightness = &st7789_set_brightness,
};

#endif
