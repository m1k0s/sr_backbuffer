// SPDX-License-Identifier: Zlib
// Copyright (c) 2023-2026 Michael Steliaros. The licence is at the end of this file.

#pragma once

/**
 *  @file nuklear_backbuffer.h
 *  A Nuklear backend that draws a Nuklear context's commands into an sr_backbuffer.h backbuffer,
 *  with text in sr_font_t fonts. nuklear_backbuffer.c also compiles Nuklear's implementation,
 *  with its default allocator and standard varargs.
 *  @code
 *  struct nk_user_font user_font;
 *  nk_backbuffer_font(&user_font, &font);
 *  struct nk_context context;
 *  nk_init_default(&context, &user_font);
 *
 *  // Each frame: input, the UI, then
 *  nk_backbuffer_render(&context, backbuffer);
 *  @endcode
 *  nk_backbuffer_changed() tells whether a frame's UI draws anything other than the last one's,
 *  so that an app can skip a frame that would draw the same.
 *
 *  With NK_BACKBUFFER_WIDGETS, a script can find a widget by its name rather than its position:
 *  nk_backbuffer_widgets_init() starts recording where they are and nk_backbuffer_find_widget()
 *  finds one.
 */

#include "sr_backbuffer.h"

// Released with one version of sr_backbuffer.h, this one's: a copy from another release may not
// match it.
#if SR_BACKBUFFER_VERSION != 0x010000
#error "nuklear_backbuffer.h needs the sr_backbuffer.h of its own release, 1.0.0"
#endif

/**
 *  Which renderer nk_backbuffer_render() uses, 1 by default. 0 draws each command as one
 *  sr_backbuffer.h call, with every outline a pixel wide: the fastest. 1 does the same, but
 *  builds strokes thicker than a pixel from filled shapes and draws nothing for colours with
 *  alpha 0.
 */
#ifndef NK_BACKBUFFER_RENDERER
#define NK_BACKBUFFER_RENDERER 1
#endif

/**
 *  1 to blend filled rects with square corners whose colours are partly transparent, with
 *  renderer 1. 0 by default, which draws the UI opaque: blending costs about 14 times as much
 *  per pixel as an opaque fill on the ESP32 and made a frame of the Nuklear demo 4 times as
 *  slow.
 */
#ifndef NK_BACKBUFFER_BLEND
#define NK_BACKBUFFER_BLEND 0
#endif

/**
 *  1 to antialias the edges of circles, rounded rects and arcs, filled or outlined at any
 *  thickness, with either renderer. 0 by default: an antialiased shape costs about 2 to 3 times
 *  as much as an aliased one on the ESP32, all of it in its edge. Lines, polygons, triangles and
 *  curves, and a thick arc's radii, are drawn aliased. Antialiased edges lie on the pixels' outer
 *  edges, so a shape can look up to half a pixel larger. Needs the library built with
 *  SR_ANTIALIAS.
 */
#ifndef NK_BACKBUFFER_ANTIALIAS
#define NK_BACKBUFFER_ANTIALIAS 0
#endif

/**
 *  1 to record where each frame's widgets are, so that nk_backbuffer_find_widget() can find them by
 *  name. 0 by default: nothing is then recorded and nothing found. The
 *  desktops' builds with REPORT_SNAPSHOT, which run scripts, set it to 1.
 */
#ifndef NK_BACKBUFFER_WIDGETS
#define NK_BACKBUFFER_WIDGETS 0
#endif

#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_STANDARD_VARARGS
// Commands' padding is zeroed, so that a frame's commands can be compared with the last's
// (nk_backbuffer_changed).
#define NK_ZERO_COMMAND_MEMORY
#include "nuklear.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Draws a Nuklear context's commands into a backbuffer, inside its scissor, which is left as it
 *  was. Then clears the context for the next frame.
 *  - With NK_BACKBUFFER_RENDERER 1, outlines are as thick as Nuklear asks and colours with alpha
 *    0 draw nothing. With NK_BACKBUFFER_BLEND as well, partly transparent filled rects with
 *    square corners are blended.
 *  - Rects with a colour at each corner are blended. Every other command is drawn opaque, but
 *    with NK_BACKBUFFER_ANTIALIAS the edges of circles, rounded rects and arcs are blended.
 *  @param context      the context.
 *  @param backbuffer   the backbuffer.
 */
NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer);

