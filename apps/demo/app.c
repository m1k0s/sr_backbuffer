#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "platform.h"
#include "sr_backbuffer.h"
#include "noto_sans_mono_regular_8pt_7b.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "noto_serif_regular_7pt_7b.h"
#include "font8x8_basic.h"
#include "minogram_6x10.h"
#include "noto_sans_regular_8pt_7b.h"
#include "noto_sans_regular_13pt_7b.h"
#include "noto_serif_regular_12pt_7b.h"
#include "proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "sr_3d.h"

// 1 to show the Nuklear demo alone, over its background colour, and to neither draw nor
// present a frame that would show what the screen shows already: the same UI
// (nk_backbuffer_changed), overlay and touches, at the same size. SHOW_FPS is then 0 unless
// set: skipped frames count, so the rate changes almost every frame (REPORT_FPS measures it).
// It can also be set from the build flags (e.g. -DTEST_NUKLEAR_ALONE=1).
#ifndef TEST_NUKLEAR_ALONE
#define TEST_NUKLEAR_ALONE 0
#endif

// 1 to show the Nuklear demo (tests_nuklear.h): over the scene, or alone with
// TEST_NUKLEAR_ALONE, which sets it. It can also be set from the build flags (e.g.
// -DTEST_NUKLEAR=1).
#ifndef TEST_NUKLEAR
#define TEST_NUKLEAR TEST_NUKLEAR_ALONE
#endif
#if TEST_NUKLEAR_ALONE && !TEST_NUKLEAR
#error "TEST_NUKLEAR_ALONE shows the Nuklear demo: leave TEST_NUKLEAR unset or 1"
#endif

// 1 to turn the display by 90 degrees (platform_set_rotation) at each press of the first button
// (the left arrow on a desktop), which then does nothing else, to try every rotation. It can
// also be set from the build flags (e.g. -DTEST_ROTATION_BUTTON=1).
#ifndef TEST_ROTATION_BUTTON
#define TEST_ROTATION_BUTTON 0
#endif

// 1 to run the performance suite (tests_perf.c) over and over instead of the scene; the
// results go to platform_log (stdout, or the ESP32's USB serial port). It can also be set
// from the build flags (e.g. PLATFORMIO_BUILD_FLAGS=-DTEST_PERF=1).
#ifndef TEST_PERF
#define TEST_PERF 0
#endif

// 1 to draw test_3d_scene (tests_3d_scene.c), the full-screen 3D scene, instead of the 2D
// tests and test_3d. A click or tap on a crate selects it, and dragging the character moves
// it along the floor (picking, sr_3d_pick_mesh). Space, or a long press off the character (a
// board's touch screen), starts and stops ray-tracing it by picking, drawn over it a part a
// frame: TEST_3D_SCENE_TRACE_US microseconds of rays a frame. 2 draws test_3d_scene_staged
// instead: the scene from a fixed camera overgrown with plants, staged once, the character
// alone drawn each frame. It can also be set from the build flags (e.g. -DTEST_3D_SCENE=1).
#ifndef TEST_3D_SCENE
#define TEST_3D_SCENE 0
#endif
#ifndef TEST_3D_SCENE_TRACE_US
#define TEST_3D_SCENE_TRACE_US 8000
#endif

// 1 to draw test_3d_teapot (tests_3d_teapot.c), the Utah teapot, still, turned by dragging
// (sideways about the vertical, up and down about the horizontal), instead of the 2D tests and
// test_3d. It can also be set from the build flags (e.g. -DTEST_3D_TEAPOT=1).
#ifndef TEST_3D_TEAPOT
#define TEST_3D_TEAPOT 0
#endif

// 1 to draw test_3d_shading (tests_3d_shading.c), matte, glossy and flat Utah teapots,
// turning with the angle (the buttons, or dragging), instead of the 2D tests and test_3d. It
// can also be set from the build flags (e.g. -DTEST_3D_SHADING=1).
#ifndef TEST_3D_SHADING
#define TEST_3D_SHADING 0
#endif

// 1 to draw test_motion (tests_motion.c), a ball that rolls as the board or phone tilts, with
// what its motion sensors read (platform_motion), instead of the 2D tests and test_3d. The
// first button (space on a desktop) takes the tilt now as level and starts the ball and the
// needle again; the arrow keys tilt it where there are no sensors (a desktop). Every second it
// logs the readings as "motion: acceleration X Y Z mg, rotation rate X Y Z mdps, N samples
// since the last line" (tools/board.py ENV --flags "-DTEST_MOTION=1" --grep '^motion:'). It
// can also be set from the build flags (e.g. -DTEST_MOTION=1).
#ifndef TEST_MOTION
#define TEST_MOTION 0
#endif

// The display's rotation in degrees (0, 90, 180 or 270; see sr_display_rotation_t). 270 is
// landscape on the T-Display-S3-AMOLED; 0 or 180 turn it to portrait (240x536), e.g. to give
// the Nuklear demo's windows more height (-DDISPLAY_ROTATION=0). On the Waveshare boards 270
// is landscape (448x368) too, slower than portrait (panel_sh8601.cpp).
#ifndef DISPLAY_ROTATION
#define DISPLAY_ROTATION 270
#endif

// The display the test app asks for (see app_config_t); each can also be set from the build
// flags. A board's display is its panel, so only the rotation and the border apply there.
// The backbuffer's size on a desktop, before the rotation (e.g. -DDISPLAY_WIDTH=240
// -DDISPLAY_HEIGHT=536 for the T-Display-S3-AMOLED's).
#ifndef DISPLAY_WIDTH
#define DISPLAY_WIDTH 720
#endif
#ifndef DISPLAY_HEIGHT
#define DISPLAY_HEIGHT (DISPLAY_WIDTH * 16 / 9)
#endif
// How many pixels wide the border around the scissor is at least (draw_border): wider where
// the screen's safe area is (platform_screen: the boards' rounded corners).
#ifndef DISPLAY_BORDER
#define DISPLAY_BORDER 4
#endif
// How many screen pixels across each backbuffer pixel takes on a desktop, at the start: 2 is
// one per point on a Retina screen, and 0 the display's scale. Command-0 to 4 on macOS and
// Ctrl-0 to 4 elsewhere change it, down to the largest that fits the screen.
#ifndef DISPLAY_PIXEL_SIZE
#define DISPLAY_PIXEL_SIZE 2
#endif
// What resizing a desktop's window does: 0 (APP_RESIZE_FIXED) keeps the backbuffer's size,
// 1 (APP_RESIZE_FOLLOW) gives it the window's.
#ifndef DISPLAY_RESIZE
#define DISPLAY_RESIZE 0
#endif
// 1: draw a frame per refresh of the screen (120 fps on a ProMotion display); 0: draw frames
// as fast as they can be drawn, to see the true frame rate.
#ifndef DISPLAY_VSYNC
#define DISPLAY_VSYNC 1
#endif
// 0: a backbuffer that holds the whole frame; otherwise a banded display, drawn and sent in
// bands of this many rows, as on a board whose frame doesn't fit in internal RAM, so that
// record and replay run off the board (desktop: a board's driver picks its own,
// LCD_BAND_ROWS).
#ifndef DISPLAY_BAND_ROWS
#define DISPLAY_BAND_ROWS 0
#endif
// 1: show the frame rate in the top right corner, after A while it auto-rotates and M while it
// is turned by hand.
#ifndef SHOW_FPS
#define SHOW_FPS !TEST_NUKLEAR_ALONE
#endif
// 1: show the app's resident memory and the most it has been in the top right corner, under
// the frame rate, as "resident/peak" in KiB (K) or, from 10 MiB, in MiB (M).
#ifndef SHOW_MEMORY
#define SHOW_MEMORY 1
#endif

