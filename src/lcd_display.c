#include <assert.h>
#include <esp_heap_caps.h>
#include "lcd_display.h"
#include "lcd.h"

static void lcd_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->backbuffer != NULL);
    assert(display->backbuffer->buffer != NULL);
    heap_caps_free(display->backbuffer->buffer);
    display->backbuffer->buffer = NULL;
    sr_backbuffer_destroy(display->backbuffer);
    display->backbuffer = NULL;
    lcd_sleep();
}

static void lcd_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->backbuffer != NULL);
    lcd_address_set(0, 0, display->backbuffer->width - 1, display->backbuffer->height - 1);
    lcd_push_colors((sr_pixel_t*)display->backbuffer->buffer, display->backbuffer->width * display->backbuffer->height);
}

sr_display_t* lcd_display_create(sr_display_rotation_t rotation, sr_backbuffer_allocate_t alloc, sr_backbuffer_free_t free)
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

    uint16_t pitch = sizeof(sr_pixel_t) * width;
    uint8_t* buffer = (uint8_t*)heap_caps_malloc(pitch * height, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    sr_display_t* display = sr_display_create(&lcd_display_destroy, &lcd_display_present, alloc, free);
    assert(display != NULL);

    display->backbuffer = sr_pixmap_create(width, height, buffer, alloc, free);
    assert(display->backbuffer != NULL);

    return display;
}
