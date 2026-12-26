// SPDX-License-Identifier: Zlib
// Copyright (c) 2023-2026 Michael Steliaros. The licence is at the end of this file.

#include <assert.h>
#include <stdio.h>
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

/* The flags for the shapes NK_BACKBUFFER_ANTIALIAS antialiases: circles, rounded rects and arcs,
 * filled or outlined at any thickness. */
enum { nk_backbuffer_curved_flags = SR_CLIP_CHECKED_NONE | (NK_BACKBUFFER_ANTIALIAS ? SR_DRAW_ANTIALIAS : 0) };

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

/* Strokes: a thick rect, rounded rect, circle or arc is sr_backbuffer's outline call with a
 * thickness, its shape grown by the part of the stroke outside it: one shape, which
 * NK_BACKBUFFER_ANTIALIAS antialiases without seams. A thicker path (lines, polylines,
 * polygons, triangles, curves and an arc's radii) is built from filled shapes at subpixel
 * precision (sr_interpolate_polygon), which cover the pixel centres within half the thickness
 * of the path's own pixel centres: a quad per segment (half a pixel longer at both ends, so
 * that they cover their end pixels as a 1 pixel line does), with a disc on each joint that
 * turns too sharply for the segments' ends to cover. Neighbouring shapes share their vertices
 * exactly, so the fill rule leaves no gaps between them. Curves are cut into as few pieces as
 * keep them within a quarter of a pixel of the true curve.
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
            sr_draw_rect_rounded(backbuffer, nk_backbuffer_curved_flags, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (int16_t)rounding, color);
        }
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    /* The outline grown by the part of the stroke outside it, its corners' centres kept. */
    const int32_t outside = (thickness - 1) / 2;
    const int16_t gx = (int16_t)(x - outside);
    const int16_t gy = (int16_t)(y - outside);
    const int16_t gw = (int16_t)(w + 2 * outside);
    const int16_t gh = (int16_t)(h + 2 * outside);
    if (rounding == 0)
    {
        sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, gx, gy, gw, gh, color, .thickness = (int16_t)thickness);
    }
    else
    {
        sr_draw_rect_rounded(backbuffer, nk_backbuffer_curved_flags, gx, gy, gw, gh, (int16_t)(rounding + outside), color, .thickness = (int16_t)thickness);
    }
}

#if NK_BACKBUFFER_WIDGETS
static void nk_backbuffer_widgets_drawn(struct nk_context* context, const sr_backbuffer_t* backbuffer);
#endif

NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer)
{
    const struct nk_command* cmd;
    SR_PROBE_BEGIN(nk_render);
#if NK_BACKBUFFER_WIDGETS
    nk_backbuffer_widgets_drawn(context, backbuffer);
#endif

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
                sr_fill_rect_rounded(backbuffer, nk_backbuffer_curved_flags, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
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
                sr_draw_circle(backbuffer, nk_backbuffer_curved_flags, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            }
            else if (c->w > 0 && c->h > 0)
            {
                /* The ellipse grown by the part of the stroke outside it. */
                const int32_t thickness = nk_backbuffer_thickness(c->line_thickness);
                const int32_t outside = (thickness - 1) / 2;
                sr_draw_circle(backbuffer, nk_backbuffer_curved_flags, (int16_t)(c->x - outside), (int16_t)(c->y - outside), (int16_t)(c->w + 2 * outside), (int16_t)(c->h + 2 * outside), nk_color_to_pixel(&c->color), .thickness = (int16_t)thickness);
            }
            break; }
        case NK_COMMAND_CIRCLE_FILLED: {
            const struct nk_command_circle_filled* c = (const struct nk_command_circle_filled *)cmd;
            if (!nk_color_is_visible(&c->color)) { break; }
            sr_fill_circle(backbuffer, nk_backbuffer_curved_flags, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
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
            sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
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
                sr_draw_arc_closed(backbuffer, nk_backbuffer_curved_flags, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            }
            else if (a->r > 0)
            {
                /* The same sector outline: the arc grown by the part of the stroke outside it,
                 * and the two radii as a path from one end of the arc through the centre to the
                 * other. */
                const sr_pixel_t color = nk_color_to_pixel(&a->color);
                const int32_t thickness = nk_backbuffer_thickness(a->line_thickness);
                const int32_t outside = (thickness - 1) / 2;
                sr_fixed_t a_sweep = (a_max - a_min) % SR_FIXED_360;
                if (a_sweep <= 0) { a_sweep += SR_FIXED_360; }
                sr_draw_arc(backbuffer, nk_backbuffer_curved_flags, a->cx, a->cy, (int16_t)(a->r + outside), a_min, a_max, color, .thickness = (int16_t)thickness);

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
            sr_fill_arc(backbuffer, nk_backbuffer_curved_flags, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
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
    SR_PROBE_END(nk_render);
}

/* nk_backbuffer_changed keeps a frame as how many bytes of commands it has, the commands
 * themselves, then the state of each image and font they draw with, in the order they're drawn. */

/* Appends size bytes to a buffer. Returns false if it couldn't grow. */
static bool nk_backbuffer_push(struct nk_buffer* buffer, const void* data, nk_size size)
{
    const nk_size allocated = buffer->allocated;
    nk_buffer_push(buffer, NK_BUFFER_FRONT, data, size, 1);
    return buffer->allocated == allocated + size;
}

/* What a command draws by pointer, which its own bytes don't tell from another at the same
 * address: an image, or the font of an nk_user_font. */
typedef struct
{
    const sr_font_t* font;  /* NULL for an image, whose command has its address. */
    uint32_t serial;
    uint32_t version;       /* 0 for a font. */
} nk_backbuffer_state_t;

/* Returns false if the command draws nothing by pointer. */
static bool nk_backbuffer_command_state(const struct nk_command* cmd, nk_backbuffer_state_t* state)
{
    memset(state, 0, sizeof(*state));
    if (cmd->type == NK_COMMAND_IMAGE)
    {
        const sr_backbuffer_t* image = (const sr_backbuffer_t*)((const struct nk_command_image*)cmd)->img.handle.ptr;
        if (image != NULL)
        {
            state->serial = image->serial;
            state->version = image->version;
        }
        return true;
    }
    if (cmd->type == NK_COMMAND_TEXT)
    {
        state->font = (const sr_font_t*)((const struct nk_command_text*)cmd)->font->userdata.ptr;
        state->serial = state->font->serial;
        return true;
    }
    return false;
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
        nk_backbuffer_state_t state;
        if (!nk_backbuffer_command_state(cmd, &state)) { continue; }
        same = previous_size >= offset + sizeof(state) && memcmp(previous + offset, &state, sizeof(state)) == 0;
        offset += sizeof(state);
    }
    if (same && offset == previous_size) { return false; }

    nk_buffer_clear(last);
    bool kept = nk_backbuffer_push(last, &size, sizeof(size)) && (size == 0 || nk_backbuffer_push(last, commands, size));
    for (const struct nk_command* cmd = first; cmd != NULL && kept; cmd = nk__next(context, cmd))
    {
        nk_backbuffer_state_t state;
        if (!nk_backbuffer_command_state(cmd, &state)) { continue; }
        kept = nk_backbuffer_push(last, &state, sizeof(state));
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

/* Widgets by name (NK_BACKBUFFER_WIDGETS). Nuklear keeps no list of its widgets, but each gets its
 * bounds from nk_widget, whose NK_WIDGET_HOOK records them here as the UI is built, and draws its
 * text by commands. All windows' commands go into one block of memory in the order they're made,
 * so where that block ended when a widget was laid out tells which text came after it: that in its
 * bounds is its own. nk_backbuffer_render joins the two, while the commands last. */
#if NK_BACKBUFFER_WIDGETS

/* The most strings the names' table holds, a power of two, in twice as many slots. */
#define NK_BACKBUFFER_NAMES_MAX 4096
#define NK_BACKBUFFER_NAME_SLOTS (2 * NK_BACKBUFFER_NAMES_MAX)

/* A string that an id is the hash of, for messages. */
typedef struct
{
    uint32_t id;
    uint32_t text;          /* Where it is in the table's texts, plus 1: 0 for an empty slot. */
    bool collides;          /* Another string has the same id. */
} nk_backbuffer_name_t;

typedef struct
{
    struct nk_rect bounds;
    struct nk_rect visible; /* The part of its bounds in view: empty if none is. */
    struct nk_rect target;  /* Where to click it: its text if that names it, or else as visible. */
    nk_size commands;       /* The size of the commands made before it. */
    uint32_t ids[2];        /* Its names: the app's, or its text and the label to its left. 0 for none. */
    uint32_t window;        /* Its window's name: a popup's is that of the window it's from. */
    uint32_t parent;        /* For a part, its widget's index plus 1, and until they are joined ids[0] is the part's own name. 0 for a widget. */
    bool popup;
    bool named;             /* By the app, or by the hook: its text then isn't a name. */
} nk_backbuffer_widget_t;

typedef struct nk_backbuffer_widgets
{
    struct nk_backbuffer_widgets* next;
    const struct nk_context* context;
    struct nk_allocator allocator;
    struct nk_buffer building;  /* nk_backbuffer_widget_t: the frame's whose UI is being built. */
    struct nk_buffer drawn;     /* The last frame's drawn. */
    struct nk_buffer texts;     /* The names' strings, each with its nul. */
    uint32_t names_count;
    unsigned int seq;           /* The context's, of the frame in building. */
    uint32_t pending;           /* The name for the next widget, 0 for none. */
    bool leave_out;             /* The next widget isn't recorded. */
    uint32_t last;              /* The last widget's index plus 1, 0 if it isn't in view. */
    uint32_t window;            /* The last widget's window. */
    bool popup;
    nk_backbuffer_name_t names[NK_BACKBUFFER_NAME_SLOTS];
} nk_backbuffer_widgets_t;

/* Those of every context that records. */
static nk_backbuffer_widgets_t* nk_backbuffer_widgets_first = NULL;

static nk_backbuffer_widgets_t* nk_backbuffer_widgets_of(const struct nk_context* context)
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_first;
    while (widgets != NULL && widgets->context != context) { widgets = widgets->next; }
    return widgets;
}

static nk_backbuffer_widget_t* nk_backbuffer_widgets_array(const struct nk_buffer* buffer, uint32_t* count)
{
    *count = (uint32_t)(buffer->allocated / sizeof(nk_backbuffer_widget_t));
    return (nk_backbuffer_widget_t*)buffer->memory.ptr;
}

/* Appends to a buffer, or empties it if it couldn't grow, which loses its memory but not its size. */
static bool nk_backbuffer_widgets_push(struct nk_buffer* buffer, const void* data, nk_size size)
{
    if (nk_backbuffer_push(buffer, data, size)) { return true; }
    if (buffer->memory.ptr == NULL) { buffer->memory.size = 0; }
    nk_buffer_clear(buffer);
    return false;
}

/* The slot of an id, or the empty one where it would go. */
static nk_backbuffer_name_t* nk_backbuffer_name_slot(nk_backbuffer_widgets_t* widgets, uint32_t id)
{
    uint32_t slot = id % NK_BACKBUFFER_NAME_SLOTS;
    while (widgets->names[slot].text != 0 && widgets->names[slot].id != id) { slot = (slot + 1) % NK_BACKBUFFER_NAME_SLOTS; }
    return &widgets->names[slot];
}

/* The string of an id, or NULL if the table hasn't it. */
static const char* nk_backbuffer_name_text(nk_backbuffer_widgets_t* widgets, uint32_t id)
{
    const nk_backbuffer_name_t* name = nk_backbuffer_name_slot(widgets, id);
    return name->text != 0 ? (const char*)widgets->texts.memory.ptr + name->text - 1 : NULL;
}

static void nk_backbuffer_names_clear(nk_backbuffer_widgets_t* widgets)
{
    memset(widgets->names, 0, sizeof(widgets->names));
    widgets->names_count = 0;
    nk_buffer_clear(&widgets->texts);
}

/* A string's id. The table takes a copy of the string if it is new and there is room. */
static uint32_t nk_backbuffer_name_id(nk_backbuffer_widgets_t* widgets, const char* text)
{
    const uint32_t id = sr_hash_string(text);
    nk_backbuffer_name_t* name = nk_backbuffer_name_slot(widgets, id);
    if (name->text != 0)
    {
        if (strcmp((const char*)widgets->texts.memory.ptr + name->text - 1, text) != 0) { name->collides = true; }
        return id;
    }
    if (widgets->names_count == NK_BACKBUFFER_NAMES_MAX) { return id; }
    const uint32_t start = (uint32_t)widgets->texts.allocated;
    if (!nk_backbuffer_widgets_push(&widgets->texts, text, strlen(text) + 1))
    {
        nk_backbuffer_names_clear(widgets);
        return id;
    }
    name->id = id;
    name->text = start + 1;
    name->collides = false;
    ++widgets->names_count;
    return id;
}

/* Readies building for the context's frame, if what it has is of one before, such as one that
 * nk_clear() skipped. Text that changes adds names each frame, so the table is emptied here once it
 * is half full: the frame then adds its own again. */
static void nk_backbuffer_widgets_frame(nk_backbuffer_widgets_t* widgets)
{
    if (widgets->seq == widgets->context->seq) { return; }
    widgets->seq = widgets->context->seq;
    widgets->pending = 0;
    widgets->leave_out = false;
    widgets->last = 0;
    widgets->window = 0;
    widgets->popup = false;
    nk_buffer_clear(&widgets->building);
    if (widgets->names_count > NK_BACKBUFFER_NAMES_MAX / 2) { nk_backbuffer_names_clear(widgets); }
}

static struct nk_rect nk_backbuffer_intersect(struct nk_rect a, struct nk_rect b)
{
    const float x0 = a.x > b.x ? a.x : b.x;
    const float y0 = a.y > b.y ? a.y : b.y;
    const float x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    const float y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    struct nk_rect r = { 0, 0, 0, 0 };
    if (x0 < x1 && y0 < y1)
    {
        r.x = x0;
        r.y = y0;
        r.w = x1 - x0;
        r.h = y1 - y0;
    }
    return r;
}

/* NK_WIDGET_HOOK: Nuklear lays a widget out in the current window. name is NULL but for the
 * buttons of a window's header. */
static void nk_backbuffer_widget_laid_out(const struct nk_context* context, struct nk_rect bounds, const char* name)
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL) { return; }
    nk_backbuffer_widgets_frame(widgets);

    const struct nk_window* window = context->current;
    const bool popup = window->parent != NULL;
    while (window->parent != NULL) { window = window->parent; }
    /* A group's header is laid out in a window without a name that stands for the group: it is taken
     * for the last widget's window. */
    if (window->name_string[0] != '\0')
    {
        widgets->window = nk_backbuffer_name_id(widgets, window->name_string);
        widgets->popup = popup;
    }

    nk_backbuffer_widget_t widget;
    memset(&widget, 0, sizeof(widget));
    widget.bounds = bounds;
    /* The header's buttons are drawn before the panel has its clip. */
    widget.visible = nk_backbuffer_intersect(bounds, name != NULL ? context->current->buffer.clip : context->current->layout->clip);
    widget.commands = context->memory.allocated;
    widget.window = widgets->window;
    widget.popup = widgets->popup;
    bool recorded = widget.visible.w > 0;
    if (name != NULL)
    {
        widget.ids[0] = nk_backbuffer_name_id(widgets, name);
        widget.named = true;
    }
    else
    {
        /* A line that separates others (nk_rule_horizontal) is laid out as they are, but isn't clicked. */
        recorded = recorded && !widgets->leave_out && bounds.w >= 2 && bounds.h >= 2;
        widgets->leave_out = false;
        widget.ids[0] = widgets->pending;
        widget.named = widgets->pending != 0;
        widgets->pending = 0;
    }
    widgets->last = 0;
    if (recorded && nk_backbuffer_widgets_push(&widgets->building, &widget, sizeof(widget)))
    {
        nk_backbuffer_widgets_array(&widgets->building, &widgets->last);
    }
}
#define NK_WIDGET_HOOK(context, bounds, name) nk_backbuffer_widget_laid_out(context, bounds, name)
#define NK_WIDGET_PART_HOOK(context, bounds, part) nk_backbuffer_name_part(context, part, bounds)

/* Names a widget by a text command, if it is the widget's own or the label to the left of the next. */
static void nk_backbuffer_widgets_join_text(nk_backbuffer_widgets_t* widgets, nk_backbuffer_widget_t* array, uint32_t count, nk_size offset, const struct nk_command_text* text)
{
    /* How many were laid out before the text. */
    uint32_t before = 0;
    uint32_t end = count;
    while (before < end)
    {
        const uint32_t middle = (before + end) / 2;
        if (array[middle].commands <= offset) { before = middle + 1; } else { end = middle; }
    }
    const float x = (float)text->x + (float)text->w / 2;
    const float y = (float)text->y + (float)text->h / 2;
    if (before > 0)
    {
        nk_backbuffer_widget_t* widget = &array[before - 1];
        if (widget->parent != 0) { widget = &array[widget->parent - 1]; }
        const struct nk_rect* b = &widget->bounds;
        if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h)
        {
            if (!widget->named && widget->ids[0] == 0)
            {
                widget->ids[0] = nk_backbuffer_name_id(widgets, text->string);
                const struct nk_rect bounds = { (float)text->x, (float)text->y, (float)text->w, (float)text->h };
                widget->target = bounds;
            }
            return;
        }
    }
    while (before < count && array[before].parent != 0) { ++before; }
    if (before < count && !array[before].named)
    {
        /* The last such text is the nearest. */
        nk_backbuffer_widget_t* widget = &array[before];
        if ((float)text->x < widget->bounds.x && y >= widget->bounds.y && y < widget->bounds.y + widget->bounds.h)
        {
            widget->ids[1] = nk_backbuffer_name_id(widgets, text->string);
        }
    }
}

/* Names the frame's widgets by its text, before nk_backbuffer_render clears the commands, and makes
 * them the ones that nk_backbuffer_find_widget looks in. */
static void nk_backbuffer_widgets_drawn(struct nk_context* context, const sr_backbuffer_t* backbuffer)
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL) { return; }
    nk_backbuffer_widgets_frame(widgets);
    uint32_t count;
    nk_backbuffer_widget_t* array = nk_backbuffer_widgets_array(&widgets->building, &count);
    const struct nk_command* cmd;
    nk_foreach(cmd, context)
    {
        if (cmd->type == NK_COMMAND_TEXT)
        {
            const nk_size offset = (nk_size)((const nk_byte*)cmd - (const nk_byte*)context->memory.memory.ptr);
            nk_backbuffer_widgets_join_text(widgets, array, count, offset, (const struct nk_command_text*)cmd);
        }
    }
    const struct nk_rect screen = { 0, 0, (float)backbuffer->width, (float)backbuffer->height };
    for (uint32_t i = 0; i < count; ++i)
    {
        nk_backbuffer_widget_t* widget = &array[i];
        widget->visible = nk_backbuffer_intersect(widget->visible, screen);
        widget->target = nk_backbuffer_intersect(widget->target, widget->visible);
        if (widget->target.w <= 0) { widget->target = widget->visible; }
        if (widget->parent == 0) { continue; }
        /* A part follows its widget, whose names are known by now. */
        const nk_backbuffer_widget_t* parent = &array[widget->parent - 1];
        const uint32_t part = widget->ids[0];
        widget->ids[0] = 0;
        for (uint32_t n = 0; n < 2; ++n)
        {
            const char* name = parent->ids[n] != 0 ? nk_backbuffer_name_text(widgets, parent->ids[n]) : NULL;
            const char* part_name = nk_backbuffer_name_text(widgets, part);
            if (name == NULL || part_name == NULL) { continue; }
            char text[256];
            snprintf(text, sizeof(text), "%s/%s", name, part_name);
            widget->ids[n] = nk_backbuffer_name_id(widgets, text);
        }
    }
    const struct nk_buffer drawn = widgets->drawn;
    widgets->drawn = widgets->building;
    widgets->building = drawn;
    nk_buffer_clear(&widgets->building);
    widgets->last = 0;
}

