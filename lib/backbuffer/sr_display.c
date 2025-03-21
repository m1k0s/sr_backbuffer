#include <assert.h>
#include "sr_display.h"

sr_display_t* sr_display_create(sr_display_destroy_t destroy, sr_display_present_t present, sr_allocator_t allocator)
{
    assert(allocator.allocate != NULL);
    sr_display_t* display = (sr_display_t*)allocator.allocate(sizeof(sr_display_t));
    assert(display != NULL);
    display->destroy = destroy;
    display->present = present;
    display->allocator = allocator;
    return display;
}

void sr_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->destroy != NULL);
    display->destroy(display);
    assert(display->allocator.free != NULL);
    display->allocator.free(display);
}

void sr_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->present != NULL);
    display->present(display);
}
