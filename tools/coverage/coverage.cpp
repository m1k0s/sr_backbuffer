// The coverage driver (see coverage.sh): runs every scene the app can show, at many angles,
// pans and scissors, the 3D scene in bands on threads and with the camera low, the Nuklear
// demo with the mouse moved and clicked, then the perf suite, so that llvm-cov can show what
// of sr_backbuffer.h and mesh_3d.h none of them reaches. It draws offscreen and checks
// nothing: what it measures is which code runs.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "sr_backbuffer.h"
#include "fonts/free_mono_9pt_7b.h"
#include "fonts/free_mono_12pt_7b.h"
#include "fonts/free_sans_9pt_7b.h"
#include "fonts/free_serif_9pt_7b.h"
#include "fonts/geebeeyay_8x8.h"
#include "fonts/minogram_6x10.h"
#include "fonts/noto_sans_regular_9pt_7b.h"
#include "fonts/org_01.h"
#include "fonts/pico_pixel.h"
#include "fonts/proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "mesh_3d.h"
#include "tests_nuklear.h"

static void* allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void deallocate(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

static void send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    SR_UNUSED(pixels);
    SR_UNUSED(pitch);
    SR_UNUSED(x);
    SR_UNUSED(y);
    SR_UNUSED(w);
    SR_UNUSED(h);
}

// banded: drawn into a banded display's backbuffer, which records, so the 3D scene's list is
// drawn once a frame (each prepare would empty or replace the list the last one recorded).
static void scenes(sr_backbuffer_t* bb, sr_backbuffer_t* bitmap, sr_backbuffer_t* pixmap, int32_t degrees, sr_fixed_t ox, sr_fixed_t oy, bool banded = false)
{
    static const sr_font_t* (*const fonts[])(void) = { free_mono_9pt_7b, free_mono_12pt_7b, free_sans_9pt_7b, free_serif_9pt_7b, geebeeyay_8x8, minogram_6x10, noto_sans_regular_9pt_7b, org_01, pico_pixel, proggy_clean_8pt_7b };
    sr_fixed_t s, c;
    sr_maths_trig(SR_INT32_TO_FIXED(degrees), &s, &c);
    sr_clear(bb, sr_pack_pixel(20, 24, 24));
    test_shapes(bb, s, c, ox, oy);
    test_bitmap(bb, s, c, ox, oy, bitmap);
    test_pixmap(bb, s, c, ox, oy, pixmap);
    for (size_t f = 0; f < sizeof(fonts) / sizeof(*fonts); ++f)
    {
        test_text(bb, (f & 1) ? -s : s, (f & 2) ? -c : c, ox, oy, fonts[f]());
    }
    test_tris(bb, s, c, ox, oy);
    test_arcs(bb, SR_INT32_TO_FIXED(degrees), ox, oy);
    test_interpolation(bb, s, c, ox, oy, ((degrees / 15) & 1) != 0);
    test_rect_multi_color(bb, ox, oy);
    test_lines(bb, s, c, ox, oy);
    test_3d(bb, s, c, ox, oy);
    test_3d_shading(bb, s, c, ox, oy);
    test_3d_materials(bb, s, c, ox, oy);
    test_image_scaling(bb, ox, oy);
    test_aa_lines(bb, ox, oy);
    test_scissor_overhang(bb, ox, oy);
    test_text_overhang(bb, ox, oy);
    test_large_gradients(bb, ox, oy);
    test_polygons(bb, s, c, ox, oy);
    test_nuklear_strokes(bb, ox, oy);
    test_nuklear_scissor(bb, ox, oy);
    // The teapot on threads, which splits its prepare (see prepare_meshes), at either size.
    test_3d_teapot_prepare(bb, (uint32_t)degrees * 100u, NULL, ((degrees / 15) & 1) != 0, ox, oy, 2, &platform_run_parallel);
    test_3d_teapot_draw(bb, &platform_run_parallel);
    if (banded)
    {
        test_3d_scene_prepare(bb, s, c, ox, oy, 2, &platform_run_parallel);
        test_3d_scene_draw(bb, &platform_run_parallel);
        return;
    }
    // Turned on top of its animation (as the app turns it by dragging): by the frame's angle
    // about the view's vertical.
    const sr_fixed_t turn[9] = { c, 0, s, 0, SR_FIXED_1, 0, -s, 0, c };
    test_3d_teapot(bb, (uint32_t)degrees * 100u, turn, false, ox, oy);
    test_3d_scene(bb, s, c, ox, oy);
    static const uint16_t bands[] = { 1, 3, 8 };
    for (size_t b = 0; b < sizeof(bands) / sizeof(*bands); ++b)
    {
        test_3d_scene_prepare(bb, s, c, ox, oy, bands[b], b == 0 ? NULL : &platform_run_parallel);
        test_3d_scene_draw(bb, b == 0 ? NULL : &platform_run_parallel);
    }
}

