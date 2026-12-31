#if defined(ESP_PLATFORM)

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
#include <esp_check.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_rom_sys.h>

#include "sr_esp32_board_i2c.h"
#include "panel_driver.h"

// The ESP32-S3-Touch-AMOLED-1.8's QSPI AMOLED controllers: the SH8601 on the original board
// (FT3168 touch) and the CO5300 on the V2 board (CST820 touch). The two take the same
// commands but for their flips (sh8601_turn): Waveshare's ESP-IDF colour bar example
// (examples/esp-idf/13_display_colorbar) sends both this initialisation, through its CO5300
// driver, and only sets the V2 panel's X gap. sh8601_start tells the boards apart by their touch
// controllers on the I2C bus (sh8601_find_co5300), so one build runs on both.

// The board's I2C bus, which the touch controller is on, and the original board's FT3168.
#define LCD_I2C_SDA 15
#define LCD_I2C_SCL 14
#define LCD_FT3168_ADDRESS 0x38
#define LCD_CST820_ADDRESS 0x15
// How long sh8601_start waits for either controller to answer before taking the board for a V2,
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
// The clock column windows (sh8601_columns_begin) are sent at, commands and pixels alike: a
// device of their own, so that it can differ from LCD_SPI_CLOCK_HZ. The SH8601 loses pixels
// of narrow windows at 80 MHz, whatever the commands' clock and up to 8 columns at least. The
// S3's SPI clock divides 80 MHz: nothing lies between.
#define LCD_SH8601_COLUMNS_CLOCK_HZ (40 * 1000 * 1000)
#define LCD_CO5300_COLUMNS_CLOCK_HZ LCD_SPI_CLOCK_HZ
// Column windows go in segmented-configure transfers (SCT), two segments each (its columns,
// then its pixels), so that the hardware sends their commands too: one at a time, each window
// waited on, three commands a window took 40% of the frame rate. This many windows a
// transfer, this many transfers queued at once, a 64-row band's, so that it is sent while the
// next is drawn, and CS high for this many clocks between segments.
#define LCD_SCT_WINDOWS 4
#define LCD_SCT_BATCHES 4
#define LCD_SCT_GAP_CLOCKS 16
#define LCD_SPI_MODE SPI_MODE0
#define LCD_SPI_HOST SPI2_HOST

#define LCD_WIDTH 368
#define LCD_HEIGHT 448
// #define LCD_WIDTH 365
// #define LCD_HEIGHT 300
// 32 rows a transaction: a whole frame is 14 of them, and a 64-row band two.
#define LCD_MAX_PIXELS_PER_TRANSFER (LCD_WIDTH * 32)
// The transactions of the last sh8601_send_rows, sent in the background: sh8601_wait
// collects them. Within the device's queue_size.
#define LCD_MAX_TRANSFERS 16

#define LCD_CS_GPIO GPIO_NUM_12
#define LCD_SCLK_GPIO GPIO_NUM_11
#define LCD_DATA0_GPIO GPIO_NUM_4
#define LCD_DATA1_GPIO GPIO_NUM_5
#define LCD_DATA2_GPIO GPIO_NUM_6
#define LCD_DATA3_GPIO GPIO_NUM_7

// How many columns a column window takes, and so how many rows of a landscape picture. The
// CO5300 ignores a 1-column window; 4 works on both panels.
#define LCD_COLUMN_WINDOW_WIDTH 4
// A column window's pixels, and the DMA descriptors a transfer of LCD_SCT_WINDOWS of them
// takes (4092 bytes a descriptor): for each window, each segment's configuration, its
// columns and its pixels.
#define LCD_COLUMN_WINDOW_PIXELS (LCD_COLUMN_WINDOW_WIDTH * LCD_HEIGHT)
#define LCD_SCT_DESCRIPTORS (LCD_SCT_WINDOWS * (3 + (LCD_COLUMN_WINDOW_PIXELS * 2 + 4091) / 4092))
// spi_device_queue_multi_trans mallocs a configuration buffer of SOC_SPI_SCT_BUFFER_NUM_MAX
// words a segment (480 bytes a batch) with MALLOC_CAP_DMA, which is internal RAM, and the SPI
// interrupt frees it once the transfer has been sent: with none to be had the transfer isn't
// queued. sh8601_reserve_landscape makes a block this size a heap of its own, which only allocations
// asking for MALLOC_CAP_DMA alone can use, and only once the other heaps can't give it: malloc
// never takes it, so every batch's buffer fits however full the app has made internal RAM.
// The heap's own bookkeeping takes 372 bytes of it.
#define LCD_SCT_HEAP_BYTES (372 + LCD_SCT_BATCHES * (LCD_SCT_WINDOWS * 120 + 32))

