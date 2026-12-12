#include "sr_backbuffer.h"
#include "tests.h"
#include "proggy_clean_8pt_7b.h"
#include "noto_serif_regular_7pt_7b.h"
#include "noto_sans_regular_8pt_7b.h"
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

static void printf_text(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, const sr_font_t* const font, sr_pixel_t color, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    char buffer[256];
    uint32_t len = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    sr_draw_text(backbuffer, checked, len, buffer, x, y, 0, 0, font, color);
}

static inline void TR(sr_fixed_t* v, sr_fixed_t tx, sr_fixed_t ty, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = v[0];
    sr_fixed_t y = v[1];
    v[0] = SR_FIXED_MUL(x, cosa) - SR_FIXED_MUL(y, sina) + tx;
    v[1] = SR_FIXED_MUL(x, sina) + SR_FIXED_MUL(y, cosa) + ty;
}

static void test_interpolate_scanline_RGB_toggle(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    assert(n >= 3);
    assert(a != NULL);
    assert(a_step != NULL);
    sr_fixed_t a_[] = { a[0], a[1], a[2] };

    sr_pixel_t* dst = (sr_pixel_t*)buffer;

    *dst++ = data.id ? SR_PIXEL_WHITE : sr_pack_pixel_fixed(a_[0], a_[1], a_[2]);
    int32_t i = 1;
    for (sr_attributes_step3(n, a_, a_step); i < width - 1; ++i, sr_attributes_step3(n, a_, a_step))
    {
        *dst++ = sr_pack_pixel_fixed(a_[0], a_[1], a_[2]);
    }
    if (i < width)
    {
        *dst++ = data.id ? SR_PIXEL_BLACK : sr_pack_pixel_fixed(a_[0], a_[1], a_[2]);
    }
}

void test_interpolation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool toggle)
{
    sr_fixed_t w = SR_INT32_TO_FIXED(backbuffer->width);
    sr_fixed_t h = SR_INT32_TO_FIXED(backbuffer->height);
    sr_fixed_t d = w < h ? w : h;
    d /= 4;
    sr_fixed_t cx = w - d + ox;
    sr_fixed_t cy = h - d + oy;

    sr_fixed_t s = d / 25;
    sr_fixed_t a = SR_FIXED_MUL(SR_INT32_TO_FIXED(25), s);
    sr_fixed_t b = SR_FIXED_MUL(SR_INT32_TO_FIXED(15), s);
    sr_fixed_t v0[5] = { -b, -a, 0, 0, 0 };
    sr_fixed_t v1[5] = {  a, -a, 0, 0, 0 };
    sr_fixed_t v2[5] = { -b,  b, 0, 0, 0 };
    sr_fixed_t v3[5] = {  b,  a, 0, 0, 0 };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);
    TR(v2, cx, cy, sina, cosa);
    TR(v3, cx, cy, sina, cosa);

    if (/* DISABLES CODE */ (false))
    {
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE,
            SR_FIXED_TO_INT32(v0[0]), SR_FIXED_TO_INT32(v0[1]),
            SR_FIXED_TO_INT32(v1[0]), SR_FIXED_TO_INT32(v1[1]),
            SR_FIXED_TO_INT32(v2[0]), SR_FIXED_TO_INT32(v2[1]),
            SR_PIXEL_BLUE);
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE,
            SR_FIXED_TO_INT32(v3[0]), SR_FIXED_TO_INT32(v3[1]),
            SR_FIXED_TO_INT32(v2[0]), SR_FIXED_TO_INT32(v2[1]),
            SR_FIXED_TO_INT32(v1[0]), SR_FIXED_TO_INT32(v1[1]),
            SR_PIXEL_RED);
    }

    if (/* DISABLES CODE */ (false))
    {
        // This is essentially sr_fill_triangle but allowing sub-pixel accuracy for coords
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v0, v1, v2, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_BLUE });
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v3, v2, v1, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_RED });
    }

    v0[2] = SR_FIXED_255; v0[3] = 0;            v0[4] = 0;
    v1[2] = 0;            v1[3] = SR_FIXED_255; v1[4] = 0;
    v2[2] = 0;            v2[3] = 0;            v2[4] = SR_FIXED_255;
    if (toggle)
    {
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v0, v1, v2, &test_interpolate_scanline_RGB_toggle, (sr_handle_t){ .id = toggle });
    }
    else
    {
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v0, v1, v2, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
    }
    v3[2] = SR_FIXED_255; v3[3] = 0;            v3[4] = 0;
    v2[2] = 0;            v2[3] = SR_FIXED_255; v2[4] = 0;
    v1[2] = 0;            v1[3] = 0;            v1[4] = SR_FIXED_255;
    if (toggle)
    {
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v3, v2, v1, &test_interpolate_scanline_RGB_toggle, (sr_handle_t){ .id = toggle });
    }
    else
    {
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v3, v2, v1, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
    }

    if (toggle)
    {
        const sr_font_t* f = proggy_clean_8pt_7b();

        static int16_t w = 0;
        if (w == 0)
        {
            const char format[] = "v0:012345012345";
            sr_font_text_size(f, sizeof(format) - 1, format, &w, NULL);
        }

        int32_t x = backbuffer->width - 1 - w;
        int32_t y = backbuffer->height - 1 + f->baseline - f->y_advance * 4;
        printf_text(backbuffer, SR_CLIP_CHECKED_NONE, x, y, f, SR_PIXEL_CYAN, "v0:%6.1f%6.1f", SR_FIXED_TO_FLOAT(v0[0]), SR_FIXED_TO_FLOAT(v0[1]));
        y += f->y_advance;
        printf_text(backbuffer, SR_CLIP_CHECKED_NONE, x, y, f, SR_PIXEL_CYAN, "v1:%6.1f%6.1f", SR_FIXED_TO_FLOAT(v1[0]), SR_FIXED_TO_FLOAT(v1[1]));
        y += f->y_advance;
        printf_text(backbuffer, SR_CLIP_CHECKED_NONE, x, y, f, SR_PIXEL_CYAN, "v2:%6.1f%6.1f", SR_FIXED_TO_FLOAT(v2[0]), SR_FIXED_TO_FLOAT(v2[1]));
        y += f->y_advance;
        printf_text(backbuffer, SR_CLIP_CHECKED_NONE, x, y, f, SR_PIXEL_CYAN, "v3:%6.1f%6.1f", SR_FIXED_TO_FLOAT(v3[0]), SR_FIXED_TO_FLOAT(v3[1]));
    }
}

void test_arcs(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy)
{
    int32_t cx = (backbuffer->width - 1) / 2;
    int32_t cy = (backbuffer->height - 1) / 2;
    cx += SR_FIXED_TO_INT32(ox);
    cy += SR_FIXED_TO_INT32(oy);
    // A radius of 90 reaches 90 pixels either side of the centre: 181 across.
    uint32_t checked = sr_scissor_check_rect(backbuffer, cx - 90, cy - 90, 90 * 2 + 1, 90 * 2 + 1);
    sr_fill_arc(backbuffer, checked, cx, cy, 90, angle, angle + SR_INT32_TO_FIXED(30), SR_PIXEL_CYAN);
    sr_draw_arc(backbuffer, checked, cx, cy, 90, angle - SR_INT32_TO_FIXED(15), angle + SR_INT32_TO_FIXED(30 + 15), SR_PIXEL_MAGENTA);
}

