#pragma once

#include <SDL2/SDL.h>
#include <stdbool.h>
#include "sr_display.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Create an SDL window backed display container.
 *  @param name  the SDL window name.
 *  @param width  the SDL window width.
 *  @param height  the SDL window height.
 *  @param rotation  the display rotation.
 *  @param allocator    the allocator to use.
 *  @return the newly allocated display container.
 */
sr_display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height, sr_display_rotation_t rotation, sr_allocator_t allocator);

bool sdl_event_pump(void);

static inline uint32_t millis(void)
{
    return SDL_GetTicks();
}

#ifdef  __cplusplus
}
#endif
