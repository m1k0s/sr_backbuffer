#include <stdlib.h>
#include <assert.h>
#include "display.h"

display_t* display_alloc(display_destroy_t destroy, display_present_t present)
{
    display_t* display = (display_t*)malloc(sizeof(display_t));
    assert(display != NULL);
    display->destroy = destroy;
    display->present = present;
    return display;
}

void display_destroy(display_t* display)
{
    assert(display != NULL);
    assert(display->destroy != NULL);
    (display->destroy)(display);
    free(display);
}

void display_present(display_t* display)
{
    assert(display != NULL);
    assert(display->present != NULL);
    (display->present)(display);
}