int main(void)
{
    sr_allocator_t a = { { .ptr = NULL }, &allocate, &deallocate };
    sr_display_t* display = sr_display_create(536, 240, 0, a, NULL, &send, NULL, a);
    sr_backbuffer_t* bb = display->backbuffer;
    sr_clear(bb, sr_pack_pixel(20, 24, 24));
    sr_scissor(bb, 16, 16, 536 - 32, 240 - 32);

    // The app's test images.
    sr_backbuffer_t* bitmap = sr_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits, a, a);
    sr_backbuffer_t* pixmap = sr_pixmap_create(gear_width + 4, gear_height + 4, NULL, a, a);
    pixmap->transparent = SR_PIXEL_MAGENTA;
    sr_clear(pixmap, pixmap->transparent);
    for (int32_t y = 1; y <= 3; ++y)
    {
        for (int32_t x = 1; x <= 3; ++x)
        {
            sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, (int16_t)x, (int16_t)y, bitmap->width, bitmap->height, bitmap, (x == 2 && y == 2) ? SR_PIXEL_CYAN : SR_PIXEL_BLACK);
        }
    }

    test_fixed();

    // Every scene, at angles all the way round and pans near and far, in the app's scissor.
    static const int32_t pans[][2] = { { 0, 0 }, { 60, 0 }, { -60, 0 }, { 0, 40 }, { 0, -40 }, { 300, 0 }, { -300, 0 }, { 0, 200 }, { 0, -110 }, { -250, -500 }, { 600, 300 } };
    for (int32_t degrees = 0; degrees < 360; degrees += 15)
    {
        for (size_t p = 0; p < sizeof(pans) / sizeof(*pans); ++p)
        {
            scenes(bb, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]));
        }
    }

    // A small scissor, one a pixel high and an empty one.
    static const int16_t scissors[][4] = { { 100, 50, 200, 100 }, { 0, 120, 536, 1 }, { 10, 10, 0, 0 } };
    for (size_t k = 0; k < sizeof(scissors) / sizeof(*scissors); ++k)
    {
        sr_scissor_reset(bb);
        sr_scissor(bb, scissors[k][0], scissors[k][1], scissors[k][2], scissors[k][3]);
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            scenes(bb, bitmap, pixmap, degrees, 0, 0);
        }
    }
    sr_scissor_reset(bb);
    sr_scissor(bb, 16, 16, 536 - 32, 240 - 32);

    // The scenes on banded displays, recorded and drawn a band at a time.
    static const uint16_t band_rows[] = { 32, 7 };
    for (size_t r = 0; r < sizeof(band_rows) / sizeof(*band_rows); ++r)
    {
        sr_display_t* banded = sr_display_create(536, 240, band_rows[r], a, NULL, &send, NULL, a);
        sr_backbuffer_t* rb = banded->backbuffer;
        sr_scissor(rb, 16, 16, 536 - 32, 240 - 32);
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            for (size_t p = 0; p < 3; ++p)
            {
                scenes(rb, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]), true);
                sr_display_present(banded);
            }
        }
        sr_display_destroy(banded);
    }

    // Displays resized between frames (as a desktop window's are), whole-frame and banded:
    // growing, shrinking, and shorter than a band.
    static const uint16_t sizes[][2] = { { 640, 300 }, { 320, 200 }, { 536, 20 }, { 900, 500 }, { 536, 240 } };
    for (size_t r = 0; r < 2; ++r)
    {
        sr_display_t* resized = sr_display_create(536, 240, r == 0 ? 0 : 32, a, NULL, &send, NULL, a);
        for (size_t k = 0; k < sizeof(sizes) / sizeof(*sizes); ++k)
        {
            sr_display_resize(resized, sizes[k][0], sizes[k][1]);
            sr_backbuffer_t* rb = resized->backbuffer;
            sr_scissor(rb, 16, 16, (int16_t)(rb->width - 32), (int16_t)(rb->height - 32));
            for (int32_t degrees = 0; degrees < 360; degrees += 90)
            {
                scenes(rb, bitmap, pixmap, degrees, 0, 0, r != 0);
                sr_display_present(resized);
            }
        }
        sr_display_destroy(resized);
    }

    // The Nuklear demo, with the mouse moved and clicked across the screen.
    test_nuklear_setup(proggy_clean_8pt_7b());
    for (int32_t frame = 0; frame < 400; ++frame)
    {
        const int32_t x = 16 + (frame * 37) % 504;
        const int32_t y = 16 + (frame * 23) % 208;
        nk_input_begin(&nk_ctx);
        nk_input_motion(&nk_ctx, x, y);
        nk_input_button(&nk_ctx, NK_BUTTON_LEFT, x, y, (frame & 1) != 0);
        if (frame % 50 == 0)
        {
            nk_input_scroll(&nk_ctx, nk_vec2(0, -1));
        }
        nk_input_end(&nk_ctx);
        const sr_pixel_t bg = test_nuklear_update();
        sr_clear(bb, bg);
        test_nuklear_render(bb);
    }
    test_nuklear_teardown();

    // The perf suite.
    test_perf(display, bitmap, pixmap);

    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(bitmap);
    sr_display_destroy(display);
    return 0;
}
