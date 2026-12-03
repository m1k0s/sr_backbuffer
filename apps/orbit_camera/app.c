// A camera orbiting a mesh, the same on every platform: the Utah Teapot (from the University of
// Utah, apps/content/meshes/utah_teapot.h) on a floor, seen from a camera that drags round it.
// Build it with an app name after the configuration, such as platforms/macos/run.sh release
// orbit_camera (see AGENTS.md).
//
// The camera is three numbers, how far round (yaw), how far up (pitch) and how far away
// (distance), and sr_3d_transform_look_at places it from them each frame. Input only changes
// those numbers:
// - Dragging (the left mouse button or one finger) turns it round and up, once round for the
//   screen's width; let go mid-drag and it carries on, slowing.
// - Scrolling, or pinching with two fingers, moves it nearer and further. Pinching is untried:
//   no platform reports two fingers yet (the boards' touch controllers report one, and a Mac
//   trackpad's pinch isn't an app event), so it waits for iOS and Android.
// - The arrow keys (a board's buttons: left and right) turn it; Page Up and Page Down move it.
//
// Everything is drawn again every frame over a clear, so the camera can go anywhere. The floor
// and the teapot are prepared into a triangle list before the frame waits for the display, so the
// work overlaps the last frame's send, then the list is drawn in bands on all the platform's
// threads; on a banded display, each triangle only in the bands it reaches.
//
// The frame rate shows at the top right. Frames aren't held to the screen's refresh on a
// desktop, so it shows what a frame costs.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "noto_sans_regular_8pt_7b.h"
// The teapot, as exported (its own red glaze): 6.4 long and 3.15 tall, its base at y = 0.
#include "utah_teapot.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>

// A floor 12 units square under it, one strip facing up, a colour at each corner. Its
// positions reach from -8 to 8 (a range of 2^3), so 6 is 6 / 8 of 32768. Its normal's 127 is 1.
#define FLOOR_RANGE_LOG2 3
#define FLOOR_EDGE SR_3D_FIXED_TO_POSITION(6 * SR_FIXED_1, FLOOR_RANGE_LOG2)
static const int16_t floor_positions[] = {
    -FLOOR_EDGE, 0, -FLOOR_EDGE,    -FLOOR_EDGE, 0, FLOOR_EDGE,
     FLOOR_EDGE, 0, -FLOOR_EDGE,     FLOOR_EDGE, 0, FLOOR_EDGE,
};
static const int8_t floor_normals[] = { 0, 127, 0 };
static const uint8_t floor_colors[] = {
    70, 90, 120, 255,    110, 140, 170, 255,    90, 110, 140, 255,    140, 170, 200, 255,
};
static const sr_3d_vertex_t floor_strip[] = {
    // { position, normal, texture coordinate (none), colour }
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
    .normals = floor_normals, .normals_count = 3,
    .colors = floor_colors, .colors_count = sizeof(floor_colors) / sizeof(floor_colors[0]),
    .submeshes = &floor_submesh, .submeshes_count = 1,
    .positions_extents = { 6 * SR_FIXED_1, 0, 6 * SR_FIXED_1 },
};

static const char text[] = "Drag to turn, scroll to zoom";
#define TEXT_LENGTH (sizeof(text) - 1)

// What the camera looks at, the teapot's middle, and how far it can be from it.
static const sr_fixed_t target[3] = { 0, SR_FLOAT_TO_FIXED(1.575f), 0 };
#define DISTANCE_MIN SR_INT32_TO_FIXED(5)
#define DISTANCE_MAX SR_INT32_TO_FIXED(30)
// How far up it can look from: short of straight down or up, where up is the way it looks.
#define PITCH_MAX SR_INT32_TO_FIXED(80)

static sr_display_t* display;
static const sr_font_t* font;
static int16_t text_width;
static int16_t text_height;
static sr_3d_light_t light;

// What depends on the backbuffer's size.
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static sr_3d_triangle_list_t* triangles;
static sr_3d_mesh_instance_t instances[2];  // the floor first, then the teapot
static int32_t text_x;
static int32_t text_y;

// The camera: degrees round and up, and how far away. Turning carries on at turn_speed
// (degrees a second, across and up) once a drag lets go.
static sr_fixed_t yaw = SR_INT32_TO_FIXED(30);
static sr_fixed_t pitch = SR_INT32_TO_FIXED(20);
static sr_fixed_t distance = SR_INT32_TO_FIXED(12);
static sr_fixed_t turn_speed[2];

// The input: which keys are down, the drag (where it was, and how far it has gone since the
// last frame), and the fingers down for a pinch.
static bool keys[APP_KEY_COUNT];
static bool dragging;
static int32_t drag_x, drag_y;
static int32_t drag_dx, drag_dy;
static struct
{
    bool down;
    int32_t x, y;
} fingers[2];
static uint32_t last_ms;

// Frames a second, counted over FPS_PERIOD_US: frames drawn and microseconds since the count
// began, and the last count's rate.
#define FPS_PERIOD_US 500000u
static uint32_t last_us;
static uint32_t fps_frames;
static uint32_t fps_us;
static int32_t fps;