NK_API bool nk_backbuffer_widgets_init(struct nk_context* context)
{
    assert(nk_backbuffer_widgets_of(context) == NULL);
    const struct nk_allocator allocator = context->memory.pool;
    if (allocator.alloc == NULL) { return false; }  /* nk_init_fixed's */
    nk_backbuffer_widgets_t* widgets = (nk_backbuffer_widgets_t*)allocator.alloc(allocator.userdata, NULL, sizeof(*widgets));
    if (widgets == NULL) { return false; }
    memset(widgets, 0, sizeof(*widgets));
    widgets->context = context;
    widgets->allocator = allocator;
    widgets->seq = context->seq;
    nk_buffer_init(&widgets->building, &allocator, 64 * sizeof(nk_backbuffer_widget_t));
    nk_buffer_init(&widgets->drawn, &allocator, 64 * sizeof(nk_backbuffer_widget_t));
    nk_buffer_init(&widgets->texts, &allocator, 4096);
    widgets->next = nk_backbuffer_widgets_first;
    nk_backbuffer_widgets_first = widgets;
    return true;
}

NK_API void nk_backbuffer_widgets_free(struct nk_context* context)
{
    nk_backbuffer_widgets_t** link = &nk_backbuffer_widgets_first;
    while (*link != NULL && (*link)->context != context) { link = &(*link)->next; }
    nk_backbuffer_widgets_t* widgets = *link;
    if (widgets == NULL) { return; }
    *link = widgets->next;
    nk_buffer_free(&widgets->building);
    nk_buffer_free(&widgets->drawn);
    nk_buffer_free(&widgets->texts);
    const struct nk_allocator allocator = widgets->allocator;
    allocator.free(allocator.userdata, widgets);
}

