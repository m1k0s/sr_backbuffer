#if defined(LCD_CO5300)

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_rom_sys.h>

#include "lcd.h"

#ifndef LCD_X_OFFSET
#define LCD_X_OFFSET 0
#endif

#define LCD_SPI_CLOCK_HZ (40 * 1000 * 1000)
#define LCD_SPI_MODE SPI_MODE0
#define LCD_SPI_HOST SPI2_HOST

#define LCD_WIDTH 368
#define LCD_HEIGHT 448
// #define LCD_WIDTH 365
// #define LCD_HEIGHT 300
#define LCD_MAX_PIXELS_PER_TRANSFER 1024

#define LCD_CS_GPIO GPIO_NUM_12
#define LCD_SCLK_GPIO GPIO_NUM_11
#define LCD_DATA0_GPIO GPIO_NUM_4
#define LCD_DATA1_GPIO GPIO_NUM_5
#define LCD_DATA2_GPIO GPIO_NUM_6
#define LCD_DATA3_GPIO GPIO_NUM_7

static spi_device_handle_t s_spi;
static bool s_initialized;
static DMA_ATTR uint8_t s_pixel_buffer[LCD_MAX_PIXELS_PER_TRANSFER * 2];

static void lcd_send_command(uint8_t command, const uint8_t *data, size_t length)
{
    spi_transaction_ext_t transaction = {0};
    transaction.base.flags = SPI_TRANS_MULTILINE_CMD | SPI_TRANS_MULTILINE_ADDR;
    transaction.base.cmd = 0x02;
    transaction.base.addr = (uint32_t)command << 8;
    transaction.base.length = length * 8;
    if (length > 0 && length <= sizeof(transaction.base.tx_data)) {
        transaction.base.flags |= SPI_TRANS_USE_TXDATA;
        memcpy(transaction.base.tx_data, data, length);
    } else if (length > 0) {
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
    if (s_initialized) {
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
        .queue_size = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_SPI_HOST, &device_config, &s_spi));

    const gpio_config_t cs_config = {
        .pin_bit_mask = 1ULL << LCD_CS_GPIO,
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

void lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height)
{
    static const uint8_t madctl[] = {0x00, 0x02, 0x07, 0x05};
    const uint8_t rotation = r & 3;
    lcd_write_register(0x36, madctl[rotation]);

    if (width != NULL) {
        *width = (rotation & 1) ? LCD_HEIGHT : LCD_WIDTH;
    }
    if (height != NULL) {
        *height = (rotation & 1) ? LCD_WIDTH : LCD_HEIGHT;
    }
}

void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    lcd_send_address(0x2A, x1 + LCD_X_OFFSET, x2 + LCD_X_OFFSET);
    lcd_send_address(0x2B, y1, y2);
    lcd_send_command(0x2C, NULL, 0);
}

void lcd_push_colors(uint16_t *data, uint32_t len)
{
    if (data == NULL || len == 0) {
        return;
    }

    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 0));
    bool first_transfer = true;
    while (len > 0) {
        const uint32_t pixel_count = len > LCD_MAX_PIXELS_PER_TRANSFER
            ? LCD_MAX_PIXELS_PER_TRANSFER
            : len;
        for (uint32_t i = 0; i < pixel_count; ++i) {
            const uint16_t color = data[i];
            s_pixel_buffer[i * 2] = (uint8_t)(color >> 8);
            s_pixel_buffer[i * 2 + 1] = (uint8_t)color;
        }

        spi_transaction_ext_t transaction = {0};
        transaction.base.flags = SPI_TRANS_MODE_QIO;
        if (first_transfer) {
            transaction.base.cmd = 0x32;
            transaction.base.addr = 0x003C00;
            first_transfer = false;
        } else {
            transaction.base.flags |= SPI_TRANS_VARIABLE_CMD |
                                      SPI_TRANS_VARIABLE_ADDR |
                                      SPI_TRANS_VARIABLE_DUMMY;
        }
        transaction.base.tx_buffer = s_pixel_buffer;
        transaction.base.length = pixel_count * 16;
        ESP_ERROR_CHECK(spi_device_polling_transmit(s_spi, &transaction.base));

        data += pixel_count;
        len -= pixel_count;
    }
    ESP_ERROR_CHECK(gpio_set_level(LCD_CS_GPIO, 1));
}

// Each chunk is byte-swapped into s_pixel_buffer before it is sent, so the CPU is busy
// for the whole push: it can't go in the background.
void lcd_push_colors_async(uint16_t *data, uint32_t len)
{
    lcd_push_colors(data, len);
}

void lcd_wait(void)
{
}

void lcd_sleep(void)
{
    if (!s_initialized) {
        return;
    }

    lcd_send_command(0x28, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_send_command(0x10, NULL, 0);
    esp_rom_delay_us(120000);
}

#endif