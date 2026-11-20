#include <assert.h>
#include <stddef.h>
#include <esp_heap_caps.h>
#include "lcd_display.h"
#include "lcd.h"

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

    sr_backbuffer_destroy(display->backbuffer);
    display->backbuffer = NULL;

    lcd_sleep();
}

static void lcd_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->backbuffer != NULL);
    lcd_address_set(0, 0, display->backbuffer->width - 1, display->backbuffer->height - 1);
    // Returns while the backbuffer is still being sent: see lcd_display_wait.
    lcd_push_colors_async((sr_pixel_t*)display->backbuffer->buffer, display->backbuffer->width * display->backbuffer->height);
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

    uint16_t width;
    uint16_t height;
    switch (rotation)
    {
        case sr_display_rotation_90: lcd_set_rotation(1, &width, &height); break;
        case sr_display_rotation_180: lcd_set_rotation(2, &width, &height); break;
        case sr_display_rotation_270: lcd_set_rotation(3, &width, &height); break;
        default /* sr_display_rotation_0 */: lcd_set_rotation(0, &width, &height); break;
    }

    sr_display_t* display = sr_display_create(&lcd_display_destroy, &lcd_display_present, allocator);
    if (display == NULL)
    {
        return NULL;
    }

    display->rotation = rotation;
    display->wait = &lcd_display_wait;

    display->backbuffer = sr_pixmap_create(width, height, NULL, allocator, dma_allocator);
    if (display->backbuffer == NULL)
    {
        assert(allocator.free != NULL);
        allocator.free(allocator.data, display);
        return NULL;
    }

    return display;
}