NK_API void nk_backbuffer_name_widget(struct nk_context* context, const char* name)
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL) { return; }
    nk_backbuffer_widgets_frame(widgets);
    widgets->pending = name != NULL ? nk_backbuffer_name_id(widgets, name) : 0;
    widgets->leave_out = name == NULL;
}

NK_API void nk_backbuffer_name_part(struct nk_context* context, const char* part, struct nk_rect bounds)
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL) { return; }
    nk_backbuffer_widgets_frame(widgets);
    uint32_t count;
    const nk_backbuffer_widget_t* array = nk_backbuffer_widgets_array(&widgets->building, &count);
    if (widgets->last == 0 || widgets->last > count) { return; }
    nk_backbuffer_widget_t widget = array[widgets->last - 1];
    widget.visible = nk_backbuffer_intersect(bounds, context->current->layout->clip);
    if (widget.visible.w <= 0) { return; }
    widget.bounds = bounds;
    widget.commands = context->memory.allocated;
    widget.ids[0] = nk_backbuffer_name_id(widgets, part);
    widget.ids[1] = 0;
    widget.parent = widgets->last;
    widget.named = true;
    nk_backbuffer_widgets_push(&widgets->building, &widget, sizeof(widget));
}

static char nk_backbuffer_lower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

/* How far a name is from the one looked for, whatever their case: 0 if one starts with the other,
 * or else how many letters have to change (Levenshtein's distance), of the first 63. */