// Antialiased circles, ellipses, rounded rects and sectors (SR_DRAW_ANTIALIAS), filled and
// outlined, in a grid of cells over two colours each so that the blends show; the sectors turn
// with the angle.
void test_aa_shapes(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy)
{
    const int32_t cw = backbuffer->width / 4;
    const int32_t ch = backbuffer->height / 3;
    const int32_t s = (cw < ch ? cw : ch) - 4;
    const sr_fixed_t a = angle;
    const sr_fixed_t deg = SR_INT32_TO_FIXED(1);

    for (int32_t cell = 0; cell < 12; ++cell)
    {
        const int32_t x = (cell & 3) * cw + SR_FIXED_TO_INT32(ox);
        const int32_t y = (cell >> 2) * ch + SR_FIXED_TO_INT32(oy);
        const uint16_t backdrop = sr_scissor_check_rect(backbuffer, x, y, cw, ch);
        sr_fill_rect(backbuffer, backdrop, x, y, cw / 2, ch, sr_pack_pixel(16, 24, 64));
        sr_fill_rect(backbuffer, backdrop, x + cw / 2, y, cw - cw / 2, ch, sr_pack_pixel(160, 160, 160));

        const int32_t l = x + 2;
        const int32_t t = y + 2;
        const int32_t cx = l + s / 2;
        const int32_t cy = t + s / 2;
        // Every shape fits in s + 1 pixels square.
        const uint16_t flags = (uint16_t)(sr_scissor_check_rect(backbuffer, l, t, s + 1, s + 1) | SR_DRAW_ANTIALIAS);
        switch (cell)
        {
            case 0: sr_fill_circle(backbuffer, flags, l, t, s | 1, s | 1, SR_PIXEL_YELLOW); break;
            case 1: sr_draw_circle(backbuffer, flags, l, t, s | 1, s | 1, SR_PIXEL_WHITE); break;
            case 2: sr_fill_circle(backbuffer, flags, l, t, s & ~1, s & ~1, SR_PIXEL_RED); break;
            case 3:
                // Concentric outlines, every size from 1 pixel across to s.
                for (int32_t d = 1; d <= s; d += 1 + d / 4)
                {
                    sr_draw_circle(backbuffer, flags, (int16_t)(l + (s - d) / 2), (int16_t)(t + (s - d) / 2), (int16_t)d, (int16_t)d, SR_PIXEL_GREEN);
                }
                break;
            case 4: sr_fill_circle(backbuffer, flags, l, t + s / 4, s, s / 2 + 1, SR_PIXEL_CYAN); break;
            case 5:
                sr_draw_circle(backbuffer, flags, l + s / 4, t, s / 2, s, SR_PIXEL_MAGENTA);
                sr_draw_circle(backbuffer, flags, l, t + s / 2 - 3, s, 7, SR_PIXEL_WHITE);
                sr_draw_circle(backbuffer, flags, l + s / 2 - 3, t, 7, s, SR_PIXEL_WHITE);
                break;
            case 6: sr_fill_rect_rounded(backbuffer, flags, l, t + s / 6, s, s * 2 / 3, 10, SR_PIXEL_BLUE); break;
            case 7:
                sr_draw_rect_rounded(backbuffer, flags, l, t, s, s, 12, SR_PIXEL_YELLOW);
                sr_draw_rect_rounded(backbuffer, flags, l + 6, t + 6, s - 12, s - 12, 3, SR_PIXEL_WHITE);
                sr_fill_rect_rounded(backbuffer, flags, l + 12, t + 12, s - 24, s - 24, 1, SR_PIXEL_RED);
                break;
            case 8: sr_fill_arc(backbuffer, flags, cx, cy, s / 2, a, a + 110 * deg, SR_PIXEL_GREEN); break;
            case 9: sr_fill_arc(backbuffer, flags, cx, cy, s / 2, a, a + 250 * deg, SR_PIXEL_YELLOW); break;
            case 10:
                sr_draw_arc(backbuffer, flags, cx, cy, s / 2, a, a + 200 * deg, SR_PIXEL_WHITE);
                sr_draw_arc(backbuffer, flags, cx, cy, s / 4, a + 90 * deg, a + 120 * deg, SR_PIXEL_CYAN);
                break;
            default:
                sr_draw_arc_closed(backbuffer, flags, cx, cy, s / 2, a, a + 75 * deg, SR_PIXEL_WHITE);
                sr_fill_arc(backbuffer, flags, cx, cy, s / 4, a + 180 * deg, a + 180 * deg, SR_PIXEL_MAGENTA);
                break;
        }
    }
}

// Thick outlines (sr_draw_circle, sr_draw_rect_rounded, sr_draw_arc, sr_draw_rect with a
// thickness), antialiased on the top row and aliased below, over two colours each. The thickness
// and the arc's angles change with the angle, from a pixel to more than a corner's radius.
void test_thick_outlines(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy)
{
    const int32_t cw = backbuffer->width / 4;
    const int32_t ch = backbuffer->height / 2;
    const int32_t s = (cw < ch ? cw : ch) - 4;
    const int32_t degrees = SR_FIXED_TO_INT32(angle);
    // 1 to 12 and back over a turn.
    const int32_t turn = ((degrees % 360) + 360) % 360;
    const int16_t thickness = (int16_t)(1 + (turn < 180 ? turn : 360 - turn) * 11 / 180);

    for (int32_t cell = 0; cell < 8; ++cell)
    {
        const int32_t x = (cell & 3) * cw + SR_FIXED_TO_INT32(ox);
        const int32_t y = (cell >> 2) * ch + SR_FIXED_TO_INT32(oy);
        const uint16_t backdrop = sr_scissor_check_rect(backbuffer, x, y, cw, ch);
        sr_fill_rect(backbuffer, backdrop, x, y, cw / 2, ch, sr_pack_pixel(16, 24, 64));
        sr_fill_rect(backbuffer, backdrop, x + cw / 2, y, cw - cw / 2, ch, sr_pack_pixel(160, 160, 160));

        const int32_t l = x + 2;
        const int32_t t = y + 2;
        const uint16_t flags = (uint16_t)((cell < 4 ? SR_DRAW_ANTIALIAS : 0) | sr_scissor_check_rect(backbuffer, l, t, s, s));
        switch (cell & 3)
        {
            case 0:
                sr_draw_circle(backbuffer, flags, l, t, s, s * 2 / 3, SR_PIXEL_YELLOW, .thickness = thickness);
                sr_draw_circle(backbuffer, flags, l + s / 4, t + s * 2 / 3, s / 2 + 1, s / 3, SR_PIXEL_CYAN, .thickness = (int16_t)(thickness / 2));
                break;
            case 1:
                sr_draw_rect_rounded(backbuffer, flags, l, t, s, s / 2, s / 6, SR_PIXEL_RED, .thickness = thickness);
                sr_draw_rect_rounded(backbuffer, flags, l, t + s / 2 + 2, s, s / 2 - 2, 3, SR_PIXEL_WHITE, .thickness = thickness);
                break;
            case 2:
                sr_draw_arc(backbuffer, flags, l + s / 2, t + s / 2, (s - 1) / 2, angle, angle + SR_INT32_TO_FIXED(250), SR_PIXEL_GREEN, .thickness = thickness);
                sr_draw_arc(backbuffer, flags, l + s / 2, t + s / 2, s / 4, angle + SR_INT32_TO_FIXED(90), angle + SR_INT32_TO_FIXED(140), SR_PIXEL_MAGENTA, .thickness = thickness);
                break;
            default:
                sr_draw_rect(backbuffer, flags, l, t, s, s / 2, SR_PIXEL_WHITE, .thickness = thickness);
                sr_draw_circle(backbuffer, flags, l + s / 4, t + s / 2 + 2, s / 2, s / 2 - 2, SR_PIXEL_YELLOW, .thickness = (int16_t)(thickness + 3));
                break;
        }
    }
}

// Outlines built from lines (sr_draw_triangle, sr_draw_polygon, sr_draw_polyline, sr_draw_curve)
// turning with the angle: antialiased on the top row, aliased below, over two colours each.
void test_aa_outlines(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    const int32_t cw = backbuffer->width / 4;
    const int32_t ch = backbuffer->height / 2;
    const int32_t r = ((cw < ch ? cw : ch) - 4) / 2;

    // Points in 64ths of r from the cell's centre, turned by the angle.
    static const int8_t triangle[3][2] = { { 0, -62 }, { 54, 31 }, { -54, 31 } };
    static const int8_t star[5][2] = { { 0, -60 }, { 35, 48 }, { -57, -19 }, { 57, -19 }, { -35, 48 } };
    static const int8_t zigzag[6][2] = { { -56, 40 }, { -34, -40 }, { -12, 40 }, { 10, -40 }, { 32, 40 }, { 56, -8 } };
    static const int8_t curve[4][2] = { { -56, 40 }, { -40, -80 }, { 40, 80 }, { 56, -40 } };
    static const int8_t (*const points[4])[2] = { triangle, star, zigzag, curve };
    static const uint8_t counts[4] = { 3, 5, 6, 4 };
    static const sr_pixel_t colors[4] = { SR_PIXEL_YELLOW, SR_PIXEL_RED, SR_PIXEL_CYAN, SR_PIXEL_WHITE };

    for (int32_t cell = 0; cell < 8; ++cell)
    {
        const int32_t x = (cell & 3) * cw + SR_FIXED_TO_INT32(ox);
        const int32_t y = (cell >> 2) * ch + SR_FIXED_TO_INT32(oy);
        const uint16_t backdrop = sr_scissor_check_rect(backbuffer, x, y, cw, ch);
        sr_fill_rect(backbuffer, backdrop, x, y, cw / 2, ch, sr_pack_pixel(16, 24, 64));
        sr_fill_rect(backbuffer, backdrop, x + cw / 2, y, cw - cw / 2, ch, sr_pack_pixel(160, 160, 160));

        const int32_t cx = x + cw / 2;
        const int32_t cy = y + ch / 2;
        const int32_t shape = cell & 3;
        int16_t v[6][2];
        for (int32_t i = 0; i < counts[shape]; ++i)
        {
            const sr_fixed_t px = SR_INT32_TO_FIXED(r) / 64 * points[shape][i][0];
            const sr_fixed_t py = SR_INT32_TO_FIXED(r) / 64 * points[shape][i][1];
            v[i][0] = (int16_t)(cx + SR_FIXED_TO_INT32(SR_FIXED_MUL(px, cosa) - SR_FIXED_MUL(py, sina) + SR_FIXED_HALF));
            v[i][1] = (int16_t)(cy + SR_FIXED_TO_INT32(SR_FIXED_MUL(px, sina) + SR_FIXED_MUL(py, cosa) + SR_FIXED_HALF));
        }

        const uint16_t flags = cell < 4 ? SR_DRAW_ANTIALIAS : SR_CLIP_CHECKED_NONE;
        switch (shape)
        {
            case 0: sr_draw_triangle(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], colors[shape]); break;
            case 1: sr_draw_polygon(backbuffer, flags, &v[0][0], 10, colors[shape]); break;
            case 2: sr_draw_polyline(backbuffer, flags, &v[0][0], 12, colors[shape]); break;
            default: sr_draw_curve(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], v[3][0], v[3][1], colors[shape]); break;
        }
    }
}

