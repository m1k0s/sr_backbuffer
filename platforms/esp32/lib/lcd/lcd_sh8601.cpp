#if defined(LCD_SH8601)

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include <driver/spi_master.h>
#include <esp_private/spi_master_internal.h>
#include <esp_heap_caps.h>
#include <esp_heap_caps_init.h>
#include <heap_memory_layout.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_rom_sys.h>

#include "i2c_bus.h"
#include "lcd.h"

// The ESP32-S3-Touch-AMOLED-1.8's QSPI AMOLED controllers: the SH8601 on the original board
// (FT3168 touch) and the CO5300 on the V2 board (CST820 touch). The two take the same
// commands but for their flips (lcd_set_rotation): Waveshare's ESP-IDF colour bar example
// (examples/esp-idf/13_display_colorbar) sends both this initialisation, through its CO5300
// driver, and only sets the V2 panel's X gap. lcd_init tells the boards apart by their touch
// controllers on the I2C bus (lcd_find_co5300), so one build runs on both.

// The board's I2C bus, which the touch controller is on, and the original board's FT3168.
#define LCD_I2C_SDA 15
#define LCD_I2C_SCL 14
#define LCD_FT3168_ADDRESS 0x38
#define LCD_CST820_ADDRESS 0x15
// How long lcd_init waits for either controller to answer before taking the board for a V2,
// whose CST820 may be asleep, and how often it asks meanwhile.
#define LCD_PROBE_MS 300
#define LCD_PROBE_INTERVAL_MS 20

// The panel's first visible column in the controller's memory: 0 on the original board, 16
// on the V2 board (as Waveshare's V2 examples set it). An X offset of 16 keeps the original
// board's panel dark.
#define LCD_SH8601_X_OFFSET 0
#define LCD_CO5300_X_OFFSET 16

// Waveshare's drivers use 40 MHz; the original board's panel is clean at 80, which halves
// the time a frame takes to send (about 8 ms).
#ifndef LCD_SPI_CLOCK_HZ
#define LCD_SPI_CLOCK_HZ (80 * 1000 * 1000)
#endif
// The clock column windows (lcd_columns_begin) are sent at, commands and pixels alike: a
// device of their own, so that it can differ from LCD_SPI_CLOCK_HZ. The SH8601 loses pixels
// of narrow windows at 80 MHz, whatever the commands' clock and up to 8 columns at least:
// landscape runs at 49 fps at 40 rather than the CO5300's 68 at 80. The S3's SPI clock
// divides 80 MHz: nothing lies between.
#define LCD_SH8601_COLUMNS_CLOCK_HZ (40 * 1000 * 1000)
#define LCD_CO5300_COLUMNS_CLOCK_HZ LCD_SPI_CLOCK_HZ
// Column windows go in segmented-configure transfers (SCT), two segments each (its columns,
// then its pixels), so that the hardware sends their commands too: one at a time, each window
// waited on, three commands a window took 40% of the frame rate. This many windows a
// transfer, two transfers taking turns, and CS high for this many clocks between segments.
#define LCD_SCT_WINDOWS 4
#define LCD_SCT_GAP_CLOCKS 16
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

// How many columns a column window takes. The CO5300 ignores a 1-column window; 4 works on
// both panels.
#define LCD_COLUMN_WINDOW_WIDTH 4
// A column window's pixels, and the DMA descriptors a transfer of LCD_SCT_WINDOWS of them
// takes (4092 bytes a descriptor): for each window, each segment's configuration, its
// columns and its pixels.
#define LCD_COLUMN_WINDOW_PIXELS (LCD_COLUMN_WINDOW_WIDTH * LCD_HEIGHT)
#define LCD_SCT_DESCRIPTORS (LCD_SCT_WINDOWS * (3 + (LCD_COLUMN_WINDOW_PIXELS * 2 + 4091) / 4092))
// spi_device_queue_multi_trans mallocs a configuration buffer of SOC_SPI_SCT_BUFFER_NUM_MAX
// words a segment (480 bytes a batch) with MALLOC_CAP_DMA, which is internal RAM, and the SPI
// interrupt frees it once the transfer has been sent: with none to be had the transfer isn't
// queued. lcd_columns_begin makes a block this size a heap of its own, which only allocations
// asking for MALLOC_CAP_DMA alone can use, and only once the other heaps can't give it: malloc
// never takes it, so both batches' buffers fit however full the app has made internal RAM.
// The heap's own bookkeeping takes some of it: 1,676 bytes are left, room for three.
#define LCD_SCT_HEAP_BYTES 2048

// The panel's brightness by default (Write Display Brightness, 0x51): the brightest.
#define LCD_DEFAULT_BRIGHTNESS 0xFF

