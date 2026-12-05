// The animation system on placements rather than a mesh's key frames, the same on every platform:
// a crate on a floor that reacts when tapped, and a light that turns round it and changes colour.
// Build it with an app name after the configuration, such as platforms/macos/run.sh release
// animated_crate (see AGENTS.md).
//
// Each thing is played by an animator (sr_3d_animator_t) over clips of key frames that hold only
// what it animates, blended into the placement or colour with sr_3d_linear_interpolate() and
// sr_3d_quaternion_interpolate():
// - The crate pulses gently at rest. A reaction (a squash, a hop, a spin) plays once and blends
//   back into the pulse when it finishes (SR_3D_ANIMATOR_FINISHED). The hop moves the crate and
//   squashes it on landing: one pose drives its position, scale and rotation, three key frame
//   arrays side by side.
// - The hop's landing raises a puff of dust, pale squares spreading over the floor, when the step
//   passes its time (sr_3d_animator_passed()): the dust is a third animator, over its own clip.
// - The light turns round the scene, warm to cool, on an animator of its own: its rotation and
//   its colour are two key frame arrays side by side again.
// The clips and key frames are shared and constant (the rotations, built once at the start, aside).
//
// Each frame prepares every mesh into a triangle list before it waits for the display, so the
// work overlaps the last frame's send, then draws the list in bands on all the platform's threads,
// as the test app's 3D scenes do. Nothing is allocated after a resize.
//
// It is also the example of drawing without a z-buffer: NULL in its place, which saves 2 bytes a
// pixel and the depth test. Each pixel then covers what was drawn before it, so the meshes go
// back to front. That works here because the scene is simple: the camera stays above the floor,
// the crate is a cube, which hides nothing of itself with its back faces culled, and the dust
// lies flat on the floor. So the floor goes first, then the dust, then the crate, which nothing
// on the floor can be in front of. A scene where meshes overlap in depth, or a mesh hides parts of
// itself (a teapot's spout, a character's limbs), needs a z-buffer (see apps/orbit_camera).
//
// Controls (a desktop's left and right arrow keys are the buttons):
// - Button 1, or a tap on the crate: the next reaction. Held: pause everything, or play again.
// - Button 2, or a tap anywhere else: pause the light, or turn it again.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "minogram_6x10.h"
#include "noto_sans_regular_8pt_7b.h"
#include "cube.h"
#include "app.h"
#include "platform.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// How long a button is held before it counts as held, and below how many rows the text is in the
// smaller font.
#define HOLD_MS 500
#define SMALL_HEIGHT 240

// Blends into a reaction and back to rest.
#define REACT_BLEND SR_FLOAT_TO_FIXED(0.08f)
#define REST_BLEND SR_FLOAT_TO_FIXED(0.25f)

// ---------------------------------------------------------------------------------------------
// The crate's key frames: a position, a scale and a rotation for each, side by side, so that one
// pose places all three. The cube mesh reaches from -1 to 1, so the crate is drawn at half size
// with its base at the placement's position: a squash keeps it on the floor.

#define F(x) SR_FLOAT_TO_FIXED(x)
#define ONE { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }
#define STILL { 0, 0, 0 }

enum
{
    CRATE_REST,     // a gentle pulse, looping
    CRATE_SQUASH,   // flattens fast, springs back slowly
    CRATE_HOP,      // stretches, hops, squashes on landing
    CRATE_SPIN,     // a turn about its upright
    CRATE_CLIP_COUNT
};
static const char* const crate_clip_names[CRATE_CLIP_COUNT] = { "rest", "squash", "hop", "spin" };

static const sr_fixed_t crate_positions[][3] = {
    STILL, STILL,                                                       // rest: 0 to 1
    STILL, STILL, STILL, STILL,                                         // squash: 2 to 5
    STILL, { 0, F(0.25f), 0 }, { 0, F(1.0f), 0 }, STILL, STILL, STILL,  // hop: 6 to 11
    STILL, STILL, STILL, STILL,                                         // spin: 12 to 15
};
static const sr_fixed_t crate_scales[][3] = {
    ONE, { F(1.04f), F(1.04f), F(1.04f) },
    ONE, { F(1.3f), F(0.6f), F(1.3f) }, { F(0.9f), F(1.15f), F(0.9f) }, ONE,
    ONE, { F(0.9f), F(1.15f), F(0.9f) }, ONE, ONE, { F(1.25f), F(0.7f), F(1.25f) }, ONE,
    ONE, ONE, ONE, ONE,
};
#define CRATE_FRAMES ((int32_t)(sizeof(crate_scales) / sizeof(crate_scales[0])))
// Degrees about the upright, made rotations at the start (crate_rotations).
static const int16_t crate_turns[CRATE_FRAMES] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 120, 240, 360 };
static sr_3d_quaternion_t crate_rotations[CRATE_FRAMES];

