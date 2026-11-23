#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "sr_backbuffer.h"
#include "config.h"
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

// 1 to show the Nuklear demo over the scene (tests_nuklear.h). It can also be set from the
// build flags (e.g. -DTEST_NUKLEAR=1).
#ifndef TEST_NUKLEAR
#define TEST_NUKLEAR 0
#endif

// 1 to run the performance suite (tests_perf.c) over and over instead of the scene; the
// results go to platform_log (stdout, or the ESP32's USB serial port). It can also be set
// from the build flags (e.g. PLATFORMIO_BUILD_FLAGS=-DTEST_PERF=1).
#ifndef TEST_PERF
#define TEST_PERF 0
#endif

// The display's rotation in degrees (0, 90, 180 or 270; see sr_display_rotation_t). 270 is
// landscape on the T-Display-S3-AMOLED; 0 or 180 turn it to portrait (240x536), e.g. to give
// the Nuklear demo's windows more height (-DDISPLAY_ROTATION=0). The Waveshare panels can't
// exchange rows and columns, so they stay portrait whatever it is.
#ifndef DISPLAY_ROTATION
#define DISPLAY_ROTATION 270
#endif

#if TEST_NUKLEAR
#include "tests_nuklear.h"
#endif

#if MESH_3D_PROFILE_COUNTERS
// Draws 3D counters (see mesh_3d_profile_counters_t) in the top left corner, inside the
// border, one per line, on a dark box so that they can be read over the scene.
static void render_mesh_3d_counters(sr_backbuffer_t* backbuffer, const sr_font_t* font, const mesh_3d_profile_counters_t* c)
{
    enum { max_lines = 24 };
    char lines[max_lines][32];
    int32_t count = 0;
    #define COUNTER_LINE(label, format, ...) \
        do { if (count < max_lines) { snprintf(lines[count++], sizeof(lines[0]), "%-10s " format, label, __VA_ARGS__); } } while (false)
    char ratio[16];
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->meshes_in_view, (int)c->meshes);
    COUNTER_LINE("meshes", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->front_facing, (int)c->triangles);
    COUNTER_LINE("triangles", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->small_triangles, (int)c->big_triangles);
    COUNTER_LINE("small/big", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->lit_vertices, (int)c->vertices);
    COUNTER_LINE("lit verts", "%9s", ratio);
    COUNTER_LINE("spans", "%9d", (int)c->spans);
    COUNTER_LINE("pixels", "%9d", (int)c->pixels);
    COUNTER_LINE("textured", "%9d", (int)c->textured);
    COUNTER_LINE("no z-test", "%9d", (int)c->untested);
    COUNTER_LINE("untouched", "%9d", (int)c->untouched);
    COUNTER_LINE("z segments", "%9d", (int)c->segments_cleared);

    // Pixels by scanline function, the ones used only; depth modes as a suffix:
    // test off (-t), write off (-w), both (-d).
    static const char* const kinds[3] = { "zrgb", "zrgbuv", "zuv" };
    static const char* const modes[4] = { "", "-t", "-w", "-d" };
    for (int32_t kind = 0; kind < 3; ++kind)
    {
        for (int32_t mode = 0; mode < 4; ++mode)
        {
            const uint32_t pixels = c->scanline_pixels[kind][mode];
            if (pixels != 0)
            {
                char name[16];
                snprintf(name, sizeof(name), "%s%s", kinds[kind], modes[mode]);
                COUNTER_LINE(name, "%9d", (int)pixels);
            }
        }
    }
    #undef COUNTER_LINE

    int32_t width = 0;
    for (int32_t i = 0; i < count; ++i)
    {
        int16_t w, h;
        sr_font_text_size(font, (uint32_t)strlen(lines[i]), lines[i], &w, &h);
        if (w > width) { width = w; }
    }
    const int32_t x = SCREEN_BORDER;
    const int32_t y = SCREEN_BORDER;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, (int16_t)(width + 4), (int16_t)(font->y_advance * count + 2), SR_PIXEL_BLACK);
    for (int32_t i = 0; i < count; ++i)
    {
        int16_t w, h;
        sr_font_text_size(font, (uint32_t)strlen(lines[i]), lines[i], &w, &h);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(lines[i]), lines[i], (int16_t)(x + 2), (int16_t)(y + 1 + font->baseline + font->y_advance * i), w, h, font, SR_PIXEL_WHITE);
    }
}
#endif

const sr_font_t* font = proggy_clean_8pt_7b();
const sr_display_rotation_t display_rotation = (sr_display_rotation_t)DISPLAY_ROTATION;
// The colour around the scissor (SCREEN_BORDER pixels wide).
static const sr_pixel_t border_color = sr_pack_pixel(20, 24, 24);
#if MESH_3D_PROFILE_COUNTERS
// The last frame's counts, drawn in the next frame: a banded display draws a frame's
// triangles when it presents it, after the frame has drawn its counts.
static mesh_3d_profile_counters_t mesh_3d_counters;
#endif
static sr_display_t* display = nullptr;
static sr_backbuffer_t* bitmap = nullptr;
static sr_backbuffer_t* pixmap = nullptr;