// The panel's brightness by default (Write Display Brightness, 0x51): the brightest.
#define LCD_DEFAULT_BRIGHTNESS 0xFF

static const char TAG[] = "panel_sh8601";
static spi_device_handle_t s_spi;
// Set by sh8601_start once the panel is on, though it can be asleep since.
static bool s_started;
// The board's panel is a CO5300 (the V2 board) rather than an SH8601: sh8601_start finds out.
static bool s_co5300;
static uint32_t s_x_offset;
// Whether the picture is turned by 90 or 270 degrees, and so goes in column windows: each
// LCD_COLUMN_WINDOW_WIDTH rows of it as one.
static bool s_landscape;

// Memory for a column window of each of the two bands in flight, the one being sent and the next
// (sh8601_send_columns), and whose turn it is.
static sr_pixel_t *s_windows[2];
static uint32_t s_next_window = 0;

// Column windows (sh8601_columns_begin): a transfer's windows, filled while others are sent.
typedef struct {
    spi_multi_transaction_t segments[2 * LCD_SCT_WINDOWS];
    uint8_t *columns;                       // Each window's CASET data, 4 bytes, DMA capable.
    uint32_t count;                         // Windows filled.
    bool queued;                            // Being sent: collect it before filling it.
} lcd_sct_batch_t;
// The device column windows go through, with CS its own: NULL outside sh8601_columns_begin and
// sh8601_columns_end.
static spi_device_handle_t s_sct_spi;
static lcd_sct_batch_t s_sct_batches[LCD_SCT_BATCHES];
static uint32_t s_sct_filling = 0;
// The last batch couldn't be queued: logged once until one is.
static bool s_sct_failing = false;
static spi_transaction_ext_t s_transfers[LCD_MAX_TRANSFERS];
static uint32_t s_transfers_pending = 0;
// The last rows couldn't all be queued: logged once until they are.
static bool s_transfers_failing = false;
// The window sh8601_set_window last sent, and the row after the last one it was asked for:
// where the panel writes next. LCD_HEIGHT or more when no window continues there.
static uint32_t s_window_first_column;
static uint32_t s_window_last_column;
static uint32_t s_window_next_row = UINT32_MAX;

static void sh8601_wait(void);

// Through s_spi, or the device for column windows before its SCT mode is on, whose CS is its own.
// Returns a failure having logged it.
static esp_err_t sh8601_send_command_through(spi_device_handle_t device, uint8_t command, const uint8_t *data, size_t length)
{
    // A polling transaction can't go while queued ones are still being sent.
    sh8601_wait();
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

    gpio_set_level(LCD_CS_GPIO, 0);
    const esp_err_t error = spi_device_polling_transmit(device, &transaction.base);
    gpio_set_level(LCD_CS_GPIO, 1);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "command 0x%02x wasn't sent (%s)", command, esp_err_to_name(error));
    }
    return error;
}

static esp_err_t sh8601_send_command(uint8_t command, const uint8_t *data, size_t length)
{
    return sh8601_send_command_through(s_spi, command, data, length);
}

