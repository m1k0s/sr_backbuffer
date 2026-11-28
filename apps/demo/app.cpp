#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "platform.h"
#include "sr_backbuffer.h"
#include "free_mono_9pt_7b.h"
#include "free_mono_12pt_7b.h"
#include "free_sans_9pt_7b.h"
#include "free_serif_9pt_7b.h"
#include "geebeeyay_8x8.h"
#include "minogram_6x10.h"
#include "noto_sans_regular_9pt_7b.h"
#include "org_01.h"
#include "pico_pixel.h"
#include "proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "sr_3d.h"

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

// 1 to draw test_3d_scene (tests_3d_scene.c), the full-screen 3D scene, instead of the 2D
// tests and test_3d. It can also be set from the build flags (e.g. -DTEST_3D_SCENE=1).
#ifndef TEST_3D_SCENE
#define TEST_3D_SCENE 0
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

// The display's rotation in degrees (0, 90, 180 or 270; see sr_display_rotation_t). 270 is
// landscape on the T-Display-S3-AMOLED; 0 or 180 turn it to portrait (240x536), e.g. to give
// the Nuklear demo's windows more height (-DDISPLAY_ROTATION=0). The Waveshare panels can't
// exchange rows and columns, so they stay portrait whatever it is.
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
// one per point on a Retina screen (macOS's View menu, Command-1 to 4, changes it).
#ifndef DISPLAY_PIXEL_SIZE
#define DISPLAY_PIXEL_SIZE 2
#endif
// What resizing a desktop's window does: 0 (APP_RESIZE_FIXED) keeps the backbuffer's size,
// 1 (APP_RESIZE_FOLLOW) gives it the window's.
#ifndef DISPLAY_RESIZE
#define DISPLAY_RESIZE 0
#endif
// 1: draw a frame per refresh of the screen (120 fps on a ProMotion display); 0: draw frames
// as fast as they can be drawn, to see the true frame rate (desktop).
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
#define SHOW_FPS 1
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

static void input_button(nk_buttons button, int32_t x, int32_t y, bool down)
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

static void clipboard_paste(nk_handle handle, nk_text_edit* edit)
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
            nk_input_button(&nk_ctx, (nk_buttons)b, (int)input_buttons[b].x, (int)input_buttons[b].y, false);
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
    static const char* const kinds[SR_3D_SCANLINE_KINDS] = { "zrgb", "zrgbuv", "zuv", "zrgb_flat", "zrgbuv_flat", "zrgbsuv", "zrgbsuv_flat" };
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

const sr_font_t* font = proggy_clean_8pt_7b();

// A line of the overlay in the top right corner (SHOW_FPS, SHOW_MEMORY), formatted and measured
// only when what it shows changes, not every frame.
typedef struct
{
    char text[24];
    uint32_t length;
    int16_t w;
    int16_t h;
} overlay_line_t;

static void overlay_line_format(overlay_line_t* line, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(line->text, sizeof(line->text), format, args);
    va_end(args);
    line->length = length < 0 ? 0 : (uint32_t)length < sizeof(line->text) ? (uint32_t)length : (uint32_t)sizeof(line->text) - 1;
    sr_font_text_size(font, line->length, line->text, &line->w, &line->h);
}
const sr_display_rotation_t display_rotation = (sr_display_rotation_t)DISPLAY_ROTATION;
// The colour around the scissor (see set_frame_scissor).
static const sr_pixel_t border_color = sr_pack_pixel(20, 24, 24);
#if SR_3D_PROFILE_COUNTERS
// The last frame's counts, drawn in the next frame: a banded display draws a frame's
// triangles when it presents it, after the frame has drawn its counts.
static sr_3d_profile_counters_t counters_3d;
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

// An orientation, as a unit quaternion in 2.30 fixed point (QUATERNION_ONE is 1): w the
// cosine of half its angle, x, y, z its axis times the sine.
#define QUATERNION_SHIFT 30
#define QUATERNION_ONE ((int32_t)1 << QUATERNION_SHIFT)

typedef struct
{
    int32_t w, x, y, z;
} quaternion_t;

