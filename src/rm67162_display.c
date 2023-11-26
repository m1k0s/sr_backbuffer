#include <assert.h>
#include <esp_heap_caps.h>
#include "rm67162_display.h"
#include "rm67162.h"

static void rm67162_display_destroy(display_t* display)
{
    assert(display != NULL);
    assert(display->backbuffer != NULL);
    assert(display->backbuffer->buffer != NULL);
    heap_caps_free(display->backbuffer->buffer);
    display->backbuffer->buffer = NULL;
    backbuffer_destroy(display->backbuffer);
    display->backbuffer = NULL;
    lcd_sleep();
}

static void rm67162_display_present(display_t* display)
{
    assert(display != NULL);
    assert(display->backbuffer != NULL);
    lcd_address_set(0, 0, display->backbuffer->width - 1, display->backbuffer->height - 1);
    lcd_push_colors((pixel_t*)display->backbuffer->buffer, display->backbuffer->width * display->backbuffer->height);
}

display_t* rm67162_display_create(display_rotation_t rotation)
{
    display_t* display = display_alloc(&rm67162_display_destroy, &rm67162_display_present);
    assert(display != NULL);

    rm67162_init();

    uint16_t width;
    uint16_t height;
    switch (rotation)
    {
        case display_rotation_90: lcd_set_rotation(1, &width, &height); break;
        case display_rotation_180: lcd_set_rotation(2, &width, &height); break;
        case display_rotation_270: lcd_set_rotation(3, &width, &height); break;
        default /* display_rotation_0 */: lcd_set_rotation(0, &width, &height); break;
    }

    uint16_t pitch = sizeof(pixel_t) * width;
    uint8_t* buffer = (uint8_t*)heap_caps_malloc(pitch * height, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    display->backbuffer = backbuffer_pixmap_create(width, height, buffer);
    assert(display->backbuffer != NULL);

    return display;
}
