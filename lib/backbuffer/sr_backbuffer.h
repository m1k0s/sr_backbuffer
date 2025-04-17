#pragma once

/**
 *  @file
 *  Backbuffer creation & drawing functionality.
 */

#include <stdint.h>
#include <stddef.h>
#include "sr_allocator.h"
#include "sr_fixed_point.h"
#include "sr_pixel.h"
#include "sr_font.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Backbuffer format type.
 */
typedef enum
{
    sr_backbuffer_type_pixmap = 1 << 0,     ///< Backbuffer is a pixmap (one \ref sr_pixel_t per pixel).
    sr_backbuffer_type_bitmap = 1 << 1,     ///< Backbuffer is a bitmap (one bit per pixel).
    sr_backbuffer_type_external = 1 << 7    ///< Flag indicating that the bitmap allocation policy is external.
} sr_backbuffer_type_t;

/**
 *  The backbuffer.
 */
typedef struct
{
    uint8_t* buffer;    ///< The backbuffer backing memory.

    uint16_t width;     ///< The backbuffer width (pixels).
    uint16_t height;    ///< The backbuffer height (pixels).
    uint16_t pitch;     ///< The backbuffer pitch (bytes).

    int16_t scissor_x0; ///< The backbuffer scissor top-left x coordinate.
    int16_t scissor_y0; ///< The backbuffer scissor top-left y coordinate.
    int16_t scissor_x1; ///< The backbuffer scissor bottom-right x coordinate.
    int16_t scissor_y1; ///< The backbuffer scissor bottom-right y coordinate.

    sr_backbuffer_type_t type;  ///< The backbuffer type.

    sr_allocator_t allocator;              ///< Allocator details.
    sr_allocator_t backbuffer_allocator;   ///< Backbuffer allocator details (or NULL).
} sr_backbuffer_t;

/**
 *  No clip bounds checked yet - full clipping.
 */
#define SR_CLIP_CHECKED_NONE    0x0

/**
 *  Left clip bound checked.
 */
#define SR_CLIP_CHECKED_LEFT    0x1

/**
 *  Top clip bound checked.
 */
#define SR_CLIP_CHECKED_TOP     0x2

/**
 *  Right clip bound checked.
 */
#define SR_CLIP_CHECKED_RIGHT   0x4

/**
 *  Bottom clip bound checked.
 */
#define SR_CLIP_CHECKED_BOTTOM  0x8

/**
 *  All clip bound checked - no clipping.
 */
#define SR_CLIP_CHECKED_ALL     (SR_CLIP_CHECKED_LEFT | SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_RIGHT | SR_CLIP_CHECKED_BOTTOM)

/**
 *  Create a backbuffer representing a bitmap of the specified size.
 *  @note Bitmaps cannot be written to by any of the clear, draw, fill or interpolate functions.
 *  @param w    width in pixels.
 *  @param h    height in pixels.
 *  @param bitmap_data    the bitmap data pointer if the source data is already known, or NULL .
 *  @param allocator    the general allocator to use.
 *  @param backbuffer_allocator    the backbuffer memory allocator to use (can be different to allocator).
 *  @return the newly created bitmap.
 */
sr_backbuffer_t* sr_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator);

/**
 *  Create a backbuffer representing a pixmap of the specified size.
 *  @note Subject to pixmap memory being read-write, pixmaps can themselves be targets of any
 *  of the clear, draw, fill or interpolate functions.
 *  @param w    width in pixels.
 *  @param h    height in pixels.
 *  @param pixmap_data    the pixmap data pointer if the source data is already known, or NULL.
 *  @param allocator    the allocator to use.
 *  @param backbuffer_allocator    the backbuffer memory allocator to use (can be different to allocator).
 *  @return the newly created pixmap.
 */
sr_backbuffer_t* sr_pixmap_create(uint16_t w, uint16_t h, uint8_t* pixmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator);

/**
 *  Destroy the supplied backbuffer.
 *  @param backbuffer   the backbuffer to destroy.
 */
void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer);

/**
 *  Reset the backbuffer scissor rect to the full extents.
 *  @param backbuffer   the backbuffer.
 */
void sr_scissor_reset(sr_backbuffer_t* backbuffer);

/**
 *  Set the backbuffer scissor rect.
 *  \note The rect will be clamped to the backbuffer size.
 *  @param backbuffer   the backbuffer.
 *  @param x    the scissor rect top-left x coordinate.
 *  @param y    the scissor rect top-left y coordinate.
 *  @param w    the scissor rect width.
 *  @param h    the scissor rect height.
 */
