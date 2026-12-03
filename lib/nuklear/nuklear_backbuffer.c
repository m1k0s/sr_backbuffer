// SPDX-License-Identifier: Zlib
// Copyright (c) 2023-2026 Michael Steliaros. The licence is at the end of this file.

#include <string.h>
#include "nuklear_backbuffer.h"

#define NK_INV_SQRT maths_reciprocal_sqrt_float
static inline float maths_reciprocal_sqrt_float(float n)
{
    return SR_FIXED_TO_FLOAT(sr_maths_reciprocal_sqrt(SR_FLOAT_TO_FIXED(n)));
}

/* Nuklear works in radians, of any sign and size; sr_maths_trig takes degrees in [0, 360). */
static inline sr_fixed_t maths_radians_to_degrees(float a)
{
    sr_fixed_t degrees = SR_FLOAT_TO_FIXED(a * (180.0f / 3.1415926535f)) % SR_FIXED_360;
    if (degrees < 0) { degrees += SR_FIXED_360; }
    return degrees;
}

#define NK_SIN maths_trig_float_sin
static inline float maths_trig_float_sin(float a)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(maths_radians_to_degrees(a), &sina, &cosa);
    return SR_FIXED_TO_FLOAT(sina);
}

#define NK_COS maths_trig_float_cos
static inline float maths_trig_float_cos(float a)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(maths_radians_to_degrees(a), &sina, &cosa);
    return SR_FIXED_TO_FLOAT(cosa);
}

static inline sr_pixel_t nk_color_to_pixel(const struct nk_color* c)
{
    return sr_pack_pixel(c->r, c->g, c->b);
}

/* What NK_BACKBUFFER_RENDERER 1 (and NK_BACKBUFFER_BLEND) add to 0. When one is false the
 * compiler drops the code it guards, which still compiles (as the library's if (false)
 * paths do). */
enum { nk_backbuffer_strokes_and_alpha = NK_BACKBUFFER_RENDERER >= 1 };
enum { nk_backbuffer_blend = nk_backbuffer_strokes_and_alpha && NK_BACKBUFFER_BLEND };

/* A command's stroke thickness: 1 with renderer 0, which draws every outline 1 pixel wide. */
static inline int32_t nk_backbuffer_thickness(int32_t line_thickness)
{
    return nk_backbuffer_strokes_and_alpha ? line_thickness : 1;
}

/* Alpha: sr_backbuffer's draw calls take opaque colours. With renderer 1 a colour with alpha
 * 0 draws nothing, and with NK_BACKBUFFER_BLEND a plain (not rounded) filled rect with a
 * partly transparent colour is blended, which covers window, header and widget
 * backgrounds. Every other command draws a partly transparent colour as if it were
 * opaque, as renderer 0 does every one. */
static inline bool nk_color_is_visible(const struct nk_color* c)
{
    return !nk_backbuffer_strokes_and_alpha || c->a != 0;
}

/* Strokes: sr_backbuffer's outlines are one pixel wide. A thicker stroke is built from
 * filled shapes at subpixel precision (sr_interpolate_polygon), which cover the pixel centres
 * within half the thickness of the outline's own pixel centres: straight segments are a quad
 * each (half a pixel longer at both ends, so that they cover their end pixels as a 1 pixel
 * line does), with a disc on each joint that turns too sharply for the segments' ends to
 * cover; circles, arcs and rounded corners are a band of quads between two concentric
 * curves. Neighbouring shapes share their vertices exactly, so the fill rule leaves no gaps
 * between them. Curves and bands are cut into as few pieces as keep them within a quarter of
 * a pixel of the true curve.
 * A stroke that is `thickness` pixels wide covers the 1 pixel outline, (thickness - 1) / 2
 * pixels outside it (for a path: above it, or to its left) and the rest inside. */

/* The first pixel centre at or after a fixed-point coordinate. */
static inline int32_t nk_backbuffer_ceil(sr_fixed_t v)
{
    return SR_FIXED_TO_INT32(v + SR_FIXED_1 - 1);
}

/* Fills a convex polygon of count (at most 12) fixed-point points. */
static void nk_backbuffer_fill(sr_backbuffer_t* backbuffer, sr_fixed_t points[][2], int32_t count, sr_pixel_t color)
{
    const sr_fixed_t* vertices[12];
    for (int32_t i = 0; i < count; ++i)
    {
        vertices[i] = points[i];
    }
    sr_interpolate_polygon(backbuffer, SR_CLIP_CHECKED_NONE, 2, (uint16_t)count, vertices, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)color });
}

/* A path's points: Nuklear's (whole pixels) or computed ones (fixed-point). */
typedef struct
{
    const int16_t* integers;
    const sr_fixed_t* fixed;
} nk_backbuffer_points_t;

static inline sr_fixed_t nk_backbuffer_coordinate(const nk_backbuffer_points_t* points, int32_t i)
{
    return points->integers != NULL ? SR_INT32_TO_FIXED(points->integers[i]) : points->fixed[i];
}

/* A path's centre line is its outline's pixel centres, moved by half a pixel right and down
 * when the thickness is even, so that (thickness - 1) / 2 pixels are above or to its left. */
