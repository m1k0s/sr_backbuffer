#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <esp_heap_caps.h>
#include "lcd_display.h"
#include "lcd.h"

// 0 for a backbuffer that holds the whole screen, in internal DMA capable RAM. Otherwise the
// display is banded (see sr_display_create): its backbuffer records what is drawn, and the
// present draws it this many rows at a time into two band pixmaps of that many rows, one
// drawn while the other is sent, which is all the internal RAM it takes (the recording
// goes through the app's allocator). Faster than a whole frame even where one fits (see
// platformio.ini, which sets it for every board). Keep it even: some panels (the SH8601 and
// CO5300) take windows on even rows only. Where the panel takes column windows, keep it a
// multiple of their width (LCD_COLUMN_WINDOW_ROWS): each window takes that many rows.
#ifndef LCD_BAND_ROWS
#define LCD_BAND_ROWS 0
#endif

// A driver's lcd_column_window_width, where it has column windows: lcd_display_interleave is
// written for it.
#define LCD_COLUMN_WINDOW_ROWS 4

// Bytes of never-run code placed before the app's in flash, to move every flash function of
// the app and the libraries it compiles by that much (this object links before the app's):
// timing a build at several pads shows how much of a difference is where the code landed
// (tools/board.py ENV --flags "-DPLACEMENT_PAD=256"). A multiple of 4; the instruction
// cache's sets repeat every 2048.
#ifndef PLACEMENT_PAD
#define PLACEMENT_PAD 0
#endif

#if PLACEMENT_PAD
#define PLACEMENT_PAD_STRING_(x) #x
#define PLACEMENT_PAD_STRING(x) PLACEMENT_PAD_STRING_(x)
static volatile bool placement_pad_run = false;
// It reads the flag for a relocation: the linker puts code without one after the rest.
static SR_NOINLINE void placement_pad(void)
{
    if (placement_pad_run)
    {
        __asm__ volatile(".fill " PLACEMENT_PAD_STRING(PLACEMENT_PAD) ", 1, 0");
    }
}
#endif

// Whether the display is turned by 90 or 270 degrees on a panel that can't exchange rows and
// columns: each LCD_COLUMN_WINDOW_ROWS rows of a frame go to the panel as a column window, of
// lcd_column_window_width columns.
static bool lcd_display_by_columns = false;

// Memory for a column window of each of the two bands in flight, the one being sent and the next
// (lcd_display_send_columns), and whose turn it is. Allocated once and kept.
static sr_pixel_t* lcd_display_windows[2] = { NULL, NULL };
static uint32_t lcd_display_next_window = 0;

// The pixels' allocator, from internal DMA-capable RAM. Its blocks, in bytes, as the heap sizes
// them: those not yet freed and the most there have been. Only the display allocates from it,
// on one thread.
static size_t dma_used = 0;
static size_t dma_peak = 0;

static void* dma_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    // Aligned for lcd_display_interleave.
    void* block = heap_caps_aligned_alloc(16, size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (block != NULL)
    {
        dma_used += heap_caps_get_allocated_size(block);
        if (dma_used > dma_peak) { dma_peak = dma_used; }
    }
    return block;
}

static void dma_free(sr_handle_t data, void* ptr)
{
    SR_UNUSED(data);
    assert(ptr != NULL);
    dma_used -= heap_caps_get_allocated_size(ptr);
    heap_caps_free(ptr);
}

static bool dma_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    usage->size = heap_caps_get_total_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    usage->used = dma_used;
    usage->largest = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    usage->peak = dma_peak;
    return true;
}

static sr_allocator_t dma_allocator = { .allocate = &dma_allocate, .free = &dma_free, .usage = &dma_usage };

static void lcd_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    SR_UNUSED(display);
    lcd_sleep();
    lcd_display_by_columns = false;
}

// Allocates lcd_display_windows, for frames of this width, unless it has been: false without
// the memory.
static bool lcd_display_reserve_windows(uint16_t width)
{
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (lcd_display_windows[i] != NULL) { continue; }
        lcd_display_windows[i] = (sr_pixel_t*)heap_caps_aligned_alloc(16, sizeof(sr_pixel_t) * LCD_COLUMN_WINDOW_ROWS * width, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (lcd_display_windows[i] == NULL) { return false; }
    }
    return true;
}