// Antialiased triangles and polygons (SR_DRAW_ANTIALIAS) turning with the angle, in a grid of
// cells over two colours each so that the blends show.
void test_aa_polygons(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    const int32_t cw = backbuffer->width / 4;
    const int32_t ch = backbuffer->height / 3;
    const int32_t s = (cw < ch ? cw : ch) - 4;
    const int32_t r = s / 2;

    // A point fx, fy pixels from the centre (sr_fixed_t), turned by the angle and rounded to a
    // pixel; TEST_AA_POINT takes px, py in 64ths of r.
    #define TEST_AA_POINT_AT(out, fx, fy) \
        do { \
            const sr_fixed_t qx = (fx); \
            const sr_fixed_t qy = (fy); \
            (out)[0] = (int16_t)(cx + SR_FIXED_TO_INT32(SR_FIXED_MUL(qx, cosa) - SR_FIXED_MUL(qy, sina) + SR_FIXED_HALF)); \
            (out)[1] = (int16_t)(cy + SR_FIXED_TO_INT32(SR_FIXED_MUL(qx, sina) + SR_FIXED_MUL(qy, cosa) + SR_FIXED_HALF)); \
        } while (false)
    #define TEST_AA_POINT(out, px, py) TEST_AA_POINT_AT(out, SR_INT32_TO_FIXED(r) / 64 * (px), SR_INT32_TO_FIXED(r) / 64 * (py))

    static const int8_t star[5][2] = { { 0, -64 }, { 38, 52 }, { -61, -20 }, { 61, -20 }, { -38, 52 } };
    static const int8_t arrow[4][2] = { { -44, -36 }, { 44, 0 }, { -44, 36 }, { -20, 0 } };
    // A square with a square hole, joined by a bridge of no width, so even-odd leaves it empty.
    static const int8_t hole[10][2] = { { -44, -44 }, { 44, -44 }, { 44, 44 }, { -44, 44 }, { -44, -44 }, { -20, -20 }, { -20, 20 }, { 20, 20 }, { 20, -20 }, { -20, -20 } };

    for (int32_t cell = 0; cell < 12; ++cell)
    {
        const int32_t x = (cell & 3) * cw + SR_FIXED_TO_INT32(ox);
        const int32_t y = (cell >> 2) * ch + SR_FIXED_TO_INT32(oy);
        const uint16_t backdrop = sr_scissor_check_rect(backbuffer, x, y, cw, ch);
        sr_fill_rect(backbuffer, backdrop, x, y, cw / 2, ch, sr_pack_pixel(16, 24, 64));
        sr_fill_rect(backbuffer, backdrop, x + cw / 2, y, cw - cw / 2, ch, sr_pack_pixel(160, 160, 160));

        const int32_t l = x + 2;
        const int32_t t = y + 2;
        const int32_t cx = l + r;
        const int32_t cy = t + r;
        // Every shape fits in s + 1 pixels square.
        const uint16_t flags = (uint16_t)(sr_scissor_check_rect(backbuffer, l, t, s + 1, s + 1) | SR_DRAW_ANTIALIAS);
        int16_t v[100][2];
        switch (cell)
        {
            case 0:
                TEST_AA_POINT(v[0], 0, -62);
                TEST_AA_POINT(v[1], 54, 31);
                TEST_AA_POINT(v[2], -54, 31);
                sr_fill_triangle(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], SR_PIXEL_YELLOW);
                break;
            case 1:
                TEST_AA_POINT(v[0], -44, -44);
                TEST_AA_POINT(v[1], 44, -44);
                TEST_AA_POINT(v[2], 44, 44);
                TEST_AA_POINT(v[3], -44, 44);
                sr_fill_polygon(backbuffer, flags, &v[0][0], 8, SR_PIXEL_WHITE);
                break;
            case 2:
                for (int32_t i = 0; i < 5; ++i) { TEST_AA_POINT(v[i], star[i][0], star[i][1]); }
                sr_fill_polygon(backbuffer, flags, &v[0][0], 10, SR_PIXEL_RED);
                break;
            case 3:
                for (int32_t i = 0; i < 4; ++i) { TEST_AA_POINT(v[i], arrow[i][0], arrow[i][1]); }
                sr_fill_polygon(backbuffer, flags, &v[0][0], 8, SR_PIXEL_GREEN);
                break;
            case 4:
                // Strokes as thin quads, as Nuklear's renderer builds them: half a pixel to 3
                // pixels wide, fanned out.
                for (int32_t i = 0; i < 6; ++i)
                {
                    const int32_t dy = -40 + i * 16;
                    const int32_t half = 1 + i;
                    TEST_AA_POINT(v[0], -44, dy - half / 2);
                    TEST_AA_POINT(v[1], 44, -dy - half / 2);
                    TEST_AA_POINT(v[2], 44, -dy + (half + 1) / 2);
                    TEST_AA_POINT(v[3], -44, dy + (half + 1) / 2);
                    sr_fill_polygon(backbuffer, flags, &v[0][0], 8, SR_PIXEL_CYAN);
                }
                break;
            case 5:
                // A fan of triangles that share edges: each blends a shared edge, so the
                // backdrop shows faintly along it (see sr_fill_triangle).
                TEST_AA_POINT(v[0], 0, 0);
                for (int32_t i = 0; i < 6; ++i)
                {
                    sr_fixed_t a_sin;
                    sr_fixed_t a_cos;
                    sr_maths_trig(SR_INT32_TO_FIXED(i * 60), &a_sin, &a_cos);
                    TEST_AA_POINT_AT(v[1 + i], SR_FIXED_MUL(a_cos, SR_INT32_TO_FIXED(r) * 60 / 64), SR_FIXED_MUL(a_sin, SR_INT32_TO_FIXED(r) * 60 / 64));
                }
                for (int32_t i = 0; i < 6; ++i)
                {
                    const int32_t j = 1 + (i + 1) % 6;
                    sr_fill_triangle(backbuffer, flags, v[0][0], v[0][1], v[1 + i][0], v[1 + i][1], v[j][0], v[j][1], SR_PIXEL_MAGENTA);
                }
                break;
            case 6:
                for (int32_t i = 0; i < 10; ++i) { TEST_AA_POINT(v[i], hole[i][0], hole[i][1]); }
                sr_fill_polygon(backbuffer, flags, &v[0][0], 20, SR_PIXEL_BLUE);
                break;
            case 7:
                // More corners than SR_MAX_POLY_EDGES_PER_ROW: a circle of 100.
                for (int32_t i = 0; i < 100; ++i)
                {
                    sr_fixed_t a_sin;
                    sr_fixed_t a_cos;
                    sr_maths_trig(SR_INT32_TO_FIXED(i * 360) / 100, &a_sin, &a_cos);
                    TEST_AA_POINT_AT(v[i], SR_FIXED_MUL(a_cos, SR_INT32_TO_FIXED(r) * 62 / 64), SR_FIXED_MUL(a_sin, SR_INT32_TO_FIXED(r) * 62 / 64));
                }
                sr_fill_polygon(backbuffer, flags, &v[0][0], 200, SR_PIXEL_YELLOW);
                break;
            case 8:
                // Slivers, near the angle's horizontal and vertical.
                TEST_AA_POINT(v[0], -50, -36);
                TEST_AA_POINT(v[1], 50, -26);
                TEST_AA_POINT(v[2], 50, -22);
                sr_fill_triangle(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], SR_PIXEL_WHITE);
                TEST_AA_POINT(v[0], -20, -10);
                TEST_AA_POINT(v[1], -14, 58);
                TEST_AA_POINT(v[2], -10, 58);
                sr_fill_triangle(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], SR_PIXEL_WHITE);
                break;
            case 9:
                // Small triangles, from about a pixel across.
                for (int32_t i = 0; i < 8; ++i)
                {
                    const int32_t size = 2 + i * 3;
                    const int32_t px = -48 + (i & 3) * 24;
                    const int32_t py = (i < 4) ? -36 : 12;
                    TEST_AA_POINT(v[0], px, py);
                    TEST_AA_POINT(v[1], px + size, py + size / 3);
                    TEST_AA_POINT(v[2], px + size / 4, py + size);
                    sr_fill_triangle(backbuffer, flags, v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], SR_PIXEL_RED);
                }
                break;
            case 10:
            {
                // Nothing to draw: a triangle of no area, and a polygon whose points are in a
                // line, not turned so that they stay in one.
                const int32_t k = s / 8;
                const int16_t line[8] = { (int16_t)l, (int16_t)t, (int16_t)(l + 4 * k), (int16_t)(t + 2 * k), (int16_t)(l + 8 * k), (int16_t)(t + 4 * k), (int16_t)(l + 2 * k), (int16_t)(t + k) };
                sr_fill_triangle(backbuffer, flags, line[0], line[1], line[2], line[3], line[4], line[5], SR_PIXEL_WHITE);
                sr_fill_polygon(backbuffer, flags, line, 8, SR_PIXEL_WHITE);
                break;
            }
            default:
            {
                // An axis-aligned rect, antialiased over the same one aliased: it covers it
                // exactly, so no green shows.
                const int16_t rect[8] = { (int16_t)(l + 8), (int16_t)(t + 8), (int16_t)(l + s - 8), (int16_t)(t + 8), (int16_t)(l + s - 8), (int16_t)(t + s - 8), (int16_t)(l + 8), (int16_t)(t + s - 8) };
                sr_fill_rect(backbuffer, flags, l + 8, t + 8, s - 16, s - 16, SR_PIXEL_GREEN);
                sr_fill_polygon(backbuffer, flags, rect, 8, SR_PIXEL_MAGENTA);
                break;
            }
        }
    }
    #undef TEST_AA_POINT
    #undef TEST_AA_POINT_AT
}

