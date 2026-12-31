#if defined(ESP_PLATFORM)

// Based on LilyGO's RM67162 driver (rm67162.cpp in the examples of
// https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED), MIT License,
// Copyright (c) 2023 Xinyuan-LilyGO.

#include <assert.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "panel_driver.h"

#ifndef LCD_SPI_CLOCK_HZ
#define LCD_SPI_CLOCK_HZ       75000000
#endif
#define LCD_SPI_MODE        0
#define LCD_SPI_HOST        SPI2_HOST

#define LCD_WIDTH           240
#define LCD_HEIGHT          536
#define LCD_MAX_PIXELS_PER_TRANSFER       ((LCD_WIDTH / 2) * (LCD_HEIGHT / 4))

#define LCD_RES				17
#define LCD_CS              6
#define LCD_MOSI            18
#define LCD_SCK             47

#define LCD_QSPI_D0			18
#define LCD_QSPI_D1			7
#define LCD_QSPI_D2			48
#define LCD_QSPI_D3         5

// The panel's power on V2.0 boards (the green LED on V1.0).
#define LCD_POWER           38
#define LCD_TE              9

#define LCD_MADCTL          0x36
#define LCD_MAD_RGB         0x00
#define LCD_MAD_MX          0x40
#define LCD_MAD_MY          0x80
#define LCD_MAD_MV          0x20

typedef struct
{
    uint8_t cmd;
    uint8_t data[4];
    uint8_t len;
} lcd_cmd_t;

static const char TAG[] = "panel_rm67162";
static spi_device_handle_t spi;
// Set by rm67162_start once the panel is on, though it can be asleep since.
static bool started;

// The transactions of the last rm67162_send, sent in the background: rm67162_wait
// collects them. Within the device's queue_size; a 536x240 frame takes 8.
#define LCD_MAX_TRANSFERS 16
static spi_transaction_ext_t transfers[LCD_MAX_TRANSFERS];
static uint32_t transfers_pending = 0;
// The last pixels couldn't all be queued: logged once until they are.
static bool transfers_failing = false;

static void rm67162_wait(void);

// Returns a failure having logged it.
static esp_err_t rm67162_send_command(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    // A polling transaction can't go while queued ones are still being sent.
    rm67162_wait();
    gpio_set_level((gpio_num_t)LCD_CS, 0);
    spi_transaction_t t = {
        .flags = SPI_TRANS_MULTILINE_CMD | SPI_TRANS_MULTILINE_ADDR,
        .cmd = 0x02,
        .addr = (uint64_t)cmd << 8,
    };
    if (len != 0)
    {
        t.tx_buffer = data;
        t.length = 8 * len;
    }
    else
    {
        t.tx_buffer = NULL;
        t.length = 0;
    }
    const esp_err_t error = spi_device_polling_transmit(spi, &t);
    gpio_set_level((gpio_num_t)LCD_CS, 1);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "command 0x%02x wasn't sent (%s)", cmd, esp_err_to_name(error));
    }
    return error;
}

// The MADCTL rm67162_turn last sent, which rm67162_reset sends again.
static uint8_t madctl = LCD_MAD_RGB;

// The panel's brightness by default (Write Display Brightness, 0x51): LilyGO's.
#define LCD_DEFAULT_BRIGHTNESS 0xd0
// The brightness rm67162_set_brightness last sent, which rm67162_reset sends again.
static uint8_t brightness = LCD_DEFAULT_BRIGHTNESS;