static const sr_fixed_t squash_times[] = { 0, F(0.08f), F(0.25f), F(0.45f) };
static const sr_fixed_t hop_times[] = { 0, F(0.1f), F(0.3f), F(0.55f), F(0.62f), F(0.8f) };
#define HOP_LANDING SR_FLOAT_TO_FIXED(0.55f)   // hop_times' fourth: the crate back on the floor
static const sr_3d_animation_clip_t crate_clips[CRATE_CLIP_COUNT] = {
    { NULL, SR_FIXED_1, 0, 2, true },           // a beat a second
    { squash_times, 0, 2, 4, false },
    { hop_times, 0, 6, 6, false },
    { NULL, SR_INT32_TO_FIXED(5), 12, 4, false },
};

// ---------------------------------------------------------------------------------------------
// The dust's key frames: how far out its specks are and how big, a pair a frame.

#define DUST_SPECKS 8
static const sr_fixed_t dust_keys[][2] = { { F(0.45f), F(0.12f) }, { F(1.4f), 0 } };
static const sr_3d_animation_clip_t dust_clips[] = { { NULL, F(2.5f), 0, 2, false } };

// ---------------------------------------------------------------------------------------------
// The light's key frames: which way it shines from, and its colour, side by side, a quarter
// turn round the scene apart. It loops in 12 seconds.

