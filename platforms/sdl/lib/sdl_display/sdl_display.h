#pragma once

#include <SDL2/SDL.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Create an SDL window backed display container.
 *  @param name  the SDL window name.
 *  @param width  the SDL window width.
 *  @param height  the SDL window height.
 *  @param rotation  the display rotation.
 *  @param vsync  whether sr_display_present waits for the display's refresh (vsync): with
 *                false it doesn't, so the frame rate isn't capped at the refresh rate (it
 *                then uses the OpenGL renderer, unless SDL_RENDER_DRIVER picks one).
 *  @param band_rows    0 for a backbuffer that holds the whole window; otherwise the
 *                      display is banded, with bands of this many rows (see sr_display_create).
 *  @param allocator    the allocator to use.
 *  @return the newly allocated display container.
 */
sr_display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height, sr_display_rotation_t rotation, bool vsync, uint16_t band_rows, sr_allocator_t allocator);

/**
 *  Get the SDL window of a display created by sdl_display_create().
 *  @param display  the display.
 *  @return the SDL window.
 */
SDL_Window* sdl_display_window(const sr_display_t* display);

/**
 *  Take every pending SDL event off the queue and discard it; the keyboard state is
 *  updated on the way. Call once per frame when nothing else polls SDL events.
 *  @return true if the app should quit (one of the events was SDL_QUIT).
 */
bool sdl_event_pump(void);

#ifdef  __cplusplus
}
#endif