#if TEST_NUKLEAR
#include "tests_nuklear.h"

// Nuklear takes a click when it sees a button down at the end of a frame's input, so a
// button that goes down and up between two frames (as a trackpad's tap does, a few
// milliseconds apart) would never click. Its going up waits for the next frame's input.
static struct
{
    bool pressed;                           // went down since nk_input_begin
    bool release;                           // goes up after the next nk_input_begin
    int32_t x, y;                           // where it went up
} input_buttons[NK_BUTTON_MAX];

static void input_button(enum nk_buttons button, int32_t x, int32_t y, bool down)
{
    if (down)
    {
        input_buttons[button].pressed = true;
        input_buttons[button].release = false;
    }
    else if (input_buttons[button].pressed)
    {
        input_buttons[button].release = true;
        input_buttons[button].x = x;
        input_buttons[button].y = y;
        return;
    }
    nk_input_button(&nk_ctx, button, (int)x, (int)y, down);
}

// Nuklear's copy, cut and paste, on the platform's clipboard.
static void clipboard_copy(nk_handle handle, const char* text, int length)
{
    SR_UNUSED(handle);
    platform_clipboard_set(text, (uint32_t)length);
}

static void clipboard_paste(nk_handle handle, struct nk_text_edit* edit)
{
    SR_UNUSED(handle);
    uint32_t length;
    const char* text = platform_clipboard_get(&length);
    if (text != NULL)
    {
        nk_textedit_paste(edit, text, (int)length);
    }
}

// Starts taking a frame's input, with the buttons that went up too soon after going down.
static void input_begin(void)
{
    nk_input_begin(&nk_ctx);
    for (int32_t b = 0; b < NK_BUTTON_MAX; ++b)
    {
        input_buttons[b].pressed = false;
        if (input_buttons[b].release)
        {
            input_buttons[b].release = false;
            nk_input_button(&nk_ctx, (enum nk_buttons)b, (int)input_buttons[b].x, (int)input_buttons[b].y, false);
        }
    }
}
#endif

#if SR_3D_PROFILE_COUNTERS
// Draws 3D counters (see sr_3d_profile_counters_t) in the top left corner, inside the
// border, one per line, on a dark box so that they can be read over the scene.
static void render_counters_3d(sr_backbuffer_t* backbuffer, const sr_font_t* font, const sr_3d_profile_counters_t* c)
{
    enum { max_lines = 24 };
    char lines[max_lines][32];
    int32_t count = 0;
    #define COUNTER_LINE(label, format, ...) \
        do { if (count < max_lines) { snprintf(lines[count++], sizeof(lines[0]), "%-10s " format, label, __VA_ARGS__); } } while (false)
    char ratio[16];
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->meshes_in_view, (int)c->meshes);
    COUNTER_LINE("meshes", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->facing, (int)c->triangles);
    COUNTER_LINE("triangles", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->small_triangles, (int)c->big_triangles);
    COUNTER_LINE("small/big", "%9s", ratio);
    snprintf(ratio, sizeof(ratio), "%d/%d", (int)c->lit_vertices, (int)c->vertices);
    COUNTER_LINE("lit verts", "%9s", ratio);
    COUNTER_LINE("spec verts", "%9d", (int)c->specular_vertices);
    COUNTER_LINE("flat tris", "%9d", (int)c->flat_triangles);
    COUNTER_LINE("spans", "%9d", (int)c->spans);
    COUNTER_LINE("pixels", "%9d", (int)c->pixels);
    COUNTER_LINE("textured", "%9d", (int)c->textured);
    COUNTER_LINE("no z-test", "%9d", (int)c->untested);
    COUNTER_LINE("untouched", "%9d", (int)c->untouched);
    COUNTER_LINE("z segments", "%9d", (int)c->segments_cleared);

    // Pixels by scanline function, the ones used only; depth modes as a suffix:
    // test off (-t), write off (-w), both (-d).
    static const char* const kinds[] = { "zrgb", "zrgbuv", "zuv", "zrgb_flat", "zrgbuv_flat", "zrgbsuv", "zrgbsuv_flat", "z" };
    // C11, an extension in C99 that every compiler here accepts (only -pedantic warns).
    _Static_assert(sizeof(kinds) / sizeof(kinds[0]) == SR_3D_SCANLINE_KINDS, "a name for every scanline kind");
    static const char* const modes[4] = { "", "-t", "-w", "-d" };
    for (int32_t kind = 0; kind < SR_3D_SCANLINE_KINDS; ++kind)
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
    // In the scissor's top left corner (see set_frame_scissor).
    const int32_t x = backbuffer->scissor_x0;
    const int32_t y = backbuffer->scissor_y0;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, (int16_t)(width + 4), (int16_t)(font->y_advance * count + 2), SR_PIXEL_BLACK);
    for (int32_t i = 0; i < count; ++i)
    {
        int16_t w, h;
        sr_font_text_size(font, (uint32_t)strlen(lines[i]), lines[i], &w, &h);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(lines[i]), lines[i], (int16_t)(x + 2), (int16_t)(y + 1 + font->baseline + font->y_advance * i), w, h, font, SR_PIXEL_WHITE);
    }
}
#endif

// The font of the overlay, the counters and the Nuklear demo.
static const sr_font_t* const font = &proggy_clean_8pt_7b;

// A line of the overlay in the top right corner (SHOW_FPS, SHOW_MEMORY), formatted and measured
// only when what it shows changes, not every frame.
typedef struct
{
    char text[24];
    uint32_t length;
    int16_t w;
    int16_t h;
} overlay_line_t;

// Returns whether the line's text changed.
static bool overlay_line_format(overlay_line_t* line, const char* format, ...)
{
    char text[sizeof(line->text)];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (strcmp(text, line->text) == 0) { return false; }
    memcpy(line->text, text, sizeof(text));
    line->length = length < 0 ? 0 : (uint32_t)length < sizeof(line->text) ? (uint32_t)length : (uint32_t)sizeof(line->text) - 1;
    sr_font_text_size(font, line->length, line->text, &line->w, &line->h);
    return true;
}
const sr_display_rotation_t display_rotation = (sr_display_rotation_t)DISPLAY_ROTATION;
// The colour around the scissor (see set_frame_scissor).
static const sr_pixel_t border_color = sr_pack_pixel(20, 24, 24);
#if SR_3D_PROFILE_COUNTERS
// The last frame's counts, drawn in the next frame: a banded display draws a frame's
// triangles when it presents it, after the frame has drawn its counts.
static sr_3d_profile_counters_t counters_3d;
#endif
static sr_display_t* display = NULL;
static sr_backbuffer_t* bitmap = NULL;
static sr_backbuffer_t* pixmap = NULL;

typedef enum
{
    button_state_none,
    button_state_pressed,
    button_state_released
} button_state_t;

static void update_button_state(button_state_t* state, bool pressed)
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