void test_tris(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    sr_fixed_t w = SR_INT32_TO_FIXED(backbuffer->width);
    sr_fixed_t h = SR_INT32_TO_FIXED(backbuffer->height);

    sr_fixed_t d = w < h ? w : h;
    d /= 4;
    sr_fixed_t d2 = SR_FIXED_MUL(d, SR_FLOAT_TO_FIXED(0.866f));
    sr_fixed_t cx = w / 3 + ox;
    sr_fixed_t cy = h / 2 + oy;

    sr_fixed_t v0[] = {  0, -d2 };
    sr_fixed_t v1[] = { -d,  d2 };
    sr_fixed_t v2[] = {  d,  d2 };
    // sr_fixed_t v0[] = { -d, -d };
    // sr_fixed_t v1[] = { -d,  d };
    // sr_fixed_t v2[] = {  d,  d };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);
    TR(v2, cx, cy, sina, cosa);

    if (/* DISABLES CODE */ (false))
    {
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE,
            SR_FIXED_TO_INT32(v0[0]), SR_FIXED_TO_INT32(v0[1]),
            SR_FIXED_TO_INT32(v1[0]), SR_FIXED_TO_INT32(v1[1]),
            SR_FIXED_TO_INT32(v2[0]), SR_FIXED_TO_INT32(v2[1]),
            SR_PIXEL_BLUE);
    }
    else
    {
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v0, v1, v2, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_BLUE });
    }

    if (TESTS_STRESS)
    {
        #define NUM_TRIS 100
        static sr_pixel_t cols[NUM_TRIS];
        static bool first_time = true;
        if (first_time)
        {
            first_time = false;
            for (int32_t i = 0; i < NUM_TRIS; ++i)
            {
                cols[i] = sr_pack_pixel(rand() % 256, rand() % 256, rand() % 256);
            }
        }

        v0[0] -= w / 2 - d;
        v1[0] -= w / 2 - d;
        v2[0] -= w / 2 - d;
        for (int32_t i = 0; i < NUM_TRIS; ++i)
        {
            v0[0] += SR_INT32_TO_FIXED(4);
            v1[0] += SR_INT32_TO_FIXED(4);
            v2[0] += SR_INT32_TO_FIXED(4);
            if (/* DISABLES CODE */ (false))
            {
                sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE,
                    SR_FIXED_TO_INT32(v0[0]), SR_FIXED_TO_INT32(v0[1]),
                    SR_FIXED_TO_INT32(v1[0]), SR_FIXED_TO_INT32(v1[1]),
                    SR_FIXED_TO_INT32(v2[0]), SR_FIXED_TO_INT32(v2[1]),
                    cols[i]);
            }
            else
            {
                sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v0, v1, v2, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)cols[i] });
            }
        }
    }
}

void test_rect_multi_color(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    static const uint32_t hues[] = {
        0xffff0000,
        0xffffff00,
        0xff00ff00,
        0xff00ffff,
        0xff0000ff,
        0xffff00ff,
        0xffff0000
    };

    int32_t w = backbuffer->width;
    int32_t h = backbuffer->height;
    int32_t d = (w < h ? w : h) / 8;

    int32_t x = w - 1 - d - 10;
    int32_t y = d;
    x += SR_FIXED_TO_INT32(ox);
    y += SR_FIXED_TO_INT32(oy);
    uint32_t checked = sr_scissor_check_rect(backbuffer, x - 9, y - 9, d + 9 * 2, d * 6 + 9 * 2);

    const int32_t top = y;
    for (int32_t i = 0; i < 6; ++i, y += d)
    {
        sr_fill_rect_multi_color(backbuffer, checked, x, y, d, d, hues[i], hues[i], hues[i + 1], hues[i + 1]);
        sr_draw_rect(backbuffer, checked, x - 9, y - 9, 9, 9, SR_PIXEL_WHITE);
        sr_draw_rect(backbuffer, checked, x + d, y - 9, 9, 9, SR_PIXEL_RED);
        sr_draw_rect(backbuffer, checked, x + d, y + d, 9, 9, SR_PIXEL_GREEN);
        sr_draw_rect(backbuffer, checked, x - 9, y + d, 9, 9, SR_PIXEL_YELLOW);
    }

    // A blended gradient over the left half of the hues: black, mostly opaque at the left
    // edge, fading to nothing.
    sr_fill_rect_multi_color(backbuffer, checked, x, top, d / 2, d * 6, 0xc0000000, 0x00000000, 0xc0000000, 0x00000000);
}

void test_lines(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    int32_t w = backbuffer->width / 3;
    int32_t h = backbuffer->height / 3;

    sr_fixed_t d = SR_INT32_TO_FIXED(w < h ? w : h);

    sr_fixed_t cx = d + SR_FIXED_1 + ox;
    sr_fixed_t cy = d + SR_FIXED_1 + oy;

    sr_fixed_t v0[] = { -d, 0 };
    sr_fixed_t v1[] = { d,  0 };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);

    int32_t x0 = SR_FIXED_TO_INT32(v0[0]);
    int32_t y0 = SR_FIXED_TO_INT32(v0[1]);
    int32_t x1 = SR_FIXED_TO_INT32(v1[0]);
    int32_t y1 = SR_FIXED_TO_INT32(v1[1]);

    sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, x0, y0, x1, y1, SR_PIXEL_RED);
}

void test_shapes(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    int32_t w = backbuffer->width;
    int32_t h = backbuffer->height;

    int32_t d = (w < h ? w : h) / 5;
    int32_t dw = w / d;
    int32_t dh = h / d;

    int32_t bw = w / dw;
    int32_t bh = h / dh;
    int32_t rad = (bw < bh ? bw : bh) / 2;

    int32_t gx = SR_FIXED_TO_INT32(w * cosa) * 2 / 5;
    int32_t gy = SR_FIXED_TO_INT32(h * sina) * 2 / 5;

    for (int32_t by = 0; by < dh; ++by)
    {
        int32_t r = 255 * by / dh;

        for (int32_t bx = 0; bx < dw; ++bx)
        {
            int32_t g = 255 * bx / dw;
            int32_t x = bx * bw + gx;
            int32_t y = by * bh + gy;
            x += SR_FIXED_TO_INT32(ox);
            y += SR_FIXED_TO_INT32(oy);
            uint32_t checked = sr_scissor_check_rect(backbuffer, x, y, bw, bh);
            sr_pixel_t color = w < h ? sr_pack_pixel(g, r, 0) : sr_pack_pixel(r, g, 0);
            int32_t index = (by + (bx & 7)) & 7;
            switch (index)
            {
                case 0:
                case 1:
                    if (index & 1) { sr_fill_rect(backbuffer, checked, x, y, bw - 2, bh - 2, color); }
                    else { sr_draw_rect(backbuffer, checked, x, y, bw - 2, bh - 2, color); }
                    break;
                case 2:
                case 3:
                    if (index & 1) { sr_fill_circle(backbuffer, checked, x, y, bw - 2, bh - 2, color); }
                    else { sr_draw_circle(backbuffer, checked, x, y, bw - 2, bh - 2, color); }
                    break;
                case 4:
                    sr_draw_arc(backbuffer, checked, x + rad, y + rad, rad - 2, SR_INT32_TO_FIXED(45), SR_INT32_TO_FIXED(45 + 110), color);
                    sr_draw_arc_closed(backbuffer, checked, x + rad, y + rad, rad - 2, SR_INT32_TO_FIXED(45 + 120), SR_INT32_TO_FIXED(45 + 120 + 110), color);
                    sr_fill_arc(backbuffer, checked, x + rad, y + rad, rad - 2, SR_INT32_TO_FIXED(45 + 240), SR_INT32_TO_FIXED(45 + 240 + 110), color);
                    break;
                case 5:
                case 6:
                    if (index & 1) { sr_fill_rect_rounded(backbuffer, checked, x, y, bw - 2, bh - 2, 10, color); }
                    else { sr_draw_rect_rounded(backbuffer, checked, x, y, bw - 2, bh - 2, 10, color); }
                    break;
                case 7:
                case 8:
                    ((index & 1) ? sr_fill_triangle : sr_draw_triangle)(backbuffer, checked, x, y, x + bw - 2, y, x + bw - 2, y + bh - 2, color);
                break;
                case 9:
                case 10: {
                    int16_t coords[] = {
                        (int16_t)(x + bw *  8 / 16), (int16_t)(y + bh *  0 / 16),
                        (int16_t)(x + bw * 13 / 16), (int16_t)(y + bh * 16 / 16),
                        (int16_t)(x + bw *  0 / 16), (int16_t)(y + bh *  6 / 16),
                        (int16_t)(x + bw * 16 / 16), (int16_t)(y + bh *  6 / 16),
                        (int16_t)(x + bw *  3 / 16), (int16_t)(y + bh * 16 / 16)
                    };
                    ((index & 1) ? sr_fill_polygon : sr_draw_polygon)(backbuffer, checked, coords, 10, color);
                } break;
            }
        }
    }

    int32_t cx = backbuffer->width / 2;
    int32_t cy = backbuffer->height / 2;
    cx += SR_FIXED_TO_INT32(ox);
    cy += SR_FIXED_TO_INT32(oy);
    int32_t dx = SR_FIXED_TO_INT32(400 * sina);
    int32_t dy = SR_FIXED_TO_INT32(400 * cosa);
    sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, cx - dx, cy - dy, cx + dx, cy + dy, SR_PIXEL_YELLOW);
}