static inline sr_fixed_t nk_backbuffer_path_shift(int32_t thickness)
{
    return (thickness & 1) ? 0 : SR_FIXED_HALF;
}

/* The unit vector (ux, uy) along (dx, dy); false (and (0, 0)) if that has no length. Only the
 * direction matters, so (dx, dy) is first scaled until its larger component is between half a
 * pixel and a pixel: then its squares fit in 32 bits, and sr_maths_reciprocal_sqrt gives the
 * unit vector to about 1 part in 6000, with no division. */
static bool nk_backbuffer_unit(sr_fixed_t dx, sr_fixed_t dy, sr_fixed_t* ux, sr_fixed_t* uy)
{
    if (dx == 0 || dy == 0)
    {
        *ux = dx > 0 ? SR_FIXED_1 : dx < 0 ? -SR_FIXED_1 : 0;
        *uy = dy > 0 ? SR_FIXED_1 : dy < 0 ? -SR_FIXED_1 : 0;
        return dx != 0 || dy != 0;
    }
    sr_fixed_t larger = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > larger) { larger = dy < 0 ? -dy : dy; }
    while (larger >= SR_FIXED_1) { dx /= 2; dy /= 2; larger /= 2; }
    while (larger < SR_FIXED_HALF) { dx *= 2; dy *= 2; larger *= 2; }
    /* |dx|, |dy| < 2^SR_FIXED_SHIFT: their squares add up to under 2^(2 * SR_FIXED_SHIFT + 1). */
    const sr_fixed_t inverse_length = sr_maths_reciprocal_sqrt((dx * dx + dy * dy) >> SR_FIXED_SHIFT);
    /* The length is at least half a pixel, so inverse_length is at most 2.0: the products are
     * under 2^(2 * SR_FIXED_SHIFT + 1). */
    *ux = (dx * inverse_length) >> SR_FIXED_SHIFT;
    *uy = (dy * inverse_length) >> SR_FIXED_SHIFT;
    return true;
}

/* One segment of a path, from (x0, y0) to (x1, y1) on its centre line along the unit vector
 * (ux, uy), half the thickness to either side. */
static void nk_backbuffer_stroke_segment(sr_backbuffer_t* backbuffer, sr_fixed_t x0, sr_fixed_t y0, sr_fixed_t x1, sr_fixed_t y1, sr_fixed_t ux, sr_fixed_t uy, sr_fixed_t half, sr_pixel_t color)
{
    if (y0 == y1 || x0 == x1)
    {
        /* Along a row or a column: a rect of the pixel centres the quad would cover. */
        const sr_fixed_t x_min = (x0 < x1 ? x0 : x1) - (y0 == y1 ? SR_FIXED_HALF : half);
        const sr_fixed_t x_max = (x0 < x1 ? x1 : x0) + (y0 == y1 ? SR_FIXED_HALF : half);
        const sr_fixed_t y_min = (y0 < y1 ? y0 : y1) - (y0 == y1 ? half : SR_FIXED_HALF);
        const sr_fixed_t y_max = (y0 < y1 ? y1 : y0) + (y0 == y1 ? half : SR_FIXED_HALF);
        const int32_t x = nk_backbuffer_ceil(x_min);
        const int32_t y = nk_backbuffer_ceil(y_min);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)(nk_backbuffer_ceil(x_max) - x), (int16_t)(nk_backbuffer_ceil(y_max) - y), color);
        return;
    }

    /* Offset the segment along its normal by half the thickness to either side, and lengthen it
     * by half a pixel at both ends. */
    const sr_fixed_t nx = SR_FIXED_MUL(-uy, half);
    const sr_fixed_t ny = SR_FIXED_MUL(ux, half);
    const sr_fixed_t ex = ux / 2;
    const sr_fixed_t ey = uy / 2;
    sr_fixed_t quad[4][2] =
    {
        { x0 - ex + nx, y0 - ey + ny },
        { x1 + ex + nx, y1 + ey + ny },
        { x1 + ex - nx, y1 + ey - ny },
        { x0 - ex - nx, y0 - ey - ny },
    };
    nk_backbuffer_fill(backbuffer, quad, 4, color);
}

/* Whether the joint between two segments along the unit vectors a and b needs a disc. The
 * segments' outer edges meet half * tan(turn / 2) past the joint, so where that is within the
 * half pixel each segment is lengthened by, their ends cover the joint between them (with a
 * pointed corner rather than a round one). tan(turn / 2) = sin(turn) / (1 + cos(turn)), from
 * the cross and dot products. */
static bool nk_backbuffer_joint_needed(sr_fixed_t ax, sr_fixed_t ay, sr_fixed_t bx, sr_fixed_t by, sr_fixed_t half)
{
    /* Unit vectors' components are at most 2^SR_FIXED_SHIFT: the products fit in 32 bits. */
    sr_fixed_t cross = (ax * by - ay * bx) >> SR_FIXED_SHIFT;
    const sr_fixed_t dot = (ax * bx + ay * by) >> SR_FIXED_SHIFT;
    if (cross < 0) { cross = -cross; }
    return SR_FIXED_MUL(half, cross) > SR_FIXED_MUL(SR_FIXED_HALF, SR_FIXED_1 + dot);
}