// Writes LCD_COLUMN_WINDOW_ROWS rows of w pixels as a column window, whose columns they are: the
// last row's first pixel, the row before's, up to the first row's, then their second pixels. Eight
// pixels of each row at a time, with the ESP32-S3's vector instructions, which read and write 16
// aligned bytes: 2 ms a 448x368 frame less than C that reads two at a time.
static void lcd_display_interleave(sr_pixel_t* window, const sr_pixel_t* rows, int32_t w)
{
    assert(sizeof(sr_pixel_t) == 2 && w % 8 == 0 && (uintptr_t)window % 16 == 0 && (uintptr_t)rows % 16 == 0);
    const sr_pixel_t* row0 = rows;
    const sr_pixel_t* row1 = rows + w;
    const sr_pixel_t* row2 = rows + 2 * w;
    const sr_pixel_t* row3 = rows + 3 * w;
    for (int32_t i = 0; i < w; i += 8)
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

// Sends a band as column windows. Row r of the frame is the panel's column height - 1 - r, top to
// bottom: turned 90 degrees clockwise, and for 270, 180 more by the panel's flips. The windows are
// sent from the band's own memory, which the display doesn't read once it has given it to send:
// each is written over the rows of the one before it, already interleaved, and the first into
// memory of its own. So the whole band is queued at once and sent while the next is drawn, and it
// is interleaved while the last one is still being sent.
static void lcd_display_send_columns(sr_display_t* display, sr_pixel_t* pixels, int16_t y, uint16_t w, uint16_t h)
{
    const int32_t n = LCD_COLUMN_WINDOW_ROWS;
    const int32_t height = display->backbuffer->height;
    assert(y % n == 0 && h % n == 0);
    sr_pixel_t* first = lcd_display_windows[lcd_display_next_window];
    lcd_display_next_window ^= 1;
    sr_pixel_t* window = first;
    for (int32_t i = 0; i < h; i += n)
    {
        sr_pixel_t* rows = pixels + i * w;
        lcd_display_interleave(window, rows, w);
        window = rows;
    }
    lcd_wait();
    window = first;
    for (int32_t i = 0; i < h; i += n)
    {
        lcd_columns_push((uint16_t)(height - n - (y + i)), (const uint16_t*)window);
        window = pixels + i * w;
    }
}

// Sends whole rows (the frame, or a band of it). Returns while they are still being sent,
// once what was sent before has been: see lcd_display_wait.
static void lcd_display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    assert(display != NULL);
    // Rows back to back, as one transfer.
    assert(pitch == (int32_t)(sizeof(sr_pixel_t) * w));
    SR_UNUSED(pitch);
    if (lcd_display_by_columns)
    {
        assert(x == 0 && w == display->backbuffer->width);
        // It overwrites the pixels, which only a band can lose.
        assert(display->band_rows != 0);
        lcd_display_send_columns(display, (sr_pixel_t*)pixels, y, w, h);
        return;
    }
    lcd_wait();
    lcd_address_set(x, y, x + w - 1, y + h - 1);
    lcd_push_colors_async((sr_pixel_t*)pixels, (uint32_t)w * h);
}

static void lcd_display_wait(sr_display_t* display)
{
    assert(display != NULL);
    SR_UNUSED(display);
    lcd_wait();
}

// Turns the panel by rotation, or the nearest it can, and gives the rotation the display has,
// the frame's size and whether its rows go as column windows: a panel that can't exchange
// rows and columns (the SH8601's turns 90 and 270 degrees into 0 and 180) takes 90 and 270
// that way where its driver has column windows.
static sr_display_rotation_t lcd_display_turn(sr_display_rotation_t rotation, uint16_t* width, uint16_t* height, bool* by_columns)
{
    static const sr_display_rotation_t rotations[] = { sr_display_rotation_0, sr_display_rotation_90, sr_display_rotation_180, sr_display_rotation_270 };
    const lcd_rotation_t asked = (lcd_rotation_t)(((uint32_t)rotation / 90) & 3);
    const lcd_rotation_t given = lcd_set_rotation(asked, width, height);
    *by_columns = given != asked && lcd_column_window_width() != 0;
    if (*by_columns)
    {
        const uint16_t panel_width = *width;
        *width = *height;
        *height = panel_width;
    }
    return rotations[*by_columns ? asked : given];
}