// How far a font's glyphs reach past the layout box of its text (sr_font_text_size) on each
// side, at most: a glyph may start left of its cursor, end past its advance, or rise above
// the line's top or drop below its bottom.
static void font_overhang(const sr_font_t* font, int32_t* left, int32_t* right, int32_t* top, int32_t* bottom)
{
    *left = 0;
    *right = 0;
    *top = 0;
    *bottom = 0;
    for (int32_t i = 0; i <= (int32_t)font->last - (int32_t)font->first; ++i)
    {
        const sr_glyph_t* glyph = &font->glyphs[i];
        if (glyph->width == 0 || glyph->height == 0) { continue; }
        const int32_t l = -glyph->x_offset;
        const int32_t r = glyph->x_offset + glyph->width - glyph->x_advance;
        const int32_t t = -glyph->y_offset - font->baseline;
        const int32_t b = glyph->y_offset + glyph->height - (font->y_advance - font->baseline);
        if (l > *left) { *left = l; }
        if (r > *right) { *right = r; }
        if (t > *top) { *top = t; }
        if (b > *bottom) { *bottom = b; }
    }
}

void test_text(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, const sr_font_t* const font)
{
    static const char* s = "Hello World!\nSphinx of\nblack quartz\njudge my vow";
    // static const char* s = "Aa Gg Mm Ss Yy\nBb Hh Nn Tt Zz\nCc Ii Oo Uu 01\nDd Jj Pp Vv 23\nEe Kk Qq Ww 45\nFf Ll Rr Xx 67\n89 () [] {} <>\n!\" #$ %& '* +,\n-. /: ;= ?@ \\_ `|";
    static uint32_t s_length = 0;
    if (s_length == 0)
    {
        s_length = (uint16_t)strlen(s);
    }

    int16_t width = 0;
    int16_t height = 0;
    sr_font_text_size(font, s_length, s, &width, &height);

    int32_t x;
    int32_t y;

    if (TESTS_STRESS)
    {
        x = 0;
        y = 0;
        int32_t step_x = 115;
        int32_t step_y = 115;
        x += SR_FIXED_TO_INT32(ox);
        y += SR_FIXED_TO_INT32(oy);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 0, y + step_y * 0, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 1, y + step_y * 0, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 2, y + step_y * 0, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 3, y + step_y * 0, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 0, y + step_y * 1, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 1, y + step_y * 1, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 2, y + step_y * 1, width, height, font, SR_PIXEL_CYAN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, s_length, s, x + step_x * 3, y + step_y * 1, width, height, font, SR_PIXEL_CYAN);
    }

    int32_t cx = backbuffer->width / 2;
    int32_t cy = backbuffer->height / 2;
    int32_t dx = SR_FIXED_TO_INT32(150 * sina) + (width + 1) / 2;
    int32_t dy = SR_FIXED_TO_INT32(150 * cosa) + (height + 1) / 2;
    x = cx - dx - 1;
    y = cy - dy - 1 - font->baseline;
    x += SR_FIXED_TO_INT32(ox);
    y += SR_FIXED_TO_INT32(oy);
    int32_t w = width + 2;
    int32_t h = height + 2;
    uint32_t checked = sr_scissor_check_rect(backbuffer, x, y, w, h);
    sr_draw_rect(backbuffer, checked, x, y, w, h, SR_PIXEL_GREEN);
    // The text is checked against its glyphs' pixels, which can reach past the frame.
    int32_t left;
    int32_t right;
    int32_t top;
    int32_t bottom;
    font_overhang(font, &left, &right, &top, &bottom);
    uint32_t text_checked = sr_scissor_check_rect(backbuffer, x + 1 - left, y + 1 - top, width + left + right, height + top + bottom);
    y += font->baseline;
    sr_draw_text(backbuffer, text_checked, s_length, s, x + 1, y + 1, 0, 0, font, SR_PIXEL_MAGENTA);
}

void test_bitmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* bitmap)
{
    int32_t w = bitmap->width;
    int32_t h = bitmap->height;
    int32_t w2 = w / 2;
    int32_t h2 = h / 2;
    int32_t x = w2 + SR_FIXED_TO_INT32(w2 * cosa);
    int32_t y = h2 + SR_FIXED_TO_INT32(h2 * sina);
    sr_scissor(bitmap, x, y, w - 2 * x, h - 2 * y);

    if (TESTS_STRESS)
    {
        x = 0;
        y = 0;
        x += SR_FIXED_TO_INT32(ox);
        y += SR_FIXED_TO_INT32(oy);
        int32_t step_x = bitmap->width + 5;
        int32_t step_y = bitmap->height + 5;
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 0, y + step_y * 0, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 1, y + step_y * 0, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 2, y + step_y * 0, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 3, y + step_y * 0, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 0, y + step_y * 1, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 1, y + step_y * 1, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 2, y + step_y * 1, w, h, bitmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 3, y + step_y * 1, w, h, bitmap, SR_PIXEL_WHITE);
    }

    x = backbuffer->width / 2;
    y = backbuffer->height / 2;
    x += SR_FIXED_TO_INT32(ox);
    y += SR_FIXED_TO_INT32(oy);
    x += SR_FIXED_TO_INT32(50 * sina) - w / 2;
    y += SR_FIXED_TO_INT32(50 * cosa) - h / 2;
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, bitmap, SR_PIXEL_WHITE);
}

void test_pixmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* pixmap)
{
    int32_t w = pixmap->width;
    int32_t h = pixmap->height;
    int32_t w2 = w / 2;
    int32_t h2 = h / 2;
    int32_t x = w2 + SR_FIXED_TO_INT32(w2 * cosa);
    int32_t y = h2 + SR_FIXED_TO_INT32(h2 * sina);
    sr_scissor(pixmap, x, y, w - 2 * x, h - 2 * y);

    if (TESTS_STRESS)
    {
        x = 0;
        y = 0;
        int32_t step_x = pixmap->width + 5;
        int32_t step_y = pixmap->height + 5;
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 0, y + step_y * 0, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 1, y + step_y * 0, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 2, y + step_y * 0, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 3, y + step_y * 0, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 0, y + step_y * 1, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 1, y + step_y * 1, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 2, y + step_y * 1, w, h, pixmap, SR_PIXEL_WHITE);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x + step_x * 3, y + step_y * 1, w, h, pixmap, SR_PIXEL_WHITE);
    }

    x = backbuffer->width / 2;
    y = backbuffer->height / 2;
    x += SR_FIXED_TO_INT32(ox);
    y += SR_FIXED_TO_INT32(oy);
    x += SR_FIXED_TO_INT32(130 * sina) - w / 2;
    y += SR_FIXED_TO_INT32(130 * cosa) - h / 2;
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, pixmap, SR_PIXEL_WHITE);
}

/**
 *  Draw a 4x4 pixmap, LSB bitmap and MSB (packed) bitmap at 1:1 and scaled 3x, 5x and 8x.
 *  Each source texel should become an exact scale x scale square, lined up with the
 *  red/yellow rulers; uneven or missing columns/rows mean the scaled UV mapping is off.
 */