static uint32_t nk_backbuffer_name_distance(const char* a, const char* b)
{
    uint32_t row[64];
    uint32_t length = 0;
    while (length < 63 && b[length] != '\0') { ++length; }
    for (uint32_t j = 0; j <= length; ++j) { row[j] = j; }
    uint32_t i = 0;
    bool starts = true;
    for (; i < 63 && a[i] != '\0'; ++i)
    {
        if (i < length && nk_backbuffer_lower(a[i]) != nk_backbuffer_lower(b[i])) { starts = false; }
        uint32_t diagonal = row[0];
        row[0] = i + 1;
        for (uint32_t j = 1; j <= length; ++j)
        {
            uint32_t best = diagonal + (nk_backbuffer_lower(a[i]) != nk_backbuffer_lower(b[j - 1]) ? 1 : 0);
            if (row[j] + 1 < best) { best = row[j] + 1; }
            if (row[j - 1] + 1 < best) { best = row[j - 1] + 1; }
            diagonal = row[j];
            row[j] = best;
        }
    }
    return starts && i > 0 && length > 0 ? 0 : row[length];
}

/* Says that no widget has a name, with up to three that do have one near it. */
static void nk_backbuffer_widgets_missing(nk_backbuffer_widgets_t* widgets, const char* name, char* error, uint32_t error_size)
{
    int32_t size = (int32_t)snprintf(error, error_size, "no widget in view is called \"%s\"", name);
    uint32_t count;
    const nk_backbuffer_widget_t* array = nk_backbuffer_widgets_array(&widgets->drawn, &count);
    const uint32_t furthest = (uint32_t)strlen(name) / 2;
    uint32_t said[3] = { 0, 0, 0 };
    for (uint32_t s = 0; s < 3; ++s)
    {
        uint32_t nearest = 0;
        uint32_t nearest_distance = furthest + 1;
        for (uint32_t i = 0; i < 2 * count; ++i)
        {
            const uint32_t id = array[i / 2].visible.w > 0 ? array[i / 2].ids[i % 2] : 0;
            const char* text = id != 0 && id != said[0] && id != said[1] ? nk_backbuffer_name_text(widgets, id) : NULL;
            const uint32_t distance = text != NULL ? nk_backbuffer_name_distance(name, text) : nearest_distance;
            if (distance < nearest_distance)
            {
                nearest = id;
                nearest_distance = distance;
            }
        }
        if (nearest == 0 || size < 0 || (uint32_t)size >= error_size) { return; }
        said[s] = nearest;
        size += (int32_t)snprintf(error + size, error_size - (uint32_t)size, "%s\"%s\"", s == 0 ? ": there is " : ", ", nk_backbuffer_name_text(widgets, nearest));
    }
}