void sr_scissor(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h);

/**
 *  Check the supplied rect against the backbuffer scissor rect and compute a check mask
 *  that can be passed to subsequence draw calls that are known to be fully contained in
 *  the supplied rect.
 *  The mask is used to optimise clipping checks against the sides of the scissor rect.
 *  \note If used incorrectly, subsequent draw calls will likely cause asserts in DEBUG
 *  (and most likely a crash in NDEBUG).
 *  @param backbuffer   the backbuffer.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @return a check mask that can be passed to draw calls inside the supplied rect.
 */
uint16_t sr_scissor_check_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h);

/**
 *  Clear the backbuffer scissor rect to the specified color.
 *  @param backbuffer   the backbuffer.
 *  @param color    the clear color.
 */
void sr_clear(sr_backbuffer_t* backbuffer, sr_pixel_t color);

/**
 *  Draw a line.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the line start x coordinate.
 *  @param y0   the line start y coordinate.
 *  @param x1   the line end x coordinate.
 *  @param y1   the line end y coordinate.
 *  @param color    the draw color.
 */
void sr_draw_line(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color);

/**
 *  Draw an antialiased line.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the line start x coordinate.
 *  @param y0   the line start y coordinate.
 *  @param x1   the line end x coordinate.
 *  @param y1   the line end y coordinate.
 *  @param aa_color    the precomputed antialiased color to use for drawing.
 */
void sr_draw_aa_line(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, const sr_aa_pixel_t* aa_color);

/**
 *  Draw a horizontal line.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the line start x coordinate.
 *  @param y0   the line y coordinate.
 *  @param x1   the line end x coordinate.
 *  @param color    the draw color.
 */
void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color);

/**
 *  Draw a vertical line.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the line x coordinate.
 *  @param y0   the line start y coordinate.
 *  @param y1   the line end y coordinate.
 *  @param color    the draw color.
 */
void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color);

/**
 *  Draw a rectangle outline.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @param color    the draw color.
 */
void sr_draw_rect(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);

/**
 *  Draw a filled rectangle.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @param color    the fill color.
 */
void sr_fill_rect(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);

/**
 *  Draw a gradient-filled rectangle.
 *  The fill color is interpolated from the four corner colors.
 *  If any of the alpha values are non-opaque, the fill operation is additionally alpha-blended with the contents of the backbuffer.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @param tl   the top-left ARGB fill color.
 *  @param tr   the top-right ARGB fill color.
 *  @param bl   the bottom-left ARGB fill color.
 *  @param br   the bottom-right ARGB fill color.
 */
void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br);

/**
 *  Draw an circular outline.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the circumscribed rect top-left x coordinate.
 *  @param y    the circumscribed rect top-left y coordinate.
 *  @param w    the circumscribed rect width.
 *  @param h    the circumscribed rect height.
 *  @param color    the draw color.
 */
void sr_draw_circle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);

/**
 *  Draw a filled circle.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the circumscribed rect top-left x coordinate.
 *  @param y    the circumscribed rect top-left y coordinate.
 *  @param w    the circumscribed rect width.
 *  @param h    the circumscribed rect height.
 *  @param color    the draw color.
 */
void sr_fill_circle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);

/**
 *  Draw a rectangle outline with rounded corners.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @param radius   the corner radius (>= 0).
 *  @param color    the draw color.
 */
void sr_draw_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color);

/**
 *  Draw a filled rectangle with rounded corners.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the rect top-left x coordinate.
 *  @param y    the rect top-left y coordinate.
 *  @param w    the rect width.
 *  @param h    the rect height.
 *  @param radius   the corner radius (>= 0).
 *  @param color    the fill color.
 */
void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color);

/**
 *  Draw an arc at the specified center & radius.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param cx   the circle center x coordinate.
 *  @param cy   the circle center y coordinate.
 *  @param radius   the circle radius.
 *  @param a_min    the arc start angle (degrees).
 *  @param a_max    the arc end angle (degrees).
 *  @param color    the draw color.
 */