// A sum of products of 2.30 values (2.60, in 64 bits) back to 2.30, rounded.
static int32_t quaternion_round(int64_t sum)
{
    return (int32_t)((sum + ((int64_t)1 << (QUATERNION_SHIFT - 1))) >> QUATERNION_SHIFT);
}

static quaternion_t quaternion_multiply(const quaternion_t* a, const quaternion_t* b)
{
    quaternion_t q;
    q.w = quaternion_round((int64_t)a->w * b->w - (int64_t)a->x * b->x - (int64_t)a->y * b->y - (int64_t)a->z * b->z);
    q.x = quaternion_round((int64_t)a->w * b->x + (int64_t)a->x * b->w + (int64_t)a->y * b->z - (int64_t)a->z * b->y);
    q.y = quaternion_round((int64_t)a->w * b->y - (int64_t)a->x * b->z + (int64_t)a->y * b->w + (int64_t)a->z * b->x);
    q.z = quaternion_round((int64_t)a->w * b->z + (int64_t)a->x * b->y - (int64_t)a->y * b->x + (int64_t)a->z * b->w);
    return q;
}

// Brings q back to unit length, which rounding wears away, with steps of Newton's method
// for 1 / sqrt(|q|^2) from 1: each scales q by (3 - |q|^2) / 2. One step brings a q within a
// few units of 1 to within rounding of it; one as short as 0.7 takes three.
static void quaternion_normalize(quaternion_t* q, int32_t steps)
{
    for (int32_t i = 0; i < steps; ++i)
    {
        const int64_t length2 = quaternion_round((int64_t)q->w * q->w + (int64_t)q->x * q->x + (int64_t)q->y * q->y + (int64_t)q->z * q->z);
        const int64_t scale = (3 * (int64_t)QUATERNION_ONE - length2) / 2;
        q->w = quaternion_round(q->w * scale);
        q->x = quaternion_round(q->x * scale);
        q->y = quaternion_round(q->y * scale);
        q->z = quaternion_round(q->z * scale);
    }
}

// Turns q by degrees about the view's x axis (axis 0) or y axis (axis 1), after what q turns.
static void quaternion_turn(quaternion_t* q, int32_t axis, sr_fixed_t degrees)
{
    sr_fixed_t half = (degrees / 2) % SR_FIXED_360;
    if (half < 0) { half += SR_FIXED_360; }
    sr_fixed_t s, c;
    sr_maths_trig(half, &s, &c);
    const int32_t scale = 1 << (QUATERNION_SHIFT - SR_FIXED_SHIFT);
    quaternion_t turn = { c * scale, 0, 0, 0 };
    if (axis == 0) { turn.x = s * scale; } else { turn.y = s * scale; }
    *q = quaternion_multiply(&turn, q);
    quaternion_normalize(q, 1);
}

// The rotation q is, as a row-major 3x3 matrix in sr_fixed_t: worked out in 2.60, then
// rounded.
static void quaternion_matrix(const quaternion_t* q, sr_fixed_t* m)
{
    const int64_t w = q->w, x = q->x, y = q->y, z = q->z;
    const int64_t one = (int64_t)1 << (2 * QUATERNION_SHIFT);
    const int64_t r[9] = {
        one - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y),
        2 * (x * y + w * z), one - 2 * (x * x + z * z), 2 * (y * z - w * x),
        2 * (x * z - w * y), 2 * (y * z + w * x), one - 2 * (x * x + y * y),
    };
    const int32_t shift = 2 * QUATERNION_SHIFT - SR_FIXED_SHIFT;
    for (int32_t i = 0; i < 9; ++i) { m[i] = (sr_fixed_t)((r[i] + ((int64_t)1 << (shift - 1))) >> shift); }
}

typedef struct
{
    sr_fixed_t a;
    quaternion_t turn;                      // turned by dragging (test_3d_teapot)
    sr_fixed_t ox;
    sr_fixed_t oy;
    rotation_state_t rotation;
    float fps;
    uint32_t memory_ms;                     // when resident was read (SHOW_MEMORY)
    uint64_t resident;                      // the app's resident memory, 0 if the platform can't tell
    uint64_t resident_peak;                 // the most resident has been
    bool toggle;
} state_t;

