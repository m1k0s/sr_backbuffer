// An animated character's clips, the same on every platform: character-male-g from Mini Characters
// 2.0 by Kenney (www.kenney.nl, CC0: apps/content/meshes/kenney_mini_characters_license.txt), baked
// by mesh_3d_unity_exporter into apps/content/meshes/character_male_g.h, on a floor, with the
// camera turning slowly round it. It shows what sr_3d_animation_pose() and the pose's blend do, and
// checks an export clip by clip. Build it with an app name after the configuration, such as
// platforms/macos/run.sh release animation_viewer (see AGENTS.md).
//
// Two buttons do everything (a desktop's left and right arrow keys):
// - Button 1: a tap blends into the next clip over TRANSITION_TIME; held, the previous clip,
//   then one more every HOLD_MS.
// - Button 2: a tap changes how it plays: normal, quarter speed, or key frames alone, without
//   the blend between them. Held, it pauses, and the camera stops; then each button's tap steps
//   a key frame back or forward. Held again, it plays.
// With touch, or a mouse, as well:
// - The text line at the top is button 2, tapped or held: a board with one button (the
//   Waveshare's BOOT) has the second there.
// - Dragging turns the camera round and up; scrolling or pinching moves it nearer.
// - The strip of clip names along the bottom: a tap blends into a clip, and dragging scrolls it.
// - The timeline above the strip: pressing or dragging anywhere in its band scrubs the clip,
//   paused.
// - A tap on the character plays ONE_OFF_CLIP once, then blends back.
//
// The line at the top says the clip, the key frame it's on of how many, and how it plays, with
// a bar for the blend from that key frame to the next, and the frames drawn a second at its right.
//
// An animator (sr_3d_animator_t) plays the clips: it blends into another clip in step, at the
// same point of its cycle, so the feet carry on where they were, and it slows and pauses. The app
// keeps only what the viewer adds: the key frames alone, stepping, scrubbing, and the one-off.
//
// Each frame prepares its meshes into a triangle list before it waits for the display, so the work
// overlaps the last frame's send, then draws the list in bands on all the platform's threads. On
// a banded display that also files each triangle under only the bands it reaches, where drawing a
// mesh straight away goes through all of it in every band its box reaches.
//
// Everything is laid out from the backbuffer's size, inside the screen's safe area (a board's
// rounded corners), so it works at any size and on a banded display: the text is Free Sans from
// SMALL_HEIGHT rows up, and the smaller Minogram below. Nothing is allocated after a resize.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "minogram_6x10.h"
#include "free_sans_9pt_7b.h"
#include "app.h"
#include "platform.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// The character, with its clip enum and names.
#include "character_male_g.h"

static const char* const clip_names[CHARACTER_MALE_G_CLIP_COUNT] = { CHARACTER_MALE_G_CLIP_NAMES };

#define FIRST_CLIP CHARACTER_MALE_G_CLIP_IDLE
#define ONE_OFF_CLIP CHARACTER_MALE_G_CLIP_EMOTE_YES

// How long a blend into another clip takes, how long a button is held before it counts as held
// (and repeats), and how long a clip that doesn't loop holds its last frame before it starts
// again.
#define TRANSITION_TIME SR_FLOAT_TO_FIXED(0.2f)
#define HOLD_MS 500
#define END_HOLD_TIME SR_FIXED_1

// Below this many rows, the text is in the smaller font.
#define SMALL_HEIGHT 240

// How far a press moves before it's a drag rather than a tap, in pixels.
#define TAP_SLOP 6