#define LIGHT_FRAMES 4
static const sr_fixed_t light_colors[LIGHT_FRAMES][3] = {
    { SR_FIXED_1, F(0.82f), F(0.62f) },     // warm
    { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    { F(0.7f), F(0.82f), SR_FIXED_1 },      // cool
    { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
};
static sr_3d_quaternion_t light_rotations[LIGHT_FRAMES];
static const sr_3d_animation_clip_t light_clips[] = { { NULL, SR_FIXED_1 / 3, 0, LIGHT_FRAMES, true } };

#undef F
#undef ONE
#undef STILL

// ---------------------------------------------------------------------------------------------
// The crate: the cube mesh (cube.h) with a wooden crate on each face instead of its tinted
// checkerboard, the test app's 3D scene's crate (tests_3d_scene.c) at 8 by 8: a dark frame, two
// planks with a gap between them and a diagonal brace. Made at the start (crate_create).

#define CRATE_FRAME sr_pixel(0xff78481e)
#define CRATE_PLANK sr_pixel(0xffac6e32)
#define CRATE_BRACE sr_pixel(0xffc48440)
#define CRATE_GAP sr_pixel(0xff462812)
#define F CRATE_FRAME
#define P CRATE_PLANK
#define B CRATE_BRACE
#define G CRATE_GAP
static const sr_pixel_t crate_pixels[] = {
    F, F, F, F, F, F, F, F,
    F, B, P, P, P, P, P, F,
    F, P, B, P, P, P, P, F,
    F, P, P, B, P, P, P, F,
    F, G, G, G, B, G, G, F,
    F, P, P, P, P, B, P, F,
    F, P, P, P, P, P, B, F,
    F, F, F, F, F, F, F, F,
};
#undef F
#undef P
#undef B
#undef G
#define CRATE_TEXTURE_SIZE 8
static const sr_backbuffer_t crate_texture = {
    .buffer = (uint8_t*)crate_pixels,
    .width = CRATE_TEXTURE_SIZE,
    .height = CRATE_TEXTURE_SIZE,
    .pitch = CRATE_TEXTURE_SIZE * sizeof(sr_pixel_t),
    .scissor_x1 = CRATE_TEXTURE_SIZE - 1,
    .scissor_y1 = CRATE_TEXTURE_SIZE - 1,
    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
    .transparent = SR_PIXEL_MAGENTA,
};
static const sr_3d_material_t crate_material = {
    .ambient = { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 },
    .diffuse = { SR_FIXED_1 * 3 / 4, SR_FIXED_1 * 3 / 4, SR_FIXED_1 * 3 / 4 },
    .alpha = SR_FIXED_1,
    .diffuse_map = &crate_texture,
    .texture_blend = SR_3D_TEXTURE_MODULATE,
    .shading = SR_3D_SHADE_SMOOTH,
    .culling = SR_3D_CULL_BACK,
    .perspective = SR_3D_PERSPECTIVE_CORRECT,
};
// White, so that the texture isn't tinted: one for each of the cube's four colours.
static const uint8_t crate_colors[] = {
    255, 255, 255, 255,    255, 255, 255, 255,    255, 255, 255, 255,    255, 255, 255, 255,
};
static sr_3d_submesh_t crate_submesh;
static sr_3d_mesh_t crate_mesh;

// The cube with the crate's material and colours.
static void crate_create(void)
{
    const sr_3d_mesh_t* cube = cube_mesh();
    assert(cube->submeshes_count == 1 && cube->colors_count == sizeof(crate_colors));
    crate_submesh = cube->submeshes[0];
    crate_submesh.material = &crate_material;
    crate_mesh = *cube;
    crate_mesh.colors = crate_colors;
    crate_mesh.submeshes = &crate_submesh;
}

// ---------------------------------------------------------------------------------------------
// A floor under the crate, drawn first.

#define FLOOR_RANGE_LOG2 2
#define FLOOR_EDGE SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(3.0f), FLOOR_RANGE_LOG2)
static const int16_t floor_positions[] = {
    -FLOOR_EDGE, 0, -FLOOR_EDGE,    -FLOOR_EDGE, 0, FLOOR_EDGE,
     FLOOR_EDGE, 0, -FLOOR_EDGE,     FLOOR_EDGE, 0, FLOOR_EDGE,
};
static const int8_t floor_normals[] = { 0, 127, 0 };
static const uint8_t floor_colors[] = {
    80, 70, 60, 255,    120, 105, 90, 255,    100, 88, 75, 255,    150, 132, 112, 255,
};
static const sr_3d_vertex_t floor_strip[] = {
    { 0, 0, 0, 0 }, { 1, 0, 0, 1 }, { 2, 0, 0, 2 }, { 3, 0, 0, 3 },
};
static const uint16_t floor_strip_lengths[] = { 4 };
static const sr_3d_material_t floor_material = {
    .ambient = { SR_FIXED_1 / 3, SR_FIXED_1 / 3, SR_FIXED_1 / 3 },
    .diffuse = { SR_FIXED_1 * 2 / 3, SR_FIXED_1 * 2 / 3, SR_FIXED_1 * 2 / 3 },
    .alpha = SR_FIXED_1,
};
static const sr_3d_submesh_t floor_submesh = {
    .strips = floor_strip, .strips_count = 4,
    .strip_lengths = floor_strip_lengths, .strip_lengths_count = 1,
    .material = &floor_material,
};
static const sr_3d_mesh_t floor_mesh = {
    .positions = floor_positions, .positions_count = sizeof(floor_positions) / sizeof(floor_positions[0]),
    .positions_range_log2 = FLOOR_RANGE_LOG2,
    .positions_extents = { SR_FLOAT_TO_FIXED(3.0f), 0, SR_FLOAT_TO_FIXED(3.0f) },
    .normals = floor_normals, .normals_count = 3,
    .colors = floor_colors, .colors_count = sizeof(floor_colors) / sizeof(floor_colors[0]),
    .submeshes = &floor_submesh, .submeshes_count = 1,
};

// A speck of dust: a flat square lying on the floor, 2 across, untextured and pale.
#define DUST_RANGE_LOG2 1
#define DUST_EDGE SR_3D_FIXED_TO_POSITION(SR_FIXED_1, DUST_RANGE_LOG2)
static const int16_t dust_positions[] = {
    -DUST_EDGE, 0, -DUST_EDGE,    -DUST_EDGE, 0, DUST_EDGE,
     DUST_EDGE, 0, -DUST_EDGE,     DUST_EDGE, 0, DUST_EDGE,
};
static const uint8_t dust_colors[] = { 210, 196, 172, 255 };
static const sr_3d_vertex_t dust_strip[] = {
    { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { 2, 0, 0, 0 }, { 3, 0, 0, 0 },
};
static const sr_3d_material_t dust_material = {
    .ambient = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 },
    .diffuse = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 },
    .alpha = SR_FIXED_1,
};
static const sr_3d_submesh_t dust_submesh = {
    .strips = dust_strip, .strips_count = 4,
    .strip_lengths = floor_strip_lengths, .strip_lengths_count = 1,
    .material = &dust_material,
};
static const sr_3d_mesh_t dust_mesh = {
    .positions = dust_positions, .positions_count = sizeof(dust_positions) / sizeof(dust_positions[0]),
    .positions_range_log2 = DUST_RANGE_LOG2,
    .positions_extents = { SR_FIXED_1, 0, SR_FIXED_1 },
    .normals = floor_normals, .normals_count = 3,
    .colors = dust_colors, .colors_count = sizeof(dust_colors) / sizeof(dust_colors[0]),
    .submeshes = &dust_submesh, .submeshes_count = 1,
};

// ---------------------------------------------------------------------------------------------
// State

static sr_display_t* display;
static const sr_font_t* font;
static sr_3d_camera_t camera;

// The meshes each frame draws, back to front, prepared into a triangle list drawn in two bands per
// thread: the floor, the dust, then the crate.
#define MAX_INSTANCES (2 + DUST_SPECKS)
static sr_3d_triangle_list_t* triangles;
static sr_3d_mesh_instance_t instances[MAX_INSTANCES];
static uint32_t instance_count;

static sr_3d_animator_t crate_animator;
static sr_3d_animator_t dust_animator;
static sr_3d_animator_t light_animator;
static bool dust_rising;            // whether the dust is out, between a landing and its end
static int32_t next_reaction = CRATE_SQUASH;
static bool paused;                 // everything
static sr_fixed_t speck_sin[DUST_SPECKS], speck_cos[DUST_SPECKS];

// What the camera looks at, the crate's middle, and from where.
static const sr_fixed_t target[3] = { 0, SR_FIXED_1 / 2, 0 };
static const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(2.2f), SR_FLOAT_TO_FIXED(3.4f) };
#define CRATE_REACH SR_FLOAT_TO_FIXED(0.7f)  // the crate's half-size and then some, for a tap

