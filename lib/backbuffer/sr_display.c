#include <stdlib.h>
#include <assert.h>
#include "sr_display.h"

sr_display_t* sr_display_alloc(sr_display_destroy_t destroy, sr_display_present_t present)
{
    sr_display_t* display = (sr_display_t*)malloc(sizeof(sr_display_t));
    assert(display != NULL);
    display->destroy = destroy;
    display->present = present;
    return display;
}

void sr_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->destroy != NULL);
    (display->destroy)(display);
    free(display);
}

void sr_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->present != NULL);
    (display->present)(display);
}