static void* allocator_allocate(sr_handle_t data, size_t size)
{
    return malloc(size);
}

static void allocator_free(sr_handle_t data, void* ptr)
{
    return free(ptr);
}

static sr_allocator_t allocator = { .allocate = &allocator_allocate, .free = &allocator_free };

enum button_state_t {
    button_state_none,
    button_state_pressed,
    button_state_released
};

void update_button_state(button_state_t* state, bool pressed)
{
    assert(state);

    switch (*state)
    {
    case button_state_none:
        if (pressed)
        {
            *state = button_state_pressed;
        }
        break;
    case button_state_pressed:
        if (pressed)
        {
            // While button is pressed do nothing
        }
        else
        {
            *state = button_state_released;
        }
        break;
    case button_state_released:
        *state = button_state_none;
        break;
    }
}

enum rotation_state_t {
    rotation_state_none,
    rotation_state_auto_transition,
    rotation_state_auto,
    rotation_state_manual_transition,
    rotation_state_manual,
    rotation_state_none_transition,
};

typedef struct
{
    sr_fixed_t a;
    sr_fixed_t ox;
    sr_fixed_t oy;
    rotation_state_t rotation;
    float fps;
    bool toggle;
} state_t;

void state_interpolate(state_t* interpolated, const state_t* previous, const state_t* current, sr_fixed_t f)
{
    sr_fixed_t f1 = SR_FIXED_1 - f;
    interpolated->a = SR_FIXED_MUL(current->a, f) + SR_FIXED_MUL(previous->a, f1);
    interpolated->ox = SR_FIXED_MUL(current->ox, f) + SR_FIXED_MUL(previous->ox, f1);
    interpolated->oy = SR_FIXED_MUL(current->oy, f) + SR_FIXED_MUL(previous->oy, f1);
    interpolated->rotation = current->rotation;
    interpolated->fps = current->fps;
    interpolated->toggle = current->toggle;
}

void app_setup(void)
{
    platform_init();

    display = platform_display_create(display_rotation, allocator);

    assert(display != NULL);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // The border around the scissor is drawn every frame (see draw_border).
    const int32_t border = SCREEN_BORDER;
    sr_scissor(backbuffer, border, border, backbuffer->width - 2 * border, backbuffer->height - 2 * border);

    bitmap = sr_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits, allocator, allocator);
    assert(bitmap != NULL);

    pixmap = sr_pixmap_create(gear_width + 4, gear_height + 4, NULL, allocator, allocator);
    assert(pixmap != NULL);
    sr_pixel_t transparent = SR_PIXEL_MAGENTA;
    pixmap->transparent = transparent;
    sr_clear(pixmap, transparent);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 1, 1, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 2, 1, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 3, 1, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 1, 2, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 3, 2, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 1, 3, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 2, 3, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 3, 3, bitmap->width, bitmap->height, bitmap, SR_PIXEL_BLACK);
    sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, 2, 2, bitmap->width, bitmap->height, bitmap, SR_PIXEL_CYAN);

#if TEST_NUKLEAR
    test_nuklear_setup(font);
#endif

    test_fixed();
}

void app_teardown(void)
{
#if TEST_NUKLEAR
    test_nuklear_teardown();
#endif

    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(bitmap);
    sr_display_destroy(display);
}