static void lcd_display_columns(bool by_columns)
{
    lcd_display_by_columns = by_columns;
    if (by_columns) { lcd_columns_begin(); }
}

sr_display_t* lcd_display_create(sr_display_rotation_t rotation, app_orientation_t orientation, bool rotatable, sr_allocator_t allocator)
{
#if PLACEMENT_PAD
    if (placement_pad_run)
    {
        placement_pad();
    }
#endif
    lcd_init();
    const bool has_columns = lcd_column_window_width() != 0;
    assert(!has_columns || (lcd_column_window_width() == LCD_COLUMN_WINDOW_ROWS && LCD_BAND_ROWS % LCD_COLUMN_WINDOW_ROWS == 0));
    uint16_t width;
    uint16_t height;
    bool by_columns;
    sr_display_rotation_t given = lcd_display_turn(rotation, &width, &height, &by_columns);
    if ((orientation == APP_ORIENTATION_PORTRAIT && width > height) || (orientation == APP_ORIENTATION_LANDSCAPE && height > width))
    {
        given = lcd_display_turn((sr_display_rotation_t)(((uint32_t)rotation + 90) % 360), &width, &height, &by_columns);
    }

    // A display that turns is made at its largest, then resized: buffers only grow, to twice
    // what they had, and on a Waveshare board two band pixmaps of twice a portrait band's don't
    // fit beside the two they replace.
    const uint16_t largest = width > height ? width : height;
    if (has_columns && (by_columns || rotatable) && !lcd_display_reserve_windows(largest))
    {
        return NULL;
    }
    sr_display_t* display = sr_display_create(rotatable ? largest : width, rotatable ? largest : height, LCD_BAND_ROWS, dma_allocator, &lcd_display_destroy, &lcd_display_send, &lcd_display_wait, allocator);
    if (display == NULL)
    {
        return NULL;
    }
    if (rotatable && !sr_display_resize(display, width, height))
    {
        sr_display_destroy(display);
        return NULL;
    }
    display->rotation = given;
    lcd_display_columns(by_columns);
    return display;
}

bool lcd_display_set_rotation(sr_display_t* display, sr_display_rotation_t rotation)
{
    assert(display != NULL);
    lcd_wait();
    if (lcd_display_by_columns) { lcd_columns_end(); }
    uint16_t width;
    uint16_t height;
    bool by_columns;
    sr_display_rotation_t given = lcd_display_turn(rotation, &width, &height, &by_columns);
    const bool resized = (!by_columns || lcd_display_reserve_windows(width)) && sr_display_resize(display, width, height);
    if (!resized)
    {
        // Back as it was, at the size it still has.
        given = lcd_display_turn(display->rotation, &width, &height, &by_columns);
    }
    display->rotation = given;
    lcd_display_columns(by_columns);
    // The screen shows the last frame turned: send all of the next.
    sr_display_invalidate(display);
    return resized;
}

void lcd_display_set_power(sr_display_t* display, bool on)
{
    assert(display != NULL);
    if (on)
    {
        lcd_wake();
        if (lcd_display_by_columns) { lcd_columns_begin(); }
        // A panel needn't keep its pixels while asleep: send all of the next frame.
        sr_display_invalidate(display);
    }
    else
    {
        lcd_wait();
        if (lcd_display_by_columns) { lcd_columns_end(); }
        lcd_sleep();
    }
}

void lcd_display_set_brightness(sr_display_t* display, int32_t level)
{
    assert(display != NULL);
    SR_UNUSED(display);
    lcd_wait();
    if (lcd_display_by_columns) { lcd_columns_end(); }
    lcd_set_brightness(level);
    if (lcd_display_by_columns) { lcd_columns_begin(); }
}
