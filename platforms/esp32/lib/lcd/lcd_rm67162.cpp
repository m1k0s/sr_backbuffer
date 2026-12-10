#if defined(LCD_RM67162)

// Based on LilyGO's RM67162 driver (rm67162.cpp in the examples of
// https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED), MIT License,
// Copyright (c) 2023 Xinyuan-LilyGO.

#include <assert.h>
#include <driver/gpio.h>
#include <driver/spi_master.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "lcd.h"

#define LCD_SPI_CLOCK_HZ       75000000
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

static spi_device_handle_t spi;

// The transactions of the last lcd_push_colors_async, sent in the background: lcd_wait
// collects them. Within the device's queue_size; a 536x240 frame takes 8.
#define LCD_MAX_TRANSFERS 16
static spi_transaction_ext_t transfers[LCD_MAX_TRANSFERS];
static uint32_t transfers_pending = 0;

static void lcd_send_cmd(uint8_t cmd, const uint8_t *data, uint8_t len)
{
    // A polling transaction can't go while queued ones are still being sent.
    lcd_wait();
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
    spi_device_polling_transmit(spi, &t);
    gpio_set_level((gpio_num_t)LCD_CS, 1);
}

// The MADCTL lcd_set_rotation last sent, which lcd_wake sends again.
static uint8_t madctl = LCD_MAD_RGB;

// The panel's brightness by default (Write Display Brightness, 0x51): LilyGO's.
#define LCD_DEFAULT_BRIGHTNESS 0xd0
// The brightness lcd_set_brightness last sent, which lcd_wake sends again.
static uint8_t brightness = LCD_DEFAULT_BRIGHTNESS;