/* A disc of radius half on a path's joint: a polygon around it, of 8 sides up to 2 pixels
 * across and of 12 above. */
static void nk_backbuffer_stroke_joint(sr_backbuffer_t* backbuffer, sr_fixed_t x, sr_fixed_t y, sr_fixed_t half, sr_pixel_t color)
{
    /* cos and sin of every 360 / sides degrees, over cos(180 / sides degrees) so that the
     * polygon covers the circle. */
    static const sr_fixed_t unit8[8][2] =
    {
        { SR_FLOAT_TO_FIXED(1.0823922f), SR_FLOAT_TO_FIXED(0.0f) },
        { SR_FLOAT_TO_FIXED(0.7653669f), SR_FLOAT_TO_FIXED(0.7653669f) },
        { SR_FLOAT_TO_FIXED(0.0f), SR_FLOAT_TO_FIXED(1.0823922f) },
        { SR_FLOAT_TO_FIXED(-0.7653669f), SR_FLOAT_TO_FIXED(0.7653669f) },
        { SR_FLOAT_TO_FIXED(-1.0823922f), SR_FLOAT_TO_FIXED(0.0f) },
        { SR_FLOAT_TO_FIXED(-0.7653669f), SR_FLOAT_TO_FIXED(-0.7653669f) },
        { SR_FLOAT_TO_FIXED(0.0f), SR_FLOAT_TO_FIXED(-1.0823922f) },
        { SR_FLOAT_TO_FIXED(0.7653669f), SR_FLOAT_TO_FIXED(-0.7653669f) },
    };
    static const sr_fixed_t unit12[12][2] =
    {
        { SR_FLOAT_TO_FIXED(1.0352762f), SR_FLOAT_TO_FIXED(0.0f) },
        { SR_FLOAT_TO_FIXED(0.8965755f), SR_FLOAT_TO_FIXED(0.5176381f) },
        { SR_FLOAT_TO_FIXED(0.5176381f), SR_FLOAT_TO_FIXED(0.8965755f) },
        { SR_FLOAT_TO_FIXED(0.0f), SR_FLOAT_TO_FIXED(1.0352762f) },
        { SR_FLOAT_TO_FIXED(-0.5176381f), SR_FLOAT_TO_FIXED(0.8965755f) },
        { SR_FLOAT_TO_FIXED(-0.8965755f), SR_FLOAT_TO_FIXED(0.5176381f) },
        { SR_FLOAT_TO_FIXED(-1.0352762f), SR_FLOAT_TO_FIXED(0.0f) },
        { SR_FLOAT_TO_FIXED(-0.8965755f), SR_FLOAT_TO_FIXED(-0.5176381f) },
        { SR_FLOAT_TO_FIXED(-0.5176381f), SR_FLOAT_TO_FIXED(-0.8965755f) },
        { SR_FLOAT_TO_FIXED(0.0f), SR_FLOAT_TO_FIXED(-1.0352762f) },
        { SR_FLOAT_TO_FIXED(0.5176381f), SR_FLOAT_TO_FIXED(-0.8965755f) },
        { SR_FLOAT_TO_FIXED(0.8965755f), SR_FLOAT_TO_FIXED(-0.5176381f) },
    };
    const bool small = half <= SR_FIXED_1;
    const int32_t sides = small ? 8 : 12;
    const sr_fixed_t (*unit)[2] = small ? unit8 : unit12;
    sr_fixed_t disc[12][2];
    for (int32_t i = 0; i < sides; ++i)
    {
        disc[i][0] = x + SR_FIXED_MUL(half, unit[i][0]);
        disc[i][1] = y + SR_FIXED_MUL(half, unit[i][1]);
    }
    nk_backbuffer_fill(backbuffer, disc, sides, color);
}

/* A path of thickness (> 1) through points (x, y pairs; the last back to the first if closed). */
static void nk_backbuffer_stroke_path(sr_backbuffer_t* backbuffer, const nk_backbuffer_points_t* points, int32_t count, bool closed, int32_t thickness, sr_pixel_t color)
{
    if (count < 2) { return; }

    const sr_fixed_t shift = nk_backbuffer_path_shift(thickness);
    const sr_fixed_t half = SR_INT32_TO_FIXED(thickness) / 2;
    const int32_t segments = closed ? count : count - 1;

    /* The direction of the segment before the first joint: a closed path's last. */
    sr_fixed_t previous_ux = 0;
    sr_fixed_t previous_uy = 0;
    bool previous = false;
    if (closed)
    {
        previous = nk_backbuffer_unit(nk_backbuffer_coordinate(points, 0) - nk_backbuffer_coordinate(points, (count - 1) * 2),
            nk_backbuffer_coordinate(points, 1) - nk_backbuffer_coordinate(points, (count - 1) * 2 + 1), &previous_ux, &previous_uy);
    }

    for (int32_t i = 0; i < segments; ++i)
    {
        const int32_t j = (i + 1) % count;
        const sr_fixed_t x0 = nk_backbuffer_coordinate(points, i * 2) + shift;
        const sr_fixed_t y0 = nk_backbuffer_coordinate(points, i * 2 + 1) + shift;
        const sr_fixed_t x1 = nk_backbuffer_coordinate(points, j * 2) + shift;
        const sr_fixed_t y1 = nk_backbuffer_coordinate(points, j * 2 + 1) + shift;
        sr_fixed_t ux;
        sr_fixed_t uy;
        const bool current = nk_backbuffer_unit(x1 - x0, y1 - y0, &ux, &uy);
        if (current)
        {
            nk_backbuffer_stroke_segment(backbuffer, x0, y0, x1, y1, ux, uy, half, color);
        }

        /* Round off the joint at the segment's start (an open path's first point stays square),
         * unless the segments' ends cover it. A segment of no length leaves its point to a disc. */
        if ((closed || i > 0) && (!previous || !current || nk_backbuffer_joint_needed(previous_ux, previous_uy, ux, uy, half)))
        {
            nk_backbuffer_stroke_joint(backbuffer, x0, y0, half, color);
        }
        previous_ux = ux;
        previous_uy = uy;
        previous = current;
    }
}

