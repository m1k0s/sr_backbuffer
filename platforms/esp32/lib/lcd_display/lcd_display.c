#include <assert.h>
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
// CO5300) take windows on even rows only.
#ifndef LCD_BAND_ROWS
#define LCD_BAND_ROWS 0
#endif

static void* dma_allocate(sr_handle_t data, size_t size)
{
    return heap_caps_malloc(size, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
}

static void dma_free(sr_handle_t data, void* ptr)
{
    assert(ptr != NULL);
    heap_caps_free(ptr);
}

static sr_allocator_t dma_allocator = { .allocate = &dma_allocate, .free = &dma_free };

static void lcd_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    SR_UNUSED(display);
    lcd_sleep();
}

// Sends whole rows (the frame, or a band of it). Returns while they are still being sent,
// once what was sent before has been: see lcd_display_wait.
static void lcd_display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    assert(display != NULL);
    SR_UNUSED(display);
    // Rows back to back, as one transfer.
    assert(pitch == (int32_t)(sizeof(sr_pixel_t) * w));
    SR_UNUSED(pitch);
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

sr_display_t* lcd_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator)
{
    lcd_init();

    // The rotation the panel gives, which can differ from the one asked for (the
    // SH8601's turns 90 and 270 degrees into 0 and 180).
    static const sr_display_rotation_t rotations[] = { sr_display_rotation_0, sr_display_rotation_90, sr_display_rotation_180, sr_display_rotation_270 };
    uint16_t width;
    uint16_t height;
    const lcd_rotation_t given = lcd_set_rotation((lcd_rotation_t)(((uint32_t)rotation / 90) & 3), &width, &height);

    sr_display_t* display = sr_display_create(width, height, LCD_BAND_ROWS, dma_allocator, &lcd_display_destroy, &lcd_display_send, &lcd_display_wait, allocator);
    if (display == NULL)
    {
        return NULL;
    }
    display->rotation = rotations[given];
    return display;
}