// Resets the panel and sends its settings: lcd_init's, and lcd_wake's, as the panel didn't
// light again after Sleep Out and Display on alone (on a V1.0 board).
static void lcd_reset(void)
{
    gpio_set_level((gpio_num_t)LCD_RES, 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    gpio_set_level((gpio_num_t)LCD_RES, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    // LilyGO's sequence since February 2024 (rm67162_cmd in LilyGo-AMOLED-Series'
    // initSequence.cpp), which sets the panel's supply voltages on pages 5 and 1 (0xFE
    // selects the page). Its MADCTL is lcd_set_rotation's, and its brightness
    // lcd_set_brightness's, sent once the picture is on.
    const static lcd_cmd_t rm67162_init[] = {
        { 0xfe, { 0x00 }, 1 }, // Page 0
        { 0x11, { 0 }, 0 },    // Sleep Out
        { 0xfe, { 0x05 }, 1 }, // Page 5
        { 0x05, { 0x05 }, 1 }, // ELVSS -3.95 V
        { 0xfe, { 0x01 }, 1 }, // Page 1
        { 0x73, { 0x25 }, 1 }, // OVSS -4.0 V
        { 0xfe, { 0x00 }, 1 }, // Page 0
        // { 0x44, { 0x01, 0x66 }, 2 }, // Set_Tear_Scanline
        { 0x35, { 0x00 }, 1 }, // TE ON, at the vertical blank alone (lcd_te_pin)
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
        lcd_send_cmd(command->cmd, command->cmd == LCD_MADCTL ? &madctl : command->data, command->len);
        if (command->cmd == 0x11 || command->cmd == 0x29)
        {
            vTaskDelay(pdMS_TO_TICKS(120));
        }
    }
    lcd_send_cmd(0x51, &brightness, 1); // Write Display Brightness
}

// Makes a pin an output at level, as the panel's power, CS and reset are.
static void lcd_output(int32_t pin, uint32_t level)
{
    gpio_config_t config = {};
    config.pin_bit_mask = 1ull << pin;
    config.mode = GPIO_MODE_OUTPUT;
    gpio_config(&config);
    gpio_set_level((gpio_num_t)pin, level);
}

void lcd_init(void)
{
    lcd_output(LCD_POWER, 1);
    // CS high (idle) until a transfer; reset low until lcd_reset lets the panel out of it.
    lcd_output(LCD_CS, 1);
    lcd_output(LCD_RES, 0);

    spi_bus_config_t buscfg = {
        .data0_io_num = LCD_QSPI_D0,
        .data1_io_num = LCD_QSPI_D1,
        .sclk_io_num = LCD_SCK,
        .data2_io_num = LCD_QSPI_D2,
        .data3_io_num = LCD_QSPI_D3,
        .max_transfer_sz = LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8,
        .flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t devcfg = {
        .command_bits = 8,
        .address_bits = 24,
        .mode = LCD_SPI_MODE,
        .clock_speed_hz = LCD_SPI_CLOCK_HZ,
        .spics_io_num = -1,
        .flags = SPI_DEVICE_HALFDUPLEX,
        .queue_size = 17,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_SPI_HOST, &devcfg, &spi));
    lcd_reset();
}

lcd_rotation_t lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height)
{
    uint8_t data = LCD_MAD_RGB;

    switch (r & 3)
    {
    case LCD_ROTATION_90: // Landscape (Portrait + 90)
        data |= LCD_MAD_MX | LCD_MAD_MV;
        *width = LCD_HEIGHT;
        *height = LCD_WIDTH;
        break;
    case LCD_ROTATION_180: // Inverted portrait
        data |= LCD_MAD_MX | LCD_MAD_MY;
        *width = LCD_WIDTH;
        *height = LCD_HEIGHT;
        break;
    case LCD_ROTATION_270: // Inverted landscape
        data |= LCD_MAD_MY | LCD_MAD_MV;
        *width = LCD_HEIGHT;
        *height = LCD_WIDTH;
        break;
    default: // Portrait
        *width = LCD_WIDTH;
        *height = LCD_HEIGHT;
        break;
    }

    madctl = data;
    lcd_send_cmd(LCD_MADCTL, &data, 1);
    return (lcd_rotation_t)(r & 3);
}

void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    lcd_cmd_t commands[3] = {
        { 0x2a, { (uint8_t)(x1 >> 8), (uint8_t)(x1), (uint8_t)(x2 >> 8), (uint8_t)(x2) }, 4 },
        { 0x2b, { (uint8_t)(y1 >> 8), (uint8_t)(y1), (uint8_t)(y2 >> 8), (uint8_t)(y2) }, 4 },
        { 0x2c, { 0 }, 0 },
    };

    for (uint32_t i = 0; i < sizeof(commands) / sizeof(lcd_cmd_t); i++)
    {
        lcd_send_cmd(commands[i].cmd, commands[i].data, commands[i].len);
    }
}

void lcd_push_colors_async(uint16_t *data, uint32_t len)
{
    lcd_wait();
    gpio_set_level((gpio_num_t)LCD_CS, 0);

    // Queue every transaction at once: the SPI driver sends them one after another from
    // its interrupt, and CS stays low until lcd_wait has them all back.
    bool first_send = true;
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

        ESP_ERROR_CHECK(spi_device_queue_trans(spi, &t->base, portMAX_DELAY));
        ++transfers_pending;

        data += chunk_size;
        len -= chunk_size;
    }

    if (transfers_pending == 0)
    {
        gpio_set_level((gpio_num_t)LCD_CS, 1);
    }
}

int32_t lcd_te_pin(void)
{
    return LCD_TE;
}

void lcd_wait(void)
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

void lcd_push_colors(uint16_t *data, uint32_t len)
{
    lcd_push_colors_async(data, len);
    lcd_wait();
}

void lcd_sleep(void)
{
    lcd_send_cmd(0x28, NULL, 0); // Display off
    lcd_send_cmd(0x10, NULL, 0); // Sleep in
}

void lcd_wake(void)
{
    lcd_reset();
}

void lcd_set_brightness(int32_t level)
{
    assert(level <= 255);
    brightness = level < 0 ? LCD_DEFAULT_BRIGHTNESS : (uint8_t)level;
    lcd_send_cmd(0x51, &brightness, 1); // Write Display Brightness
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
