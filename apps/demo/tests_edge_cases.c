#include "tests.h"
#include "proggy_clean_8pt_7b.h"

/*
 * test_edge_cases: what the other scenes don't draw, laid out round the backbuffer's centre,
 * panned by ox, oy and turning with the angle, so that the shapes cross the scissor's sides
 * at some angles and pans:
 *
 * - The calls no other scene makes: pixels (a spiral), horizontal and vertical lines (from
 *   turning ends, so reversed at some angles), a polygon's outline (a star, over its fill),
 *   a draw callback (a framed box) and a triangle set up once and drawn with
 *   sr_interpolate_set_up_triangle, and lines drawn with all four sides checked, inside a box
 *   that sr_scissor_check_rect says is inside the scissor.
 * - Shapes at their limits: rounded rects of radius 0 and less, ellipses one to three pixels
 *   across (outlined and filled, upright and flat), polygons with more corners than
 *   SR_MAX_POLY_EDGES_PER_ROW (a shaded cog and a disc), triangles and a polygon too thin to fill,
 *   a triangle whose gradient doesn't fit, one between two columns of pixel centres, and
 *   triangles from far above the backbuffer (their edges skip the rows above the scissor in one
 *   go), one from far to its left too.
 * - Anti-aliased lines from the centre to 5000 pixels out, which the scissor clips.
 * - Text with characters the font lacks and a carriage return, and text wholly outside the
 *   scissor, whole and cut to a box.
 * - The pixmap given, scaled down to a pixel and stretched to a sliver, whole and through a
 *   scissor of its own (a part of it, as an atlas's).
 */

// (x, y) turned about (cx, cy) by the angle whose sine and cosine are given, in whole pixels.
static void edge_turn(int32_t* x, int32_t* y, int32_t cx, int32_t cy, sr_fixed_t sina, sr_fixed_t cosa)
{
    const int32_t dx = *x - cx;
    const int32_t dy = *y - cy;
    *x = cx + SR_FIXED_TO_INT32(dx * cosa - dy * sina);
    *y = cy + SR_FIXED_TO_INT32(dx * sina + dy * cosa);
}

// A span shaded in grey by its one attribute, from 0 (black) to 255 (white).
static void edge_scanline_grey(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(n);
    SR_UNUSED(data);
    sr_pixel_t* row = (sr_pixel_t*)sr_backbuffer_row(backbuffer, y) + x;
    sr_fixed_t grey = a[0];
    for (int32_t i = 0; i < width; ++i)
    {
        int32_t v = SR_FIXED_TO_INT32(grey);
        if (v < 0) { v = 0; } else if (v > 255) { v = 255; }
        row[i] = sr_pack_pixel((uint8_t)v, (uint8_t)v, (uint8_t)v);
        grey += a_step[0];
    }
}

// A framed box, through sr_draw_callback: data is its rect.
static void edge_callback_box(sr_backbuffer_t* backbuffer, const void* data)
{
    const int16_t* rect = (const int16_t*)data;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, rect[0], rect[1], rect[2], rect[3], SR_PIXEL_BLUE);
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, rect[0], rect[1], rect[2], rect[3], SR_PIXEL_WHITE);
}