// A floor 2.5 units square under the character, which is 0.67 tall with its feet at y = 0. Its
// positions reach from -2 to 2 (a range of 2^1).
#define FLOOR_RANGE_LOG2 1
#define FLOOR_EDGE SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.25f), FLOOR_RANGE_LOG2)
static const int16_t floor_positions[] = {
    -FLOOR_EDGE, 0, -FLOOR_EDGE,    -FLOOR_EDGE, 0, FLOOR_EDGE,
     FLOOR_EDGE, 0, -FLOOR_EDGE,     FLOOR_EDGE, 0, FLOOR_EDGE,
};
static const int8_t floor_normals[] = { 0, 127, 0 };
static const uint8_t floor_colors[] = {
    70, 90, 120, 255,    110, 140, 170, 255,    90, 110, 140, 255,    140, 170, 200, 255,
};
static const sr_3d_vertex_t floor_strip[] = {
    { 0, 0, 0, 0 }, { 1, 0, 0, 1 }, { 2, 0, 0, 2 }, { 3, 0, 0, 3 },
};
static const uint16_t floor_strip_lengths[] = { 4 };
// The floor is drawn first and with no depth, as test_3d_scene draws its floor: nothing is ever
// under it (the character stands on it, and from below it faces away and isn't drawn), so the
// character drawn after it covers it correctly, and the z-buffer is only touched where the
// character is. It covers most of the screen, so its depth was most of the frame's.
static const sr_3d_material_t floor_material = {
    .ambient = { SR_FIXED_1 / 3, SR_FIXED_1 / 3, SR_FIXED_1 / 3 },
    .diffuse = { SR_FIXED_1 * 2 / 3, SR_FIXED_1 * 2 / 3, SR_FIXED_1 * 2 / 3 },
    .alpha = SR_FIXED_1,
    .depth_mode = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF,
};
static const sr_3d_submesh_t floor_submesh = {
    .strips = floor_strip, .strips_count = 4,
    .strip_lengths = floor_strip_lengths, .strip_lengths_count = 1,
    .material = &floor_material,
};
static const sr_3d_mesh_t floor_mesh = {
    .positions = floor_positions, .positions_count = sizeof(floor_positions) / sizeof(floor_positions[0]),
    .positions_range_log2 = FLOOR_RANGE_LOG2,
    .positions_extents = { SR_FLOAT_TO_FIXED(1.25f), 0, SR_FLOAT_TO_FIXED(1.25f) },
    .normals = floor_normals, .normals_count = 3,
    .colors = floor_colors, .colors_count = sizeof(floor_colors) / sizeof(floor_colors[0]),
    .submeshes = &floor_submesh, .submeshes_count = 1,
};

// What the camera looks at, the character's middle, and its half-sizes about it for the tap
// test; how far the camera can be from it, and how far up it can look from.
static const sr_fixed_t target[3] = { 0, SR_FLOAT_TO_FIXED(0.34f), 0 };
#define CHARACTER_HALF_WIDTH SR_FLOAT_TO_FIXED(0.4f)
#define CHARACTER_HALF_HEIGHT SR_FLOAT_TO_FIXED(0.36f)
#define DISTANCE_MIN SR_FLOAT_TO_FIXED(0.8f)
#define DISTANCE_MAX SR_INT32_TO_FIXED(6)
#define PITCH_MAX SR_INT32_TO_FIXED(80)
// Degrees a second the camera turns by itself while playing.
#define TURN_SPEED SR_INT32_TO_FIXED(12)

typedef enum
{
    MODE_NORMAL,
    MODE_QUARTER,   // a quarter of the speed
    MODE_KEYS,      // the nearer key frame alone, without the blend
    MODE_COUNT
} play_mode_t;
static const char* const mode_names[MODE_COUNT] = { "normal", "1/4 speed", "key frames" };

static sr_display_t* display;
static const sr_font_t* font;
static const sr_3d_mesh_t* character;
static sr_3d_light_t light;
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
// The floor and the character, prepared into a triangle list each frame before the display is
// waited for, then drawn in two bands per thread (see apps/animated_crate).
static sr_3d_triangle_list_t* triangles;
static sr_3d_mesh_instance_t instances[2];

// The camera: degrees round and up, and how far away. It starts in front of the character,
// which faces -z.
static sr_fixed_t yaw = SR_INT32_TO_FIXED(200);
static sr_fixed_t pitch = SR_INT32_TO_FIXED(12);
static sr_fixed_t distance = SR_FLOAT_TO_FIXED(2.2f);

// What plays, and how. A clip that doesn't loop holds its end for END_HOLD_TIME (end_held so far)
// before it starts again.
static sr_3d_animator_t animator;
static play_mode_t mode = MODE_NORMAL;
static sr_fixed_t end_held;
// Whether ONE_OFF_CLIP is playing once, and the clip to blend back into after it.
static bool one_off;
static int32_t return_clip;