void state_interpolate(state_t* interpolated, const state_t* previous, const state_t* current, sr_fixed_t f)
{
    sr_fixed_t f1 = SR_FIXED_1 - f;
    interpolated->a = SR_FIXED_MUL(current->a, f) + SR_FIXED_MUL(previous->a, f1);
    // Between the two orientations the short way round, normalized: close enough to a
    // spherical interpolation for the turns of one update.
    const quaternion_t* p = &previous->turn;
    quaternion_t c = current->turn;
    if ((int64_t)p->w * c.w + (int64_t)p->x * c.x + (int64_t)p->y * c.y + (int64_t)p->z * c.z < 0)
    {
        c.w = -c.w; c.x = -c.x; c.y = -c.y; c.z = -c.z;
    }
    interpolated->turn.w = p->w + (int32_t)((((int64_t)c.w - p->w) * f) >> SR_FIXED_SHIFT);
    interpolated->turn.x = p->x + (int32_t)((((int64_t)c.x - p->x) * f) >> SR_FIXED_SHIFT);
    interpolated->turn.y = p->y + (int32_t)((((int64_t)c.y - p->y) * f) >> SR_FIXED_SHIFT);
    interpolated->turn.z = p->z + (int32_t)((((int64_t)c.z - p->z) * f) >> SR_FIXED_SHIFT);
    quaternion_normalize(&interpolated->turn, 3);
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
    config->band_rows = DISPLAY_BAND_ROWS;
    config->pixel_size = DISPLAY_PIXEL_SIZE;
    config->resize = DISPLAY_RESIZE ? APP_RESIZE_FOLLOW : APP_RESIZE_FIXED;
    config->vsync = DISPLAY_VSYNC != 0;
    config->allocator = allocator;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    assert(display != NULL);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    set_frame_scissor(backbuffer);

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
    display = nullptr;
}

// Which keys are down (app_event).
static bool keys[APP_KEY_COUNT];
// The fingers on the screen (app_event), each drawn as a ring (render).
static struct
{
    bool down;
    int32_t x, y;
} touches[APP_TOUCH_COUNT];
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
// app_frame restarts its clock: at the first frame, and after the app was hidden.
static bool frame_restart = true;