typedef enum
{
    rotation_state_none,
    rotation_state_auto_transition,
    rotation_state_auto,
    rotation_state_manual_transition,
    rotation_state_manual,
    rotation_state_none_transition,
} rotation_state_t;

typedef struct
{
    sr_fixed_t a;
    sr_3d_quaternion_t turn;                // turned by dragging (test_3d_teapot)
    sr_fixed_t ox;
    sr_fixed_t oy;
    rotation_state_t rotation;
    float fps;
    uint32_t memory_ms;                     // when resident was read (SHOW_MEMORY)
    uint64_t resident;                      // the app's resident memory, 0 if the platform can't tell
    uint64_t resident_peak;                 // the most resident has been
    bool toggle;
} state_t;

static void state_interpolate(state_t* interpolated, const state_t* previous, const state_t* current, sr_fixed_t f)
{
    sr_fixed_t f1 = SR_FIXED_1 - f;
    interpolated->a = SR_FIXED_MUL(current->a, f) + SR_FIXED_MUL(previous->a, f1);
    sr_3d_quaternion_interpolate(&interpolated->turn, &previous->turn, &current->turn, f);
    interpolated->ox = SR_FIXED_MUL(current->ox, f) + SR_FIXED_MUL(previous->ox, f1);
    interpolated->oy = SR_FIXED_MUL(current->oy, f) + SR_FIXED_MUL(previous->oy, f1);
    interpolated->rotation = current->rotation;
    interpolated->fps = current->fps;
    interpolated->memory_ms = current->memory_ms;
    interpolated->resident = current->resident;
    interpolated->resident_peak = current->resident_peak;
    interpolated->toggle = current->toggle;
}

// The scissor every frame is drawn in, the border (see draw_border) around it: DISPLAY_BORDER
// pixels in from each edge of the backbuffer, or the screen's safe area where that is wider
// (the boards' rounded corners). Set each frame, as both can change between frames (a desktop
// window's size; see sr_display_resize, which resets the scissor).
static void set_frame_scissor(sr_backbuffer_t* backbuffer)
{
    platform_screen_t screen;
    platform_screen(&screen);
    const int32_t left = screen.inset_left > DISPLAY_BORDER ? screen.inset_left : DISPLAY_BORDER;
    const int32_t top = screen.inset_top > DISPLAY_BORDER ? screen.inset_top : DISPLAY_BORDER;
    const int32_t right = screen.inset_right > DISPLAY_BORDER ? screen.inset_right : DISPLAY_BORDER;
    const int32_t bottom = screen.inset_bottom > DISPLAY_BORDER ? screen.inset_bottom : DISPLAY_BORDER;
    sr_scissor(backbuffer, left, top, backbuffer->width - left - right, backbuffer->height - top - bottom);
}

void app_configure(app_config_t* config)
{
    config->title = "Backbuffer";
    config->width = DISPLAY_WIDTH;
    config->height = DISPLAY_HEIGHT;
    config->rotation = display_rotation;
    config->rotatable = TEST_ROTATION_BUTTON != 0;
    config->band_rows = DISPLAY_BAND_ROWS;
    config->pixel_size = DISPLAY_PIXEL_SIZE;
    config->resize = DISPLAY_RESIZE ? APP_RESIZE_FOLLOW : APP_RESIZE_FIXED;
    config->vsync = DISPLAY_VSYNC != 0;
    config->motion_rate = TEST_MOTION ? 100 : 0;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    assert(display != NULL);

    // The perf suite runs with no input, and a board would turn its panel off mid-run.
    if (TEST_PERF) { platform_keep_screen_on(true); }
    sr_backbuffer_t* backbuffer = display->backbuffer;

    set_frame_scissor(backbuffer);

    // The platform's allocator, which knows where its memory is best spent.
    const sr_allocator_t allocator = display->allocator;
    bitmap = sr_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits, allocator, allocator);
    assert(bitmap != NULL);

    pixmap = sr_pixmap_create(gear_width + 4, gear_height + 4, NULL, allocator, allocator);
    assert(pixmap != NULL);
    pixmap->type = (sr_backbuffer_type_t)(pixmap->type | sr_backbuffer_type_keyed);
    sr_clear(pixmap, pixmap->key);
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
    nk_ctx.clip.copy = &clipboard_copy;
    nk_ctx.clip.paste = &clipboard_paste;
    input_begin();                          // for the input before the first frame
#endif

    test_fixed();
}

void app_cleanup(void)
{
#if TEST_NUKLEAR
    test_nuklear_teardown();
#endif

    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(bitmap);
    display = NULL;
}

// Which keys are down (app_event).
static bool keys[APP_KEY_COUNT];
// The fingers on the screen (app_event), each drawn as a ring (render).
typedef struct
{
    bool down;
    int32_t x, y;
} touch_t;
static touch_t touches[APP_TOUCH_COUNT];
// A drag (the left mouse button, or finger 0) turns the angle the buttons turn, once round
// for the backbuffer's width, and the turn (test_3d_teapot) about the view's vertical and
// horizontal axes, once round for its width and height: where it is,
// how far it has gone across and down since the last update, and how fast (pixels an
// update), which carries the turn on, slowing, once it's let go.
static bool drag_down = false;
static int32_t drag_x = 0;
static int32_t drag_y = 0;
static int32_t drag_dx = 0;
static int32_t drag_dy = 0;
static sr_fixed_t drag_velocity_x = 0;
static sr_fixed_t drag_velocity_y = 0;
// A long press: a drag held within LONG_PRESS_REACH pixels of where it went down for
// LONG_PRESS_MS toggles as space does, once, for a board with a touch screen and no keyboard.
#define LONG_PRESS_MS 600
#define LONG_PRESS_REACH 8
static bool long_press_down = false;
static uint32_t long_press_ms = 0;
static int32_t long_press_x = 0;
static int32_t long_press_y = 0;
// Scrolling (a trackpad's two fingers, or a mouse wheel) pans as the arrow keys do, the
// content following the fingers, SCROLL_PIXELS_PER_LINE pixels a line: what it has scrolled
// since the last update, in pixels.
#define SCROLL_PIXELS_PER_LINE 7
static sr_fixed_t scroll_pan_x = 0;
static sr_fixed_t scroll_pan_y = 0;
// app_frame restarts its clock: at the first frame, and after the app was hidden.
static bool frame_restart = true;