// The buttons: whether each is down, since when, and how many times its hold has acted.
typedef struct
{
    bool down;
    uint32_t down_ms;
    uint32_t holds;
} button_t;
static button_t buttons[2];

// The pointer (the mouse, or the first finger) from where it went down, and a second finger for
// a pinch. What it went down on decides what it does.
typedef enum
{
    POINTER_VIEW,
    POINTER_LINE,       // the text line at the top, which is button 2
    POINTER_STRIP,
    POINTER_TIMELINE
} pointer_target_t;
static struct
{
    bool down;
    bool moved;
    pointer_target_t target;
    int32_t start_x, start_y;
    int32_t x, y;
} pointer;
static struct
{
    bool down;
    int32_t x, y;
} second_finger;

// What depends on the backbuffer's size: the safe area's edges (left and top inclusive, right and
// bottom exclusive), the text line at the top, the timeline and the strip of clip names at the
// bottom. The names lie side by side from strip_x, name_x apart, strip_scroll pixels scrolled.
static struct
{
    int32_t width, height;
    int32_t left, top, right, bottom;
    int32_t line_height;
    int32_t strip_x;
    int32_t name_gap;
    int32_t timeline_x, timeline_y, timeline_width, timeline_height;
    int32_t timeline_top;     // the top of its band, which a finger can press anywhere along
    int32_t strip_y, strip_height;
} layout;
static int32_t name_x[CHARACTER_MALE_G_CLIP_COUNT + 1];
static uint32_t name_length[CHARACTER_MALE_G_CLIP_COUNT];

// A line of the overlay, formatted and measured only when what it shows changes, not every
// frame: snprintf and sr_font_text_size each frame cost the demo noticeably. shown packs what
// it shows, -1 for nothing yet (and after a resize, which can change the font).
typedef struct
{
    int32_t shown;
    char text[64];
    uint32_t length;
    int16_t width;
} text_line_t;
static text_line_t status_line;
static text_line_t fps_line;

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
static int32_t strip_scroll;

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

// A key frame's time in a clip, from its start, for key 0 to frames_count (frames_count: a looping
// clip's duration).
static sr_fixed_t key_time(const sr_3d_animation_clip_t* c, uint32_t key)
{
    if (c->frame_times != NULL) { return c->frame_times[key]; }
    return SR_FIXED_DIV(SR_INT32_TO_FIXED((int32_t)key), c->frames_per_second);
}

// How long a clip takes: to come round to its first frame if it loops, to its last otherwise.
static sr_fixed_t clip_duration(const sr_3d_animation_clip_t* c)
{
    return key_time(c, c->loops ? c->frames_count : c->frames_count - 1u);
}

// Whether a blend into the clip is under way.
static bool blending(void)
{
    return animator.blend_duration > 0;
}

// The pose drawn this frame, the animator's. Key frames alone show the nearer of its two.
static void current_pose(sr_3d_pose_t* pose)
{
    sr_3d_animator_pose(&animator, pose);
    if (mode == MODE_KEYS)
    {
        if (pose->blend >= SR_FIXED_1 / 2) { pose->frame = pose->next_frame; }
        pose->next_frame = pose->frame;
        pose->blend = 0;
    }
}

// The key frame the character is nearest, of the whole mesh's.
static uint16_t held_frame(void)
{
    sr_3d_pose_t pose;
    current_pose(&pose);
    return pose.blend < SR_FIXED_1 / 2 ? pose.frame : pose.next_frame;
}

// Keeps the strip scrolled so that the clip's name is on the screen, within the safe area and a
// line's height in from its right edge.
static void show_in_strip(int32_t c)
{
    const int32_t left = layout.strip_x + name_x[c] - strip_scroll;
    const int32_t right = layout.strip_x + name_x[c + 1] - strip_scroll;
    if (left < layout.strip_x) { strip_scroll -= layout.strip_x - left; }
    if (right > layout.right - layout.line_height) { strip_scroll += right - (layout.right - layout.line_height); }
    if (strip_scroll < 0) { strip_scroll = 0; }
}