static void update(state_t* state, uint32_t delta_ms)
{
    static button_state_t button1 = button_state_none;
    static button_state_t button2 = button_state_none;
    static button_state_t button3 = button_state_none;
    static button_state_t button4 = button_state_none;
    static button_state_t button5 = button_state_none;

    update_button_state(&button1, platform_button_pressed(0));
    update_button_state(&button2, platform_button_pressed(1));
    update_button_state(&button3, platform_button_pressed(2));
    update_button_state(&button4, platform_button_pressed(3));
    update_button_state(&button5, platform_button_pressed(4));

    switch (state->rotation)
    {
        case rotation_state_none:
            if (button1 == button_state_pressed && button2 == button_state_pressed)
            {
                state->rotation = rotation_state_auto_transition;
            }
            else
            {
                if (button1 == button_state_pressed) state->ox -= SR_FIXED_1;
                if (button2 == button_state_pressed) state->ox += SR_FIXED_1;
                if (button3 == button_state_pressed) state->oy -= SR_FIXED_1;
                if (button4 == button_state_pressed) state->oy += SR_FIXED_1;
            }
            break;
        case rotation_state_auto_transition:
            if (button1 == button_state_none && button2 == button_state_none)
            {
                state->rotation = rotation_state_auto;
            }
            break;
        case rotation_state_auto:
            if (button1 == button_state_pressed && button2 == button_state_pressed)
            {
                state->rotation = rotation_state_manual_transition;
            }
            else
            {
                state->a -= SR_FIXED_1;
                if (button1 == button_state_pressed) state->ox -= SR_FIXED_1;
                if (button2 == button_state_pressed) state->ox += SR_FIXED_1;
                if (button3 == button_state_pressed) state->oy -= SR_FIXED_1;
                if (button4 == button_state_pressed) state->oy += SR_FIXED_1;
            }
            break;
        case rotation_state_manual_transition:
            if (button1 == button_state_none && button2 == button_state_none)
            {
                state->rotation = rotation_state_manual;
            }
            break;
        case rotation_state_manual:
            if (button1 == button_state_pressed && button2 == button_state_pressed)
            {
                state->rotation = rotation_state_none_transition;
            }
            else
            {
                if (button1 == button_state_released) state->a -= SR_FIXED_1;
                if (button2 == button_state_released) state->a += SR_FIXED_1;
            }
            break;
        case rotation_state_none_transition:
            if (button1 == button_state_none && button2 == button_state_none)
            {
                state->rotation = rotation_state_none;
            }
            break;
    }

    if (button5 == button_state_released)
    {
        state->toggle = !state->toggle;
    }
}

// Fills the part of the backbuffer outside its scissor (the border, which the frame doesn't
// draw). It is drawn every frame, as a banded display keeps no pixels from one frame to
// the next.
static void draw_border(sr_backbuffer_t* backbuffer)
{
    const int32_t x0 = backbuffer->scissor_x0;
    const int32_t y0 = backbuffer->scissor_y0;
    const int32_t x1 = backbuffer->scissor_x1;
    const int32_t y1 = backbuffer->scissor_y1;
    const int32_t w = backbuffer->width;
    const int32_t h = backbuffer->height;
    sr_scissor_reset(backbuffer);
    if (x0 > x1 || y0 > y1)
    {
        // An empty scissor: all border.
        sr_clear(backbuffer, border_color);
        sr_scissor(backbuffer, 0, 0, 0, 0);
        return;
    }
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 0, 0, w, y0, border_color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 0, (int16_t)(y1 + 1), w, (int16_t)(h - y1 - 1), border_color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 0, y0, x0, (int16_t)(y1 - y0 + 1), border_color);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x1 + 1), y0, (int16_t)(w - x1 - 1), (int16_t)(y1 - y0 + 1), border_color);
    sr_scissor(backbuffer, x0, y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1));
}