static void update(state_t* state, uint32_t delta_ms)
{
    // It moves its ball itself, every frame (motion_update).
    if (TEST_MOTION)
    {
        scroll_pan_x = 0;
        scroll_pan_y = 0;
        return;
    }

    static button_state_t button1 = button_state_none;
    static button_state_t button2 = button_state_none;
    static button_state_t button3 = button_state_none;
    static button_state_t button4 = button_state_none;
    static button_state_t button5 = button_state_none;

    // A board's buttons, or the arrow keys and space: buttons 1 and 2 move left and right (and
    // together cycle the rotation mode), 3 and 4 move up and down, 5 toggles.
    update_button_state(&button1, keys[APP_KEY_LEFT] || keys[APP_KEY_BUTTON_1]);
    update_button_state(&button2, keys[APP_KEY_RIGHT] || keys[APP_KEY_BUTTON_1 + 1]);
    update_button_state(&button3, keys[APP_KEY_UP] || keys[APP_KEY_BUTTON_1 + 2]);
    update_button_state(&button4, keys[APP_KEY_DOWN] || keys[APP_KEY_BUTTON_1 + 3]);
    update_button_state(&button5, keys[APP_KEY_SPACE]);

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
    state->ox += scroll_pan_x;
    state->oy += scroll_pan_y;
    scroll_pan_x = 0;
    scroll_pan_y = 0;
#if TEST_3D_SCENE
    // Held, a button or a scroll would take the pan on past where the scene stops panning.
    test_3d_scene_limit_offset(display->backbuffer->height, &state->ox, &state->oy);
#endif

    if (button5 == button_state_released)
    {
        state->toggle = !state->toggle;
    }
    if (long_press_down && platform_millis() - long_press_ms >= LONG_PRESS_MS)
    {
        long_press_down = false;
        state->toggle = !state->toggle;
    }

    // While dragging, the drag (and its speed, smoothed, as an update can see none of it);
    // once let go, the speed it had, slowing by a twelfth an update until it stops.
    sr_fixed_t step_x;
    sr_fixed_t step_y;
    if (drag_down)
    {
        step_x = SR_INT32_TO_FIXED(drag_dx);
        step_y = SR_INT32_TO_FIXED(drag_dy);
        drag_velocity_x = (drag_velocity_x + step_x) / 2;
        drag_velocity_y = (drag_velocity_y + step_y) / 2;
    }
    else
    {
        step_x = drag_velocity_x;
        step_y = drag_velocity_y;
        drag_velocity_x = drag_velocity_x * 11 / 12;
        drag_velocity_y = drag_velocity_y * 11 / 12;
        if ((drag_velocity_x < 0 ? -drag_velocity_x : drag_velocity_x) + (drag_velocity_y < 0 ? -drag_velocity_y : drag_velocity_y) < SR_FIXED_1 / 20)
        {
            drag_velocity_x = 0;
            drag_velocity_y = 0;
        }
    }
    drag_dx = 0;
    drag_dy = 0;
    if (step_x != 0 || step_y != 0)
    {
        // Degrees: once round for the backbuffer's width (across) and height (down).
        const sr_fixed_t across = (sr_fixed_t)((int64_t)step_x * 360 / display->backbuffer->width);
        const sr_fixed_t down = (sr_fixed_t)((int64_t)step_y * 360 / display->backbuffer->height);
        state->a += across;
        // About the view's y axis, then its x axis, after what it has turned.
        sr_3d_quaternion_t step;
        sr_3d_quaternion_rotation(&step, across, 0, SR_FIXED_1, 0);
        sr_3d_quaternion_multiply(&state->turn, &step, &state->turn);
        sr_3d_quaternion_rotation(&step, down, SR_FIXED_1, 0, 0);
        sr_3d_quaternion_multiply(&state->turn, &step, &state->turn);
    }
}

#if TEST_MOTION
// What test_motion shows, and the ball's velocity, in box half-widths a second across and
// half-heights down (motion_update).
static test_motion_t motion;
static sr_fixed_t motion_velocity_x = 0;
static sr_fixed_t motion_velocity_y = 0;
// The micros of the readings the spin was last added up to, or 0 before the first.
static uint64_t motion_micros = 0;
// The acceleration across and down taken as level (the first button), which motion_update
// takes out of the readings, and whether that button was down at the last update.
static sr_fixed_t motion_level_x = 0;
static sr_fixed_t motion_level_y = 0;
static bool motion_reset_down = false;

// The ball and the readings, a frame of frame_ms on: the ball rolls down the tilt, 1 g
// speeding it by 3 half-widths a second each second, and bounces off the walls. Like a marble,
// a still ball stays still on a tilt under MOTION_STATIC_TILT (static friction): without that,
// the few mg a sensor reads off level would keep it creeping across the box.
#define MOTION_STATIC_TILT      (SR_FIXED_1 / 50)
// How slow, in half-widths a second, a ball counts as still.
#define MOTION_STILL_SPEED      (SR_FIXED_1 / 20)
static void motion_update(uint32_t frame_ms)
{
    if (frame_ms > 100) { frame_ms = 100; }
    const bool reset_down = keys[APP_KEY_BUTTON_1] || keys[APP_KEY_SPACE];
    const bool reset = reset_down && !motion_reset_down;
    motion_reset_down = reset_down;
    platform_motion_t readings;
    if (platform_motion(&readings))
    {
        motion.acceleration[0] = readings.acceleration.x;
        motion.acceleration[1] = readings.acceleration.y;
        motion.acceleration[2] = readings.acceleration.z;
        motion.rotation_rate[0] = readings.rotation_rate.x;
        motion.rotation_rate[1] = readings.rotation_rate.y;
        motion.rotation_rate[2] = readings.rotation_rate.z;
        // The mean rate times the time since the last readings is the angle turned between.
        if (readings.sample_count > 0)
        {
            if (motion_micros != 0)
            {
                const int64_t turned = (int64_t)readings.rotation_rate.z * (int64_t)(readings.micros - motion_micros) / 1000000;
                motion.spin = (sr_fixed_t)((motion.spin + turned) % SR_FIXED_360);
                if (motion.spin < 0) { motion.spin += SR_FIXED_360; }
            }
            motion_micros = readings.micros;
        }
        static uint32_t logged_ms = 0;
        static uint32_t logged_samples = 0;
        logged_samples += readings.sample_count;
        const uint32_t now_ms = platform_millis();
        if (now_ms - logged_ms >= 1000)
        {
            logged_ms = now_ms;
            char line[160];
            snprintf(line, sizeof(line), "motion: acceleration %d %d %d mg, rotation rate %d %d %d mdps, %u samples since the last line\n",
                (int)((int64_t)readings.acceleration.x * 1000 / SR_FIXED_1), (int)((int64_t)readings.acceleration.y * 1000 / SR_FIXED_1), (int)((int64_t)readings.acceleration.z * 1000 / SR_FIXED_1),
                (int)((int64_t)readings.rotation_rate.x * 1000 / SR_FIXED_1), (int)((int64_t)readings.rotation_rate.y * 1000 / SR_FIXED_1), (int)((int64_t)readings.rotation_rate.z * 1000 / SR_FIXED_1),
                (unsigned)logged_samples);
            platform_log(line);
            logged_samples = 0;
        }
    }
    else
    {
        // No sensors: the arrow keys tilt it by half a g.
        const sr_fixed_t half = SR_FIXED_1 / 2;
        motion.acceleration[0] = (keys[APP_KEY_RIGHT] ? half : 0) - (keys[APP_KEY_LEFT] ? half : 0);
        motion.acceleration[1] = (keys[APP_KEY_DOWN] ? half : 0) - (keys[APP_KEY_UP] ? half : 0);
        motion.acceleration[2] = SR_FIXED_1;
    }

    // The tilt now becomes level, the needle points right again and the ball starts from the
    // centre, still.
    if (reset)
    {
        motion_level_x = motion.acceleration[0];
        motion_level_y = motion.acceleration[1];
        motion.spin = 0;
        motion.ball_x = 0;
        motion.ball_y = 0;
        motion_velocity_x = 0;
        motion_velocity_y = 0;
    }
    motion.acceleration[0] -= motion_level_x;
    motion.acceleration[1] -= motion_level_y;

    const sr_fixed_t tilt = (motion.acceleration[0] < 0 ? -motion.acceleration[0] : motion.acceleration[0]) + (motion.acceleration[1] < 0 ? -motion.acceleration[1] : motion.acceleration[1]);
    const sr_fixed_t speed = (motion_velocity_x < 0 ? -motion_velocity_x : motion_velocity_x) + (motion_velocity_y < 0 ? -motion_velocity_y : motion_velocity_y);
    if (tilt < MOTION_STATIC_TILT && speed < MOTION_STILL_SPEED)
    {
        motion_velocity_x = 0;
        motion_velocity_y = 0;
        return;
    }
    sr_fixed_t* position[2] = { &motion.ball_x, &motion.ball_y };
    sr_fixed_t* velocity[2] = { &motion_velocity_x, &motion_velocity_y };
    for (uint32_t axis = 0; axis < 2; ++axis)
    {
        sr_fixed_t v = *velocity[axis] + motion.acceleration[axis] * 3 * (sr_fixed_t)frame_ms / 1000;
        v -= v * (sr_fixed_t)frame_ms / 2000;   // rolling friction
        sr_fixed_t p = *position[axis] + v * (sr_fixed_t)frame_ms / 1000;
        if (p > SR_FIXED_1 || p < -SR_FIXED_1)
        {
            p = p > 0 ? SR_FIXED_1 : -SR_FIXED_1;
            v = -v * 3 / 5;
        }
        *position[axis] = p;
        *velocity[axis] = v;
    }
}
#endif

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