// Plays another clip, blending into it unless paused (a paused blend would never end).
static void start_clip(int32_t next, uint32_t flags)
{
    sr_3d_animator_play(&animator, (uint32_t)next, animator.paused ? 0 : TRANSITION_TIME, flags);
    end_held = 0;
    show_in_strip(next);
}

static void change_clip(int32_t step)
{
    one_off = false;
    start_clip((animator.clip + step + CHARACTER_MALE_G_CLIP_COUNT) % CHARACTER_MALE_G_CLIP_COUNT, SR_3D_PLAY_IN_STEP);
}

// Steps a key frame forward or back while paused, round a looping clip and to its ends otherwise.
static void step_key(int32_t step)
{
    const sr_3d_animation_clip_t* c = &character->clips[animator.clip];
    int32_t key = (int32_t)held_frame() - c->first_frame + step;
    const int32_t count = c->frames_count;
    if (c->loops) { key = (key + count) % count; }
    else if (key < 0) { key = 0; }
    else if (key >= count) { key = count - 1; }
    sr_3d_animator_seek(&animator, key_time(c, (uint32_t)key));
}

// Moves time on by a frame's seconds, at the mode's speed: the one-off then hands back, and a clip
// that doesn't loop starts again after holding its end.
static void play(sr_fixed_t seconds)
{
    animator.speed = mode == MODE_QUARTER ? SR_FIXED_1 / 4 : SR_FIXED_1;
    const uint32_t events = sr_3d_animator_advance(&animator, seconds);
    if (one_off && (events & SR_3D_ANIMATOR_FINISHED) != 0)
    {
        one_off = false;
        start_clip(return_clip, SR_3D_PLAY_IN_STEP);
        return;
    }
    if (animator.paused || !sr_3d_animator_finished(&animator)) { return; }
    end_held += seconds;
    if (end_held >= END_HOLD_TIME)
    {
        end_held = 0;
        sr_3d_animator_seek(&animator, 0);
    }
}

static void turn(sr_fixed_t across, sr_fixed_t up)
{
    yaw = (yaw - across) % SR_FIXED_360;
    pitch += up;
    if (pitch > PITCH_MAX) { pitch = PITCH_MAX; } else if (pitch < -PITCH_MAX) { pitch = -PITCH_MAX; }
}

static void zoom(sr_fixed_t scale)
{
    distance = SR_FIXED_MUL(distance, scale);
    if (distance < DISTANCE_MIN) { distance = DISTANCE_MIN; } else if (distance > DISTANCE_MAX) { distance = DISTANCE_MAX; }
}

// The distance between the pointer and the second finger, in eighths of a pixel's worth of
// sr_fixed_t: a square root, with no libm, as n / sqrt(n).
static sr_fixed_t finger_spread(void)
{
    const int32_t dx = (second_finger.x - pointer.x) / 8;
    const int32_t dy = (second_finger.y - pointer.y) / 8;
    const sr_fixed_t n = SR_INT32_TO_FIXED(dx * dx + dy * dy);
    return n == 0 ? 0 : SR_FIXED_MUL(n, sr_maths_reciprocal_sqrt(n));
}