// Resets the panel and sends its settings: to start it, and to turn it on again, as the panel
// didn't light after Sleep Out and Display on alone (on a V1.0 board). Returns the first failure.
static esp_err_t rm67162_reset(void)
{
    gpio_set_level((gpio_num_t)LCD_RES, 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    gpio_set_level((gpio_num_t)LCD_RES, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    // LilyGO's sequence since February 2024 (rm67162_cmd in LilyGo-AMOLED-Series'
    // initSequence.cpp), which sets the panel's supply voltages on pages 5 and 1 (0xFE
    // selects the page). Its MADCTL is rm67162_turn's, and its brightness
    // rm67162_set_brightness's, sent once the picture is on.
    const static lcd_cmd_t rm67162_init[] = {
        { 0xfe, { 0x00 }, 1 }, // Page 0
        { 0x11, { 0 }, 0 },    // Sleep Out
        { 0xfe, { 0x05 }, 1 }, // Page 5
        { 0x05, { 0x05 }, 1 }, // ELVSS -3.95 V
        { 0xfe, { 0x01 }, 1 }, // Page 1
        { 0x73, { 0x25 }, 1 }, // OVSS -4.0 V
        { 0xfe, { 0x00 }, 1 }, // Page 0
        // { 0x44, { 0x01, 0x66 }, 2 }, // Set_Tear_Scanline
        { 0x35, { 0x00 }, 1 }, // TE ON, at the vertical blank alone (te_pin)
        // { 0x34, { 0x00 }, 1 }, // TE OFF
        { 0x3a, { 0x55 }, 1 }, // Interface Pixel Format 16bit/pixel
        // { 0x3a, { 0x66 }, 1 }, // Interface Pixel Format 18bit/pixel
        // { 0x3a, { 0x77 }, 1 }, // Interface Pixel Format 24bit/pixel
        { LCD_MADCTL, { 0 }, 1 }, // madctl
        { 0x51, { 0x00 }, 1 }, // Write Display Brightness MAX_VAL=0xff
        { 0x29, { 0 }, 0 },    // Display on
    };

    // 120 ms after Sleep Out and Display on, as LilyGO waits.
    for (uint32_t i = 0; i < sizeof(rm67162_init) / sizeof(lcd_cmd_t); i++)
    {
        const lcd_cmd_t *command = &rm67162_init[i];
        const esp_err_t error = rm67162_send_command(command->cmd, command->cmd == LCD_MADCTL ? &madctl : command->data, command->len);
        if (error != ESP_OK)
        {
            return error;
        }
        if (command->cmd == 0x11 || command->cmd == 0x29)
        {
            vTaskDelay(pdMS_TO_TICKS(120));
        }
    }
    return rm67162_send_command(0x51, &brightness, 1); // Write Display Brightness
}

// Makes a pin an output at level, as the panel's power, CS and reset are.
static esp_err_t rm67162_output(int32_t pin, uint32_t level)
{
    gpio_config_t config = {};
    config.pin_bit_mask = 1ull << pin;
    config.mode = GPIO_MODE_OUTPUT;
    const esp_err_t error = gpio_config(&config);
    return error != ESP_OK ? error : gpio_set_level((gpio_num_t)pin, level);
}

static esp_err_t rm67162_start(bool landscape)
{
    SR_UNUSED(landscape);
    if (started)
    {
        return rm67162_reset();
    }
    ESP_RETURN_ON_ERROR(rm67162_output(LCD_POWER, 1), TAG, "the panel's power can't be turned on");
    // CS high (idle) until a transfer; reset low until rm67162_reset lets the panel out of it.
    ESP_RETURN_ON_ERROR(rm67162_output(LCD_CS, 1), TAG, "the panel's CS can't be an output");
    ESP_RETURN_ON_ERROR(rm67162_output(LCD_RES, 0), TAG, "the panel can't be reset");

    spi_bus_config_t buscfg = {
        .data0_io_num = LCD_QSPI_D0,
        .data1_io_num = LCD_QSPI_D1,
        .sclk_io_num = LCD_SCK,
        .data2_io_num = LCD_QSPI_D2,
        .data3_io_num = LCD_QSPI_D3,
        .max_transfer_sz = LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8,
        .flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "the SPI bus can't be started");

    spi_device_interface_config_t devcfg = {
        .command_bits = 8,
        .address_bits = 24,
        .mode = LCD_SPI_MODE,
        .clock_speed_hz = LCD_SPI_CLOCK_HZ,
        .spics_io_num = -1,
        .flags = SPI_DEVICE_HALFDUPLEX,
        .queue_size = 17,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(LCD_SPI_HOST, &devcfg, &spi), TAG, "the SPI bus can't take the panel");
    const esp_err_t error = rm67162_reset();
    started = error == ESP_OK;
    return error;
}

static esp_err_t rm67162_turn(sr_display_rotation_t rotation)
{
    switch (rotation)
    {
    case sr_display_rotation_90: // Landscape (Portrait + 90)
        madctl = LCD_MAD_RGB | LCD_MAD_MX | LCD_MAD_MV;
        break;
    case sr_display_rotation_180: // Inverted portrait
        madctl = LCD_MAD_RGB | LCD_MAD_MX | LCD_MAD_MY;
        break;
    case sr_display_rotation_270: // Inverted landscape
        madctl = LCD_MAD_RGB | LCD_MAD_MY | LCD_MAD_MV;
        break;
    default: // Portrait
        madctl = LCD_MAD_RGB;
        break;
    }
    return rm67162_send_command(LCD_MADCTL, &madctl, 1);
}

// Sets the window (inclusive) the next pixels go to.
static void rm67162_set_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    lcd_cmd_t commands[3] = {
        { 0x2a, { (uint8_t)(x1 >> 8), (uint8_t)(x1), (uint8_t)(x2 >> 8), (uint8_t)(x2) }, 4 },
        { 0x2b, { (uint8_t)(y1 >> 8), (uint8_t)(y1), (uint8_t)(y2 >> 8), (uint8_t)(y2) }, 4 },
        { 0x2c, { 0 }, 0 },
    };

    for (uint32_t i = 0; i < sizeof(commands) / sizeof(lcd_cmd_t); i++)
    {
        rm67162_send_command(commands[i].cmd, commands[i].data, commands[i].len);
    }
}

// Pixels that can't be queued are dropped, and the panel keeps what it had there: rm67162_wait
// would wait for them for ever.
static void rm67162_send(sr_pixel_t *pixels, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    rm67162_wait();
    rm67162_set_window(x, y, x + w - 1, y + h - 1);
    const sr_pixel_t *data = pixels;
    uint32_t len = (uint32_t)w * h;
    gpio_set_level((gpio_num_t)LCD_CS, 0);

    // Queue every transaction at once: the SPI driver sends them one after another from
    // its interrupt, and CS stays low until rm67162_wait has them all back.
    bool first_send = true;
    esp_err_t error = ESP_OK;
    while (len > 0)
    {
        size_t chunk_size = len;
        if (chunk_size > LCD_MAX_PIXELS_PER_TRANSFER)
        {
            chunk_size = LCD_MAX_PIXELS_PER_TRANSFER;
        }

        assert(transfers_pending < LCD_MAX_TRANSFERS);
        spi_transaction_ext_t *t = &transfers[transfers_pending];
        *t = (spi_transaction_ext_t){};
        if (first_send)
        {
            t->base.flags = SPI_TRANS_MODE_QIO;
            t->base.cmd = 0x32;
            t->base.addr = 0x002C00;
            first_send = false;
        }
        else
        {
            t->base.flags = SPI_TRANS_MODE_QIO |
                            SPI_TRANS_VARIABLE_CMD |
                            SPI_TRANS_VARIABLE_ADDR |
                            SPI_TRANS_VARIABLE_DUMMY;
        }

        t->base.tx_buffer = data;
        t->base.length = chunk_size * 16;

        error = spi_device_queue_trans(spi, &t->base, portMAX_DELAY);
        if (error != ESP_OK)
        {
            break;
        }
        ++transfers_pending;

        data += chunk_size;
        len -= chunk_size;
    }
    if (error != ESP_OK && !transfers_failing)
    {
        ESP_LOGE(TAG, "pixels not sent (%s)", esp_err_to_name(error));
    }
    transfers_failing = error != ESP_OK;
    if (transfers_pending == 0)
    {
        gpio_set_level((gpio_num_t)LCD_CS, 1);
    }
}

static void rm67162_wait(void)
{
    if (transfers_pending == 0)
    {
        return;
    }
    for (; transfers_pending > 0; --transfers_pending)
    {
        spi_transaction_t *result;
        ESP_ERROR_CHECK(spi_device_get_trans_result(spi, &result, portMAX_DELAY));
    }
    gpio_set_level((gpio_num_t)LCD_CS, 1);
}

static void rm67162_set_on(bool on)
{
    if (on)
    {
        rm67162_reset();
        return;
    }
    rm67162_send_command(0x28, NULL, 0); // Display off
    rm67162_send_command(0x10, NULL, 0); // Sleep in
}

static void rm67162_set_brightness(int32_t level)
{
    assert(level <= 255);
    brightness = level < 0 ? LCD_DEFAULT_BRIGHTNESS : (uint8_t)level;
    rm67162_send_command(0x51, &brightness, 1); // Write Display Brightness
}

const panel_driver_t sr_esp32_panel_rm67162 = {
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .te_pin = LCD_TE,
    .start = &rm67162_start,
    .turn = &rm67162_turn,
    .create_display = NULL,
    .send = &rm67162_send,
    .wait = &rm67162_wait,
    .set_on = &rm67162_set_on,
    .set_brightness = &rm67162_set_brightness,
};

#endif