/* Fills the band of a stroke along an elliptical arc through pixel centres: from `outside`
 * pixels outside the arc with radii rx and ry to `inside` pixels inside it, each including
 * the whole pixel. The centre and radii are fixed-point pixels, the angles degrees (0 is +x,
 * 90 is +y, i.e. down the screen), and the arc runs from a_min over a_sweep (> 0) degrees. */
static void nk_backbuffer_stroke_band(sr_backbuffer_t* backbuffer, sr_fixed_t cx, sr_fixed_t cy, sr_fixed_t rx, sr_fixed_t ry, sr_fixed_t a_min, sr_fixed_t a_sweep, int32_t outside, int32_t inside, sr_pixel_t color)
{
    const sr_fixed_t outer_rx = rx + SR_INT32_TO_FIXED(outside) + SR_FIXED_HALF;
    const sr_fixed_t outer_ry = ry + SR_INT32_TO_FIXED(outside) + SR_FIXED_HALF;
    sr_fixed_t inner_rx = rx - SR_INT32_TO_FIXED(inside) - SR_FIXED_HALF;
    sr_fixed_t inner_ry = ry - SR_INT32_TO_FIXED(inside) - SR_FIXED_HALF;
    if (inner_rx < 0) { inner_rx = 0; }
    if (inner_ry < 0) { inner_ry = 0; }

    /* A chord across angle d of a circle of radius r strays r * d^2 / 8 inside it. Within a
     * quarter of a pixel, d is at most sqrt(2 / r), so the sweep takes sweep * pi / 180 / d
     * steps: sweep * pi / 180 * sqrt(r / 2), using the larger radius. */
    const sr_fixed_t r = outer_rx > outer_ry ? outer_rx : outer_ry;
    const sr_fixed_t q = r / 2;
    const sr_fixed_t root = SR_FIXED_MUL(q, sr_maths_reciprocal_sqrt(q));
    int32_t steps = nk_backbuffer_ceil(SR_FIXED_MUL(SR_FIXED_MUL(a_sweep, SR_FLOAT_TO_FIXED(3.14159265f / 180.0f)), root));
    if (steps < 2) { steps = 2; }
    if (steps > 180) { steps = 180; }

    /* Each quad is { previous outer, outer, inner, previous inner }. */
    sr_fixed_t quad[4][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } };
    for (int32_t i = 0; i <= steps; ++i)
    {
        /* a_sweep * i is at most 360 * 180 degrees, under 2^28 in fixed point. */
        sr_fixed_t a = (a_min + a_sweep * i / steps) % SR_FIXED_360;
        if (a < 0) { a += SR_FIXED_360; }
        sr_fixed_t sina;
        sr_fixed_t cosa;
        sr_maths_trig(a, &sina, &cosa);
        quad[1][0] = cx + SR_FIXED_MUL(outer_rx, cosa);
        quad[1][1] = cy + SR_FIXED_MUL(outer_ry, sina);
        quad[2][0] = cx + SR_FIXED_MUL(inner_rx, cosa);
        quad[2][1] = cy + SR_FIXED_MUL(inner_ry, sina);
        if (i > 0)
        {
            nk_backbuffer_fill(backbuffer, quad, 4, color);
        }
        quad[0][0] = quad[1][0];
        quad[0][1] = quad[1][1];
        quad[3][0] = quad[2][0];
        quad[3][1] = quad[2][1];
    }
}