// CS as a GPIO, high: sh8601_send_command and sh8601_send_rows drive it themselves, to keep
// it low across several transactions.
static esp_err_t sh8601_cs_as_gpio(void)
{
    const gpio_config_t cs_config = {
        .pin_bit_mask = (uint64_t)1 << LCD_CS_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    const esp_err_t error = gpio_config(&cs_config);
    return error != ESP_OK ? error : gpio_set_level(LCD_CS_GPIO, 1);
}

static esp_err_t sh8601_write_register(uint8_t command, uint8_t value)
{
    return sh8601_send_command(command, &value, sizeof(value));
}

static esp_err_t sh8601_send_address(uint8_t command, uint16_t start, uint16_t end)
{
    const uint8_t data[] = {
        (uint8_t)(start >> 8), (uint8_t)start,
        (uint8_t)(end >> 8), (uint8_t)end,
    };
    return sh8601_send_command(command, data, sizeof(data));
}

// Whether the board is the V2 (CO5300 panel, CST820 touch) rather than the original (SH8601,
// FT3168), as Waveshare's ESP-IDF examples tell them apart: by which touch controller answers.
// The CST820 doesn't answer while asleep, which it falls into a few seconds after its last
// touch and may still be in after a reset of the S3 alone (an upload), so a board where
// neither answers is taken for a V2. Either may still be starting after power-on: ask again
// for up to LCD_PROBE_MS.
static bool sh8601_find_co5300(void)
{
    for (uint32_t waited_ms = 0; waited_ms < LCD_PROBE_MS; waited_ms += LCD_PROBE_INTERVAL_MS)
    {
        if (sr_esp32_board_i2c_probe(LCD_I2C_SDA, LCD_I2C_SCL, LCD_FT3168_ADDRESS))
        {
            return false;
        }
        if (sr_esp32_board_i2c_probe(LCD_I2C_SDA, LCD_I2C_SCL, LCD_CST820_ADDRESS))
        {
            return true;
        }
        esp_rom_delay_us(LCD_PROBE_INTERVAL_MS * 1000);
    }
    return true;
}

// Waits for the oldest batch queued to have been sent. Batches are sent in the order queued.
static void sh8601_sct_collect(void)
{
    spi_multi_transaction_t *done = NULL;
    ESP_ERROR_CHECK(spi_device_get_multi_trans_result(s_sct_spi, &done, portMAX_DELAY));
    for (uint32_t i = 0; i < LCD_SCT_BATCHES; ++i)
    {
        if (s_sct_batches[i].segments == done)
        {
            s_sct_batches[i].queued = false;
        }
    }
}

// Whether any batch is being sent.
static bool sh8601_sct_sending(void)
{
    for (uint32_t i = 0; i < LCD_SCT_BATCHES; ++i)
    {
        if (s_sct_batches[i].queued)
        {
            return true;
        }
    }
    return false;
}

// Queues the windows of the batch being filled, if any, and starts filling the next. A batch
// that can't be queued is dropped, and the panel keeps what its windows had: the builds' NDEBUG
// makes ESP_ERROR_CHECK do nothing, and sh8601_sct_collect would wait for it for ever.
static void sh8601_sct_flush(void)
{
    lcd_sct_batch_t *batch = &s_sct_batches[s_sct_filling];
    if (batch->count == 0)
    {
        return;
    }
    esp_err_t result = spi_device_queue_multi_trans(s_sct_spi, batch->segments, 2 * batch->count, portMAX_DELAY);
    while (result == ESP_ERR_NO_MEM && sh8601_sct_sending())
    {
        // A batch's buffer is freed once it has been sent.
        sh8601_sct_collect();
        result = spi_device_queue_multi_trans(s_sct_spi, batch->segments, 2 * batch->count, portMAX_DELAY);
    }
    batch->count = 0;
    if (result != ESP_OK)
    {
        if (!s_sct_failing)
        {
            ESP_LOGE(TAG, "column windows not sent (%s): DMA capable RAM free %u, largest block %u",
                     esp_err_to_name(result),
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
        }
        s_sct_failing = true;
        return;
    }
    s_sct_failing = false;
    batch->queued = true;
    s_sct_filling = (s_sct_filling + 1) % LCD_SCT_BATCHES;
}

// Allocates what landscape takes, unless it has been, all of it in internal RAM: LCD_SCT_HEAP_BYTES,
// each window's columns and the bands' first windows. It is kept. Returns false without the memory,
// having logged it.
static bool sh8601_reserve_landscape(void)
{
    static bool heap_added = false;
    if (!heap_added)
    {
        // At the lowest priority: the driver's buffers come from here only when the other
        // heaps can't give them.
        static const uint32_t caps[SOC_MEMORY_TYPE_NO_PRIOS] = {0, 0, MALLOC_CAP_DMA};
        void *heap = heap_caps_malloc(LCD_SCT_HEAP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        heap_added = heap != NULL && heap_caps_add_region_with_caps(caps, (intptr_t)heap, (intptr_t)heap + LCD_SCT_HEAP_BYTES) == ESP_OK;
        if (!heap_added)
        {
            heap_caps_free(heap);
        }
    }
    bool reserved = heap_added;
    for (uint32_t b = 0; b < LCD_SCT_BATCHES; ++b)
    {
        lcd_sct_batch_t *batch = &s_sct_batches[b];
        if (batch->columns == NULL)
        {
            batch->columns = (uint8_t *)heap_caps_malloc(4 * LCD_SCT_WINDOWS, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        }
        reserved = reserved && batch->columns != NULL;
    }
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (s_windows[i] == NULL)
        {
            s_windows[i] = (sr_pixel_t *)heap_caps_aligned_alloc(16, sizeof(sr_pixel_t) * LCD_COLUMN_WINDOW_PIXELS, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        }
        reserved = reserved && s_windows[i] != NULL;
    }
    if (!reserved)
    {
        ESP_LOGE(TAG, "no internal RAM for landscape");
    }
    return reserved;
}

// Column windows, for landscape on a panel that can't exchange rows and columns: a picture turned
// by 90 degrees goes to the panel a few columns at a time, each window filled top to bottom.
// Between sh8601_columns_begin and sh8601_columns_end, pixels go only with sh8601_columns_push and
// no command can. ESP-IDF's SCT API is private (esp_private), and polling commands can't go while
// it is on. Call sh8601_reserve_landscape first. Returns a failure having logged it.
static esp_err_t sh8601_columns_begin(void)
{
    assert(s_sct_spi == NULL);
    // CS goes to this device: the hardware raises it between segments.
    spi_device_interface_config_t device_config = {};
    device_config.command_bits = 8;
    device_config.address_bits = 24;
    device_config.mode = 0;
    device_config.clock_speed_hz = s_co5300 ? LCD_CO5300_COLUMNS_CLOCK_HZ : LCD_SH8601_COLUMNS_CLOCK_HZ;
    device_config.spics_io_num = LCD_CS_GPIO;
    device_config.flags = SPI_DEVICE_HALFDUPLEX;
    device_config.queue_size = LCD_SCT_BATCHES;
    spi_device_handle_t device;
    esp_err_t error = spi_bus_add_device(LCD_SPI_HOST, &device_config, &device);
    if (error == ESP_OK)
    {
        // Every window takes all the rows. Sent through this device, so that ESP-IDF knows that the
        // bus has its clock: turning SCT mode on sets the clock without noting whose it is, and with
        // no window sent before sh8601_columns_end, s_spi then went on at this one's.
        static const uint8_t rows[] = { 0, 0, (LCD_HEIGHT - 1) >> 8, (LCD_HEIGHT - 1) & 0xFF };
        error = sh8601_send_command_through(device, 0x2B, rows, sizeof(rows));
        if (error == ESP_OK) { error = spi_bus_multi_trans_mode_enable(device, true); }
        if (error != ESP_OK)
        {
            spi_bus_remove_device(device);
        }
    }
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "no column windows (%s)", esp_err_to_name(error));
        sh8601_cs_as_gpio();
        return error;
    }
    s_sct_spi = device;
    for (uint32_t b = 0; b < LCD_SCT_BATCHES; ++b)
    {
        s_sct_batches[b].count = 0;
        s_sct_batches[b].queued = false;
    }
    s_sct_filling = 0;
    return ESP_OK;
}

// Does nothing outside column windows.
static void sh8601_columns_end(void)
{
    if (s_sct_spi == NULL)
    {
        return;
    }
    sh8601_wait();
    spi_bus_multi_trans_mode_enable(s_sct_spi, false);
    spi_bus_remove_device(s_sct_spi);
    s_sct_spi = NULL;
    sh8601_cs_as_gpio();
    // The panel's window is the last column window's.
    s_window_next_row = UINT32_MAX;
}

// Sends pixels to the window of LCD_COLUMN_WINDOW_WIDTH columns from x: that many a row, for every
// row of the panel, top to bottom. They are sent from where they are, LCD_SCT_WINDOWS windows at a
// time: sh8601_wait sends what is left.
static void sh8601_columns_push(uint16_t x, const sr_pixel_t *pixels)
{
    assert(s_sct_spi != NULL);
    assert(x % LCD_COLUMN_WINDOW_WIDTH == 0 && x + LCD_COLUMN_WINDOW_WIDTH <= LCD_WIDTH);
    lcd_sct_batch_t *batch = &s_sct_batches[s_sct_filling];
    // The batch queued before the others: the oldest.
    while (batch->queued)
    {
        sh8601_sct_collect();
    }
    assert(batch->count < LCD_SCT_WINDOWS);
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
    write->base.tx_buffer = pixels;
    write->sct_gap_len = LCD_SCT_GAP_CLOCKS;

    if (++batch->count == LCD_SCT_WINDOWS)
    {
        sh8601_sct_flush();
    }
}

// Writes LCD_COLUMN_WINDOW_WIDTH rows of LCD_HEIGHT pixels as a column window, whose columns they
// are: the last row's first pixel, the row before's, up to the first row's, then their second
// pixels. Eight pixels of each row at a time, with the ESP32-S3's vector instructions, which read
// and write 16 aligned bytes: 2 ms a 448x368 frame less than C that reads two at a time.
static void sh8601_interleave(sr_pixel_t *window, const sr_pixel_t *rows)
{
    static_assert(sizeof(sr_pixel_t) == 2 && LCD_COLUMN_WINDOW_WIDTH == 4 && LCD_HEIGHT % 8 == 0, "written for these");
    assert((uintptr_t)window % 16 == 0 && (uintptr_t)rows % 16 == 0);
    const sr_pixel_t *row0 = rows;
    const sr_pixel_t *row1 = rows + LCD_HEIGHT;
    const sr_pixel_t *row2 = rows + 2 * LCD_HEIGHT;
    const sr_pixel_t *row3 = rows + 3 * LCD_HEIGHT;
    for (int32_t i = 0; i < LCD_HEIGHT; i += 8)
    {
        __asm__ volatile(
            "ee.vld.128.ip q0, %[row3], 16\n"
            "ee.vld.128.ip q1, %[row2], 16\n"
            "ee.vld.128.ip q2, %[row1], 16\n"
            "ee.vld.128.ip q3, %[row0], 16\n"
            "ee.vzip.16 q0, q1\n"              // Rows 3 and 2, a pixel of each in turn: q0, then q1.
            "ee.vzip.16 q2, q3\n"              // Rows 1 and 0.
            "ee.vzip.32 q0, q2\n"              // Rows 3, 2, 1 and 0: q0, q2, then q1, q3.
            "ee.vzip.32 q1, q3\n"
            "ee.vst.128.ip q0, %[window], 16\n"
            "ee.vst.128.ip q2, %[window], 16\n"
            "ee.vst.128.ip q1, %[window], 16\n"
            "ee.vst.128.ip q3, %[window], 16\n"
            : [row0] "+r"(row0), [row1] "+r"(row1), [row2] "+r"(row2), [row3] "+r"(row3), [window] "+r"(window)
            :
            : "memory");
    }
}

// Sends h rows of a landscape picture from row y as column windows. Row r of the picture is the
// panel's column LCD_WIDTH - 1 - r, top to bottom: turned 90 degrees clockwise, and for 270, 180
// more by the panel's flips. The windows are sent from the band's own memory, which the display
// doesn't read once it has given it to send: each is written over the rows of the one before it,
// already interleaved, and the first into memory of its own. So the whole band is queued at once
// and sent while the next is drawn, and it is interleaved while the last one is still being sent.
static void sh8601_send_columns(sr_pixel_t *pixels, uint32_t y, uint32_t h)
{
    const uint32_t n = LCD_COLUMN_WINDOW_WIDTH;
    assert(y % n == 0 && h % n == 0);
    sr_pixel_t *first = s_windows[s_next_window];
    s_next_window ^= 1;
    sr_pixel_t *window = first;
    for (uint32_t i = 0; i < h; i += n)
    {
        sr_pixel_t *rows = pixels + i * LCD_HEIGHT;
        sh8601_interleave(window, rows);
        window = rows;
    }
    sh8601_wait();
    window = first;
    for (uint32_t i = 0; i < h; i += n)
    {
        sh8601_columns_push((uint16_t)(LCD_WIDTH - n - (y + i)), window);
        window = pixels + i * LCD_HEIGHT;
    }
}

// Sets the window (inclusive) the next pixels go to: exactly its pixels follow before the next
// window. One that starts on the row after the last one, with the same columns (the next band
// of a frame), sends nothing: the window set runs to the panel's last row, so the pixels
// carry on where the last ones stopped (sh8601_send_rows writes with memory write
// continue). That saves three commands a band, each waiting on its own transaction.
static void sh8601_set_window(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    if (x1 == s_window_first_column && x2 == s_window_last_column && y1 == s_window_next_row)
    {
        s_window_next_row = (uint32_t)y2 + 1;
        return;
    }
    sh8601_send_address(0x2A, x1 + s_x_offset, x2 + s_x_offset);
    sh8601_send_address(0x2B, y1, LCD_HEIGHT - 1);
    sh8601_send_command(0x2C, NULL, 0);
    s_window_first_column = x1;
    s_window_last_column = x2;
    s_window_next_row = (uint32_t)y2 + 1;
}

// Queues every transaction at once, sent by DMA straight from data (which must be DMA
// capable, and already in the panel's byte order: SR_PIXEL_RGB565_SWAPPED), one after another
// from the SPI driver's interrupt; CS stays low until sh8601_wait has them all back. Pixels that
// can't be queued are dropped, and the panel keeps what it had there: sh8601_wait would wait for
// them for ever.
static void sh8601_send_rows(const sr_pixel_t *data, uint32_t len)
{
    gpio_set_level(LCD_CS_GPIO, 0);
    bool first_transfer = true;
    esp_err_t error = ESP_OK;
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
            // Memory write continue, after sh8601_set_window's memory write.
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
        error = spi_device_queue_trans(s_spi, &transaction->base, portMAX_DELAY);
        if (error != ESP_OK)
        {
            break;
        }
        ++s_transfers_pending;

        data += pixel_count;
        len -= pixel_count;
    }
    if (error != ESP_OK)
    {
        if (!s_transfers_failing)
        {
            ESP_LOGE(TAG, "rows not sent (%s)", esp_err_to_name(error));
        }
        // The panel didn't get to the row after them.
        s_window_next_row = UINT32_MAX;
    }
    s_transfers_failing = error != ESP_OK;
    if (s_transfers_pending == 0)
    {
        gpio_set_level(LCD_CS_GPIO, 1);
    }
}

static void sh8601_send(sr_pixel_t *pixels, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    if (s_landscape)
    {
        assert(x == 0 && w == LCD_HEIGHT);
        // Not without them (sh8601_columns_begin logs why).
        if (s_sct_spi != NULL)
        {
            sh8601_send_columns(pixels, y, h);
        }
        return;
    }
    sh8601_wait();
    sh8601_set_window(x, y, x + w - 1, y + h - 1);
    sh8601_send_rows(pixels, (uint32_t)w * h);
}

static void sh8601_wait(void)
{
    if (s_sct_spi != NULL)
    {
        sh8601_sct_flush();
        while (sh8601_sct_sending())
        {
            sh8601_sct_collect();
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
    gpio_set_level(LCD_CS_GPIO, 1);
}

// The panel can't exchange rows and columns: MADCTL only flips them. Tried: the usual exchange
// bit (0x20) is ignored, and the controller's memory is wider than the panel, so a landscape
// frame comes out untransposed with its right-hand columns cut off. Landscape goes in column
// windows (sh8601_columns_begin), which the panel fills top to bottom, so 90 and 270 degrees have
// the flips of 0 and 180. Both flip x with 0x02. The SH8601 flips y with 0x05, the CO5300 with
// 0x80: at 0x07 (or 0x06) it flips only x, mirroring the picture.
#define LCD_SH8601_MADCTL_FLIP_XY 0x07
#define LCD_CO5300_MADCTL_FLIP_XY 0x82

static esp_err_t sh8601_turn(sr_display_rotation_t rotation)
{
    const bool landscape = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_270;
    const bool flipped = rotation == sr_display_rotation_180 || rotation == sr_display_rotation_270;
    if (landscape && !sh8601_reserve_landscape())
    {
        return ESP_ERR_NO_MEM;
    }
    sh8601_columns_end();
    const uint8_t flip_xy = s_co5300 ? LCD_CO5300_MADCTL_FLIP_XY : LCD_SH8601_MADCTL_FLIP_XY;
    const esp_err_t error = sh8601_write_register(0x36, flipped ? flip_xy : 0x00);
    if (error != ESP_OK)
    {
        return error;
    }
    s_window_next_row = UINT32_MAX;
    s_landscape = landscape;
    return landscape ? sh8601_columns_begin() : ESP_OK;
}

static void sh8601_set_on(bool on)
{
    sh8601_columns_end();
    if (!on)
    {
        sh8601_send_command(0x28, NULL, 0);
        esp_rom_delay_us(120000);
        sh8601_send_command(0x10, NULL, 0);
        esp_rom_delay_us(120000);
        return;
    }

    // 120 ms after Sleep Out, as sh8601_start waits.
    sh8601_send_command(0x11, NULL, 0);
    esp_rom_delay_us(120000);
    sh8601_send_command(0x29, NULL, 0);
    if (s_landscape)
    {
        sh8601_columns_begin();
    }
}

// The panel keeps it while asleep.
static void sh8601_set_brightness(int32_t level)
{
    assert(level <= 255);
    sh8601_columns_end();
    sh8601_write_register(0x51, level < 0 ? LCD_DEFAULT_BRIGHTNESS : (uint8_t)level);
    if (s_landscape)
    {
        sh8601_columns_begin();
    }
}

static esp_err_t sh8601_start(bool landscape)
{
    if (landscape && !sh8601_reserve_landscape())
    {
        return ESP_ERR_NO_MEM;
    }
    if (s_started)
    {
        sh8601_set_on(true);
        return ESP_OK;
    }
    s_co5300 = sh8601_find_co5300();
    s_x_offset = s_co5300 ? LCD_CO5300_X_OFFSET : LCD_SH8601_X_OFFSET;

    const spi_bus_config_t bus_config = {
        .mosi_io_num = LCD_DATA0_GPIO,
        .miso_io_num = LCD_DATA1_GPIO,
        .sclk_io_num = LCD_SCLK_GPIO,
        .quadwp_io_num = LCD_DATA2_GPIO,
        .quadhd_io_num = LCD_DATA3_GPIO,
        // Sets how many DMA descriptors the bus has: also room for the column window transfers.
        .max_transfer_sz = LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8 > LCD_SCT_BATCHES * LCD_SCT_DESCRIPTORS * 4092
            ? LCD_MAX_PIXELS_PER_TRANSFER * 2 + 8
            : LCD_SCT_BATCHES * LCD_SCT_DESCRIPTORS * 4092,
        .flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_GPIO_PINS,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO), TAG, "the SPI bus can't be started");

    const spi_device_interface_config_t device_config = {
        .command_bits = 8,
        .address_bits = 24,
        .mode = 0,
        .clock_speed_hz = LCD_SPI_CLOCK_HZ,
        .spics_io_num = -1,
        .flags = SPI_DEVICE_HALFDUPLEX,
        .queue_size = LCD_MAX_TRANSFERS,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(LCD_SPI_HOST, &device_config, &s_spi), TAG, "the SPI bus can't take the panel");
    ESP_RETURN_ON_ERROR(sh8601_cs_as_gpio(), TAG, "the panel's CS can't be an output");

    esp_err_t error = sh8601_send_command(0x11, NULL, 0);
    esp_rom_delay_us(120000);
    static const uint8_t registers[][2] = {
        { 0xFE, 0x00 },
        { 0xC4, 0x80 },
        { 0x3A, 0x55 },
        { 0x35, 0x00 },
        { 0x53, 0x20 },
        { 0x51, LCD_DEFAULT_BRIGHTNESS },
        { 0x63, 0xFF },
    };
    for (uint32_t i = 0; error == ESP_OK && i < sizeof(registers) / sizeof(registers[0]); ++i)
    {
        error = sh8601_write_register(registers[i][0], registers[i][1]);
    }
    if (error == ESP_OK) { error = sh8601_send_address(0x2A, s_x_offset, s_x_offset + LCD_WIDTH - 1); }
    if (error == ESP_OK) { error = sh8601_send_address(0x2B, 0, LCD_HEIGHT - 1); }
    if (error == ESP_OK) { error = sh8601_send_command(0x29, NULL, 0); }
    if (error == ESP_OK) { error = sh8601_turn(sr_display_rotation_0); }
    s_started = error == ESP_OK;
    return error;
}

const panel_driver_t sr_esp32_panel_sh8601 = {
    .width = LCD_WIDTH,
    .height = LCD_HEIGHT,
    .te_pin = -1,   // Waveshare's boards don't wire the TE signal that sh8601_start turns on.
    .start = &sh8601_start,
    .turn = &sh8601_turn,
    .create_display = NULL,
    .send = &sh8601_send,
    .wait = &sh8601_wait,
    .set_on = &sh8601_set_on,
    .set_brightness = &sh8601_set_brightness,
};

#endif