// The lines SHOW_FPS and SHOW_MEMORY show, each formatted again when what it shows changes:
// puts them in lines and returns how many. Sets changed if they show anything other than the
// last time.
static uint32_t overlay_update(const state_t* state, const overlay_line_t** lines, bool* changed)
{
    static overlay_line_t fps_line;
    static int32_t fps_shown = -1;
    static char rotation_shown = 0;
    static overlay_line_t memory_line;
    static uint32_t memory_shown_ms = UINT32_MAX;
    static uint32_t line_count_shown = 0;
    uint32_t line_count = 0;
    if (SHOW_FPS)
    {
        const int32_t fps = (int32_t)(state->fps + 0.5f);
        const char rotation = state->rotation == rotation_state_auto ? 'A' : state->rotation == rotation_state_manual ? 'M' : ' ';
        if (fps != fps_shown || rotation != rotation_shown)
        {
            if (overlay_line_format(&fps_line, "%c %4d", rotation, (int)fps)) { *changed = true; }
            fps_shown = fps;
            rotation_shown = rotation;
        }
        lines[line_count++] = &fps_line;
    }
    if (SHOW_MEMORY && state->resident > 0)
    {
        if (state->memory_ms != memory_shown_ms)
        {
            const bool megabytes = state->resident_peak >= 10u * 1024u * 1024u;
            const uint32_t shift = megabytes ? 20 : 10;
            if (overlay_line_format(&memory_line, "%u/%u%c", (unsigned)(state->resident >> shift), (unsigned)(state->resident_peak >> shift), megabytes ? 'M' : 'K')) { *changed = true; }
            memory_shown_ms = state->memory_ms;
        }
        lines[line_count++] = &memory_line;
    }
    if (line_count != line_count_shown) { *changed = true; }
    line_count_shown = line_count;
    return line_count;
}

// Draws the overlay's lines in the scissor's top right corner, each right aligned, on a black
// box so that they can be read over the scene (as the 3D counters are).
static void overlay_draw(sr_backbuffer_t* backbuffer, const overlay_line_t* const* lines, uint32_t line_count)
{
    if (line_count == 0) { return; }
    int32_t w = 0;
    for (uint32_t i = 0; i < line_count; ++i)
    {
        if (lines[i]->w > w) { w = lines[i]->w; }
    }
    const int32_t h = lines[0]->h;
    const int32_t x = backbuffer->scissor_x1 + 1 - w - 4;
    const int32_t y = backbuffer->scissor_y0;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)(w + 4), (int16_t)(h * (int32_t)line_count + 2), SR_PIXEL_BLACK);
    for (uint32_t i = 0; i < line_count; ++i)
    {
        const overlay_line_t* line = lines[i];
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, line->length, line->text, (int16_t)(x + 2 + w - line->w), (int16_t)(y + 1 + h * (int32_t)i + font->baseline), line->w, line->h, font, SR_PIXEL_YELLOW);
    }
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
    set_frame_scissor(backbuffer);

    const overlay_line_t* overlay_lines[2];
    bool overlay_changed = false;
    const uint32_t overlay_line_count = overlay_update(state, overlay_lines, &overlay_changed);

#if TEST_NUKLEAR
    // The input since the last frame (see app_event) goes into this frame's demo.
    nk_input_end(&nk_ctx);
    SR_PROBE_BEGIN(nk_build);
    sr_pixel_t bg = test_nuklear_update();
    SR_PROBE_END(nk_build);
    input_begin();
#if TEST_NUKLEAR_ALONE
    {
        // What the last frame drawn showed, besides the demo.
        static uint16_t drawn_width = 0;
        static uint16_t drawn_height = 0;
        static sr_pixel_t drawn_bg = 0;
        static touch_t drawn_touches[APP_TOUCH_COUNT];
        const bool demo_changed = test_nuklear_changed();
        if (!demo_changed && !overlay_changed && backbuffer->width == drawn_width && backbuffer->height == drawn_height && bg == drawn_bg && memcmp(touches, drawn_touches, sizeof(touches)) == 0)
        {
            nk_clear(&nk_ctx);
            return;
        }
        drawn_width = backbuffer->width;
        drawn_height = backbuffer->height;
        drawn_bg = bg;
        memcpy(drawn_touches, touches, sizeof(touches));
    }
    // For the scenes, which it leaves out.
    SR_UNUSED(sina);
    SR_UNUSED(cosa);
    SR_UNUSED(ox);
    SR_UNUSED(oy);
#endif
#else
    static sr_pixel_t bg = sr_pack_pixel(50, 60, 60);
#endif
    SR_UNUSED(bg); // unused when the clear below is commented out

#if SR_3D_PROFILE_COUNTERS
    counters_3d = sr_3d_profile_counters;
    sr_3d_profile_counters_reset();
#endif

    // Work that draws nothing, done while the last frame may still be being sent to the
    // screen (sr_display_present can return before it has been), then wait for the backbuffer.
    // The 3D scene is prepared a mesh at a time and drawn in bands on all the platform's
    // threads, two bands per thread (of the scissor, or of each band of a banded display):
    // enough to even out the load, while each triangle a band boundary crosses is set up
    // again.
#if TEST_3D_SCENE == 2
    // Its frame starts from what it staged and draws through the display's queue: prepared at
    // the wait, drawn with the border.
    // Its camera is fixed: no pan.
    test_3d_scene_staged(backbuffer, sina, cosa, true, &platform_run_parallel);
    SR_UNUSED(ox);
    SR_UNUSED(oy);