// The rate as text, formatted and measured only when it changes (snprintf and
// sr_font_text_size every frame cost a board noticeably), -1 for nothing yet; and where it goes,
// its right edge inside the screen's safe area.
static int32_t fps_shown = -1;
static char fps_text[16];
static uint32_t fps_length;
static int16_t fps_width;
static int32_t fps_right;
static int32_t fps_y;

// A depth for every pixel, the camera's viewport and the text's place, for the backbuffer's
// size.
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
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(50), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 4, SR_INT32_TO_FIXED(60));

    // Centred near the bottom.
    text_x = (backbuffer->width - text_width) / 2;
    text_y = backbuffer->height - text_height * 2 + font->baseline;

    // Half a line in from the safe area's top right corner.
    platform_screen_t screen;
    platform_screen(&screen);
    fps_right = backbuffer->width - screen.inset_right - font->y_advance / 2;
    fps_y = screen.inset_top + font->y_advance / 2 + font->baseline;
}

// Turns the camera by degrees across and up, keeping it short of looking straight down or up.
static void turn(sr_fixed_t across, sr_fixed_t up)
{
    yaw = (yaw - across) % SR_FIXED_360;
    pitch += up;
    if (pitch > PITCH_MAX) { pitch = PITCH_MAX; } else if (pitch < -PITCH_MAX) { pitch = -PITCH_MAX; }
}

// Moves the camera nearer (scale under 1) or further (over 1), within its range.
static void zoom(sr_fixed_t scale)
{
    distance = SR_FIXED_MUL(distance, scale);
    if (distance < DISTANCE_MIN) { distance = DISTANCE_MIN; } else if (distance > DISTANCE_MAX) { distance = DISTANCE_MAX; }
}

