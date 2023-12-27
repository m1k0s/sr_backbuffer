#pragma once

#include <SDL2/SDL.h>
#include <stdbool.h>
#include "display.h"

#ifdef  __cplusplus
extern "C" {
#endif

display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height, display_rotation_t rotation);
bool sdl_event_pump(void);

static inline uint32_t millis(void)
{
    return SDL_GetTicks();
}

#ifdef  __cplusplus
}
#endif