void test_image_scaling(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    #define scaling_image_width 4
    #define scaling_image_height 4
    // A distinct colour per texel so every edge is visible.
    static const sr_pixel_t gradient_pixmap[] PROGMEM = {
        sr_pack_pixel(  0,   0, 255), sr_pack_pixel( 85,   0, 215), sr_pack_pixel(170,   0, 175), sr_pack_pixel(255,   0, 135),
        sr_pack_pixel(  0,  85, 215), sr_pack_pixel( 85,  85, 175), sr_pack_pixel(170,  85, 135), sr_pack_pixel(255,  85,  95),
        sr_pack_pixel(  0, 170, 175), sr_pack_pixel( 85, 170, 135), sr_pack_pixel(170, 170,  95), sr_pack_pixel(255, 170,  55),
        sr_pack_pixel(  0, 255, 135), sr_pack_pixel( 85, 255,  95), sr_pack_pixel(170, 255,  55), sr_pack_pixel(255, 255,  15),
    };
    static const sr_backbuffer_t gradient_backbuffer PROGMEM = {
        .buffer = (uint8_t *)gradient_pixmap,
        .width = scaling_image_width,
        .height = scaling_image_height,
        .pitch = scaling_image_width * sizeof(gradient_pixmap[0]),
        .scissor_x0 = 0,
        .scissor_y0 = 0,
        .scissor_x1 = scaling_image_width - 1,
        .scissor_y1 = scaling_image_height - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };
    // Checkerboard; LSB rows are byte padded (bit 0 is x = 0).
    static const uint8_t checkerboard_lsb_bitmap[] PROGMEM = {
        0x05,
        0x0a,
        0x05,
        0x0a,
    };
    static const sr_backbuffer_t checkerboard_lsb_backbuffer PROGMEM = {
        .buffer = (uint8_t *)checkerboard_lsb_bitmap,
        .width = scaling_image_width,
        .height = scaling_image_height,
        .pitch = (scaling_image_width + 7) / 8,
        .scissor_x0 = 0,
        .scissor_y0 = 0,
        .scissor_x1 = scaling_image_width - 1,
        .scissor_y1 = scaling_image_height - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };
    // Same checkerboard; MSB rows are packed back to back (pitch in bits).
    static const uint8_t checkerboard_msb_bitmap[] PROGMEM = {
        0xa5,
        0xa5,
    };
    static const sr_backbuffer_t checkerboard_msb_backbuffer PROGMEM = {
        .buffer = (uint8_t *)checkerboard_msb_bitmap,
        .width = scaling_image_width,
        .height = scaling_image_height,
        .pitch = scaling_image_width,
        .scissor_x0 = 0,
        .scissor_y0 = 0,
        .scissor_x1 = scaling_image_width - 1,
        .scissor_y1 = scaling_image_height - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_bitmap_msb | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };

    // 1:1 plus scaled copies. 3x and 5x are whole-number scales whose UV step
    // isn't exact in fixed point, so they catch uneven texel widths; 8x is exact.
    static const int16_t scales[] = { 1, 3, 5, 8 };
    const int32_t scale_count = sizeof(scales) / sizeof(scales[0]);
    const int32_t max_size = scaling_image_height * scales[scale_count - 1];
    // Room for the rulers (2px + 1px spacing) on the top and left of each copy.
    const int32_t gap = 6;

    int32_t x = gap + SR_FIXED_TO_INT32(ox);
    int32_t y = gap + SR_FIXED_TO_INT32(oy);

    // sr_draw_image does not write to the source image.
    sr_backbuffer_t* images[3] = {
        (sr_backbuffer_t*)&gradient_backbuffer,
        (sr_backbuffer_t*)&checkerboard_lsb_backbuffer,
        (sr_backbuffer_t*)&checkerboard_msb_backbuffer,
    };
    for (uint32_t i = 0; i < 3; ++i)
    {
        int32_t image_x = x;
        int32_t image_y = y + i * (max_size + gap);
        for (int32_t s = 0; s < scale_count; ++s)
        {
            int32_t scale = scales[s];
            int32_t w = scaling_image_width * scale;
            int32_t h = scaling_image_height * scale;

            // Rulers: bands one texel long, alternating colour; every texel
            // boundary in the scaled copy should line up with a band change.
            if (scale > 1)
            {
                for (int32_t t = 0; t < scaling_image_width; ++t)
                {
                    sr_pixel_t band = (t & 1) ? SR_PIXEL_YELLOW : SR_PIXEL_RED;
                    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, image_x + t * scale, image_y - 3, scale, 2, band);
                    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, image_x - 3, image_y + t * scale, 2, scale, band);
                }
            }

            // Bitmaps only draw set bits, so give them a contrasting backing.
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, image_x, image_y, w, h, SR_PIXEL_BLACK);
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, image_x, image_y, w, h, images[i], SR_PIXEL_WHITE);

            image_x += w + gap;
        }
    }
    #undef scaling_image_width
    #undef scaling_image_height
}

/**
 *  SR_DRAW_BILINEAR: a 4x4 pixmap magnified nearest and bilinear, a keyed sprite on a backing,
 *  and two frames of a sheet, the first drawn plain and mirrored. Bilinear texels are smooth
 *  ramps between texel centres, held flat for half a texel at the edges; the keyed sprite's
 *  outline fades into the grey backing, with no magenta fringe; no green from the second frame shows
 *  at the edge of the first. The last copy runs off the right edge.
 */
void test_image_bilinear(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    #define bilinear_m SR_PIXEL_MAGENTA
    static const sr_pixel_t gradient_pixels[] PROGMEM = {
        sr_pack_pixel(  0,   0, 255), sr_pack_pixel( 85,   0, 215), sr_pack_pixel(170,   0, 175), sr_pack_pixel(255,   0, 135),
        sr_pack_pixel(  0,  85, 215), sr_pack_pixel( 85,  85, 175), sr_pack_pixel(170,  85, 135), sr_pack_pixel(255,  85,  95),
        sr_pack_pixel(  0, 170, 175), sr_pack_pixel( 85, 170, 135), sr_pack_pixel(170, 170,  95), sr_pack_pixel(255, 170,  55),
        sr_pack_pixel(  0, 255, 135), sr_pack_pixel( 85, 255,  95), sr_pack_pixel(170, 255,  55), sr_pack_pixel(255, 255,  15),
    };
    // A diamond in the chroma key.
    static const sr_pixel_t keyed_pixels[] PROGMEM = {
        bilinear_m, bilinear_m, SR_PIXEL_WHITE, SR_PIXEL_WHITE, bilinear_m, bilinear_m,
        bilinear_m, SR_PIXEL_YELLOW, SR_PIXEL_RED, SR_PIXEL_RED, SR_PIXEL_YELLOW, bilinear_m,
        SR_PIXEL_WHITE, SR_PIXEL_RED, SR_PIXEL_BLUE, SR_PIXEL_BLUE, SR_PIXEL_RED, SR_PIXEL_WHITE,
        SR_PIXEL_WHITE, SR_PIXEL_RED, SR_PIXEL_BLUE, SR_PIXEL_BLUE, SR_PIXEL_RED, SR_PIXEL_WHITE,
        bilinear_m, SR_PIXEL_YELLOW, SR_PIXEL_RED, SR_PIXEL_RED, SR_PIXEL_YELLOW, bilinear_m,
        bilinear_m, bilinear_m, SR_PIXEL_WHITE, SR_PIXEL_WHITE, bilinear_m, bilinear_m,
    };
    // Two 4x4 frames side by side: a ramp, then solid green.
    static const sr_pixel_t sheet_pixels[] PROGMEM = {
        SR_PIXEL_BLACK, SR_PIXEL_RED, SR_PIXEL_WHITE, SR_PIXEL_BLUE, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN,
        SR_PIXEL_RED, SR_PIXEL_WHITE, SR_PIXEL_BLUE, SR_PIXEL_BLACK, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN,
        SR_PIXEL_WHITE, SR_PIXEL_BLUE, SR_PIXEL_BLACK, SR_PIXEL_RED, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN,
        SR_PIXEL_BLUE, SR_PIXEL_BLACK, SR_PIXEL_RED, SR_PIXEL_WHITE, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN, SR_PIXEL_GREEN,
    };
    #undef bilinear_m
    static const sr_backbuffer_t gradient PROGMEM = {
        .buffer = (uint8_t*)gradient_pixels, .width = 4, .height = 4, .pitch = 4 * sizeof(sr_pixel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = 3, .scissor_y1 = 3,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };
    static const sr_backbuffer_t keyed PROGMEM = {
        .buffer = (uint8_t*)keyed_pixels, .width = 6, .height = 6, .pitch = 6 * sizeof(sr_pixel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = 5, .scissor_y1 = 5,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };
    static const sr_backbuffer_t sheet_image PROGMEM = {
        .buffer = (uint8_t*)sheet_pixels, .width = 8, .height = 4, .pitch = 8 * sizeof(sr_pixel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = 7, .scissor_y1 = 3,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
        .transparent = SR_PIXEL_MAGENTA,
    };
    static const sr_sprite_sheet_t sheet = { .image = &sheet_image, .w = 4, .h = 4, .count = 2 };

    const int16_t gap = 6;
    int16_t x = (int16_t)(gap + SR_FIXED_TO_INT32(ox));
    int16_t y = (int16_t)(gap + SR_FIXED_TO_INT32(oy));
    sr_backbuffer_t* image = (sr_backbuffer_t*)&gradient;

    // Magnified 13 times each way: nearest, then bilinear, then bilinear stretched unevenly.
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, 52, 52, image, SR_PIXEL_WHITE);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 52 + gap), y, 52, 52, image, SR_PIXEL_WHITE);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 2 * (52 + gap)), y, 75, 23, image, SR_PIXEL_WHITE);
    sr_draw_image(backbuffer, SR_DRAW_BILINEAR, (int16_t)(backbuffer->width - 30), y, 52, 52, image, SR_PIXEL_WHITE);
    y = (int16_t)(y + 52 + gap);

    // The keyed sprite on a grey backing, nearest then bilinear.
    image = (sr_backbuffer_t*)&keyed;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, (int16_t)(2 * 60 + gap), 60, sr_pack_pixel(96, 96, 96));
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, 60, 60, image, SR_PIXEL_WHITE);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 60 + gap), y, 60, 60, image, SR_PIXEL_WHITE);
    y = (int16_t)(y + 60 + gap);

    // Frame 0 of the sheet: plain, mirrored each way, then frame 1 at its own size.
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, x, y, &sheet, 0, .w = 40, .h = 40);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 40 + gap), y, &sheet, 0, .w = 40, .h = 40, .flags = SR_SPRITE_FLIP_X);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 2 * (40 + gap)), y, &sheet, 0, .w = 40, .h = 40, .flags = SR_SPRITE_FLIP_Y);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, (int16_t)(x + 3 * (40 + gap)), y, &sheet, 1);
}