static void update(state_t* state, uint32_t delta_ms)
{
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

    if (button5 == button_state_released)
    {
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
        quaternion_turn(&state->turn, 1, across);
        quaternion_turn(&state->turn, 0, down);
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
    set_frame_scissor(backbuffer);

#if TEST_NUKLEAR
    // The input since the last frame (see app_event) goes into this frame's demo.
    nk_input_end(&nk_ctx);
    sr_pixel_t bg = test_nuklear_update();
    input_begin();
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
#if TEST_3D_SCENE
    test_3d_scene_prepare(backbuffer, sina, cosa, ox, oy, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#elif TEST_3D_TEAPOT
    // At the start of its animation, turned by dragging.
    sr_fixed_t turn[9];
    quaternion_matrix(&state->turn, turn);
    test_3d_teapot_prepare(backbuffer, 0, turn, false, ox, oy, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#elif TEST_3D_SHADING
    test_3d_shading_prepare(backbuffer, sina, cosa, ox, oy, TEST_3D_SHADING_ALL, (uint16_t)(platform_thread_count() * 2), &platform_run_parallel);
#endif
    sr_display_wait(display);

    draw_border(backbuffer);

#if TEST_3D_SCENE
    // It draws every pixel itself.
    test_3d_scene_draw(backbuffer, &platform_run_parallel);
#elif TEST_3D_TEAPOT
    // It draws every pixel in the scissor itself.
    test_3d_teapot_draw(backbuffer, &platform_run_parallel);
#elif TEST_3D_SHADING
    // It draws every pixel in the scissor itself.
    test_3d_shading_draw(backbuffer, &platform_run_parallel);
#else
    // The background the 2D tests draw over (Nuklear's background colour with TEST_NUKLEAR).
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
    // test_3d_teapot(backbuffer, platform_millis(), NULL, false, ox, oy); // at 480x320 (true: 240x160), rocking and turning
    // test_3d_shading(backbuffer, sina, cosa, ox, oy); // matte, glossy and flat teapots
    // test_3d_materials(backbuffer, sina, cosa, ox, oy); // every material kind and depth mode
    // test_edge_cases(backbuffer, sina, cosa, ox, oy, pixmap); // what no other scene draws
    // test_3d_edge_cases(backbuffer, sina, cosa, ox, oy); // meshes no other scene draws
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

    {
        // What SHOW_FPS and SHOW_MEMORY show, a line each, formatted again when it changes.
        static overlay_line_t fps_line;
        static int32_t fps_shown = -1;
        static char rotation_shown = 0;
        static overlay_line_t memory_line;
        static uint32_t memory_shown_ms = UINT32_MAX;
        const overlay_line_t* lines[2];
        uint32_t line_count = 0;
        if (SHOW_FPS)
        {
            const int32_t fps = (int32_t)(state->fps + 0.5f);
            const char rotation = state->rotation == rotation_state_auto ? 'A' : state->rotation == rotation_state_manual ? 'M' : ' ';
            if (fps != fps_shown || rotation != rotation_shown)
            {
                overlay_line_format(&fps_line, "%c %4d", rotation, (int)fps);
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
                overlay_line_format(&memory_line, "%u/%u%c", (unsigned)(state->resident >> shift), (unsigned)(state->resident_peak >> shift), megabytes ? 'M' : 'K');
                memory_shown_ms = state->memory_ms;
            }
            lines[line_count++] = &memory_line;
        }
        if (line_count > 0)
        {
            int32_t w = 0;
            for (uint32_t i = 0; i < line_count; ++i)
            {
                if (lines[i]->w > w) { w = lines[i]->w; }
            }
            const int32_t h = lines[0]->h;
            // In the scissor's top right corner, each line right aligned, on a black box so that
            // they can be read over the scene (as the 3D counters are).
            const int32_t x = backbuffer->scissor_x1 + 1 - w - 4;
            const int32_t y = backbuffer->scissor_y0;
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)(w + 4), (int16_t)(h * (int32_t)line_count + 2), SR_PIXEL_BLACK);
            for (uint32_t i = 0; i < line_count; ++i)
            {
                const overlay_line_t* line = lines[i];
                sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, line->length, line->text, (int16_t)(x + 2 + w - line->w), (int16_t)(y + 1 + h * (int32_t)i + font->baseline), line->w, line->h, font, SR_PIXEL_YELLOW);
            }
        }
    }

    sr_display_present(display);
}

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

    const uint32_t UPDATE_TIME_MILLIS = 33;

    static uint32_t previous_ms = 0;
    static uint32_t accumulate_ms = UPDATE_TIME_MILLIS;
    if (frame_restart)
    {
        previous_ms = platform_millis();
        frame_restart = false;
    }

    static state_t current_state = { 0, { QUATERNION_ONE, 0, 0, 0 }, 0, 0, rotation_state_none, 0.0f, 0, 0, 0, false };
    static state_t previous_state = current_state;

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
    nk_context* ctx = &nk_ctx;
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
            static const struct { char letter; nk_keys key; } shortcuts[] =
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
static void drag_start(int32_t x, int32_t y)
{
#if TEST_NUKLEAR
    drag_down = !nk_window_is_any_hovered(&nk_ctx);
#else
    drag_down = true;
#endif
    drag_x = x;
    drag_y = y;
}

static void drag_move(int32_t x, int32_t y)
{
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
            if (down) { drag_start(mouse->x, mouse->y); } else { drag_down = false; }
        }
        break;
    }
    case APP_EVENT_SCROLL: nuklear_scroll(event->scroll.dx, event->scroll.dy); break;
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
            default: drag_down = false; break;
            }
        }
        break;
    }
    case APP_EVENT_UNFOCUSED:
        // Keys and buttons down now won't report going up: let go of them.
        drag_down = false;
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
    case APP_EVENT_SUSPENDED:
    case APP_EVENT_FOCUSED:
        break;
    }
}