// The buttons: whether each is down, since when, and whether its hold has acted.
typedef struct
{
    bool down;
    uint32_t down_ms;
    bool held;
} button_t;
static button_t buttons[2];

// The pointer (the mouse, or a finger): where it went down, to tell a tap from a drag.
static struct
{
    bool down;
    int32_t x, y;
} pointer;

// A line of text, formatted and measured only when what it shows changes (see
// apps/animation_viewer): what it shows packed, -1 for nothing yet.
typedef struct
{
    int32_t shown;
    char text[48];
    uint32_t length;
    int16_t width;
} text_line_t;
static text_line_t status_line;
static text_line_t fps_line;

static struct
{
    int32_t left, top, right;
    int32_t margin;
} layout;

// The time of the last frame, in microseconds: a frame can take less than a millisecond. What
// converting frames' times to sr_fixed_t seconds (steps of 1/4096) left over, in millionths of a
// step, so that they add up at any frame rate.
static uint32_t last_us;
static uint32_t seconds_left;

// Frames a second, counted over FPS_PERIOD_US: frames drawn and microseconds since the count
// began, and the last count's rate.
#define FPS_PERIOD_US 500000u
static uint32_t fps_frames;
static uint32_t fps_us;
static int32_t fps;

static void text_line_format(text_line_t* line, int32_t shown, const char* format, ...)
{
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(line->text, sizeof(line->text), format, args);
    va_end(args);
    line->shown = shown;
    line->length = length < 0 ? 0 : (uint32_t)length < sizeof(line->text) ? (uint32_t)length : (uint32_t)sizeof(line->text) - 1;
    int16_t height;
    sr_font_text_size(font, line->length, line->text, &line->width, &height);
}

// A rotation about the upright, as sr_maths_trig() wants its degrees: 0 to under 360.
static void upright_rotation(sr_3d_quaternion_t* q, int32_t degrees)
{
    sr_3d_quaternion_rotation(q, SR_INT32_TO_FIXED(degrees), 0, SR_FIXED_1, 0);
}