// The distance between the two fingers, in eighths of a pixel's worth of sr_fixed_t: a square
// root, with no libm, as n / sqrt(n).
static sr_fixed_t finger_spread(void)
{
    const int32_t dx = (fingers[1].x - fingers[0].x) / 8;
    const int32_t dy = (fingers[1].y - fingers[0].y) / 8;
    const sr_fixed_t n = SR_INT32_TO_FIXED(dx * dx + dy * dy);
    return n == 0 ? 0 : SR_FIXED_MUL(n, sr_maths_reciprocal_sqrt(n));
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 480;
    config->height = 320;
    config->resize = APP_RESIZE_FOLLOW;
    // As fast as frames can be drawn, so the frame rate shows what a frame costs (desktop).
    config->vsync = false;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    font = noto_sans_regular_8pt_7b();
    sr_font_text_size(font, TEXT_LENGTH, text, &text_width, &text_height);

    // A white light from above, to the right and in front, fixed in the world as the camera
    // goes round.
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    const sr_fixed_t light_position[3] = { 3 * SR_FIXED_1, 6 * SR_FIXED_1, 4 * SR_FIXED_1 };
    const sr_fixed_t origin[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&light.transform, light_position, origin, up);

    // Two bands for each of the platform's threads: enough to even out the load.
    triangles = sr_3d_triangle_list_create(display->backbuffer->allocator, (uint16_t)(platform_thread_count() * 2));
    assert(triangles != NULL);

    resize(display->backbuffer);
    last_ms = platform_millis();
    last_us = platform_micros();
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    uint32_t ms = now - last_ms;
    last_ms = now;
    if (ms > 100) { ms = 100; }
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;

    // Frames a second, in microseconds: a frame can take less than a millisecond.
    const uint32_t now_us = platform_micros();
    const uint32_t us = now_us - last_us;
    last_us = now_us;
    ++fps_frames;
    fps_us += us;
    if (fps_us >= FPS_PERIOD_US)
    {
        fps = (int32_t)(((uint64_t)fps_frames * 1000000u + fps_us / 2) / fps_us);
        fps_frames = 0;
        fps_us = 0;
    }
    if (fps != fps_shown)
    {
        const int length = snprintf(fps_text, sizeof(fps_text), "%d fps", (int)fps);
        fps_length = length < 0 ? 0 : (uint32_t)length < sizeof(fps_text) ? (uint32_t)length : (uint32_t)sizeof(fps_text) - 1;
        int16_t height;
        sr_font_text_size(font, fps_length, fps_text, &fps_width, &height);
        fps_shown = fps;
    }

    // A drag turns the camera by as far as it went, once round for the screen's width, and
    // sets the speed it carries on at once let go. Without one, that speed slows, by about
    // a quarter every tenth of a second. Held keys turn and zoom at a steady speed.
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    if (dragging)
    {
        const sr_fixed_t across = (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dx) * 360 / backbuffer->width);
        const sr_fixed_t up = (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dy) * 360 / backbuffer->width);
        turn(across, up);
        if (ms > 0)
        {
            // Smoothed, as a frame can see no movement at all.
            turn_speed[0] = (turn_speed[0] + SR_FIXED_DIV(across, seconds)) / 2;
            turn_speed[1] = (turn_speed[1] + SR_FIXED_DIV(up, seconds)) / 2;
        }
    }
    else
    {
        turn(SR_FIXED_MUL(turn_speed[0], seconds), SR_FIXED_MUL(turn_speed[1], seconds));
        const sr_fixed_t slow = SR_FIXED_1 - SR_FIXED_MUL(seconds, SR_FLOAT_TO_FIXED(2.5f));
        turn_speed[0] = SR_FIXED_MUL(turn_speed[0], slow);
        turn_speed[1] = SR_FIXED_MUL(turn_speed[1], slow);
    }
    drag_dx = 0;
    drag_dy = 0;
    const sr_fixed_t key_turn = SR_FIXED_MUL(SR_INT32_TO_FIXED(90), seconds);
    if (keys[APP_KEY_LEFT] || keys[APP_KEY_BUTTON_1]) { turn(-key_turn, 0); }
    if (keys[APP_KEY_RIGHT] || keys[APP_KEY_BUTTON_1 + 1]) { turn(key_turn, 0); }
    if (keys[APP_KEY_UP]) { turn(0, key_turn); }
    if (keys[APP_KEY_DOWN]) { turn(0, -key_turn); }
    if (keys[APP_KEY_PAGE_UP]) { zoom(SR_FIXED_1 - seconds); }
    if (keys[APP_KEY_PAGE_DOWN]) { zoom(SR_FIXED_1 + seconds); }

    // The camera on a sphere round the target, looking at it.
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

    // Wait until the last frame has been sent, then draw this one.
    // The meshes into the list while the last frame may still be being sent, then the wait.
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    memset(instances, 0, sizeof(instances));
    instances[0].mesh = &floor_mesh;
    instances[0].model = model;
    instances[1].mesh = utah_teapot_mesh();
    instances[1].model = model;
    sr_3d_z_buffer_clear(z_buffer);
    sr_3d_triangle_list_clear(triangles);
    sr_3d_prepare_meshes(triangles, display->backbuffer, z_buffer, &camera, &light, instances, 2);

    sr_display_wait(display);
    sr_backbuffer_t* target_backbuffer = display->backbuffer;
    sr_clear(target_backbuffer, sr_pack_pixel(30, 34, 46));
    sr_3d_draw_triangle_list(triangles, target_backbuffer);
    sr_draw_text(target_backbuffer, SR_CLIP_CHECKED_NONE, TEXT_LENGTH, text, (int16_t)text_x, (int16_t)text_y, 0, 0, font, SR_PIXEL_WHITE);
    sr_draw_text(target_backbuffer, SR_CLIP_CHECKED_NONE, fps_length, fps_text, (int16_t)(fps_right - fps_width), (int16_t)fps_y, 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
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
        keys[event->key.key] = event->type == APP_EVENT_KEY_DOWN;
        break;
    case APP_EVENT_UNFOCUSED:
        // Keys down now won't report going up.
        for (int32_t i = 0; i < APP_KEY_COUNT; ++i) { keys[i] = false; }
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT)
        {
            dragging = true;
            drag_x = event->mouse_button.x;
            drag_y = event->mouse_button.y;
        }
        break;
    case APP_EVENT_MOUSE_MOVE:
        if (dragging)
        {
            drag_dx += event->mouse_move.x - drag_x;
            drag_dy += event->mouse_move.y - drag_y;
            drag_x = event->mouse_move.x;
            drag_y = event->mouse_move.y;
        }
        break;
    case APP_EVENT_MOUSE_UP:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { dragging = false; }
        break;
    case APP_EVENT_SCROLL:
        // A line nearer or further is a tenth of the distance. The platform reports lines as
        // a float: this is the one place the app takes one.
        zoom(SR_FIXED_1 - SR_FLOAT_TO_FIXED(event->scroll.dy) / 10);
        break;
    case APP_EVENT_TOUCH_DOWN:
    case APP_EVENT_TOUCH_MOVE:
    {
        // One finger drags; a second pinches instead, from the spread they had to the one
        // they have.
        const uint32_t f = event->touch.finger;
        if (f > 1) { break; }
        const sr_fixed_t spread = fingers[0].down && fingers[1].down ? finger_spread() : 0;
        if (f == 0 && !fingers[1].down)
        {
            if (event->type == APP_EVENT_TOUCH_MOVE && fingers[0].down)
            {
                drag_dx += event->touch.x - fingers[0].x;
                drag_dy += event->touch.y - fingers[0].y;
            }
            dragging = true;
        }
        fingers[f].down = true;
        fingers[f].x = event->touch.x;
        fingers[f].y = event->touch.y;
        if (fingers[0].down && fingers[1].down)
        {
            dragging = false;
            const sr_fixed_t now_spread = finger_spread();
            if (spread > 0 && now_spread > 0) { zoom(SR_FIXED_DIV(spread, now_spread)); }
        }
        break;
    }
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        if (event->touch.finger <= 1)
        {
            // The drag stops; a finger left down drags again from where it is when it moves.
            fingers[event->touch.finger].down = false;
            dragging = false;
        }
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
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
#define UTAH_TEAPOT_IMPLEMENTATION
#include "utah_teapot.h"
