#include <assert.h>
#include "sr_display.h"

sr_display_t* sr_display_create(sr_display_destroy_t destroy, sr_display_present_t present, sr_backbuffer_allocate_t alloc, sr_backbuffer_free_t free)
{
    sr_display_t* display = (sr_display_t*)alloc(sizeof(sr_display_t));
    assert(display != NULL);
    display->destroy = destroy;
    display->present = present;
    display->free = free;
    return display;
}

void sr_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->free != NULL);
    (display->destroy)(display);
    (display->free)(display);
}

void sr_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->present != NULL);
    (display->present)(display);
}