void sr_draw_arc(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

/**
 *  Draw a circle sector outline at the specified center & radius.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param cx   the circle center x coordinate.
 *  @param cy   the circle center y coordinate.
 *  @param radius   the circle radius.
 *  @param a_min    the arc start angle (degrees).
 *  @param a_max    the arc end angle (degrees).
 *  @param color    the draw color.
 */
void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

/**
 *  Draw a filled circle sector at the specified center & radius.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param cx   the circle center x coordinate.
 *  @param cy   the circle center y coordinate.
 *  @param radius   the circle radius.
 *  @param a_min    the arc start angle (degrees).
 *  @param a_max    the arc end angle (degrees).
 *  @param color    the draw color.
 */
void sr_fill_arc(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

/**
 *  Draw a triangle outline.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the first vertex x coordinate.
 *  @param y0   the first vertex y coordinate.
 *  @param x1   the second vertex x coordinate.
 *  @param y1   the second vertex y coordinate.
 *  @param x2   the third vertex x coordinate.
 *  @param y2   the third vertex y coordinate.
 *  @param color    the draw color.
 */
void sr_draw_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);

/**
 *  Draw a filled triangle.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the first vertex x coordinate.
 *  @param y0   the first vertex y coordinate.
 *  @param x1   the second vertex x coordinate.
 *  @param y1   the second vertex y coordinate.
 *  @param x2   the third vertex x coordinate.
 *  @param y2   the third vertex y coordinate.
 *  @param color    the draw color.
 */
void sr_fill_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);

/**
 *  Draw a bezier curve between the four control points.
 *  @note This is using a 2-recursion-step implementation always producing exactly 25 vertices.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x0   the first control point x coordinate.
 *  @param y0   the first control point y coordinate.
 *  @param x1   the second control point x coordinate.
 *  @param y1   the second control point y coordinate.
 *  @param x2   the third control point x coordinate.
 *  @param y2   the third control point y coordinate.
 *  @param x3   the fourth control point x coordinate.
 *  @param y3   the fourth control point y coordinate.
 *  @param color    the draw color.
 */
void sr_draw_curve(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color);

/**
 *  Draw a arbitrary polyline between the specified vertices.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param coords   the coordinate array (x0, y0, x1, y1, ...).
 *  @param count    the number of points in the coordinate array.
 *  @param color    the draw color.
 */
void sr_draw_polyline(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color);

/**
 *  Draw a (closed) arbitrary polygon between the specified vertices.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param coords   the coordinate array (x0, y0, x1, y1, ...).
 *  @param count    the number of points in the coordinate array.
 *  @param color    the draw color.
 */
void sr_draw_polygon(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color);

/**
 *  Draw a filled arbitrary polygon between the specified vertices.
 *  @note Uses the polygon fill algorithm by Darel Rex Finley, 2007 and is here for completeness.
 *  @todo Revisit for performance.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param coords   the coordinate array (x0, y0, x1, y1, ...).
 *  @param count    the number of points in the coordinate array.
 *  @param color    the draw color.
 */
void sr_fill_polygon(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color);

/**
 *  Draw an image/sprite/backbuffer at the specified rect in a stretch-blit fashion.
 *  The source image scissor rect is used to constrain the source rect.
 *  @note No bilinear interpolation due to performance implications for now.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param x    the target rect top-left x coordinate.
 *  @param y    the target rect top-left y coordinate.
 *  @param w    the target rect width.
 *  @param h    the target rect height.
 *  @param image    the source image.
 *  @param color    the fill color (only used if the source is a bitmap).
 */
void sr_draw_image(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_backbuffer_t* image, sr_pixel_t color);

/**
 *  Draw text at the specified rect using the supplied font.
 *  @note The supplied rect is used as a scissor rect in the backbuffer and not as a stretch-blit target.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param length   the text length.
 *  @param text the text.
 *  @param x    the target scissor-rect top-left x coordinate.
 *  @param y    the target scissor-rect top-left y coordinate.
 *  @param w    the target scissor-rect width.
 *  @param h    the target scissor-rect height.
 *  @param font the font.
 *  @param color    the fill color (only used if the font is a bitmap font).
 */
void sr_draw_text(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const sr_font_t* const font, sr_pixel_t color);

#include "sr_backbuffer_interpolators.h"

/**
 *  Draw a filled triangle.
 *  @param backbuffer   the backbuffer.
 *  @param checked    clipping checked mask.
 *  @param n    the vertex size.
 *  @param v0   the first vertex interpolation vector.
 *  @param v1   the second vertex interpolation vector.
 *  @param v2   the third vertex interpolation vector.
 *  @param interpolate_scanline the scanline function pointer.
 *  @param data the scanline function internal data pointer.
 */
void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, void* data);

#ifdef  __cplusplus
}
#endif
