#pragma once

#include <SDL2/SDL.h>
#include <stdbool.h>
#include "sr_display.h"

#ifdef  __cplusplus
extern "C" {
#endif

sr_display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height, sr_display_rotation_t rotation, sr_backbuffer_allocate_t alloc, sr_backbuffer_free_t free);
bool sdl_event_pump(void);

static inline uint32_t millis(void)
{
    return SDL_GetTicks();
}

#ifdef  __cplusplus
}
#endif