NK_API bool nk_backbuffer_find_widget(const struct nk_context* context, const char* name, const char* window, struct nk_rect* bounds, char* error, uint32_t error_size)
{
    assert(name != NULL && bounds != NULL && error != NULL && error_size > 0);
    error[0] = '\0';
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL)
    {
        snprintf(error, error_size, "widgets aren't recorded (nk_backbuffer_widgets_init)");
        return false;
    }
    const uint32_t id = sr_hash_string(name);
    const uint32_t window_id = window != NULL ? sr_hash_string(window) : 0;
    uint32_t count;
    const nk_backbuffer_widget_t* array = nk_backbuffer_widgets_array(&widgets->drawn, &count);
    const nk_backbuffer_widget_t* found = NULL;
    uint32_t matches = 0;
    bool window_found = window == NULL;
    for (uint32_t i = 0; i < count; ++i)
    {
        const nk_backbuffer_widget_t* widget = &array[i];
        if (widget->visible.w <= 0 || (window != NULL && widget->window != window_id)) { continue; }
        window_found = true;
        if (widget->ids[0] != id && widget->ids[1] != id) { continue; }
        /* A popup's hide those under it. */
        if (found != NULL && found->popup && !widget->popup) { continue; }
        if (found != NULL && !found->popup && widget->popup) { matches = 0; }
        found = widget;
        ++matches;
    }
    if (!window_found)
    {
        snprintf(error, error_size, "no window with widgets in view is called \"%s\"", window);
        return false;
    }
    if (found == NULL)
    {
        nk_backbuffer_widgets_missing(widgets, name, error, error_size);
        return false;
    }
    if (nk_backbuffer_name_slot(widgets, id)->collides)
    {
        snprintf(error, error_size, "\"%s\" has the same id as another name (sr_hash_string): rename one", name);
        return false;
    }
    if (matches > 1)
    {
        snprintf(error, error_size, "%u widgets in view are called \"%s\"", (unsigned)matches, name);
        return false;
    }
    *bounds = found->target;
    return true;
}

