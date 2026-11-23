#pragma once

#include "sr_backbuffer.h"

/* Which renderer nk_backbuffer_render draws Nuklear's commands with (1 by default):
 * 0: each command as one sr_backbuffer call, every outline 1 pixel wide. The fastest.
 * 1: as 0, but strokes thicker than a pixel are built from filled shapes, and colours with
 *    alpha 0 draw nothing. */
#ifndef NK_BACKBUFFER_RENDERER
#define NK_BACKBUFFER_RENDERER 1
#endif

/* 1 to blend plain (not rounded) filled rects whose colours are partly transparent, with
 * renderer 1 (0 by default: the UI is drawn opaque). Blending costs about 14 times as much
 * per pixel as an opaque fill on the ESP32, and the app's style makes every window
 * background partly transparent: it made a frame of the Nuklear demo 4 times as slow. */
#ifndef NK_BACKBUFFER_BLEND
#define NK_BACKBUFFER_BLEND 0
#endif
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_STANDARD_VARARGS
#include "nuklear.h"

#ifdef  __cplusplus
extern "C" {
#endif

/* Draws the context's command buffer to the backbuffer, within the backbuffer's current
 * scissor (which is left as it was), and clears the context for the next frame.
 * - With NK_BACKBUFFER_RENDERER 1, stroke thickness is honoured for every outline command,
 *   and a colour with alpha 0 draws nothing. With NK_BACKBUFFER_BLEND too, partly
 *   transparent colours are blended for plain (not rounded) filled rects.
 * - Multi-colour rects are blended; every other command draws its colours opaque.
 * - A filled polygon with more than SR_MAX_POLY_CORNERS points is drawn as its outline. */
NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer);
NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const sr_font_t* const font);
/* nuklear.h keeps nk_default_color_style file-local to the implementation;
 * this exposes it to other translation units (e.g. the demo's style configurator). */
NK_API const struct nk_color* nk_backbuffer_default_color_style(void);

#ifdef  __cplusplus
}
#endif