static void nk_backbuffer_stroke_rect(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t w, int32_t h, int32_t rounding, int32_t thickness, sr_pixel_t color)
{
    if (thickness <= 1)
    {
        if (rounding == 0)
        {
            sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, color);
        }
        else
        {
            sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)rounding, color);
        }
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    const int32_t outside = (thickness - 1) / 2;
    const int32_t inside = thickness - 1 - outside;

    if (rounding == 0)
    {
        /* Rects one inside the other. */
        for (int32_t d = -outside; d <= inside; ++d)
        {
            if (w - 2 * d <= 0 || h - 2 * d <= 0) { break; }
            sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + d), (int16_t)(y + d), (int16_t)(w - 2 * d), (int16_t)(h - 2 * d), color);
        }
        return;
    }

    if (rounding > (w - 1) / 2) { rounding = (w - 1) / 2; }
    if (rounding > (h - 1) / 2) { rounding = (h - 1) / 2; }

    /* The four straight sides, between the corners... */
    const int32_t x_left = x + rounding;
    const int32_t y_top = y + rounding;
    const int32_t x_right = x + w - 1 - rounding;
    const int32_t y_bottom = y + h - 1 - rounding;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x_left, (int16_t)(y - outside), (int16_t)(x_right - x_left + 1), (int16_t)thickness, color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x_left, (int16_t)(y + h - 1 - inside), (int16_t)(x_right - x_left + 1), (int16_t)thickness, color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - outside), (int16_t)y_top, (int16_t)thickness, (int16_t)(y_bottom - y_top + 1), color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + w - 1 - inside), (int16_t)y_top, (int16_t)thickness, (int16_t)(y_bottom - y_top + 1), color);

    /* ...and a quarter circle per corner, clockwise from the top-left. */
    const sr_fixed_t r = SR_INT32_TO_FIXED(rounding);
    const sr_fixed_t quarter = SR_INT32_TO_FIXED(90);
    nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(x_left), SR_INT32_TO_FIXED(y_top), r, r, quarter * 2, quarter, outside, inside, color);
    nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(x_right), SR_INT32_TO_FIXED(y_top), r, r, quarter * 3, quarter, outside, inside, color);
    nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(x_right), SR_INT32_TO_FIXED(y_bottom), r, r, 0, quarter, outside, inside, color);
    nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(x_left), SR_INT32_TO_FIXED(y_bottom), r, r, quarter, quarter, outside, inside, color);
}

NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer)
{
    const struct nk_command* cmd;

    /* Nuklear's scissor commands are applied within the scissor the caller had set,
     * which is put back once the frame is drawn. */
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    nk_foreach(cmd, context)
    {
        switch (cmd->type)
        {
        case NK_COMMAND_NOP:
            break;
        case NK_COMMAND_SCISSOR: {
            const struct nk_command_scissor* s =(const struct nk_command_scissor*)cmd;
            /* Intersect with the caller's scissor (inclusive edges). */
            int32_t x0 = s->x;
            int32_t y0 = s->y;
            int32_t x1 = x0 + s->w - 1;
            int32_t y1 = y0 + s->h - 1;
            if (x0 < scissor_x0) { x0 = scissor_x0; }
            if (y0 < scissor_y0) { y0 = scissor_y0; }
            if (x1 > scissor_x1) { x1 = scissor_x1; }
            if (y1 > scissor_y1) { y1 = scissor_y1; }
            if (x0 > x1 || y0 > y1)
            {
                sr_scissor(backbuffer, 0, 0, 0, 0);
            }
            else
            {
                sr_scissor(backbuffer, (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1));
            }
            break; }
        case NK_COMMAND_LINE: {
            const struct nk_command_line* l = (const struct nk_command_line *)cmd;
            if (!nk_color_is_visible(&l->color)) { break; }
            if (nk_backbuffer_thickness(l->line_thickness) <= 1)
            {
                sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, l->begin.x, l->begin.y, l->end.x, l->end.y, nk_color_to_pixel(&l->color));
            }
            else
            {
                const int16_t coords[4] = { l->begin.x, l->begin.y, l->end.x, l->end.y };
                const nk_backbuffer_points_t points = { coords, NULL };
                nk_backbuffer_stroke_path(backbuffer, &points, 2, false, nk_backbuffer_thickness(l->line_thickness), nk_color_to_pixel(&l->color));
            }
            break; }
        case NK_COMMAND_RECT: {
            const struct nk_command_rect* r = (const struct nk_command_rect *)cmd;
            if (!nk_color_is_visible(&r->color)) { break; }
            nk_backbuffer_stroke_rect(backbuffer, r->x, r->y, r->w, r->h, r->rounding, nk_backbuffer_thickness(r->line_thickness), nk_color_to_pixel(&r->color));
            break; }
        case NK_COMMAND_RECT_FILLED: {
            const struct nk_command_rect_filled* r = (const struct nk_command_rect_filled *)cmd;
            if (!nk_color_is_visible(&r->color)) { break; }
            if (r->rounding != 0)
            {
                sr_fill_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
            }
            else if (!nk_backbuffer_blend || r->color.a == 255)
            {
                sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, nk_color_to_pixel(&r->color));
            }
            else
            {
                /* Blend with what is already there. */
                const sr_pixel_argb_t c = sr_pack_pixel_argb(r->color.r, r->color.g, r->color.b, r->color.a);
                sr_fill_rect_multi_color(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, c, c, c, c);
            }
            break; }
        case NK_COMMAND_RECT_MULTI_COLOR: {
            const struct nk_command_rect_multi_color* r = (const struct nk_command_rect_multi_color *)cmd;
            sr_pixel_argb_t tl = sr_pack_pixel_argb(r->left.r, r->left.g, r->left.b, r->left.a);
            sr_pixel_argb_t tr = sr_pack_pixel_argb(r->top.r, r->top.g, r->top.b, r->top.a);
            sr_pixel_argb_t bl = sr_pack_pixel_argb(r->bottom.r, r->bottom.g, r->bottom.b, r->bottom.a);
            sr_pixel_argb_t br = sr_pack_pixel_argb(r->right.r, r->right.g, r->right.b, r->right.a);
            sr_fill_rect_multi_color(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, tl, tr, bl, br);
            break; }
        case NK_COMMAND_CIRCLE: {
            const struct nk_command_circle* c = (const struct nk_command_circle *)cmd;
            if (!nk_color_is_visible(&c->color)) { break; }
            if (nk_backbuffer_thickness(c->line_thickness) <= 1)
            {
                sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            }
            else if (c->w > 0 && c->h > 0)
            {
                /* A band around the ellipse through the middle of the rect's edge pixels. */
                const int32_t outside = (nk_backbuffer_thickness(c->line_thickness) - 1) / 2;
                const sr_fixed_t rx = SR_INT32_TO_FIXED(c->w - 1) / 2;
                const sr_fixed_t ry = SR_INT32_TO_FIXED(c->h - 1) / 2;
                nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(c->x) + rx, SR_INT32_TO_FIXED(c->y) + ry, rx, ry, 0, SR_FIXED_360, outside, nk_backbuffer_thickness(c->line_thickness) - 1 - outside, nk_color_to_pixel(&c->color));
            }
            break; }
        case NK_COMMAND_CIRCLE_FILLED: {
            const struct nk_command_circle_filled* c = (const struct nk_command_circle_filled *)cmd;
            if (!nk_color_is_visible(&c->color)) { break; }
            sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_TRIANGLE: {
            const struct nk_command_triangle* t = (const struct nk_command_triangle*)cmd;
            if (!nk_color_is_visible(&t->color)) { break; }
            if (nk_backbuffer_thickness(t->line_thickness) <= 1)
            {
                sr_draw_triangle(backbuffer, SR_CLIP_CHECKED_NONE, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            }
            else
            {
                const int16_t coords[6] = { t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y };
                const nk_backbuffer_points_t points = { coords, NULL };
                nk_backbuffer_stroke_path(backbuffer, &points, 3, true, nk_backbuffer_thickness(t->line_thickness), nk_color_to_pixel(&t->color));
            }
            break; }
        case NK_COMMAND_TRIANGLE_FILLED: {
            const struct nk_command_triangle_filled* t = (const struct nk_command_triangle_filled *)cmd;
            if (!nk_color_is_visible(&t->color)) { break; }
            sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            break; }
        case NK_COMMAND_POLYGON: {
            const struct nk_command_polygon* p = (const struct nk_command_polygon*)cmd;
            if (!nk_color_is_visible(&p->color)) { break; }
            if (nk_backbuffer_thickness(p->line_thickness) <= 1)
            {
                sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            else
            {
                const nk_backbuffer_points_t points = { &p->points[0].x, NULL };
                nk_backbuffer_stroke_path(backbuffer, &points, p->point_count, true, nk_backbuffer_thickness(p->line_thickness), nk_color_to_pixel(&p->color));
            }
            break; }
        case NK_COMMAND_POLYGON_FILLED: {
            const struct nk_command_polygon_filled* p = (const struct nk_command_polygon_filled *)cmd;
            if (!nk_color_is_visible(&p->color)) { break; }
            if (p->point_count <= SR_MAX_POLY_CORNERS)
            {
                sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            else
            {
                /* More points than sr_fill_polygon takes: the outline is the best that can be done. */
                sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            break; }
        case NK_COMMAND_POLYLINE: {
            const struct nk_command_polyline* p = (const struct nk_command_polyline *)cmd;
            if (!nk_color_is_visible(&p->color)) { break; }
            if (nk_backbuffer_thickness(p->line_thickness) <= 1)
            {
                sr_draw_polyline(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            else
            {
                const nk_backbuffer_points_t points = { &p->points[0].x, NULL };
                nk_backbuffer_stroke_path(backbuffer, &points, p->point_count, false, nk_backbuffer_thickness(p->line_thickness), nk_color_to_pixel(&p->color));
            }
            break; }
        case NK_COMMAND_TEXT: {
            const struct nk_command_text* t = (const struct nk_command_text*)cmd;
            if (!nk_color_is_visible(&t->foreground)) { break; }
            const sr_font_t* const f = (const sr_font_t* const)t->font->userdata.ptr;
            sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, t->length, t->string, t->x, t->y + f->baseline, t->w, 0, f, nk_color_to_pixel(&t->foreground));
            break; }
        case NK_COMMAND_ARC: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            if (!nk_color_is_visible(&a->color)) { break; }
            sr_fixed_t a_min = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[0]), SR_FIXED_TO_DEG);
            sr_fixed_t a_max = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[1]), SR_FIXED_TO_DEG);
            if (nk_backbuffer_thickness(a->line_thickness) <= 1)
            {
                sr_draw_arc_closed(backbuffer, SR_CLIP_CHECKED_NONE, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            }
            else if (a->r > 0)
            {
                /* The same sector outline: the arc as a band, and the two radii as a path
                 * from one end of the arc through the centre to the other. */
                const sr_pixel_t color = nk_color_to_pixel(&a->color);
                const int32_t outside = (nk_backbuffer_thickness(a->line_thickness) - 1) / 2;
                sr_fixed_t a_sweep = (a_max - a_min) % SR_FIXED_360;
                if (a_sweep <= 0) { a_sweep += SR_FIXED_360; }
                const sr_fixed_t r = SR_INT32_TO_FIXED(a->r);
                nk_backbuffer_stroke_band(backbuffer, SR_INT32_TO_FIXED(a->cx), SR_INT32_TO_FIXED(a->cy), r, r, a_min, a_sweep, outside, nk_backbuffer_thickness(a->line_thickness) - 1 - outside, color);

                sr_fixed_t coords[6];
                sr_fixed_t sina;
                sr_fixed_t cosa;
                sr_fixed_t angle = a_min % SR_FIXED_360;
                if (angle < 0) { angle += SR_FIXED_360; }
                sr_maths_trig(angle, &sina, &cosa);
                coords[0] = SR_INT32_TO_FIXED(a->cx) + a->r * cosa;
                coords[1] = SR_INT32_TO_FIXED(a->cy) + a->r * sina;
                coords[2] = SR_INT32_TO_FIXED(a->cx);
                coords[3] = SR_INT32_TO_FIXED(a->cy);
                angle = (a_min + a_sweep) % SR_FIXED_360;
                if (angle < 0) { angle += SR_FIXED_360; }
                sr_maths_trig(angle, &sina, &cosa);
                coords[4] = SR_INT32_TO_FIXED(a->cx) + a->r * cosa;
                coords[5] = SR_INT32_TO_FIXED(a->cy) + a->r * sina;
                const nk_backbuffer_points_t points = { NULL, coords };
                nk_backbuffer_stroke_path(backbuffer, &points, 3, false, nk_backbuffer_thickness(a->line_thickness), color);
            }
            break; }
        case NK_COMMAND_ARC_FILLED: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            if (!nk_color_is_visible(&a->color)) { break; }
            sr_fixed_t a_min = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[0]), SR_FIXED_TO_DEG);
            sr_fixed_t a_max = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[1]), SR_FIXED_TO_DEG);
            sr_fill_arc(backbuffer, SR_CLIP_CHECKED_NONE, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            break; }
        case NK_COMMAND_CURVE: {
            const struct nk_command_curve* c = (const struct nk_command_curve *)cmd;
            if (!nk_color_is_visible(&c->color)) { break; }
            if (nk_backbuffer_thickness(c->line_thickness) <= 1)
            {
                sr_draw_curve(backbuffer, SR_CLIP_CHECKED_NONE, c->begin.x, c->begin.y, c->ctrl[0].x, c->ctrl[0].y, c->ctrl[1].x, c->ctrl[1].y, c->end.x, c->end.y, nk_color_to_pixel(&c->color));
            }
            else
            {
                /* The cubic Bezier flattened to as few segments as keep it within a quarter of a
                 * pixel, at most 24 (as sr_draw_curve uses): by Wang's formula, sqrt(3 * m / (4 *
                 * 1/4)) for m the larger second difference of its points. Each second difference's
                 * length is put at most an eighth over by the larger component plus half the smaller. */
                enum { segments_max = 24 };
                const int32_t px[4] = { c->begin.x, c->ctrl[0].x, c->ctrl[1].x, c->end.x };
                const int32_t py[4] = { c->begin.y, c->ctrl[0].y, c->ctrl[1].y, c->end.y };
                int32_t m = 0;
                for (int32_t k = 0; k < 2; ++k)
                {
                    int32_t ddx = px[k] - 2 * px[k + 1] + px[k + 2];
                    int32_t ddy = py[k] - 2 * py[k + 1] + py[k + 2];
                    if (ddx < 0) { ddx = -ddx; }
                    if (ddy < 0) { ddy = -ddy; }
                    const int32_t d = ddx > ddy ? ddx + ddy / 2 : ddy + ddx / 2;
                    if (d > m) { m = d; }
                }
                int32_t segments = 1;
                while (segments < segments_max && segments * segments < 3 * m) { ++segments; }

                /* The points at t = i / segments, in fixed point. The weights add up to 1, so the
                 * weighted sum of whole-pixel coordinates fits in 32 bits like the coordinates. */
                sr_fixed_t coords[(segments_max + 1) * 2];
                for (int32_t i = 0; i <= segments; ++i)
                {
                    const sr_fixed_t t = SR_INT32_TO_FIXED(i) / segments;
                    const sr_fixed_t u = SR_FIXED_1 - t;
                    const sr_fixed_t uu = SR_FIXED_MUL(u, u);
                    const sr_fixed_t tt = SR_FIXED_MUL(t, t);
                    const sr_fixed_t w[4] = { SR_FIXED_MUL(uu, u), 3 * SR_FIXED_MUL(uu, t), 3 * SR_FIXED_MUL(u, tt), SR_FIXED_MUL(tt, t) };
                    sr_fixed_t x = 0;
                    sr_fixed_t y = 0;
                    for (int32_t k = 0; k < 4; ++k)
                    {
                        x += w[k] * px[k];
                        y += w[k] * py[k];
                    }
                    coords[i * 2 + 0] = x;
                    coords[i * 2 + 1] = y;
                }
                const nk_backbuffer_points_t points = { NULL, coords };
                nk_backbuffer_stroke_path(backbuffer, &points, segments + 1, false, nk_backbuffer_thickness(c->line_thickness), nk_color_to_pixel(&c->color));
            }
            break; }
        case NK_COMMAND_IMAGE: {
            const struct nk_command_image* i = (const struct nk_command_image *)cmd;
            if (!nk_color_is_visible(&i->col)) { break; }
            sr_backbuffer_t* image = (sr_backbuffer_t*)i->img.handle.ptr;
            if (nk_image_is_subimage(&i->img))
            {
                /* Draw just the region, leaving the image's own scissor as it was. */
                const int32_t image_x0 = image->scissor_x0;
                const int32_t image_y0 = image->scissor_y0;
                const int32_t image_x1 = image->scissor_x1;
                const int32_t image_y1 = image->scissor_y1;
                sr_scissor(image, i->img.region[0], i->img.region[1], i->img.region[2], i->img.region[3]);
                sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, i->x, i->y, i->w, i->h, image, nk_color_to_pixel(&i->col));
                image->scissor_x0 = image_x0;
                image->scissor_y0 = image_y0;
                image->scissor_x1 = image_x1;
                image->scissor_y1 = image_y1;
            }
            else
            {
                /* No region (it is all zero): the image as it is, i.e. its current scissor. */
                sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, i->x, i->y, i->w, i->h, image, nk_color_to_pixel(&i->col));
            }
            break; }
        default:
            break;
        }
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;

    nk_clear(context);
}

