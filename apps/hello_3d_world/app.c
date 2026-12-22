// The least an app does to draw a mesh with sr_3d, the same on every platform: a lit cube with
// a colour per face that turns once every 6 seconds, and a line of text. The cube is defined
// here, to show what a mesh is made of; an exported one (apps/content/meshes) is used the same
// way. Build it with an app name after the configuration, such as platforms/macos/run.sh
// release hello_3d_world (see AGENTS.md).
//
// What doesn't change from frame to frame is set up once: in app_init, and again when the
// backbuffer's size changes (APP_EVENT_RESIZED) for what depends on it. A frame only turns the
// cube and draws.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "proggy_clean_8pt_7b.h"
#include "app.h"
#include "platform.h"

// A cube 2 units across with a colour per face. A vertex is a position and a normal, each at
// the same index in its array: each face has 4 vertices of its own, as its corners' normals
// differ from the next face's. Positions take 16 bits, 32768 standing for 2 to the power of the
// mesh's positions_range_log2: with 1, the cube's corners at 1 are 16384. Normals take 8 bits,
// 127 standing for 1. Each face is a triangle strip of its 4 vertices, counter-clockwise from
// outside, and each of its 2 triangles takes the face's colour.
#define ONE 16384
static const int16_t cube_positions[] = {
    -ONE, -ONE, -ONE,   -ONE,  ONE, -ONE,    ONE, -ONE, -ONE,    ONE,  ONE, -ONE,   // back
     ONE, -ONE,  ONE,    ONE,  ONE,  ONE,   -ONE, -ONE,  ONE,   -ONE,  ONE,  ONE,   // front
     ONE,  ONE, -ONE,   -ONE,  ONE, -ONE,    ONE,  ONE,  ONE,   -ONE,  ONE,  ONE,   // top
    -ONE, -ONE, -ONE,    ONE, -ONE, -ONE,   -ONE, -ONE,  ONE,    ONE, -ONE,  ONE,   // bottom
    -ONE, -ONE,  ONE,   -ONE,  ONE,  ONE,   -ONE, -ONE, -ONE,   -ONE,  ONE, -ONE,   // left
     ONE, -ONE, -ONE,    ONE,  ONE, -ONE,    ONE, -ONE,  ONE,    ONE,  ONE,  ONE,   // right
};
static const int8_t cube_normals[] = {
       0,    0, -127,      0,    0, -127,      0,    0, -127,      0,    0, -127,
       0,    0,  127,      0,    0,  127,      0,    0,  127,      0,    0,  127,
       0,  127,    0,      0,  127,    0,      0,  127,    0,      0,  127,    0,
       0, -127,    0,      0, -127,    0,      0, -127,    0,      0, -127,    0,
    -127,    0,    0,   -127,    0,    0,   -127,    0,    0,   -127,    0,    0,
     127,    0,    0,    127,    0,    0,    127,    0,    0,    127,    0,    0,
};
static const uint16_t cube_strips[] = {
    0, 1, 2, 3,     4, 5, 6, 7,     8, 9, 10, 11,   12, 13, 14, 15,     16, 17, 18, 19,     20, 21, 22, 23,
};
static const uint16_t cube_strip_lengths[] = { 4, 4, 4, 4, 4, 4 };
// A palette, red, green, blue and alpha each, and an index into it for each triangle.
static const uint8_t cube_colors[] = {
    255, 80, 80, 255,    80, 255, 80, 255,    80, 80, 255, 255,
    255, 255, 80, 255,   80, 255, 255, 255,   255, 80, 255, 255,
};
static const uint8_t cube_triangle_colors[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5 };
// Lit from the colours: zeros elsewhere are the defaults (back faces culled, smooth shading,
// depth tested and written).
static const sr_3d_material_t cube_material = {
    .diffuse = { SR_FIXED_1 * 4 / 5, SR_FIXED_1 * 4 / 5, SR_FIXED_1 * 4 / 5 },
};
static const sr_3d_submesh_t cube_submesh = {
    .strips = cube_strips, .strips_count = sizeof(cube_strips) / sizeof(cube_strips[0]),
    .strip_lengths = cube_strip_lengths, .strip_lengths_count = sizeof(cube_strip_lengths) / sizeof(cube_strip_lengths[0]),
    .triangle_colors = cube_triangle_colors,
    .material = &cube_material,
};
static const sr_3d_mesh_t cube = {
    .positions = cube_positions, .vertices_count = sizeof(cube_positions) / sizeof(cube_positions[0]) / 3,
    .positions_range_log2 = 1,
    .normals = cube_normals,
    .colors = cube_colors, .colors_count = sizeof(cube_colors) / sizeof(cube_colors[0]) / 4,
    .submeshes = &cube_submesh, .submeshes_count = 1,
    .positions_extents = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
};

static const char text[] = "Hello, 3D world!";
#define TEXT_LENGTH (sizeof(text) - 1)

static sr_display_t* display;
static const sr_font_t* const font = &proggy_clean_8pt_7b;
static int16_t text_width;
static int16_t text_height;
static sr_3d_lighting_t lighting;
static sr_fixed_t tilt_sin;
static sr_fixed_t tilt_cos;

// What depends on the backbuffer's size.
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static int32_t text_x;
static int32_t text_y;

// A depth for every pixel, the camera's viewport and the text's place, for the backbuffer's
// size.
static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL)
    {
        sr_3d_z_buffer_destroy(z_buffer);
    }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(z_buffer != NULL);

    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1, SR_INT32_TO_FIXED(20));

    // Centred near the bottom.
    text_x = (backbuffer->width - text_width) / 2;
    text_y = backbuffer->height - text_height * 2 + font->baseline;
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 320;
    config->height = 240;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    sr_font_text_size(font, TEXT_LENGTH, text, &text_width, &text_height);

    // The camera 7 units back from the cube, which is 2 across: far enough that the cube fits
    // across a portrait panel too.
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(7));

    // A white light from above, to the right and in front. It shines down its -z as a camera
    // looks, so it is aimed as one would be: placed there, looking at the cube. Only its
    // direction matters, not how far away it is.
    lighting.ambient = (sr_3d_color_t){ SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FIXED_1;
    lighting.lights[0].color.b = SR_FIXED_1;
    const sr_fixed_t light_position[3] = { SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(3) };
    const sr_fixed_t cube_centre[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&lighting.lights[0].transform, light_position, cube_centre, up);

    // The cube is tipped 25 degrees towards the camera.
    sr_maths_trig(SR_INT32_TO_FIXED(25), &tilt_sin, &tilt_cos);

    resize(display->backbuffer);
}

void app_frame(void)
{
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // The cube tipped towards the camera, turning about its vertical.
    const sr_fixed_t turn = SR_FIXED_DIV(SR_INT32_TO_FIXED(platform_millis() % 6000), SR_INT32_TO_FIXED(6000));
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_FIXED_MUL(SR_FIXED_360, turn), &sina, &cosa);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_rotate_x(&model, tilt_sin, tilt_cos);
    sr_3d_transform_rotate_y(&model, sina, cosa);

    // The clear and the cube write no pixels until the text is drawn, so they go before the wait
    // for the last frame to be sent, which prepares the cube meanwhile.
    sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(30, 34, 46));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &cube, NULL, &model);
    sr_display_wait(display);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, TEXT_LENGTH, text, (int16_t)text_x, (int16_t)text_y, 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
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
#define PROGGY_CLEAN_8PT_7B_IMPLEMENTATION
#include "proggy_clean_8pt_7b.h"