static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL)
    {
        sr_3d_z_buffer_destroy(z_buffer);
    }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
    assert(z_buffer != NULL);

    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(40), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 16, SR_INT32_TO_FIXED(20));

    font = backbuffer->height >= SMALL_HEIGHT ? free_sans_9pt_7b() : minogram_6x10();

    // The names side by side, two spaces' width apart.
    int16_t space_width, height;
    sr_font_text_size(font, 2, "  ", &space_width, &height);
    name_x[0] = 0;
    for (int32_t c = 0; c < CHARACTER_MALE_G_CLIP_COUNT; ++c)
    {
        int16_t width;
        name_length[c] = (uint32_t)strlen(clip_names[c]);
        sr_font_text_size(font, name_length[c], clip_names[c], &width, &height);
        name_x[c + 1] = name_x[c] + width + space_width;
    }
    layout.name_gap = space_width;
    status_line.shown = -1;
    fps_line.shown = -1;

    platform_screen_t screen;
    platform_screen(&screen);
    layout.width = backbuffer->width;
    layout.height = backbuffer->height;
    layout.left = screen.inset_left;
    layout.top = screen.inset_top;
    layout.right = layout.width - screen.inset_right;
    layout.bottom = layout.height - screen.inset_bottom;
    layout.line_height = font->y_advance;
    layout.strip_x = layout.left + layout.line_height / 2;
    layout.strip_height = layout.line_height + 4;
    layout.strip_y = layout.bottom - layout.strip_height;
    // Two lines tall: a finger is wider than a line of text on a board's dense panel.
    layout.timeline_top = layout.strip_y - 2 * layout.line_height;
    layout.timeline_height = layout.line_height;
    layout.timeline_x = layout.left + layout.line_height;
    layout.timeline_width = layout.right - layout.left - 2 * layout.line_height;
    layout.timeline_y = layout.timeline_top + layout.line_height;
    strip_scroll = 0;
    show_in_strip(animator.clip);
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
    character = character_male_g_mesh();
    sr_3d_animator_init(&animator, character->clips, character->clips_count, FIRST_CLIP);
    triangles = sr_3d_triangle_list_create(display->backbuffer->allocator, (uint16_t)(platform_thread_count() * 2));
    assert(triangles != NULL);
    assert(character->clips_count == CHARACTER_MALE_G_CLIP_COUNT);

    // From in front of the character, which faces -z, high and to one side.
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    const sr_fixed_t light_position[3] = { -2 * SR_FIXED_1, 5 * SR_FIXED_1, -4 * SR_FIXED_1 };
    const sr_fixed_t origin[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&light.transform, light_position, origin, up);

    resize(display->backbuffer);
    last_us = platform_micros();
}

// Acts on a button held long enough: button 1 goes back a clip each HOLD_MS, button 2 pauses
// or plays once.
static void hold_buttons(uint32_t now)
{
    for (int32_t b = 0; b < 2; ++b)
    {
        button_t* button = &buttons[b];
        if (!button->down || now - button->down_ms < HOLD_MS * (button->holds + 1)) { continue; }
        if (b == 0) { change_clip(-1); }
        else if (button->holds == 0) { animator.paused = !animator.paused; }
        ++button->holds;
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
            button->holds = 0;
        }
        return;
    }
    if (!button->down) { return; }
    button->down = false;
    if (button->holds > 0) { return; }
    // A tap.
    if (animator.paused) { step_key(b == 0 ? -1 : 1); }
    else if (b == 0) { change_clip(1); }
    else { mode = (play_mode_t)((mode + 1) % MODE_COUNT); }
}

// Scrubs the clip to the pointer's place along the timeline, paused.
static void scrub(int32_t x)
{
    const sr_3d_animation_clip_t* c = &character->clips[animator.clip];
    if (x < layout.timeline_x) { x = layout.timeline_x; }
    if (x > layout.timeline_x + layout.timeline_width) { x = layout.timeline_x + layout.timeline_width; }
    animator.paused = true;
    one_off = false;
    sr_3d_animator_seek(&animator, (sr_fixed_t)((int64_t)clip_duration(c) * (x - layout.timeline_x) / layout.timeline_width));
}

// Whether a point is on the character: its box about the screen's centre, where the camera looks,
// sized for the distance.
static bool on_character(int32_t x, int32_t y)
{
    const sr_fixed_t across = SR_FIXED_DIV(SR_FIXED_MUL(SR_FIXED_MUL(CHARACTER_HALF_WIDTH, camera.projection.x_scale), camera.half_width), distance);
    const sr_fixed_t up = SR_FIXED_DIV(SR_FIXED_MUL(SR_FIXED_MUL(CHARACTER_HALF_HEIGHT, camera.projection.y_scale), camera.half_height), distance);
    const sr_fixed_t dx = SR_INT32_TO_FIXED(x) - camera.half_width;
    const sr_fixed_t dy = SR_INT32_TO_FIXED(y) - camera.half_height;
    return dx > -across && dx < across && dy > -up && dy < up;
}