/* nk_backbuffer_changed keeps a frame as how many bytes of commands it has, the commands
 * themselves, then the version of each image they draw, in the order they're drawn. */

/* Appends size bytes to a buffer. Returns false if it couldn't grow. */
static bool nk_backbuffer_push(struct nk_buffer* buffer, const void* data, nk_size size)
{
    const nk_size allocated = buffer->allocated;
    nk_buffer_push(buffer, NK_BUFFER_FRONT, data, size, 1);
    return buffer->allocated == allocated + size;
}

static uint32_t nk_backbuffer_image_version(const struct nk_command* cmd)
{
    const sr_backbuffer_t* image = (const sr_backbuffer_t*)((const struct nk_command_image*)cmd)->img.handle.ptr;
    return image != NULL ? image->version : 0;
}

NK_API bool nk_backbuffer_changed(struct nk_context* context, struct nk_buffer* last)
{
    /* nk__begin links each window's commands to the next window's, in the order they're drawn
     * (nk_build), and adds the cursor's: the commands' bytes then give the windows' order too.
     * nk_backbuffer_render finds them linked. */
    const struct nk_command* first = nk__begin(context);
    const nk_byte* commands = (const nk_byte*)context->memory.memory.ptr;
    const nk_size size = context->memory.allocated;
    const nk_byte* previous = (const nk_byte*)last->memory.ptr;
    const nk_size previous_size = last->allocated;

    bool same = previous_size >= sizeof(size) + size && memcmp(previous, &size, sizeof(size)) == 0 &&
        (size == 0 || memcmp(previous + sizeof(size), commands, size) == 0);
    nk_size offset = sizeof(size) + size;
    for (const struct nk_command* cmd = first; cmd != NULL && same; cmd = nk__next(context, cmd))
    {
        if (cmd->type != NK_COMMAND_IMAGE) { continue; }
        const uint32_t version = nk_backbuffer_image_version(cmd);
        same = previous_size >= offset + sizeof(version) && memcmp(previous + offset, &version, sizeof(version)) == 0;
        offset += sizeof(version);
    }
    if (same && offset == previous_size) { return false; }

    nk_buffer_clear(last);
    bool kept = nk_backbuffer_push(last, &size, sizeof(size)) && (size == 0 || nk_backbuffer_push(last, commands, size));
    for (const struct nk_command* cmd = first; cmd != NULL && kept; cmd = nk__next(context, cmd))
    {
        if (cmd->type != NK_COMMAND_IMAGE) { continue; }
        const uint32_t version = nk_backbuffer_image_version(cmd);
        kept = nk_backbuffer_push(last, &version, sizeof(version));
    }
    /* Part of a frame matches no frame: the next is compared with nothing. A buffer that
     * couldn't grow has lost its memory but not its size, which then has to go too. */
    if (!kept)
    {
        if (last->memory.ptr == NULL) { last->memory.size = 0; }
        nk_buffer_clear(last);
    }
    return true;
}

static float nk_text_width(nk_handle font_handle, float height, const char* text, int len)
{
    int16_t w, h;
    sr_font_text_size((const sr_font_t* const)font_handle.ptr, len, text, &w, &h);
    return w;
}

NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const sr_font_t* const font)
{
    user_font->userdata.ptr = (void*)font;
    user_font->height = font->y_advance;
    user_font->width = &nk_text_width;
}

#define NK_IMPLEMENTATION
#include "nuklear.h"

NK_API const struct nk_color* nk_backbuffer_default_color_style(void)
{
    return nk_default_color_style;
}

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