#elif TEST_3D_SCENE
    test_3d_scene_prepare(backbuffer, sina, cosa, ox, oy, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#elif TEST_3D_TEAPOT
    // At the start of its animation, turned by dragging.
    test_3d_teapot_prepare(backbuffer, 0, &state->turn, false, ox, oy, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#elif TEST_3D_SHADING
    test_3d_shading_prepare(backbuffer, sina, cosa, ox, oy, TEST_3D_SHADING_ALL, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#endif
    sr_display_wait(display);

    draw_border(backbuffer);

#if TEST_3D_SCENE
    // It draws every pixel itself.
    if (TEST_3D_SCENE != 2) { test_3d_scene_draw(backbuffer, &platform_run_parallel); }
    // Space ray-traces it by picking, over it, as many rays a frame as take about
    // TEST_3D_SCENE_TRACE_US, so that it stays interactive.
    {
        static bool tracing = false;
        static uint32_t trace_rays = 64;
        if (state->toggle && !tracing) { test_3d_scene_trace_start(backbuffer); }
        tracing = state->toggle;
        if (tracing)
        {
            const uint32_t start = platform_micros();
            test_3d_scene_trace_step(backbuffer, trace_rays);
            const uint32_t elapsed = platform_micros() - start;
            // Halfway to the count that would have taken the time, within reason.
            const uint64_t ideal = (uint64_t)trace_rays * TEST_3D_SCENE_TRACE_US / (elapsed > 0 ? elapsed : 1);
            uint64_t next = (trace_rays + ideal) / 2;
            if (next < 16) { next = 16; } else if (next > 65536) { next = 65536; }
            trace_rays = (uint32_t)next;
        }
    }
#elif TEST_3D_TEAPOT
    // It draws every pixel in the scissor itself.
    test_3d_teapot_draw(backbuffer, &platform_run_parallel);
#elif TEST_3D_SHADING
    // It draws every pixel in the scissor itself.
    test_3d_shading_draw(backbuffer, &platform_run_parallel);
#elif TEST_MOTION
    sr_clear(backbuffer, bg);
    test_motion(backbuffer, &motion, ox, oy);
#else
    // The background the 2D tests draw over (Nuklear's background colour with TEST_NUKLEAR).
    sr_clear(backbuffer, bg);
#if !TEST_NUKLEAR_ALONE
    test_shapes(backbuffer, sina, cosa, ox, oy);
    test_bitmap(backbuffer, sina, cosa, ox, oy, bitmap);
    test_pixmap(backbuffer, sina, cosa, ox, oy, pixmap);
    test_text(backbuffer, sina, cosa, ox, oy, font);
    test_text(backbuffer, -sina, cosa, ox, oy, &noto_sans_mono_regular_8pt_7b);
    test_text(backbuffer, sina, -cosa, ox, oy, &minogram_6x10);
    test_tris(backbuffer, sina, cosa, ox, oy);
    test_arcs(backbuffer, angle, ox, oy);
    test_interpolation(backbuffer, sina, cosa, ox, oy, state->toggle);
    test_rect_multi_color(backbuffer, ox, oy);
    test_lines(backbuffer, sina, cosa, ox, oy);
    // test_3d(backbuffer, sina, cosa, ox, oy);
    // test_image_scaling(backbuffer, ox, oy);
    // test_image_bilinear(backbuffer, ox, oy);
    // test_alpha_pixmaps(backbuffer, ox, oy);
    // test_aa_lines(backbuffer, ox, oy);
    // test_aa_shapes(backbuffer, angle, ox, oy);
    // test_aa_polygons(backbuffer, sina, cosa, ox, oy);
    // test_aa_outlines(backbuffer, sina, cosa, ox, oy);
    // test_thick_outlines(backbuffer, angle, ox, oy);
    // test_scissor_overhang(backbuffer, ox, oy);
    // test_text_overhang(backbuffer, ox, oy);
    // test_large_gradients(backbuffer, ox, oy);
    // test_polygons(backbuffer, sina, cosa, ox, oy);
    // test_nuklear_strokes(backbuffer, ox, oy);
    // test_nuklear_scissor(backbuffer, ox, oy);
    // test_3d_teapot(backbuffer, platform_millis(), NULL, false, ox, oy); // at 480x320 (true: 240x160), rocking and turning
    // test_3d_shading(backbuffer, sina, cosa, ox, oy); // matte, glossy and flat teapots
    // test_3d_materials(backbuffer, sina, cosa, ox, oy); // every material kind and depth mode
    // test_3d_depth_offset(backbuffer, sina, cosa, ox, oy); // decals on walls, by depth offset
    // test_3d_lights(backbuffer, sina, cosa, ox, oy); // ambient, directional, omni and spot lights
    // test_3d_mipmaps(backbuffer, sina, cosa, ox, oy); // textures with mipmaps, near to far
    // test_3d_orthographic(backbuffer, sina, cosa, ox, oy); // an isometric view, orthographic
    // test_3d_orthographic_picking(backbuffer, sina, cosa, ox, oy); // the isometric view with a dot every 8 pixels, coloured by the mesh picked there
    // test_3d_scene_picking(backbuffer, sina, cosa, ox, oy); // test_3d_scene with a dot every 8 pixels, coloured by the mesh picked there
    // test_edge_cases(backbuffer, sina, cosa, ox, oy, pixmap); // what no other scene draws
    // test_3d_edge_cases(backbuffer, sina, cosa, ox, oy); // meshes no other scene draws
    // test_3d_sprites(backbuffer, sina, cosa, platform_millis() / 100, ox, oy); // trees, an explosion and labels as sprites
    // test_3d_sprites_picking(backbuffer, sina, cosa, platform_millis() / 100, ox, oy); // test_3d_sprites with a dot every 8 pixels, coloured by the mesh or sprite picked there
    // test_3d_blending(backbuffer, sina, cosa, platform_millis() / 100, ox, oy); // alpha, additive and faded sprites and meshes, some in fog
    // test_3d_particles(backbuffer, sina, cosa, platform_millis() / 33, ox, oy); // a fire with smoke, a fountain, bursts and a comet
    test_3d_skinning(backbuffer, sina, cosa, ox, oy); // a hand-built skinned mesh
    // test_3d_assets(backbuffer, sina, cosa, ox, oy, true); // meshes and sprites from an asset pack
    // test_scene_graph(backbuffer, sina, cosa, ox, oy, false); // a world of sr_3d_scene.h's: prefabs, a camera on a boom, swords on bones
    // test_scene_order(backbuffer, sina, ox, oy); // what a world draws in order: trees through a car's windows, layers and a fading crate
    // test_scene_over(backbuffer, sina, cosa, ox, oy); // a world over a background image, and a 3D HUD over it
    // test_scene_animation(backbuffer, sina, ox, oy); // a world's animations: a door that opens and shuts, and two characters
    // test_scene_particles(backbuffer, sina, cosa, platform_millis() / 33, ox, oy); // particles that a world's nodes hold: fires, a pane of glass, a comet and explosions
    // test_scene_materials(backbuffer, sina, ox, oy); // crates of one mesh whose textures scroll and whose sides fade and glow, each its own way
#endif
#endif

#if TEST_NUKLEAR
    test_nuklear_render(backbuffer);
#endif

#if SR_3D_PROFILE_COUNTERS
    render_counters_3d(backbuffer, font, &counters_3d);
#endif

    // A ring around each finger on the screen, to show where touches land.
    for (uint32_t finger = 0; finger < APP_TOUCH_COUNT; ++finger)
    {
        if (touches[finger].down)
        {
            const int32_t radius = 24;
            sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(touches[finger].x - radius), (int16_t)(touches[finger].y - radius), (int16_t)(radius * 2 + 1), (int16_t)(radius * 2 + 1), finger == 0 ? SR_PIXEL_WHITE : SR_PIXEL_CYAN);
        }
    }

    overlay_draw(backbuffer, overlay_lines, overlay_line_count);

    sr_display_present(display);
}

// The time update() steps the state by, in milliseconds; frames interpolate between steps.
#define UPDATE_TIME_MILLIS 33u

void app_frame(void)
{
    if (TEST_PERF)
    {
        // The perf suite only draws inside the scissor, so fill the border as render() does:
        // nothing else does since app_init stopped clearing the backbuffer.
        set_frame_scissor(display->backbuffer);
        draw_border(display->backbuffer);
        test_perf(display, bitmap, pixmap);
        return;
    }

    static uint32_t previous_ms = 0;
    static uint32_t accumulate_ms = UPDATE_TIME_MILLIS;
    if (frame_restart)
    {
        previous_ms = platform_millis();
        frame_restart = false;
    }

#define STATE_START { 0, { 0, 0, 0, SR_3D_QUATERNION_ONE }, 0, 0, rotation_state_none, 0.0f, 0, 0, 0, false }
    static state_t current_state = STATE_START;
    static state_t previous_state = STATE_START;
#undef STATE_START

    uint32_t current_ms = platform_millis();
    uint32_t frame_ms = current_ms - previous_ms;
    previous_ms = current_ms;

    if (SHOW_FPS && frame_ms > 0)
    {
        float fps = 1000.0f / frame_ms;
        current_state.fps = current_state.fps * 0.9f + fps * 0.1f;
    }

    // The app's resident memory and the most it has been, read once a second as asking costs
    // more than a frame should spend.
    if (SHOW_MEMORY && (current_state.memory_ms == 0 || current_ms - current_state.memory_ms >= 1000))
    {
        current_state.memory_ms = current_ms;
        platform_memory_t memory;
        current_state.resident = platform_memory(&memory) ? memory.resident : 0;
        if (current_state.resident > current_state.resident_peak) { current_state.resident_peak = current_state.resident; }
    }

#if TEST_MOTION
    motion_update(frame_ms);
#endif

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

// Input (app_event) goes to the Nuklear demo when it's on: it arrives between frames,
// between input_begin, which app_init and each frame call after building the demo, and
// nk_input_end, which each frame calls before building it. Without the demo nothing uses it.
#if TEST_NUKLEAR
static bool input_control = false;          // APP_KEY_CONTROL is down
static bool input_double = false;           // NK_BUTTON_DOUBLE is down
#endif

static void nuklear_key(app_key_t key, bool down)
{
#if TEST_NUKLEAR
    struct nk_context* ctx = &nk_ctx;
    switch (key)
    {
    case APP_KEY_SHIFT: nk_input_key(ctx, NK_KEY_SHIFT, down); break;
    case APP_KEY_CONTROL:
        input_control = down;
        if (!down)
        {
            // Let the shortcuts go too: a platform may not report a letter going up while the
            // control key is down (macOS doesn't with Command).
            for (int32_t letter = APP_KEY_A; letter <= APP_KEY_Z; ++letter)
            {
                nuklear_key((app_key_t)letter, false);
            }
        }
        break;
    case APP_KEY_ENTER: nk_input_key(ctx, NK_KEY_ENTER, down); break;
    case APP_KEY_TAB: nk_input_key(ctx, NK_KEY_TAB, down); break;
    case APP_KEY_BACKSPACE: nk_input_key(ctx, NK_KEY_BACKSPACE, down); break;
    case APP_KEY_DELETE: nk_input_key(ctx, NK_KEY_DEL, down); break;
    case APP_KEY_UP: nk_input_key(ctx, NK_KEY_UP, down); break;
    case APP_KEY_DOWN: nk_input_key(ctx, NK_KEY_DOWN, down); break;
    case APP_KEY_LEFT: nk_input_key(ctx, input_control ? NK_KEY_TEXT_WORD_LEFT : NK_KEY_LEFT, down); break;
    case APP_KEY_RIGHT: nk_input_key(ctx, input_control ? NK_KEY_TEXT_WORD_RIGHT : NK_KEY_RIGHT, down); break;
    case APP_KEY_HOME:
        nk_input_key(ctx, NK_KEY_TEXT_START, down);
        nk_input_key(ctx, NK_KEY_SCROLL_START, down);
        break;
    case APP_KEY_END:
        nk_input_key(ctx, NK_KEY_TEXT_END, down);
        nk_input_key(ctx, NK_KEY_SCROLL_END, down);
        break;
    case APP_KEY_PAGE_UP: nk_input_key(ctx, NK_KEY_SCROLL_UP, down); break;
    case APP_KEY_PAGE_DOWN: nk_input_key(ctx, NK_KEY_SCROLL_DOWN, down); break;
    default:
        // Shortcuts: a letter with the control key down.
        if (key >= APP_KEY_A && key <= APP_KEY_Z)
        {
            static const struct { char letter; enum nk_keys key; } shortcuts[] =
            {
                { 'a', NK_KEY_TEXT_SELECT_ALL },
                { 'b', NK_KEY_TEXT_LINE_START },
                { 'c', NK_KEY_COPY },
                { 'e', NK_KEY_TEXT_LINE_END },
                { 'r', NK_KEY_TEXT_REDO },
                { 'v', NK_KEY_PASTE },
                { 'x', NK_KEY_CUT },
                { 'z', NK_KEY_TEXT_UNDO },
            };
            const char letter = (char)('a' + (key - APP_KEY_A));
            for (size_t i = 0; i < sizeof(shortcuts) / sizeof(*shortcuts); ++i)
            {
                if (shortcuts[i].letter == letter)
                {
                    nk_input_key(ctx, shortcuts[i].key, down && input_control);
                }
            }
        }
        break;
    }
#else
    SR_UNUSED(key);
    SR_UNUSED(down);
#endif
}

static void nuklear_text(uint32_t codepoint)
{
#if TEST_NUKLEAR
    nk_input_unicode(&nk_ctx, (nk_rune)codepoint);
#else
    SR_UNUSED(codepoint);
#endif
}

static void nuklear_mouse_move(int32_t x, int32_t y)
{
#if TEST_NUKLEAR
    nk_input_motion(&nk_ctx, (int)x, (int)y);
#else
    SR_UNUSED(x);
    SR_UNUSED(y);
#endif
}

static void nuklear_mouse_button(app_mouse_button_t button, int32_t x, int32_t y, bool down, bool double_click)
{
#if TEST_NUKLEAR
    switch (button)
    {
    case APP_MOUSE_LEFT:
        // A double click's NK_BUTTON_DOUBLE goes up with the left button that it went down with.
        if (down ? double_click : input_double)
        {
            input_double = down;
            input_button(NK_BUTTON_DOUBLE, x, y, down);
        }
        input_button(NK_BUTTON_LEFT, x, y, down);
        break;
    case APP_MOUSE_MIDDLE: input_button(NK_BUTTON_MIDDLE, x, y, down); break;
    case APP_MOUSE_RIGHT: input_button(NK_BUTTON_RIGHT, x, y, down); break;
    }
#else
    SR_UNUSED(button);
    SR_UNUSED(x);
    SR_UNUSED(y);
    SR_UNUSED(down);
    SR_UNUSED(double_click);
#endif
}

// Finger 0 as Nuklear's mouse, its left button down while the finger is.
static void nuklear_touch(app_event_type_t type, int32_t x, int32_t y)
{
#if TEST_NUKLEAR
    switch (type)
    {
    case APP_EVENT_TOUCH_DOWN:
        nk_input_motion(&nk_ctx, (int)x, (int)y);
        input_button(NK_BUTTON_LEFT, x, y, true);
        break;
    case APP_EVENT_TOUCH_MOVE:
        nk_input_motion(&nk_ctx, (int)x, (int)y);
        break;
    case APP_EVENT_TOUCH_UP:
        input_button(NK_BUTTON_LEFT, x, y, false);
        break;
    default:
        // Cancelled: let go somewhere off every widget, so that nothing takes it as a click.
        nk_input_motion(&nk_ctx, -10000, -10000);
        input_button(NK_BUTTON_LEFT, -10000, -10000, false);
        break;
    }
#else
    SR_UNUSED(type);
    SR_UNUSED(x);
    SR_UNUSED(y);
#endif
}

static void nuklear_scroll(float dx, float dy)
{
#if TEST_NUKLEAR
    nk_input_scroll(&nk_ctx, nk_vec2(dx, dy));
#else
    SR_UNUSED(dx);
    SR_UNUSED(dy);
#endif
}

// A drag starts with the left mouse button or finger 0 going down, except on a Nuklear window.
// test_3d_scene's character, grabbed (test_3d_scene_press): the drag moves it, not the angle.
static bool drag_scene = false;

static void drag_start(int32_t x, int32_t y)
{
#if TEST_NUKLEAR
    drag_down = !nk_window_is_any_hovered(&nk_ctx);
#else
    drag_down = true;
#endif
#if TEST_3D_SCENE
    // A press selects a crate, or grabs the character.
    drag_scene = test_3d_scene_press(x, y);
    if (drag_scene) { drag_down = false; }
#endif
    // A press selects the sprite there, if test_3d_sprites is drawn.
    test_3d_sprites_press(x, y);
    drag_x = x;
    drag_y = y;
    long_press_down = drag_down;
    long_press_ms = platform_millis();
    long_press_x = x;
    long_press_y = y;
}

static void drag_end(void)
{
    drag_down = false;
    long_press_down = false;
    if (drag_scene)
    {
        drag_scene = false;
        test_3d_scene_release();
    }
}

static void drag_move(int32_t x, int32_t y)
{
    if (drag_scene) { test_3d_scene_drag(x, y); }
    const int32_t moved_x = x - long_press_x;
    const int32_t moved_y = y - long_press_y;
    if (moved_x > LONG_PRESS_REACH || moved_x < -LONG_PRESS_REACH || moved_y > LONG_PRESS_REACH || moved_y < -LONG_PRESS_REACH) { long_press_down = false; }
    if (drag_down)
    {
        drag_dx += x - drag_x;
        drag_dy += y - drag_y;
        drag_x = x;
        drag_y = y;
    }
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
    case APP_EVENT_KEY_UP:
    {
        const bool down = event->type == APP_EVENT_KEY_DOWN;
#if TEST_ROTATION_BUTTON
        if (event->key.key == APP_KEY_BUTTON_1 || event->key.key == APP_KEY_LEFT)
        {
            if (down && !event->key.repeat)
            {
                platform_screen_t screen;
                platform_screen(&screen);
                const sr_display_rotation_t next = (sr_display_rotation_t)(((uint32_t)screen.rotation + 90u) % 360u);
                char line[64];
                snprintf(line, sizeof(line), platform_set_rotation(next) ? "rotation: %u\n" : "rotation: %u failed\n", (unsigned)next);
                platform_log(line);
            }
            break;
        }
#endif
        keys[event->key.key] = down;
        if (event->key.key == APP_KEY_CONTROL && !down)
        {
            // A platform may not report a letter going up while the shortcut key is down
            // (macOS doesn't with Command): let them go with it.
            for (int32_t letter = APP_KEY_A; letter <= APP_KEY_Z; ++letter) { keys[letter] = false; }
        }
        nuklear_key(event->key.key, down);
        break;
    }
    case APP_EVENT_TEXT: nuklear_text(event->text.codepoint); break;
    case APP_EVENT_MOUSE_MOVE:
        nuklear_mouse_move(event->mouse_move.x, event->mouse_move.y);
        drag_move(event->mouse_move.x, event->mouse_move.y);
        break;
    case APP_EVENT_MOUSE_DOWN:
    case APP_EVENT_MOUSE_UP:
    {
        const bool down = event->type == APP_EVENT_MOUSE_DOWN;
        const app_mouse_button_event_t* mouse = &event->mouse_button;
        nuklear_mouse_button(mouse->button, mouse->x, mouse->y, down, down && mouse->clicks == 2);
        if (mouse->button == APP_MOUSE_LEFT)
        {
            if (down) { drag_start(mouse->x, mouse->y); } else { drag_end(); }
        }
        break;
    }
    case APP_EVENT_SCROLL:
        nuklear_scroll(event->scroll.dx, event->scroll.dy);
#if TEST_NUKLEAR
        // A Nuklear window under the pointer scrolls instead.
        if (nk_window_is_any_hovered(&nk_ctx)) { break; }
#endif
        // dx is the view moving right, so the content moves left; dy is the content moving down.
        scroll_pan_x += SR_FLOAT_TO_FIXED(event->scroll.dx * (float)SCROLL_PIXELS_PER_LINE);
        scroll_pan_y -= SR_FLOAT_TO_FIXED(event->scroll.dy * (float)SCROLL_PIXELS_PER_LINE);
        break;
    case APP_EVENT_TOUCH_DOWN:
    case APP_EVENT_TOUCH_MOVE:
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
    {
        const app_touch_event_t* touch = &event->touch;
        assert(touch->finger < APP_TOUCH_COUNT);
        touches[touch->finger].down = event->type == APP_EVENT_TOUCH_DOWN || event->type == APP_EVENT_TOUCH_MOVE;
        touches[touch->finger].x = touch->x;
        touches[touch->finger].y = touch->y;
        if (touch->finger == 0)
        {
            nuklear_touch(event->type, touch->x, touch->y);
            switch (event->type)
            {
            case APP_EVENT_TOUCH_DOWN: drag_start(touch->x, touch->y); break;
            case APP_EVENT_TOUCH_MOVE: drag_move(touch->x, touch->y); break;
            default: drag_end(); break;
            }
        }
        break;
    }
    case APP_EVENT_UNFOCUSED:
        // Keys and buttons down now won't report going up: let go of them.
        drag_end();
        for (int32_t key = 0; key < APP_KEY_COUNT; ++key)
        {
            if (keys[key])
            {
                keys[key] = false;
                nuklear_key((app_key_t)key, false);
            }
        }
        break;
    case APP_EVENT_RESUMED:
        // Time stood still while the app was hidden, rather than catching up on it.
        frame_restart = true;
        break;
    case APP_EVENT_QUIT_REQUESTED: platform_quit(); break;
    case APP_EVENT_RESIZED:     // render() lays out from the backbuffer every frame
    case APP_EVENT_ZOOM:        // nothing here zooms
    case APP_EVENT_SUSPENDED:
    case APP_EVENT_FOCUSED:
    case APP_EVENT_COMMAND:     // a script has nothing to ask of it
        break;
    }
}