static const char *const LCD_TAG = "lcd";
static spi_device_handle_t s_spi;
static bool s_initialized;
// The board's panel is a CO5300 (the V2 board) rather than an SH8601: lcd_init finds out.
static bool s_co5300;
static uint32_t s_x_offset;

// Column windows (lcd_columns_begin): a transfer's windows, filled while the other is sent.
typedef struct {
    spi_multi_transaction_t segments[2 * LCD_SCT_WINDOWS];
    uint8_t *columns;                       // Each window's CASET data, 4 bytes, DMA capable.
    uint16_t *pixels[LCD_SCT_WINDOWS];      // Each window's pixels, DMA capable.
    uint32_t count;                         // Windows filled.
    bool queued;                            // Being sent: collect it before filling it.
} lcd_sct_batch_t;
// The device column windows go through, with CS its own: NULL outside lcd_columns_begin and
// lcd_columns_end.
static spi_device_handle_t s_sct_spi;
static lcd_sct_batch_t s_sct_batches[2];
static uint32_t s_sct_filling = 0;
// The last batch couldn't be queued: logged once until one is.
static bool s_sct_failing = false;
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

// CS as a GPIO, high: lcd_send_command and lcd_push_colors_async drive it themselves, to keep
// it low across several transactions.
static void lcd_cs_as_gpio(void)
{
    const gpio_config_t cs_config = {
        .pin_bit_mask = (uint64_t)1 << LCD_CS_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cs_config));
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

// Whether the board is the V2 (CO5300 panel, CST820 touch) rather than the original (SH8601,
// FT3168), as Waveshare's ESP-IDF examples tell them apart: by which touch controller answers.
// The CST820 doesn't answer while asleep, which it falls into a few seconds after its last
// touch and may still be in after a reset of the S3 alone (an upload), so a board where
// neither answers is taken for a V2. Either may still be starting after power-on: ask again
// for up to LCD_PROBE_MS.
static bool lcd_find_co5300(void)
{
    for (uint32_t waited_ms = 0; waited_ms < LCD_PROBE_MS; waited_ms += LCD_PROBE_INTERVAL_MS)
    {
        if (i2c_bus_probe(LCD_I2C_SDA, LCD_I2C_SCL, LCD_FT3168_ADDRESS))
        {
            return false;
        }
        if (i2c_bus_probe(LCD_I2C_SDA, LCD_I2C_SCL, LCD_CST820_ADDRESS))
        {
            return true;
        }
        esp_rom_delay_us(LCD_PROBE_INTERVAL_MS * 1000);
    }
    return true;
}