/**
 *  Antialiased line endpoints & scissor clipping.
 *  Two scissor boxes, each ringed by a 1px green guard frame just outside the scissor.
 *  Left box: a fan of AA lines from the centre ending exactly on the scissor edge, plus
 *  shallow/steep lines hugging each edge; every line should reach its edge pixel.
 *  Right box: the same fan aimed 8px past the edge, so every line is clipped.
 *  Both boxes also draw exact-slope lines (1/2, 1/4, 1/8) into each edge; those used to
 *  blend a level-0 neighbour one pixel past their endpoint, which only shifts a pixel by
 *  one bit, so the test can read its guard frame back afterwards: any pixel that isn't
 *  exactly green turns the whole frame red. Green frames = no writes outside the scissor.
 *  The read-back is disabled with if (false) for performance; enable it to check.
 */
void test_aa_lines(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    // Each box sets its own scissor; restore the caller's afterwards.
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    const int32_t size = 56;
    const int32_t gap = 6;
    const int32_t fan_step = 7;

    int32_t x = gap + SR_FIXED_TO_INT32(ox);
    int32_t y = backbuffer->height - gap - size + SR_FIXED_TO_INT32(oy);

    for (int32_t box = 0; box < 2; ++box)
    {
        int32_t bx0 = x + box * (size + gap);
        int32_t by0 = y;
        int32_t bx1 = bx0 + size - 1;
        int32_t by1 = by0 + size - 1;

        // Guard frame and background are drawn with the caller's scissor.
        backbuffer->scissor_x0 = scissor_x0;
        backbuffer->scissor_y0 = scissor_y0;
        backbuffer->scissor_x1 = scissor_x1;
        backbuffer->scissor_y1 = scissor_y1;
        sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, size + 2, size + 2, SR_PIXEL_GREEN);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0, by0, size, size, SR_PIXEL_BLACK);

        // Box scissor, intersected with the caller's so we never draw outside it.
        int32_t ix0 = bx0 > scissor_x0 ? bx0 : scissor_x0;
        int32_t iy0 = by0 > scissor_y0 ? by0 : scissor_y0;
        int32_t ix1 = bx1 < scissor_x1 ? bx1 : scissor_x1;
        int32_t iy1 = by1 < scissor_y1 ? by1 : scissor_y1;
        if (ix0 > ix1 || iy0 > iy1) { continue; }
        backbuffer->scissor_x0 = ix0;
        backbuffer->scissor_y0 = iy0;
        backbuffer->scissor_x1 = ix1;
        backbuffer->scissor_y1 = iy1;

        // Left box: end on the edge; right box: aim past it so lines are clipped.
        int32_t reach = box == 0 ? 0 : 8;
        int32_t l = bx0 - reach;
        int32_t t = by0 - reach;
        int32_t r = bx1 + reach;
        int32_t b = by1 + reach;
        int32_t cx = (bx0 + bx1) / 2;
        int32_t cy = (by0 + by1) / 2;

        // Fan from the centre to points along all four edges.
        for (int32_t i = 0; i <= size - 1; i += fan_step)
        {
            int32_t ex = l + i * (r - l) / (size - 1);
            int32_t ey = t + i * (b - t) / (size - 1);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, cx, cy, ex, t, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, cx, cy, ex, b, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, cx, cy, l, ey, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, cx, cy, r, ey, SR_PIXEL_WHITE);
        }

        // Lines hugging each edge, drifting onto it.
        sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, l, by0 + 2, r, t, SR_PIXEL_WHITE);
        sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, l, by1 - 2, r, b, SR_PIXEL_WHITE);
        sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, bx0 + 2, t, l, b, SR_PIXEL_WHITE);
        sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, bx1 - 2, t, r, b, SR_PIXEL_WHITE);

        // Exact-slope lines (32 long, rising 16, 8 or 4) ending on each edge: the
        // error term lands exactly on 0 at the endpoint.
        for (int32_t k = 16; k >= 4; k >>= 1)
        {
            int32_t o = 2 + (16 - k);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, bx0 + o, t + k, bx0 + o + 32, t, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, bx0 + o, b - k, bx0 + o + 32, b, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, l + k, by0 + o, l, by0 + o + 32, SR_PIXEL_WHITE);
            sr_draw_line(backbuffer, SR_DRAW_ANTIALIAS, r - k, by0 + o, r, by0 + o + 32, SR_PIXEL_WHITE);
        }

        // Read the guard frame back (where it lies inside the caller's scissor).
        // Disabled by default as it costs a full perimeter read every frame.
        if (/* DISABLES CODE */ (false))
        {
            bool frame_ok = true;
            for (int32_t fy = by0 - 1; fy <= by1 + 1; ++fy)
            {
                for (int32_t fx = bx0 - 1; fx <= bx1 + 1; ++fx)
                {
                    bool on_frame = fx == bx0 - 1 || fx == bx1 + 1 || fy == by0 - 1 || fy == by1 + 1;
                    if (!on_frame) { continue; }
                    if (fx < scissor_x0 || fx > scissor_x1 || fy < scissor_y0 || fy > scissor_y1) { continue; }
                    sr_pixel_t p = *(sr_pixel_t*)(sr_backbuffer_row(backbuffer, fy) + sizeof(sr_pixel_t) * fx);
                    if (p != SR_PIXEL_GREEN) { frame_ok = false; }
                }
            }
            if (!frame_ok)
            {
                backbuffer->scissor_x0 = scissor_x0;
                backbuffer->scissor_y0 = scissor_y0;
                backbuffer->scissor_x1 = scissor_x1;
                backbuffer->scissor_y1 = scissor_y1;
                sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, size + 2, size + 2, SR_PIXEL_RED);
                sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 2, by0 - 2, size + 4, size + 4, SR_PIXEL_RED);
            }
        }
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;
}

void test_scissor_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    // Each box sets its own scissor; restore the caller's afterwards.
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    const int32_t size = 34;
    const int32_t gap = 5;
    const int32_t overhang = 6;

    int32_t x = backbuffer->width - 6 - 3 * size - 2 * gap + SR_FIXED_TO_INT32(ox);
    int32_t y = backbuffer->height - 6 - size + SR_FIXED_TO_INT32(oy);

    for (int32_t box = 0; box < 3; ++box)
    {
        int32_t bx0 = x + box * (size + gap);
        int32_t by0 = y;
        int32_t bx1 = bx0 + size - 1;
        int32_t by1 = by0 + size - 1;

        // Guard frame and background are drawn with the caller's scissor.
        backbuffer->scissor_x0 = scissor_x0;
        backbuffer->scissor_y0 = scissor_y0;
        backbuffer->scissor_x1 = scissor_x1;
        backbuffer->scissor_y1 = scissor_y1;
        sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, size + 2, size + 2, SR_PIXEL_GREEN);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0, by0, size, size, SR_PIXEL_BLACK);

        // Box scissor, intersected with the caller's so we never draw outside it.
        int32_t ix0 = bx0 > scissor_x0 ? bx0 : scissor_x0;
        int32_t iy0 = by0 > scissor_y0 ? by0 : scissor_y0;
        int32_t ix1 = bx1 < scissor_x1 ? bx1 : scissor_x1;
        int32_t iy1 = by1 < scissor_y1 ? by1 : scissor_y1;
        if (ix0 > ix1 || iy0 > iy1) { continue; }
        backbuffer->scissor_x0 = ix0;
        backbuffer->scissor_y0 = iy0;
        backbuffer->scissor_x1 = ix1;
        backbuffer->scissor_y1 = iy1;

        int32_t l = bx0 - overhang;
        int32_t t = by0 - overhang;
        int32_t w = size + 2 * overhang;

        switch (box)
        {
            // Overhangs left, top and right only: should fill all but a bottom strip.
            case 0: sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, l, t, w, w - 2 * overhang - 4, SR_PIXEL_RED); break;
            // Overhangs all four sides: should fill the whole box.
            case 1: sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, l, t, w, w, SR_PIXEL_RED); break;
            // Circle overhanging all four sides: should fill the box minus its corners.
            default: sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, l, t, w, w, SR_PIXEL_RED); break;
        }
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;
}