static void resize(const sr_backbuffer_t* backbuffer)
{
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(40), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 16, SR_INT32_TO_FIXED(20));
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);

    font = backbuffer->height >= SMALL_HEIGHT ? noto_sans_regular_8pt_7b() : minogram_6x10();
    status_line.shown = -1;
    fps_line.shown = -1;

    platform_screen_t screen;
    platform_screen(&screen);
    layout.margin = font->y_advance / 2;
    layout.left = screen.inset_left + layout.margin;
    layout.top = screen.inset_top + layout.margin;
    layout.right = backbuffer->width - screen.inset_right - layout.margin;
}

void app_configure(app_config_t* config)
{
    config->width = 480;
    config->height = 320;
    config->resize = APP_RESIZE_FOLLOW;
    // As fast as frames can be drawn, so the frame rate shows what a frame costs (desktop).
    config->vsync = false;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;

    // The rotations, which sr_3d_quaternion_rotation() makes: the crate's turns, and the light's
    // direction, tipped 50 degrees up from level, then a quarter turn round further each frame.
    for (int32_t i = 0; i < CRATE_FRAMES; ++i)
    {
        upright_rotation(&crate_rotations[i], crate_turns[i]);
    }
    sr_3d_quaternion_t tip;
    sr_3d_quaternion_rotation(&tip, SR_INT32_TO_FIXED(-50), SR_FIXED_1, 0, 0);
    for (int32_t i = 0; i < LIGHT_FRAMES; ++i)
    {
        sr_3d_quaternion_t round;
        upright_rotation(&round, 30 + 90 * i);
        sr_3d_quaternion_multiply(&light_rotations[i], &round, &tip);
    }
    for (int32_t i = 0; i < DUST_SPECKS; ++i)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(i * 360 / DUST_SPECKS), &speck_sin[i], &speck_cos[i]);
    }

    crate_create();
    triangles = sr_3d_triangle_list_create(display->backbuffer->allocator, (uint16_t)(platform_thread_count() * 2));
    assert(triangles != NULL);

    sr_3d_animator_init(&crate_animator, crate_clips, CRATE_CLIP_COUNT, CRATE_REST);
    sr_3d_animator_init(&dust_animator, dust_clips, 1, 0);
    sr_3d_animator_init(&light_animator, light_clips, 1, 0);

    resize(display->backbuffer);
    last_us = platform_micros();
}

// Plays the next reaction, from the pose the crate is in.
static void react(void)
{
    sr_3d_animator_play(&crate_animator, (uint32_t)next_reaction, REACT_BLEND, SR_3D_PLAY_FROM_START);
    next_reaction = next_reaction == CRATE_SPIN ? CRATE_SQUASH : next_reaction + 1;
}

static void set_paused(bool now_paused)
{
    paused = now_paused;
    crate_animator.paused = paused;
    dust_animator.paused = paused;
}

// Moves everything on by a frame's seconds, acting on what happened.
static void animate(sr_fixed_t seconds)
{
    const uint32_t events = sr_3d_animator_advance(&crate_animator, seconds);
    if ((events & SR_3D_ANIMATOR_FINISHED) != 0)
    {
        sr_3d_animator_play(&crate_animator, CRATE_REST, REST_BLEND, SR_3D_PLAY_FROM_START);
    }
    else if (crate_animator.clip == CRATE_HOP && sr_3d_animator_passed(&crate_animator, HOP_LANDING))
    {
        sr_3d_animator_play(&dust_animator, 0, 0, SR_3D_PLAY_FROM_START);
        dust_rising = true;
    }
    if ((sr_3d_animator_advance(&dust_animator, seconds) & SR_3D_ANIMATOR_FINISHED) != 0)
    {
        dust_rising = false;
    }
    sr_3d_animator_advance(&light_animator, seconds);
}

// Adds a mesh to this frame's, unanimated (a zeroed pose), placed by model.
static void add_instance(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* model)
{
    assert(instance_count < MAX_INSTANCES);
    sr_3d_mesh_instance_t* instance = &instances[instance_count++];
    instance->mesh = mesh;
    instance->model = *model;
    memset(&instance->pose, 0, sizeof(instance->pose));
    instance->material = NULL;
}

