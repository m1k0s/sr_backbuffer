#if defined(LCD_SH8601) || defined(LCD_CO5300)

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_rom_sys.h>

#include "lcd.h"

// The ESP32-S3-Touch-AMOLED-1.8's QSPI AMOLED controllers: the SH8601 on the original board
// (FT3168 touch) and the CO5300 on the V2 board (CST820 touch). The two take the same
// commands but for their flips (lcd_set_rotation): Waveshare's ESP-IDF colour bar example
// (examples/esp-idf/13_display_colorbar) sends both this initialisation, through its CO5300
// driver, and only sets the V2 panel's X gap.

// The panel's first visible column in the controller's memory: 0 on the original board, 16
// on the V2 board (as Waveshare's V2 examples set it). An X offset of 16 keeps the original
// board's panel dark.
#ifndef LCD_X_OFFSET
#if defined(LCD_CO5300)
#define LCD_X_OFFSET 16
#else
#define LCD_X_OFFSET 0
#endif
#endif

// Waveshare's drivers use 40 MHz; the original board's panel is clean at 80, which halves
// the time a frame takes to send (about 8 ms).
#define LCD_SPI_CLOCK_HZ (80 * 1000 * 1000)
#define LCD_SPI_MODE SPI_MODE0
#define LCD_SPI_HOST SPI2_HOST

#define LCD_WIDTH 368
#define LCD_HEIGHT 448
// #define LCD_WIDTH 365
// #define LCD_HEIGHT 300
// 32 rows a transaction: a whole frame is 14 of them, and a 64-row band two.
#define LCD_MAX_PIXELS_PER_TRANSFER (LCD_WIDTH * 32)
// The transactions of the last lcd_push_colors_async, sent in the background: lcd_wait
// collects them. Within the device's queue_size.
#define LCD_MAX_TRANSFERS 16

#define LCD_CS_GPIO GPIO_NUM_12
#define LCD_SCLK_GPIO GPIO_NUM_11
#define LCD_DATA0_GPIO GPIO_NUM_4
#define LCD_DATA1_GPIO GPIO_NUM_5
#define LCD_DATA2_GPIO GPIO_NUM_6
#define LCD_DATA3_GPIO GPIO_NUM_7

static spi_device_handle_t s_spi;
static bool s_initialized;
static spi_transaction_ext_t s_transfers[LCD_MAX_TRANSFERS];
static uint32_t s_transfers_pending = 0;
// The window lcd_address_set last sent, and the row after the last one it was asked for:
// where the panel writes next. LCD_HEIGHT or more when no window continues there.
static uint32_t s_window_first_column;
static uint32_t s_window_last_column;
static uint32_t s_window_next_row = UINT32_MAX;

static void lcd_send_command(uint8_t command, const uint8_t *data, size_t length)
{
    // A polling transaction can't go while queued ones are still being sent.
    lcd_wait();
    spi_transaction_ext_t transaction = {0};
    transaction.base.flags = SPI_TRANS_MULTILINE_CMD | SPI_TRANS_MULTILINE_ADDR;
    transaction.base.cmd = 0x02;
    transaction.base.addr = (uint32_t)command << 8;
    transaction.base.length = length * 8;
    if (length > 0 && length <= sizeof(transaction.base.tx_data))
    {
        transaction.base.flags |= SPI_TRANS_USE_TXDATA;
        memcpy(transaction.base.tx_data, data, length);
    }
    else if (length > 0)
    {
        transaction.base.tx_buffer = data;
    }

    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 0));
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &transaction.base));
    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 1));
}

static void lcd_write_register(uint8_t command, uint8_t value)
{
    lcd_send_command(command, &value, sizeof(value));
}

static void lcd_send_address(uint8_t command, uint16_t start, uint16_t end)
{
    const uint8_t data[] = {
        (uint8_t)(start >> 8), (uint8_t)start,
        (uint8_t)(end >> 8), (uint8_t)end,
    };
    lcd_send_command(command, data, sizeof(data));
}

void lcd_init(void)
{
    if (s_initialized)
    {
        return;
    }

    const spi_bus_config_t bus_config = {
        .mosi_io_num = LCD_DATA0_GPIO,
        .miso_io_num = LCD_DATA1_GPIO,
        .sclk_io_num = LCD_SCLK_GPIO,
        .quadwp_io_num = LCD_DATA2_GPIO,
        .quadhd_io_num = LCD_DATA3_GPIO,
        .max_transfer_sz = LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8,
        .flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO));

    const spi_device_interface_config_t device_config = {
        .command_bits = 8,
        .address_bits = 24,
        .mode = 0,
        .clock_speed_hz = LCD_SPI_CLOCK_HZ,
        .spics_io_num = -1,
        .flags = SPI_DEVICE_HALFDUPLEX,
        .queue_size = LCD_MAX_TRANSFERS,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_SPI_HOST, &device_config, &s_spi));

    const gpio_config_t cs_config = {
        .pin_bit_mask = (uint64_t)1 << LCD_CS_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cs_config));
    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 1));

    lcd_send_command(0x11, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_write_register(0xFE, 0x00);
    lcd_write_register(0xC4, 0x80);
    lcd_write_register(0x3A, 0x55);
    lcd_write_register(0x35, 0x00);
    lcd_write_register(0x53, 0x20);
    lcd_write_register(0x51, 0xFF);
    lcd_write_register(0x63, 0xFF);
    lcd_send_address(0x2A, LCD_X_OFFSET, LCD_X_OFFSET + LCD_WIDTH - 1);
    lcd_send_address(0x2B, 0, LCD_HEIGHT - 1);
    lcd_send_command(0x29, NULL, 0);

    s_initialized = true;
    lcd_set_rotation(LCD_ROTATION_0, NULL, NULL);
}