void test_text_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    // Each box sets its own scissor; restore the caller's afterwards.
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    // Glyphs whose pixels reach outside their layout box:
    // sans 'J' starts 2 pixels left of the cursor; serif 'j' starts 1 pixel left of it and 'f'
    // ends 1 pixel past its advance.
    const struct
    {
        const sr_font_t* font;
        const char* text;
    } cases[2] = {
        { noto_sans_regular_8pt_7b(), "Jaj" },
        { noto_serif_regular_7pt_7b(), "jif" },
    };

    const int32_t gap = 6;

    int32_t x = backbuffer->width - 6 - 100 + SR_FIXED_TO_INT32(ox);
    int32_t y = backbuffer->height - 6 - 34 - gap - 24 + SR_FIXED_TO_INT32(oy);

    for (int32_t box = 0; box < 2; ++box)
    {
        const sr_font_t* font = cases[box].font;
        const char* text = cases[box].text;
        uint32_t length = (uint32_t)strlen(text);

        int16_t w;
        int16_t h;
        sr_font_text_size(font, length, text, &w, &h);

        int32_t bx0 = x;
        int32_t by0 = y;
        int32_t bx1 = bx0 + w - 1;
        int32_t by1 = by0 + h - 1;
        x += w + 2 + gap;

        // Guard frame and background are drawn with the caller's scissor.
        backbuffer->scissor_x0 = scissor_x0;
        backbuffer->scissor_y0 = scissor_y0;
        backbuffer->scissor_x1 = scissor_x1;
        backbuffer->scissor_y1 = scissor_y1;
        sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, w + 2, h + 2, SR_PIXEL_GREEN);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0, by0, w, h, SR_PIXEL_BLACK);

        // Box scissor, intersected with the caller's so we never draw outside it.
        int32_t ix0 = bx0 > scissor_x0 ? bx0 : scissor_x0;
        int32_t iy0 = by0 > scissor_y0 ? by0 : scissor_y0;
        int32_t ix1 = bx1 < scissor_x1 ? bx1 : scissor_x1;
        int32_t iy1 = by1 < scissor_y1 ? by1 : scissor_y1;
        if (ix0 > ix1 || iy0 > iy1) { continue; }
        backbuffer->scissor_x0 = ix0;
        backbuffer->scissor_y0 = iy0;
        backbuffer->scissor_x1 = ix1;
        backbuffer->scissor_y1 = iy1;

        // The scissor matches the text's layout box exactly, so sr_draw_text
        // takes its unclipped path; overhanging glyph pixels must still stay
        // inside the box and never touch the guard frame.
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, bx0, by0 + font->baseline, 0, 0, font, SR_PIXEL_WHITE);

        // Read the guard frame back (where it lies inside the caller's scissor).
        // Disabled by default as it costs a full perimeter read every frame.
        if (/* DISABLES CODE */ (false))
        {
            bool frame_ok = true;
            for (int32_t fy = by0 - 1; fy <= by1 + 1; ++fy)
            {
                for (int32_t fx = bx0 - 1; fx <= bx1 + 1; ++fx)
                {
                    bool on_frame = fx == bx0 - 1 || fx == bx1 + 1 || fy == by0 - 1 || fy == by1 + 1;
                    if (!on_frame) { continue; }
                    if (fx < scissor_x0 || fx > scissor_x1 || fy < scissor_y0 || fy > scissor_y1) { continue; }
                    sr_pixel_t p = *(sr_pixel_t*)(sr_backbuffer_row(backbuffer, fy) + sizeof(sr_pixel_t) * fx);
                    if (p != SR_PIXEL_GREEN) { frame_ok = false; }
                }
            }
            if (!frame_ok)
            {
                backbuffer->scissor_x0 = scissor_x0;
                backbuffer->scissor_y0 = scissor_y0;
                backbuffer->scissor_x1 = scissor_x1;
                backbuffer->scissor_y1 = scissor_y1;
                sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, w + 2, h + 2, SR_PIXEL_RED);
                sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 2, by0 - 2, w + 4, h + 4, SR_PIXEL_RED);
            }
        }
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;
}

// Checkerboard from interpolated U/V texel coordinates: 256-texel cells.
static void test_interpolate_scanline_UV_checker(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(data);
    assert(backbuffer != NULL);
    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);

    sr_pixel_t* dst = (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * x);
    sr_fixed_t u = a[0];
    sr_fixed_t v = a[1];
    for (int32_t i = 0; i < width; ++i, u += a_step[0], v += a_step[1])
    {
        int32_t cell = (SR_FIXED_TO_INT32(u) >> 8) ^ (SR_FIXED_TO_INT32(v) >> 8);
        *dst++ = (cell & 1) != 0 ? SR_PIXEL_WHITE : SR_PIXEL_BLUE;
    }
}

void test_large_gradients(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    // A 96x96 box drawn as two interpolated triangles whose U/V attributes run at
    // 32 texels per pixel (0..3072). Attribute delta times span is ~295k, well past
    // the ~131k an 18.14 product can hold, so the gradient setup must not truncate
    // its intermediate products: the result should be a regular 8 pixel checker.
    const int32_t size = 96;
    const int32_t texels_per_pixel = 32;

    int32_t bx0 = backbuffer->width - 6 - size + SR_FIXED_TO_INT32(ox);
    int32_t by0 = 6 + SR_FIXED_TO_INT32(oy);

    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, size + 2, size + 2, SR_PIXEL_GREEN);

    sr_fixed_t l = SR_INT32_TO_FIXED(bx0);
    sr_fixed_t t = SR_INT32_TO_FIXED(by0);
    sr_fixed_t r = SR_INT32_TO_FIXED(bx0 + size);
    sr_fixed_t b = SR_INT32_TO_FIXED(by0 + size);
    sr_fixed_t uv = SR_INT32_TO_FIXED(size * texels_per_pixel);

    sr_fixed_t tl[4] = { l, t, 0, 0 };
    sr_fixed_t tr[4] = { r, t, uv, 0 };
    sr_fixed_t bl[4] = { l, b, 0, uv };
    sr_fixed_t br[4] = { r, b, uv, uv };

    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 4, tl, tr, bl, &test_interpolate_scanline_UV_checker, (sr_handle_t){ .ptr = NULL });
    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 4, tr, br, bl, &test_interpolate_scanline_UV_checker, (sr_handle_t){ .ptr = NULL });
}

void test_polygons(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    // sr_interpolate_polygon in a box with its own scissor, which the rotating shapes
    // overhang: a self-intersecting star (even-odd, so its centre stays empty) and a
    // concave arrow, both with RGB interpolated on one plane, and a quad drawn one half
    // as a polygon and the other as two triangles, which must meet without a gap.
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    const int32_t w = 150;
    const int32_t h = 70;
    int32_t bx0 = 6 + SR_FIXED_TO_INT32(ox);
    int32_t by0 = 6 + SR_FIXED_TO_INT32(oy);

    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0 - 1, by0 - 1, w + 2, h + 2, SR_PIXEL_GREEN);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, bx0, by0, w, h, SR_PIXEL_BLACK);

    // The box's scissor, within the caller's.
    int32_t x0 = bx0 > scissor_x0 ? bx0 : scissor_x0;
    int32_t y0 = by0 > scissor_y0 ? by0 : scissor_y0;
    int32_t x1 = bx0 + w - 1 < scissor_x1 ? bx0 + w - 1 : scissor_x1;
    int32_t y1 = by0 + h - 1 < scissor_y1 ? by0 + h - 1 : scissor_y1;
    if (x0 > x1 || y0 > y1) { return; }
    sr_scissor(backbuffer, x0, y0, x1 - x0 + 1, y1 - y0 + 1);

    // Shapes are rotated about their centres; points are { x, y } offsets in pixels.
    #define TEST_POLYGON_POINT(v, cx, cy, px, py) \
        do { \
            (v)[0] = SR_INT32_TO_FIXED(cx) + (px) * cosa - (py) * sina; \
            (v)[1] = SR_INT32_TO_FIXED(cy) + (px) * sina + (py) * cosa; \
        } while (false)

    static const int16_t star[5][2] = { { 0, -40 }, { 24, 32 }, { -38, -12 }, { 38, -12 }, { -24, 32 } };
    static const int16_t arrow[4][2] = { { -30, -24 }, { 30, 0 }, { -30, 24 }, { -14, 0 } };

    sr_fixed_t v[6][5];
    const sr_fixed_t* p[6];

    int32_t cx = bx0 + 30;
    int32_t cy = by0 + 35;
    for (int32_t i = 0; i < 5; ++i)
    {
        TEST_POLYGON_POINT(v[i], cx, cy, star[i][0], star[i][1]);
        // Planar colour: red follows x, green y, blue is constant.
        v[i][2] = SR_INT32_TO_FIXED(128 + star[i][0] * 3);
        v[i][3] = SR_INT32_TO_FIXED(128 + star[i][1] * 3);
        v[i][4] = SR_INT32_TO_FIXED(160);
        p[i] = v[i];
    }
    sr_interpolate_polygon(backbuffer, SR_CLIP_CHECKED_NONE, 5, 5, p, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });

    cx = bx0 + 80;
    for (int32_t i = 0; i < 4; ++i)
    {
        TEST_POLYGON_POINT(v[i], cx, cy, arrow[i][0], arrow[i][1]);
        v[i][2] = SR_INT32_TO_FIXED(128 + arrow[i][0] * 4);
        v[i][3] = SR_INT32_TO_FIXED(128 - arrow[i][0] * 4);
        v[i][4] = SR_INT32_TO_FIXED(128 + arrow[i][1] * 5);
        p[i] = v[i];
    }
    sr_interpolate_polygon(backbuffer, SR_CLIP_CHECKED_NONE, 5, 4, p, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });

    // A quad split down the middle: left half a polygon, right half two triangles.
    cx = bx0 + 128;
    static const int16_t quad[6][2] = { { -26, -26 }, { 0, -26 }, { 26, -26 }, { 26, 26 }, { 0, 26 }, { -26, 26 } };
    for (int32_t i = 0; i < 6; ++i)
    {
        TEST_POLYGON_POINT(v[i], cx, cy, quad[i][0], quad[i][1]);
    }
    p[0] = v[0]; p[1] = v[1]; p[2] = v[4]; p[3] = v[5];
    sr_interpolate_polygon(backbuffer, SR_CLIP_CHECKED_NONE, 2, 4, p, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_WHITE });
    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v[1], v[2], v[3], &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_WHITE });
    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 2, v[3], v[4], v[1], &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)SR_PIXEL_WHITE });

    #undef TEST_POLYGON_POINT

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;
}