void test_edge_cases(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* pixmap)
{
    assert(backbuffer != NULL);
    assert(pixmap != NULL);
    const int32_t cx = backbuffer->width / 2 + SR_FIXED_TO_INT32(ox);
    const int32_t cy = backbuffer->height / 2 + SR_FIXED_TO_INT32(oy);

    // Anti-aliased lines between the centre and 5000 pixels out, every 30 degrees, every other
    // one drawn inwards: longer than 4096, so that they are clipped to the scissor before they
    // are drawn.
    static sr_aa_pixel_t aa_color;
    static bool aa_color_initialized = false;
    if (!aa_color_initialized)
    {
        sr_aa_pixel_initialize(&aa_color, sr_pack_pixel(90, 90, 120));
        aa_color_initialized = true;
    }
    for (int32_t degrees = 5; degrees < 360; degrees += 30)
    {
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED(degrees), &s, &c);
        int32_t x = cx + 5000;
        int32_t y = cy;
        edge_turn(&x, &y, cx, cy, SR_FIXED_MUL(s, cosa) + SR_FIXED_MUL(c, sina), SR_FIXED_MUL(c, cosa) - SR_FIXED_MUL(s, sina));
        if (degrees % 60 == 5)
        {
            sr_draw_aa_line(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)cx, (int16_t)cy, (int16_t)x, (int16_t)y, &aa_color);
        }
        else
        {
            sr_draw_aa_line(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)cx, (int16_t)cy, &aa_color);
        }
    }

    // Triangles from far above the backbuffer (the filled one from far to the left too) down
    // to the centre row.
    sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, -31000, -32000, (int16_t)(cx - 197), (int16_t)cy, (int16_t)(cx - 240), (int16_t)(cy + 20), sr_pack_pixel(60, 40, 20));
    {
        sr_fixed_t v0[5] = { SR_INT32_TO_FIXED(cx + 200), SR_INT32_TO_FIXED(-32000), 0, 0, SR_FIXED_255 };
        sr_fixed_t v1[5] = { SR_INT32_TO_FIXED(cx + 240), SR_INT32_TO_FIXED(cy + 20), SR_FIXED_255, 0, 0 };
        sr_fixed_t v2[5] = { SR_INT32_TO_FIXED(cx + 197) + SR_FIXED_1 / 3, SR_INT32_TO_FIXED(cy), 0, SR_FIXED_255, 0 };
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v0, v1, v2, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
    }

    // A spiral of pixels round the centre.
    for (int32_t i = 0; i < 120; ++i)
    {
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED((i * 12) % 360), &s, &c);
        int32_t x = cx + 4 + i / 3;
        int32_t y = cy;
        edge_turn(&x, &y, cx, cy, SR_FIXED_MUL(s, cosa) + SR_FIXED_MUL(c, sina), SR_FIXED_MUL(c, cosa) - SR_FIXED_MUL(s, sina));
        sr_draw_pixel(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, SR_PIXEL_YELLOW);
    }

    // Horizontal and vertical lines between turning ends, left of the centre.
    for (int32_t k = -3; k <= 3; ++k)
    {
        int32_t x0 = cx - 120 - 30, y0 = cy + k * 8;
        int32_t x1 = cx - 120 + 30, y1 = cy - k * 8;
        edge_turn(&x0, &y0, cx - 120, cy, sina, cosa);
        edge_turn(&x1, &y1, cx - 120, cy, sina, cosa);
        sr_draw_line_horizontal(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x0, (int16_t)(cy + k * 8), (int16_t)x1, SR_PIXEL_GREEN);
        sr_draw_line_vertical(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(cx - 120 + k * 8), (int16_t)y0, (int16_t)y1, SR_PIXEL_CYAN);
    }

    // A ten-cornered star right of the centre: filled, then outlined.
    {
        int16_t star[20];
        for (int32_t i = 0; i < 10; ++i)
        {
            sr_fixed_t s, c;
            sr_maths_trig(SR_INT32_TO_FIXED(i * 36), &s, &c);
            const int32_t r = (i & 1) != 0 ? 16 : 40;
            int32_t x = cx + 120 + SR_FIXED_TO_INT32(r * s);
            int32_t y = cy - SR_FIXED_TO_INT32(r * c);
            edge_turn(&x, &y, cx + 120, cy, sina, cosa);
            star[i * 2] = (int16_t)x;
            star[i * 2 + 1] = (int16_t)y;
        }
        sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, star, 20, sr_pack_pixel(120, 30, 90));
        sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, star, 20, SR_PIXEL_WHITE);
    }

    // Polygons with more corners than SR_MAX_POLY_EDGES_PER_ROW, below the lines left of the
    // centre: a cog of 72 corners (12 teeth), shaded in grey along a plane, and a disc of 96
    // corners filled over its hub.
    {
        const int32_t gx = cx - 120;
        const int32_t gy = cy + 80;
        sr_fixed_t cog[72][3];
        const sr_fixed_t* cog_corners[72];
        for (int32_t i = 0; i < 72; ++i)
        {
            sr_fixed_t s, c;
            sr_maths_trig(SR_INT32_TO_FIXED(i * 5), &s, &c);
            const int32_t r = (i % 6) < 3 ? 30 : 22;
            const sr_fixed_t dx = r * c;
            const sr_fixed_t dy = r * s;
            cog[i][0] = SR_INT32_TO_FIXED(gx) + SR_FIXED_MUL(dx, cosa) - SR_FIXED_MUL(dy, sina);
            cog[i][1] = SR_INT32_TO_FIXED(gy) + SR_FIXED_MUL(dx, sina) + SR_FIXED_MUL(dy, cosa);
            cog[i][2] = SR_INT32_TO_FIXED(128) + 2 * (cog[i][0] - SR_INT32_TO_FIXED(gx)) + (cog[i][1] - SR_INT32_TO_FIXED(gy));
            cog_corners[i] = cog[i];
        }
        sr_interpolate_polygon(backbuffer, SR_CLIP_CHECKED_NONE, 3, 72, cog_corners, &edge_scanline_grey, (sr_handle_t){ .ptr = NULL });

        int16_t disc[96 * 2];
        for (int32_t i = 0; i < 96; ++i)
        {
            sr_fixed_t s, c;
            sr_maths_trig(SR_INT32_TO_FIXED(i * 15) / 4, &s, &c);
            disc[i * 2] = (int16_t)(gx + SR_FIXED_TO_INT32(10 * c));
            disc[i * 2 + 1] = (int16_t)(gy + SR_FIXED_TO_INT32(10 * s));
        }
        sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, disc, 96 * 2, sr_pack_pixel(40, 90, 160));
    }

    // A box through a draw callback, above and right of the centre.
    {
        const int16_t box[4] = { (int16_t)(cx + 40), (int16_t)(cy - 95), 40, 24 };
        sr_draw_callback(backbuffer, box[1], (int16_t)(box[1] + box[3] - 1), &edge_callback_box, box, sizeof(box));
    }

    // Lines inside a box below the centre, drawn with the sides sr_scissor_check_rect checked.
    {
        const int16_t bx = (int16_t)(cx - 30), by = (int16_t)(cy + 52), bw = 60, bh = 26;
        const uint16_t checked = sr_scissor_check_rect(backbuffer, bx, by, bw, bh);
        for (int32_t k = 0; k < 6; ++k)
        {
            sr_draw_line(backbuffer, checked, bx, (int16_t)(by + k * 5), (int16_t)(bx + bw - 1), (int16_t)(by + bh - 1 - k * 5), sr_pack_pixel(255, 160, 0));
        }
    }

    // A triangle set up once, below the star, and drawn from its set-up.
    {
        sr_fixed_t v0[5] = { SR_INT32_TO_FIXED(cx + 100), SR_INT32_TO_FIXED(cy + 50), SR_FIXED_255, 0, 0 };
        sr_fixed_t v1[5] = { SR_INT32_TO_FIXED(cx + 150), SR_INT32_TO_FIXED(cy + 60), 0, SR_FIXED_255, 0 };
        sr_fixed_t v2[5] = { SR_INT32_TO_FIXED(cx + 110), SR_INT32_TO_FIXED(cy + 95), 0, 0, SR_FIXED_255 };
        sr_fixed_t centre[2] = { SR_INT32_TO_FIXED(cx + 120), SR_INT32_TO_FIXED(cy + 70) };
        sr_fixed_t* vertices[3] = { v0, v1, v2 };
        for (int32_t i = 0; i < 3; ++i)
        {
            const sr_fixed_t dx = vertices[i][0] - centre[0];
            const sr_fixed_t dy = vertices[i][1] - centre[1];
            vertices[i][0] = centre[0] + SR_FIXED_MUL(dx, cosa) - SR_FIXED_MUL(dy, sina);
            vertices[i][1] = centre[1] + SR_FIXED_MUL(dx, sina) + SR_FIXED_MUL(dy, cosa);
        }
        sr_fixed_t triangle[15];
        if (sr_set_up_triangle(triangle, 5, v0, v1, v2))
        {
            sr_interpolate_set_up_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, triangle, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
        }
    }

    // Shapes at their limits, in a row above the centre: rounded rects of radius 0 and -3,
    // then ellipses 1, 2 and 3 pixels across, upright and flat, outlined and filled.
    {
        const int32_t x = cx - 150;
        const int32_t y = cy - 100;
        sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, 20, 30, 0, SR_PIXEL_WHITE);
        sr_fill_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + 24), (int16_t)y, 20, 30, -3, SR_PIXEL_WHITE);
        for (int32_t across = 1; across <= 3; ++across)
        {
            const int32_t left = x + 50 + (across - 1) * 40;
            sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)left, (int16_t)y, (int16_t)across, 60, SR_PIXEL_RED);
            sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(left + 6), (int16_t)y, (int16_t)across, 60, SR_PIXEL_GREEN);
            sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(left + 12), (int16_t)(y + across * 6), 26, (int16_t)across, SR_PIXEL_RED);
            sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(left + 12), (int16_t)(y + 30 + across * 6), 26, (int16_t)across, SR_PIXEL_GREEN);
        }
    }

    // Too thin to fill: a triangle and a polygon along a line (nothing is drawn), and a
    // triangle a sixteenth of a pixel wide whose red changes by 100000 across it (its
    // gradient doesn't fit, so nothing is drawn either).
    {
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(cx - 200), (int16_t)(cy + 40), (int16_t)cx, (int16_t)(cy + 41), (int16_t)(cx + 200), (int16_t)(cy + 42), SR_PIXEL_MAGENTA);
        const int16_t sliver[6] = { (int16_t)(cx - 200), (int16_t)(cy + 44), (int16_t)cx, (int16_t)(cy + 45), (int16_t)(cx + 200), (int16_t)(cy + 46) };
        sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, sliver, 6, SR_PIXEL_MAGENTA);
        sr_fixed_t v0[5] = { SR_INT32_TO_FIXED(cx), SR_INT32_TO_FIXED(cy - 20), 0, 0, 0 };
        sr_fixed_t v1[5] = { SR_INT32_TO_FIXED(cx) + SR_FIXED_1 / 16, SR_INT32_TO_FIXED(cy + 20), SR_INT32_TO_FIXED(100000), 0, 0 };
        sr_fixed_t v2[5] = { SR_INT32_TO_FIXED(cx), SR_INT32_TO_FIXED(cy + 20), 0, SR_FIXED_255, 0 };
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v0, v1, v2, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });

        // A sliver between two columns of pixel centres, half a pixel wide: dropped at set-up,
        // and drawn directly it draws nothing.
        sr_fixed_t s0[5] = { SR_INT32_TO_FIXED(cx + 40) + SR_FIXED_1 / 4, SR_INT32_TO_FIXED(cy - 20), SR_FIXED_255, 0, 0 };
        sr_fixed_t s1[5] = { SR_INT32_TO_FIXED(cx + 40) + 3 * SR_FIXED_1 / 4, SR_INT32_TO_FIXED(cy), 0, SR_FIXED_255, 0 };
        sr_fixed_t s2[5] = { SR_INT32_TO_FIXED(cx + 40) + SR_FIXED_1 / 2, SR_INT32_TO_FIXED(cy + 20), 0, 0, SR_FIXED_255 };
        sr_fixed_t triangle[15];
        const bool set_up = sr_set_up_triangle(triangle, 5, s0, s1, s2);
        assert(!set_up);
        SR_UNUSED(set_up);
        sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, s0, s1, s2, &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
    }

    // Text with characters the font lacks (drawn as spaces) and a carriage return (skipped),
    // in a box sized to it, then text wholly outside the scissor, whole and cut to a box.
    {
        static const char text[] = "edge\r cases \x01\x7f\xe9!";
        const sr_font_t* font = proggy_clean_8pt_7b();
        int16_t w, h;
        sr_font_text_size(font, sizeof(text) - 1, text, &w, &h);
        const int16_t x = (int16_t)(cx - w / 2);
        const int16_t y = (int16_t)(cy + 96);
        sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - 2), (int16_t)(y - font->baseline - 2), (int16_t)(w + 4), (int16_t)(h + 4), SR_PIXEL_GREEN);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, x, y, 0, 0, font, SR_PIXEL_WHITE);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, x, (int16_t)(backbuffer->scissor_y1 + 40), 0, 0, font, SR_PIXEL_WHITE);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, x, (int16_t)(backbuffer->scissor_y1 + 40), 12, 6, font, SR_PIXEL_WHITE);
    }

    // The pixmap scaled down to a pixel and stretched to slivers, whole and through a scissor
    // of its own (its middle), at the left.
    {
        const int32_t x = cx - 250;
        const int32_t y = cy - 60;
        for (int32_t part = 0; part < 2; ++part)
        {
            if (part == 1)
            {
                sr_scissor(pixmap, 3, 3, (int16_t)(pixmap->width - 6), (int16_t)(pixmap->height - 6));
            }
            const int32_t px = x + part * 50;
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)px, (int16_t)y, 1, 1, pixmap, SR_PIXEL_BLACK);
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 4), (int16_t)y, 2, 120, pixmap, SR_PIXEL_BLACK);
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 8), (int16_t)y, 37, 3, pixmap, SR_PIXEL_BLACK);
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 8), (int16_t)(y + 6), 37, 113, pixmap, SR_PIXEL_BLACK);
        }
        sr_scissor_reset(pixmap);
    }
}