NK_API uint32_t nk_backbuffer_list_widgets(const struct nk_context* context, void (*write)(const char* text))
{
    nk_backbuffer_widgets_t* widgets = nk_backbuffer_widgets_of(context);
    if (widgets == NULL) { return 0; }
    uint32_t count;
    const nk_backbuffer_widget_t* array = nk_backbuffer_widgets_array(&widgets->drawn, &count);
    uint32_t unnamed = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const nk_backbuffer_widget_t* widget = &array[i];
        if (widget->visible.w <= 0) { continue; }
        char names[2][160] = { "", "" };
        for (uint32_t n = 0; n < 2; ++n)
        {
            if (widget->ids[n] == 0) { continue; }
            const char* text = nk_backbuffer_name_text(widgets, widget->ids[n]);
            if (text != NULL) { snprintf(names[n], sizeof(names[n]), " \"%.150s\"", text); }
            else { snprintf(names[n], sizeof(names[n]), " 0x%08x", (unsigned)widget->ids[n]); }
        }
        const bool named = widget->ids[0] != 0 || widget->ids[1] != 0;
        /* One partly out of view may have a text that is, which isn't drawn. */
        const bool whole = widget->visible.w >= widget->bounds.w && widget->visible.h >= widget->bounds.h;
        if (!named && whole) { ++unnamed; }
        if (write == NULL) { continue; }
        const char* window = nk_backbuffer_name_text(widgets, widget->window);
        char line[512];
        snprintf(line, sizeof(line), "%s%s: %d %d %d %d%s%s%s\n", window != NULL ? window : "", widget->popup ? " (popup)" : "",
            (int)widget->visible.x, (int)widget->visible.y, (int)widget->visible.w, (int)widget->visible.h, names[0], names[1], named ? "" : " (no name)");
        write(line);
    }
    return unnamed;
}