/**
 *  Tells whether a context's commands draw anything other than they did when last given to it,
 *  and keeps a copy of them in last if so. Call it once the UI is built, before
 *  nk_backbuffer_render(). When it returns false and nothing else the frame draws has changed,
 *  the frame can be skipped: call nk_clear() instead of drawing, and don't present it. The
 *  screen then keeps showing the last frame.
 *  @code
 *  struct nk_buffer last;
 *  nk_buffer_init_default(&last);
 *
 *  // Each frame: input, the UI, then
 *  if (nk_backbuffer_changed(&context, &last) || other_content_changed)
 *  {
 *      // Draw the frame, nk_backbuffer_render() included, and present it.
 *  }
 *  else
 *  {
 *      nk_clear(&context);
 *  }
 *
 *  nk_buffer_free(&last);
 *  @endcode
 *  Images are compared by their pointer and version (sr_backbuffer_t::version), not their pixels.
 *  One created where a destroyed one was in memory counts as changed. Text counts as changed when
 *  its nk_user_font is given another sr_font_t, or its font is identified again
 *  (sr_font_identify()).
 *  last grows as the commands need and keeps its memory. If it can't grow, every frame counts as
 *  changed until it can.
 *  @param context  the context, its UI built.
 *  @param last     the commands of the frame it was last given, which it replaces if they
 *                  differ: empty before the first frame. Each context needs its own.
 *  @return true if the commands draw anything other than last's.
 */
NK_API bool nk_backbuffer_changed(struct nk_context* context, struct nk_buffer* last);

/**
 *  Sets a Nuklear font up to draw text in an sr_font_t: Nuklear measures text with it and
 *  nk_backbuffer_render() draws in it.
 *  @param user_font    the Nuklear font to set up.
 *  @param font         the font, which must outlive user_font.
 */
NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const sr_font_t* const font);

/**
 *  Nuklear's default colours, which nuklear.h keeps private to its implementation, for code
 *  elsewhere such as the demo's style configurator.
 *  @return NK_COLOR_COUNT colours.
 */
NK_API const struct nk_color* nk_backbuffer_default_color_style(void);

/**
 *  Starts recording a context's widgets. Call it after the context's nk_init function. The record
 *  is replaced by each frame that nk_backbuffer_render() draws, and grows as widgets need.
 *  @param context  the context.
 *  @return false if there is no memory for the record. The context works without it.
 */
NK_API bool nk_backbuffer_widgets_init(struct nk_context* context);

/**
 *  Stops recording a context's widgets and frees the record. Call it before nk_free().
 *  @param context  the context.
 */
NK_API void nk_backbuffer_widgets_free(struct nk_context* context);

/**
 *  Names the next widget, for one that has no text in it or beside it, or whose text changes. The
 *  name replaces any that the widget would have had from its text.
 *  @code
 *  nk_backbuffer_name_widget(&nk, "Timeline");
 *  const enum nk_widget_layout_states state = nk_widget(&bounds, &nk);
 *  @endcode
 *  @param context  the context.
 *  @param name     optional. The name, null-terminated. It is copied. Pass NULL if the widget isn't
 *                  clicked, such as a picture: it is then left out of the record.
 */
NK_API void nk_backbuffer_name_widget(struct nk_context* context, const char* name);

/**
 *  Names a part of the last widget that is clicked by itself, or a label that goes with it and can be
 *  dragged. The part is found as the widget's name, a slash and the part's: "Speed/label". The arrow
 *  that opens a tree's node has a name already: "bearer/expand".
 *  @param context  the context.
 *  @param part     the part's name, null-terminated. It is copied.
 *  @param bounds   where the part is, in the backbuffer's pixels.
 */
NK_API void nk_backbuffer_name_part(struct nk_context* context, const char* part, struct nk_rect bounds);

/**
 *  Finds a widget of the last frame drawn, by any of its names: the one that the app gave it, or
 *  else the text in it and the label to its left in its row. A widget in an open popup, such as a
 *  combo's list, is found before those under it. Call it between frames.
 *  @param context      the context.
 *  @param name         the widget's name, null-terminated, in full and with its case.
 *  @param window       optional. The title of the window to look in. Pass NULL for all of them.
 *  @param[out] bounds  where to click the widget: the bounds of its text if that is one of its
 *                      names, as some widgets, such as a tree's nodes, only take clicks on their
 *                      text, or else the widget's. Only the part in view.
 *  @param[out] error   why no widget was found: none has the name, with the names nearest to it, or
 *                      several have. Null-terminated, and empty if one was found.
 *  @param error_size   the size of error in bytes.
 *  @return true if exactly one widget in view has the name.
 */
NK_API bool nk_backbuffer_find_widget(const struct nk_context* context, const char* name, const char* window,
                                      struct nk_rect* bounds, char* error, uint32_t error_size);

/**
 *  Writes a line for each widget in view in the last frame drawn: its window, names and bounds.
 *  @param context  the context.
 *  @param write    optional. Called with each line, such as platform_log(). Pass NULL to only count.
 *  @return how many of the widgets that are wholly in view have no name.
 */
NK_API uint32_t nk_backbuffer_list_widgets(const struct nk_context* context, void (*write)(const char* text));

#ifdef  __cplusplus
}
#endif

/*
    zlib License

    Copyright (c) 2023-2026 Michael Steliaros

    This software is provided 'as-is', without any express or implied
    warranty. In no event will the authors be held liable for any damages
    arising from the use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
       claim that you wrote the original software. If you use this software
       in a product, an acknowledgment in the product documentation would be
       appreciated but is not required.
    2. Altered source versions must be plainly marked as such, and must not be
       misrepresented as being the original software.
    3. This notice may not be removed or altered from any source distribution.
*/