static void render(const state_t* state, uint32_t delta_ms)
{
    sr_fixed_t angle = state->a % SR_FIXED_360;
    if (angle < 0) angle += SR_FIXED_360;

    sr_fixed_t cosa;
    sr_fixed_t sina;
    sr_maths_trig(angle, &sina, &cosa);

    sr_fixed_t ox = state->ox;
    sr_fixed_t oy = state->oy;

    assert(display != NULL);
    sr_backbuffer_t* backbuffer = display->backbuffer;

#if TEST_NUKLEAR
    sr_pixel_t bg = test_nuklear_update();
#else
    static sr_pixel_t bg = sr_pack_pixel(50, 60, 60);
#endif
    SR_UNUSED(bg); // unused when the clear below is commented out

#if MESH_3D_PROFILE_COUNTERS
    mesh_3d_counters = mesh_3d_profile_counters;
    mesh_3d_profile_counters_reset();
#endif

    // Work that draws nothing, done while the last frame may still be being sent to the
    // screen (sr_display_present can return before it has been), then wait for the backbuffer.
    // The 3D scene is prepared a mesh at a time and drawn in bands on all the platform's
    // threads, two bands per thread (of the scissor, or of each band of a banded display):
    // enough to even out the load, while each triangle a band boundary crosses is set up
    // again.
    // test_3d_scene_prepare(backbuffer, sina, cosa, ox, oy, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel); // with test_3d_scene_draw below
    sr_display_wait(display);

    draw_border(backbuffer);

    // The background the 2D tests draw over (Nuklear's background colour with TEST_NUKLEAR).
    // test_3d_scene_draw draws every pixel itself, so comment this out when it runs on its own.
    sr_clear(backbuffer, bg);
    test_shapes(backbuffer, sina, cosa, ox, oy);
    test_bitmap(backbuffer, sina, cosa, ox, oy, bitmap);
    test_pixmap(backbuffer, sina, cosa, ox, oy, pixmap);
    test_text(backbuffer, sina, cosa, ox, oy, font);
    test_text(backbuffer, -sina, cosa, ox, oy, free_mono_9pt_7b());
    test_text(backbuffer, sina, -cosa, ox, oy, minogram_6x10());
    test_tris(backbuffer, sina, cosa, ox, oy);
    test_arcs(backbuffer, angle, ox, oy);
    test_interpolation(backbuffer, sina, cosa, ox, oy, state->toggle);
    test_rect_multi_color(backbuffer, ox, oy);
    test_lines(backbuffer, sina, cosa, ox, oy);
    test_3d(backbuffer, sina, cosa, ox, oy);
    // test_image_scaling(backbuffer, ox, oy);
    // test_aa_lines(backbuffer, ox, oy);
    // test_scissor_overhang(backbuffer, ox, oy);
    // test_text_overhang(backbuffer, ox, oy);
    // test_large_gradients(backbuffer, ox, oy);
    // test_polygons(backbuffer, sina, cosa, ox, oy);
    // test_nuklear_strokes(backbuffer, ox, oy);
    // test_nuklear_scissor(backbuffer, ox, oy);
    // test_3d_scene_draw(backbuffer, &platform_run_parallel); // with test_3d_scene_prepare above
    // test_3d_teapot(backbuffer, platform_millis(), false, ox, oy); // at 480x320 (true: 240x160)

#if TEST_NUKLEAR
    test_nuklear_render(backbuffer);
#endif

#if MESH_3D_PROFILE_COUNTERS
    render_mesh_3d_counters(backbuffer, font, &mesh_3d_counters);
#endif

    {
        char buffer[7];
        snprintf(buffer, sizeof(buffer), "%c %4d", state->rotation == rotation_state_auto ? 'A' : state->rotation == rotation_state_manual ? 'M' : ' ', (int)(state->fps + 0.5f));
        int16_t w, h;
        sr_font_text_size(font, 6, buffer, &w, &h);
        // In the top right corner, inside the border, on a black box so that it can be read
        // over the scene (as the 3D counters are).
        const int32_t x = backbuffer->width - SCREEN_BORDER - w - 4;
        const int32_t y = SCREEN_BORDER;
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, (int16_t)(w + 4), (int16_t)(h + 2), SR_PIXEL_BLACK);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, 6, buffer, (int16_t)(x + 2), (int16_t)(y + 1 + font->baseline), w, h, font, SR_PIXEL_YELLOW);
    }

    sr_display_present(display);
}

void app_loop(void)
{
    if (TEST_PERF)
    {
        // The perf suite only draws inside the scissor, so fill the border as render() does:
        // nothing else does since app_setup stopped clearing the backbuffer.
        draw_border(display->backbuffer);
        test_perf(display, bitmap, pixmap);
        return;
    }

    const uint32_t UPDATE_TIME_MILLIS = 33;

    static uint32_t previous_ms = platform_millis();
    static uint32_t accumulate_ms = UPDATE_TIME_MILLIS;

    static state_t current_state = { 0 };
    static state_t previous_state = current_state;

    uint32_t current_ms = platform_millis();
    uint32_t frame_ms = current_ms - previous_ms;
    previous_ms = current_ms;

    if (frame_ms > 0)
    {
        float fps = 1000.0f / frame_ms;
        current_state.fps = current_state.fps * 0.9f + fps * 0.1f;
    }

    accumulate_ms += frame_ms;
    while (accumulate_ms >= UPDATE_TIME_MILLIS)
    {
        previous_state = current_state;
        // printf("update(%d): acc=%d dt=%d\n", platform_millis(), accumulate_ms, UPDATE_TIME_MILLIS);
        update(&current_state, UPDATE_TIME_MILLIS);
        accumulate_ms -= UPDATE_TIME_MILLIS;

        // Keep the angle within a turn of zero, or it runs out of fixed-point range after a
        // few hours of auto-rotation. Both states move by the same whole turn, so the
        // interpolation between them (and the angle drawn) carries on unchanged.
        if (current_state.a <= -SR_FIXED_360)
        {
            current_state.a += SR_FIXED_360;
            previous_state.a += SR_FIXED_360;
        }
        else if (current_state.a >= SR_FIXED_360)
        {
            current_state.a -= SR_FIXED_360;
            previous_state.a -= SR_FIXED_360;
        }
    }

    sr_fixed_t f = SR_FIXED_DIV(accumulate_ms, UPDATE_TIME_MILLIS);
    state_t state;
    state_interpolate(&state, &previous_state, &current_state, f);
    // printf("render(%d): ft=%d fps=%0.1f f=%.4f a=%.4f\n", platform_millis(), frame_ms, state.fps, SR_FIXED_TO_FLOAT(f), SR_FIXED_TO_FLOAT(state.a));
    render(&state, frame_ms);
}

struct nk_context* app_nuklear_context(void)
{
#if TEST_NUKLEAR
    return &nk_ctx;
#else
    return NULL;
#endif
}