static void draw_overlay(sr_backbuffer_t* backbuffer)
{
    const int32_t shown = (int32_t)crate_animator.clip | ((int32_t)paused << 4) | ((int32_t)light_animator.paused << 5);
    if (shown != status_line.shown)
    {
        text_line_format(&status_line, shown, "%s%s%s", crate_clip_names[crate_animator.clip], paused ? ", paused" : "",
                         light_animator.paused && !paused ? ", light still" : "");
    }
    const int16_t baseline = (int16_t)(layout.top + font->baseline);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, status_line.length, status_line.text, (int16_t)layout.left, baseline, 0, 0, font, SR_PIXEL_WHITE);
    if (fps != fps_line.shown)
    {
        text_line_format(&fps_line, fps, "%d fps", (int)fps);
    }
    const int32_t fps_x = layout.right - fps_line.width;
    const int32_t fps_baseline = fps_x < layout.left + status_line.width + layout.margin ? baseline + font->y_advance : baseline;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, fps_line.length, fps_line.text, (int16_t)fps_x, (int16_t)fps_baseline, 0, 0, font, SR_PIXEL_WHITE);
}

// Whether a point is on the crate: a box about the screen's centre, where the camera looks, sized
// for the camera's distance.
static bool on_crate(int32_t x, int32_t y)
{
    const sr_fixed_t dx_eye = eye[0] - target[0], dy_eye = eye[1] - target[1], dz_eye = eye[2] - target[2];
    const sr_fixed_t squared = SR_FIXED_MUL(dx_eye, dx_eye) + SR_FIXED_MUL(dy_eye, dy_eye) + SR_FIXED_MUL(dz_eye, dz_eye);
    const sr_fixed_t distance = SR_FIXED_MUL(squared, sr_maths_reciprocal_sqrt(squared));
    const sr_fixed_t across = SR_FIXED_DIV(SR_FIXED_MUL(SR_FIXED_MUL(CRATE_REACH, camera.projection.x_scale), camera.half_width), distance);
    const sr_fixed_t up = SR_FIXED_DIV(SR_FIXED_MUL(SR_FIXED_MUL(CRATE_REACH, camera.projection.y_scale), camera.half_height), distance);
    const sr_fixed_t dx = SR_INT32_TO_FIXED(x) - camera.half_width;
    const sr_fixed_t dy = SR_INT32_TO_FIXED(y) - camera.half_height;
    return dx > -across && dx < across && dy > -up && dy < up;
}

static void hold_buttons(uint32_t now)
{
    button_t* button = &buttons[0];
    if (button->down && !button->held && now - button->down_ms >= HOLD_MS)
    {
        button->held = true;
        set_paused(!paused);
    }
}

static void press_button(int32_t b, bool down)
{
    button_t* button = &buttons[b];
    if (down)
    {
        if (!button->down)
        {
            button->down = true;
            button->down_ms = platform_millis();
            button->held = false;
        }
        return;
    }
    if (!button->down) { return; }
    button->down = false;
    if (button->held) { return; }
    if (b == 0) { react(); }
    else { light_animator.paused = !light_animator.paused; }
}