#else

NK_API bool nk_backbuffer_widgets_init(struct nk_context* context)
{
    SR_UNUSED(context);
    return true;
}

NK_API void nk_backbuffer_widgets_free(struct nk_context* context)
{
    SR_UNUSED(context);
}

NK_API void nk_backbuffer_name_widget(struct nk_context* context, const char* name)
{
    SR_UNUSED(context);
    SR_UNUSED(name);
}

NK_API void nk_backbuffer_name_part(struct nk_context* context, const char* part, struct nk_rect bounds)
{
    SR_UNUSED(context);
    SR_UNUSED(part);
    SR_UNUSED(bounds);
}

NK_API bool nk_backbuffer_find_widget(const struct nk_context* context, const char* name, const char* window, struct nk_rect* bounds, char* error, uint32_t error_size)
{
    SR_UNUSED(context);
    SR_UNUSED(name);
    SR_UNUSED(window);
    SR_UNUSED(bounds);
    snprintf(error, error_size, "this build doesn't record widgets (NK_BACKBUFFER_WIDGETS)");
    return false;
}

NK_API uint32_t nk_backbuffer_list_widgets(const struct nk_context* context, void (*write)(const char* text))
{
    SR_UNUSED(context);
    SR_UNUSED(write);
    return 0;
}

#endif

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