static void pointer_down(int32_t x, int32_t y)
{
    pointer.down = true;
    pointer.moved = false;
    pointer.start_x = pointer.x = x;
    pointer.start_y = pointer.y = y;
    if (y < layout.top + 2 * layout.line_height)
    {
        pointer.target = POINTER_LINE;
        press_button(1, true);
    }
    else if (y >= layout.strip_y) { pointer.target = POINTER_STRIP; }
    else if (y >= layout.timeline_top) { pointer.target = POINTER_TIMELINE; scrub(x); }
    else { pointer.target = POINTER_VIEW; }
}

static void pointer_move(int32_t x, int32_t y)
{
    if (!pointer.down) { return; }
    const int32_t dx = x - pointer.x;
    const int32_t dy = y - pointer.y;
    pointer.x = x;
    pointer.y = y;
    if (x - pointer.start_x > TAP_SLOP || pointer.start_x - x > TAP_SLOP || y - pointer.start_y > TAP_SLOP || pointer.start_y - y > TAP_SLOP)
    {
        pointer.moved = true;
    }
    switch (pointer.target)
    {
    case POINTER_VIEW:
        // Once round for the screen's width.
        turn((sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(dx) * 360 / layout.width),
             (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(dy) * 360 / layout.width));
        break;
    case POINTER_STRIP:
        if (pointer.moved)
        {
            strip_scroll -= dx;
            const int32_t widest = layout.strip_x + name_x[CHARACTER_MALE_G_CLIP_COUNT] - (layout.right - layout.line_height);
            if (strip_scroll > widest) { strip_scroll = widest; }
            if (strip_scroll < 0) { strip_scroll = 0; }
        }
        break;
    case POINTER_TIMELINE:
        scrub(x);
        break;
    case POINTER_LINE:
        break;
    }
}

static void pointer_up(void)
{
    if (!pointer.down) { return; }
    pointer.down = false;
    if (pointer.target == POINTER_LINE)
    {
        press_button(1, false);
        return;
    }
    if (pointer.moved) { return; }
    if (pointer.target == POINTER_STRIP)
    {
        const int32_t x = pointer.x + strip_scroll - layout.strip_x;
        for (int32_t c = 0; c < CHARACTER_MALE_G_CLIP_COUNT; ++c)
        {
            if (x >= name_x[c] && x < name_x[c + 1])
            {
                one_off = false;
                start_clip(c, SR_3D_PLAY_IN_STEP);
                break;
            }
        }
    }
    else if (pointer.target == POINTER_VIEW && on_character(pointer.x, pointer.y) && !one_off)
    {
        return_clip = animator.clip;
        start_clip(ONE_OFF_CLIP, SR_3D_PLAY_ONCE);
        one_off = true;
    }
}