// The panel can't exchange rows and columns: MADCTL only flips them, so 90 and 270 degrees
// give 0 and 180 and the screen stays portrait. Tried: the usual exchange bit (0x20) is
// ignored, and the controller's memory is wider than the panel, so a landscape frame comes
// out untransposed with its right-hand columns cut off. Landscape needs rotating in software.
// Both flip x with 0x02. The SH8601 flips y with 0x05, the CO5300 with 0x80: at 0x07 (or
// 0x06) it flips only x, mirroring the picture.
#if defined(LCD_CO5300)
#define LCD_MADCTL_FLIP_XY 0x82
#else
#define LCD_MADCTL_FLIP_XY 0x07
#endif

lcd_rotation_t lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height)
{
    static const uint8_t madctl[] = {0x00, 0x00, LCD_MADCTL_FLIP_XY, LCD_MADCTL_FLIP_XY};
    const uint32_t rotation = r & 3;
    lcd_write_register(0x36, madctl[rotation]);
    s_window_next_row = UINT32_MAX;

    if (width != NULL)
    {
        *width = LCD_WIDTH;
    }
    if (height != NULL)
    {
        *height = LCD_HEIGHT;
    }
    return (rotation & 2) != 0 ? LCD_ROTATION_180 : LCD_ROTATION_0;
}

// A window that starts on the row after the last one, with the same columns (the next band
// of a frame), sends nothing: the window set runs to the panel's last row, so the pixels
// carry on where the last ones stopped (lcd_push_colors_async writes with memory write
// continue). That saves three commands a band, each waiting on its own transaction.
void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    if (x1 == s_window_first_column && x2 == s_window_last_column && y1 == s_window_next_row)
    {
        s_window_next_row = (uint32_t)y2 + 1;
        return;
    }
    lcd_send_address(0x2A, x1 + LCD_X_OFFSET, x2 + LCD_X_OFFSET);
    lcd_send_address(0x2B, y1, LCD_HEIGHT - 1);
    lcd_send_command(0x2C, NULL, 0);
    s_window_first_column = x1;
    s_window_last_column = x2;
    s_window_next_row = (uint32_t)y2 + 1;
}

// Queues every transaction at once, sent by DMA straight from data (which must be DMA
// capable, and already in the panel's byte order: SR_PIXEL_RGB565_SWAPPED), one after another
// from the SPI driver's interrupt; CS stays low until lcd_wait has them all back.
void lcd_push_colors_async(uint16_t *data, uint32_t len)
{
    lcd_wait();
    if (data == NULL || len == 0)
    {
        return;
    }

    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 0));
    bool first_transfer = true;
    while (len > 0)
    {
        const uint32_t pixel_count = len > LCD_MAX_PIXELS_PER_TRANSFER
            ? LCD_MAX_PIXELS_PER_TRANSFER
            : len;

        assert(s_transfers_pending < LCD_MAX_TRANSFERS);
        spi_transaction_ext_t *transaction = &s_transfers[s_transfers_pending];
        memset(transaction, 0, sizeof(*transaction));
        transaction->base.flags = SPI_TRANS_MODE_QIO;
        if (first_transfer)
        {
            // Memory write continue, after lcd_address_set's memory write.
            transaction->base.cmd = 0x32;
            transaction->base.addr = 0x003C00;
            first_transfer = false;
        }
        else
        {
            transaction->base.flags |= SPI_TRANS_VARIABLE_CMD |
                                       SPI_TRANS_VARIABLE_ADDR |
                                       SPI_TRANS_VARIABLE_DUMMY;
        }
        transaction->base.tx_buffer = data;
        transaction->base.length = pixel_count * 16;
        ESP_ERROR_CHECK(spi_device_queue_trans(s_spi, &transaction->base, portMAX_DELAY));
        ++s_transfers_pending;

        data += pixel_count;
        len -= pixel_count;
    }
}

void lcd_push_colors(uint16_t *data, uint32_t len)
{
    lcd_push_colors_async(data, len);
    lcd_wait();
}

void lcd_wait(void)
{
    if (s_transfers_pending == 0)
    {
        return;
    }
    for (; s_transfers_pending > 0; --s_transfers_pending)
    {
        spi_transaction_t *result;
        ESP_ERROR_CHECK(spi_device_get_trans_result(s_spi, &result, portMAX_DELAY));
    }
    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 1));
}

void lcd_sleep(void)
{
    if (!s_initialized)
    {
        return;
    }

    lcd_send_command(0x28, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_send_command(0x10, NULL, 0);
    esp_rom_delay_us(120000);
}

#endif