void lcd_init(void)
{
    if (s_initialized)
    {
        return;
    }
    s_co5300 = lcd_find_co5300();
    s_x_offset = s_co5300 ? LCD_CO5300_X_OFFSET : LCD_SH8601_X_OFFSET;

    const spi_bus_config_t bus_config = {
        .mosi_io_num = LCD_DATA0_GPIO,
        .miso_io_num = LCD_DATA1_GPIO,
        .sclk_io_num = LCD_SCLK_GPIO,
        .quadwp_io_num = LCD_DATA2_GPIO,
        .quadhd_io_num = LCD_DATA3_GPIO,
        // Sets how many DMA descriptors the bus has: also room for two column window transfers.
        .max_transfer_sz = LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8 > 2 * LCD_SCT_DESCRIPTORS * 4092
            ? LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8
            : 2 * LCD_SCT_DESCRIPTORS * 4092,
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
    lcd_cs_as_gpio();

    lcd_send_command(0x11, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_write_register(0xFE, 0x00);
    lcd_write_register(0xC4, 0x80);
    lcd_write_register(0x3A, 0x55);
    lcd_write_register(0x35, 0x00);
    lcd_write_register(0x53, 0x20);
    lcd_write_register(0x51, LCD_DEFAULT_BRIGHTNESS);
    lcd_write_register(0x63, 0xFF);
    lcd_send_address(0x2A, s_x_offset, s_x_offset + LCD_WIDTH - 1);
    lcd_send_address(0x2B, 0, LCD_HEIGHT - 1);
    lcd_send_command(0x29, NULL, 0);

    s_initialized = true;
    lcd_set_rotation(LCD_ROTATION_0, NULL, NULL);
}

// The panel can't exchange rows and columns: MADCTL only flips them, so 90 and 270 degrees
// give 0 and 180 and the screen stays portrait. Tried: the usual exchange bit (0x20) is
// ignored, and the controller's memory is wider than the panel, so a landscape frame comes
// out untransposed with its right-hand columns cut off. Landscape goes in column windows
// (lcd_columns_begin), which the panel fills top to bottom. Both flip x with 0x02. The SH8601
// flips y with 0x05, the CO5300 with 0x80: at 0x07 (or 0x06) it flips only x, mirroring the
// picture.
#define LCD_SH8601_MADCTL_FLIP_XY 0x07
#define LCD_CO5300_MADCTL_FLIP_XY 0x82

lcd_rotation_t lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height)
{
    assert(s_sct_spi == NULL);
    const uint32_t rotation = r & 3;
    const uint8_t flip_xy = s_co5300 ? LCD_CO5300_MADCTL_FLIP_XY : LCD_SH8601_MADCTL_FLIP_XY;
    lcd_write_register(0x36, (rotation & 2) != 0 ? flip_xy : 0x00);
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
    lcd_send_address(0x2A, x1 + s_x_offset, x2 + s_x_offset);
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

// Waits for the oldest batch queued to have been sent. Batches are sent in the order queued.
static void lcd_sct_collect(void)
{
    spi_multi_transaction_t *done = NULL;
    ESP_ERROR_CHECK(spi_device_get_multi_trans_result(s_sct_spi, &done, portMAX_DELAY));
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (s_sct_batches[i].segments == done)
        {
            s_sct_batches[i].queued = false;
        }
    }
}

// Queues the windows of the batch being filled, if any, and starts filling the other. A batch
// that can't be queued is dropped, and the panel keeps what its windows had: the builds' NDEBUG
// makes ESP_ERROR_CHECK do nothing, and lcd_sct_collect would wait for it for ever.
static void lcd_sct_flush(void)
{
    lcd_sct_batch_t *batch = &s_sct_batches[s_sct_filling];
    if (batch->count == 0)
    {
        return;
    }
    esp_err_t result = spi_device_queue_multi_trans(s_sct_spi, batch->segments, 2 * batch->count, portMAX_DELAY);
    if (result == ESP_ERR_NO_MEM && s_sct_batches[s_sct_filling ^ 1].queued)
    {
        // The other batch's buffer is freed once it has been sent.
        lcd_sct_collect();
        result = spi_device_queue_multi_trans(s_sct_spi, batch->segments, 2 * batch->count, portMAX_DELAY);
    }
    batch->count = 0;
    if (result != ESP_OK)
    {
        if (!s_sct_failing)
        {
            ESP_LOGE(LCD_TAG, "column windows not sent (%s): DMA capable RAM free %u, largest block %u",
                     esp_err_to_name(result),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
        }
        s_sct_failing = true;
        return;
    }
    s_sct_failing = false;
    batch->queued = true;
    s_sct_filling ^= 1;
}

uint16_t lcd_column_window_width(void)
{
    return LCD_COLUMN_WINDOW_WIDTH;
}

// The buffers are allocated the first time and kept: 2 x LCD_SCT_WINDOWS windows' pixels
// (28 KB) and LCD_SCT_HEAP_BYTES in internal RAM. ESP-IDF's SCT API is private
// (esp_private), and polling commands can't go while it is on.
void lcd_columns_begin(void)
{
    assert(s_sct_spi == NULL);
    lcd_wait();
    // Every window takes all the rows.
    lcd_send_address(0x2B, 0, LCD_HEIGHT - 1);

    // CS goes to this device: the hardware raises it between segments.
    spi_device_interface_config_t device_config = {};
    device_config.command_bits = 8;
    device_config.address_bits = 24;
    device_config.mode = 0;
    device_config.clock_speed_hz = s_co5300 ? LCD_CO5300_COLUMNS_CLOCK_HZ : LCD_SH8601_COLUMNS_CLOCK_HZ;
    device_config.spics_io_num = LCD_CS_GPIO;
    device_config.flags = SPI_DEVICE_HALFDUPLEX;
    device_config.queue_size = 2;
    ESP_ERROR_CHECK(spi_bus_add_device(LCD_SPI_HOST, &device_config, &s_sct_spi));
    ESP_ERROR_CHECK(spi_bus_multi_trans_mode_enable(s_sct_spi, true));

    if (s_sct_batches[0].columns == NULL)
    {
        // At the lowest priority: the driver's buffers come from here only when the other
        // heaps can't give them.
        static const uint32_t caps[SOC_MEMORY_TYPE_NO_PRIOS] = {0, 0, MALLOC_CAP_DMA};
        void *heap = heap_caps_malloc(LCD_SCT_HEAP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (heap == NULL || heap_caps_add_region_with_caps(caps, (intptr_t)heap, (intptr_t)heap + LCD_SCT_HEAP_BYTES) != ESP_OK)
        {
            ESP_LOGE(LCD_TAG, "no heap for the column windows' configuration buffers");
        }
    }
    for (uint32_t b = 0; b < 2; ++b)
    {
        lcd_sct_batch_t *batch = &s_sct_batches[b];
        if (batch->columns == NULL)
        {
            batch->columns = (uint8_t *)heap_caps_malloc(4 * LCD_SCT_WINDOWS, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
            assert(batch->columns != NULL);
            for (uint32_t i = 0; i < LCD_SCT_WINDOWS; ++i)
            {
                batch->pixels[i] = (uint16_t *)heap_caps_malloc(sizeof(uint16_t) * LCD_COLUMN_WINDOW_PIXELS, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
                assert(batch->pixels[i] != NULL);
            }
        }
        batch->count = 0;
        batch->queued = false;
    }
    s_sct_filling = 0;
}

void lcd_columns_end(void)
{
    assert(s_sct_spi != NULL);
    lcd_wait();
    ESP_ERROR_CHECK(spi_bus_multi_trans_mode_enable(s_sct_spi, false));
    ESP_ERROR_CHECK(spi_bus_remove_device(s_sct_spi));
    s_sct_spi = NULL;
    lcd_cs_as_gpio();
    // The panel's window is the last column window's.
    s_window_next_row = UINT32_MAX;
}

uint16_t *lcd_columns_buffer(void)
{
    assert(s_sct_spi != NULL);
    lcd_sct_batch_t *batch = &s_sct_batches[s_sct_filling];
    // The batch queued before the other one: the oldest.
    while (batch->queued)
    {
        lcd_sct_collect();
    }
    return batch->pixels[batch->count];
}

void lcd_columns_push(uint16_t x)
{
    assert(s_sct_spi != NULL);
    assert(x % LCD_COLUMN_WINDOW_WIDTH == 0 && x + LCD_COLUMN_WINDOW_WIDTH <= LCD_WIDTH);
    lcd_sct_batch_t *batch = &s_sct_batches[s_sct_filling];
    assert(!batch->queued && batch->count < LCD_SCT_WINDOWS);
    const uint32_t i = batch->count;
    const uint32_t first = x + s_x_offset;
    const uint32_t last = first + LCD_COLUMN_WINDOW_WIDTH - 1;
    uint8_t *columns = batch->columns + 4 * i;
    columns[0] = (uint8_t)(first >> 8);
    columns[1] = (uint8_t)first;
    columns[2] = (uint8_t)(last >> 8);
    columns[3] = (uint8_t)last;

    // CASET, on one line.
    spi_multi_transaction_t *caset = &batch->segments[2 * i];
    memset(caset, 0, sizeof(*caset));
    caset->base.cmd = 0x02;
    caset->base.addr = (uint32_t)0x2A << 8;
    caset->base.length = 32;
    caset->base.tx_buffer = columns;
    caset->sct_gap_len = LCD_SCT_GAP_CLOCKS;

    // Memory write, from the window's first row, its pixels on four lines.
    spi_multi_transaction_t *write = &batch->segments[2 * i + 1];
    memset(write, 0, sizeof(*write));
    write->base.flags = SPI_TRANS_MODE_QIO;
    write->base.cmd = 0x32;
    write->base.addr = (uint32_t)0x2C << 8;
    write->base.length = LCD_COLUMN_WINDOW_PIXELS * 16;
    write->base.tx_buffer = batch->pixels[i];
    write->sct_gap_len = LCD_SCT_GAP_CLOCKS;

    if (++batch->count == LCD_SCT_WINDOWS)
    {
        lcd_sct_flush();
    }
}

int32_t lcd_te_pin(void)
{
    // Waveshare's boards don't wire the TE signal lcd_init turns on.
    return -1;
}

void lcd_wait(void)
{
    if (s_sct_spi != NULL)
    {
        lcd_sct_flush();
        while (s_sct_batches[0].queued || s_sct_batches[1].queued)
        {
            lcd_sct_collect();
        }
        return;
    }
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
    if (s_sct_spi != NULL)
    {
        lcd_columns_end();
    }

    lcd_send_command(0x28, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_send_command(0x10, NULL, 0);
    esp_rom_delay_us(120000);
}

void lcd_wake(void)
{
    if (!s_initialized)
    {
        return;
    }

    // 120 ms after Sleep Out, as lcd_init waits.
    lcd_send_command(0x11, NULL, 0);
    esp_rom_delay_us(120000);
    lcd_send_command(0x29, NULL, 0);
}

// The panel keeps it while asleep.
void lcd_set_brightness(int32_t level)
{
    assert(level <= 255);
    assert(s_sct_spi == NULL);
    if (!s_initialized)
    {
        return;
    }
    lcd_write_register(0x51, level < 0 ? LCD_DEFAULT_BRIGHTNESS : (uint8_t)level);
}

#endif