// The text line, the timeline and the strip.
static void draw_overlay(sr_backbuffer_t* backbuffer, const sr_3d_pose_t* pose)
{
    const int32_t clip = animator.clip;
    const bool paused = animator.paused;
    const sr_3d_animation_clip_t* c = &character->clips[clip];
    const int32_t margin = layout.line_height / 2;
    const int32_t text_x = layout.left + margin;
    const int32_t text_y = layout.top + margin;
    const int16_t baseline = (int16_t)(text_y + font->baseline);

    // The clip, the key frame and the mode, and the blend's bar after them.
    const int32_t key = (int32_t)pose->frame - c->first_frame;
    const int32_t shown = blending() ? (1 << 30) | clip : clip | (key << 8) | ((int32_t)mode << 24) | ((int32_t)paused << 26);
    if (shown != status_line.shown)
    {
        if (blending())
        {
            text_line_format(&status_line, shown, "-> %s  blending", clip_names[clip]);
        }
        else
        {
            text_line_format(&status_line, shown, "%s  %d/%u  %s%s", clip_names[clip], (int)(key + 1), (unsigned)c->frames_count,
                             mode_names[mode], paused ? ", paused" : "");
        }
    }
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, status_line.length, status_line.text, (int16_t)text_x, baseline, 0, 0, font, SR_PIXEL_WHITE);
    const int32_t bar_x = text_x + status_line.width + margin;
    const int32_t bar_width = layout.line_height * 3;
    const int32_t bar_height = layout.line_height / 2;
    const int32_t bar_y = text_y + (layout.line_height - bar_height) / 2;
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)bar_x, (int16_t)bar_y, (int16_t)bar_width, (int16_t)bar_height, SR_PIXEL_WHITE);
    // Frames a second at the line's right, or under it where the line reaches that far.
    if (fps != fps_line.shown)
    {
        text_line_format(&fps_line, fps, "%d fps", (int)fps);
    }
    const int32_t fps_x = layout.right - margin - fps_line.width;
    const int32_t fps_baseline = fps_x < bar_x + bar_width + margin ? baseline + layout.line_height : baseline;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, fps_line.length, fps_line.text, (int16_t)fps_x, (int16_t)fps_baseline, 0, 0, font, SR_PIXEL_WHITE);
    const int32_t filled = SR_FIXED_TO_INT32(pose->blend * (bar_width - 2));
    if (filled > 0)
    {
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bar_x + 1), (int16_t)(bar_y + 1), (int16_t)filled, (int16_t)(bar_height - 2), sr_pack_pixel(240, 180, 60));
    }

    // The timeline: its band, the clip's length, a tick at each key frame and a marker at the time.
    const int32_t line_y = layout.timeline_y;
    const sr_pixel_t dim = sr_pack_pixel(140, 150, 170);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 0, (int16_t)layout.timeline_top, (int16_t)layout.width,
                 (int16_t)(layout.strip_y - layout.timeline_top), sr_pack_pixel(34, 38, 52));
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)layout.timeline_x, (int16_t)(line_y - 1),
                 (int16_t)(layout.timeline_width + 1), 3, dim);
    const sr_fixed_t duration = clip_duration(c);
    for (uint32_t k = 0; k <= c->frames_count; ++k)
    {
        if (k == c->frames_count && !c->loops) { break; }
        const int32_t x = duration > 0 ? layout.timeline_x + (int32_t)((int64_t)key_time(c, k) * layout.timeline_width / duration) : layout.timeline_x;
        sr_draw_line_vertical(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)(line_y - layout.line_height / 4), (int16_t)(line_y + layout.line_height / 4), dim);
    }
    if (!blending() && duration > 0)
    {
        sr_fixed_t t = animator.time;
        if (t > duration) { t = duration; }
        const int32_t x = layout.timeline_x + (int32_t)((int64_t)t * layout.timeline_width / duration);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - 2), (int16_t)(line_y - layout.timeline_height / 2),
                     5, (int16_t)layout.timeline_height, sr_pack_pixel(240, 180, 60));
    }

    // The strip of names, the clip's highlighted.
    // Its background reaches the screen's bottom edge, under the safe area.
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 0, (int16_t)layout.strip_y, (int16_t)layout.width, (int16_t)(layout.height - layout.strip_y), sr_pack_pixel(20, 22, 30));
    const int16_t strip_baseline = (int16_t)(layout.strip_y + 2 + font->baseline);
    for (int32_t n = 0; n < CHARACTER_MALE_G_CLIP_COUNT; ++n)
    {
        const int32_t x = layout.strip_x + name_x[n] - strip_scroll;
        if (x + (name_x[n + 1] - name_x[n]) < 0 || x >= layout.width) { continue; }
        if (n == clip)
        {
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - layout.name_gap / 2), (int16_t)layout.strip_y,
                         (int16_t)(name_x[n + 1] - name_x[n]), (int16_t)layout.strip_height, sr_pack_pixel(70, 90, 140));
        }
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, name_length[n], clip_names[n], (int16_t)x, strip_baseline, 0, 0, font,
                     n == clip ? SR_PIXEL_WHITE : dim);
    }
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
    play(seconds);
    if (!animator.paused && !(pointer.down && pointer.target == POINTER_VIEW))
    {
        turn(SR_FIXED_MUL(TURN_SPEED, seconds), 0);
    }

    sr_fixed_t sin_yaw, cos_yaw, sin_pitch, cos_pitch;
    sr_maths_trig(yaw < 0 ? yaw + SR_FIXED_360 : yaw, &sin_yaw, &cos_yaw);
    sr_maths_trig(pitch < 0 ? pitch + SR_FIXED_360 : pitch, &sin_pitch, &cos_pitch);
    const sr_fixed_t level = SR_FIXED_MUL(distance, cos_pitch);  // how far away along the floor
    const sr_fixed_t eye[3] = {
        target[0] + SR_FIXED_MUL(level, sin_yaw),
        target[1] + SR_FIXED_MUL(distance, sin_pitch),
        target[2] + SR_FIXED_MUL(level, cos_yaw),
    };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);

    sr_3d_pose_t pose;
    current_pose(&pose);

    // The floor and the character into the list, the floor first as it has no depth, while the
    // last frame may still be being sent. An instance carries its pose.
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    instances[0].mesh = &floor_mesh;
    instances[0].model = model;
    memset(&instances[0].pose, 0, sizeof(instances[0].pose));
    instances[1].mesh = character;
    instances[1].model = model;
    instances[1].pose = pose;
    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_3d_z_buffer_clear(z_buffer);
    sr_3d_triangle_list_clear(triangles);
    sr_3d_prepare_meshes(triangles, backbuffer, z_buffer, &camera, &light, instances, 2, &platform_run_parallel);

    sr_display_wait(display);
    backbuffer = display->backbuffer;
    sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
    sr_3d_draw_triangle_list(triangles, backbuffer, &platform_run_parallel);
    draw_overlay(backbuffer, &pose);
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_triangle_list_destroy(triangles);
    triangles = NULL;
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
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
        // Keys down now won't report going up: let go without acting.
        buttons[0].down = false;
        buttons[1].down = false;
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { pointer_down(event->mouse_button.x, event->mouse_button.y); }
        break;
    case APP_EVENT_MOUSE_MOVE:
        pointer_move(event->mouse_move.x, event->mouse_move.y);
        break;
    case APP_EVENT_MOUSE_UP:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { pointer_up(); }
        break;
    case APP_EVENT_SCROLL:
        // A line nearer or further is a tenth of the distance. The platform reports lines as
        // a float: this is the one place the app takes one.
        zoom(SR_FIXED_1 - SR_FLOAT_TO_FIXED(event->scroll.dy) / 10);
        break;
    case APP_EVENT_TOUCH_DOWN:
        if (event->touch.finger == 0) { pointer_down(event->touch.x, event->touch.y); }
        else if (event->touch.finger == 1)
        {
            // A second finger pinches instead: the first finger's press does nothing more.
            second_finger.down = true;
            second_finger.x = event->touch.x;
            second_finger.y = event->touch.y;
            if (pointer.down && pointer.target == POINTER_LINE) { buttons[1].down = false; }
            pointer.moved = true;
            pointer.target = POINTER_VIEW;
        }
        break;
    case APP_EVENT_TOUCH_MOVE:
    {
        const sr_fixed_t spread = pointer.down && second_finger.down ? finger_spread() : 0;
        if (event->touch.finger == 0 && !second_finger.down) { pointer_move(event->touch.x, event->touch.y); }
        else if (event->touch.finger == 0) { pointer.x = event->touch.x; pointer.y = event->touch.y; }
        else if (event->touch.finger == 1) { second_finger.x = event->touch.x; second_finger.y = event->touch.y; }
        if (spread > 0)
        {
            const sr_fixed_t now_spread = finger_spread();
            if (now_spread > 0) { zoom(SR_FIXED_DIV(spread, now_spread)); }
        }
        break;
    }
    case APP_EVENT_TOUCH_UP:
        if (event->touch.finger == 0) { pointer_up(); }
        else if (event->touch.finger == 1) { second_finger.down = false; }
        break;
    case APP_EVENT_TOUCH_CANCEL:
        // Undo nothing, but act on nothing either: a press of the line lets go of button 2 unused.
        if (event->touch.finger == 0)
        {
            if (pointer.down && pointer.target == POINTER_LINE) { buttons[1].down = false; }
            pointer.down = false;
        }
        else if (event->touch.finger == 1) { second_finger.down = false; }
        break;
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        resize(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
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
#define FREE_SANS_9PT_7B_IMPLEMENTATION
#include "free_sans_9pt_7b.h"
#define CHARACTER_MALE_G_IMPLEMENTATION
#include "character_male_g.h"