void app_frame(void)
{
    const uint32_t now = platform_millis();
    const uint32_t now_us = platform_micros();
    uint32_t us = now_us - last_us;
    last_us = now_us;
    ++fps_frames;
    fps_us += us;
    if (fps_us >= FPS_PERIOD_US)
    {
        fps = (int32_t)(((uint64_t)fps_frames * 1000000u + fps_us / 2) / fps_us);
        fps_frames = 0;
        fps_us = 0;
    }
    // At most a tenth of a second, so that a stall doesn't jump the animation.
    if (us > 100000u) { us = 100000u; }
    const uint64_t steps = (uint64_t)us * (uint64_t)SR_FIXED_1 + seconds_left;
    seconds_left = (uint32_t)(steps % 1000000u);
    const sr_fixed_t seconds = (sr_fixed_t)(steps / 1000000u);
    hold_buttons(now);
    animate(seconds);

    // The crate: one pose into its position, scale and rotation.
    sr_3d_pose_t pose;
    sr_3d_animator_pose(&crate_animator, &pose);
    sr_3d_placement_t crate;
    sr_3d_linear_interpolate(crate.position, crate_positions[pose.frame], crate_positions[pose.next_frame], pose.blend, 3);
    sr_3d_linear_interpolate(crate.scale, crate_scales[pose.frame], crate_scales[pose.next_frame], pose.blend, 3);
    sr_3d_quaternion_interpolate(&crate.rotation, &crate_rotations[pose.frame], &crate_rotations[pose.next_frame], pose.blend);

    // The light: one pose into its direction and its colour.
    sr_3d_animator_pose(&light_animator, &pose);
    sr_3d_placement_t light_placement = { { 0, 0, 0 }, { 0, 0, 0, SR_3D_QUATERNION_ONE }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
    sr_3d_quaternion_interpolate(&light_placement.rotation, &light_rotations[pose.frame], &light_rotations[pose.next_frame], pose.blend);
    sr_3d_light_t light;
    sr_3d_transform_from_placement(&light.transform, &light_placement);
    sr_fixed_t color[3];
    sr_3d_linear_interpolate(color, light_colors[pose.frame], light_colors[pose.next_frame], pose.blend, 3);
    light.color.r = color[0];
    light.color.g = color[1];
    light.color.b = color[2];

    // Every mesh into the list, back to front, while the last frame may still be being sent.
    instance_count = 0;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    add_instance(&floor_mesh, &model);
    // The dust: its specks out round the crate's base, shrinking as they go.
    if (dust_rising)
    {
        sr_3d_animator_pose(&dust_animator, &pose);
        sr_fixed_t dust[2];
        sr_3d_linear_interpolate(dust, dust_keys[pose.frame], dust_keys[pose.next_frame], pose.blend, 2);
        for (int32_t i = 0; i < DUST_SPECKS && dust[1] > 0; ++i)
        {
            const sr_3d_placement_t speck = { { SR_FIXED_MUL(dust[0], speck_cos[i]), 0, SR_FIXED_MUL(dust[0], speck_sin[i]) },
                                              { 0, 0, 0, SR_3D_QUATERNION_ONE }, { dust[1], dust[1], dust[1] } };
            sr_3d_transform_from_placement(&model, &speck);
            add_instance(&dust_mesh, &model);
        }
    }
    // The cube at half size, its base at the crate's position.
    sr_3d_transform_from_placement(&model, &crate);
    sr_3d_transform_scale(&model, SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2);
    sr_3d_transform_translate(&model, 0, SR_FIXED_1, 0);
    add_instance(&crate_mesh, &model);
    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_3d_triangle_list_clear(triangles);
    sr_3d_prepare_meshes(triangles, backbuffer, NULL, &camera, &light, instances, instance_count);

    sr_display_wait(display);
    backbuffer = display->backbuffer;
    sr_clear(backbuffer, sr_pack_pixel(28, 30, 40));
    sr_3d_draw_triangle_list(triangles, backbuffer);
    draw_overlay(backbuffer);
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_triangle_list_destroy(triangles);
    triangles = NULL;
}

// A tap: on the crate, the next reaction; elsewhere, the light still or turning.
static void tap(int32_t x, int32_t y)
{
    if (on_crate(x, y)) { react(); }
    else { light_animator.paused = !light_animator.paused; }
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
    case APP_EVENT_KEY_UP:
    {
        const bool down = event->type == APP_EVENT_KEY_DOWN;
        if (event->key.key == APP_KEY_LEFT || event->key.key == APP_KEY_BUTTON_1) { press_button(0, down); }
        else if (event->key.key == APP_KEY_RIGHT || event->key.key == APP_KEY_BUTTON_1 + 1) { press_button(1, down); }
        break;
    }
    case APP_EVENT_UNFOCUSED:
        buttons[0].down = false;
        buttons[1].down = false;
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { tap(event->mouse_button.x, event->mouse_button.y); }
        break;
    case APP_EVENT_TOUCH_DOWN:
        if (event->touch.finger == 0) { pointer.down = true; pointer.x = event->touch.x; pointer.y = event->touch.y; }
        break;
    case APP_EVENT_TOUCH_UP:
        if (event->touch.finger == 0 && pointer.down) { pointer.down = false; tap(pointer.x, pointer.y); }
        break;
    case APP_EVENT_TOUCH_CANCEL:
        if (event->touch.finger == 0) { pointer.down = false; }
        break;
    case APP_EVENT_RESIZED:
        resize(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        platform_quit();
        break;
    default:
        break;
    }
}

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define SR_3D_IMPLEMENTATION
#include "sr_3d.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
#define CUBE_IMPLEMENTATION
#include "cube.h"
