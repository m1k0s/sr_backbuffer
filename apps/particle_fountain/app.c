// A fountain of particles, the same on every platform: glowing sparks thrown up from a floor that
// fall, swayed by a wind, and change colour as time passes. Tap or click, or press space, for a
// burst of them.
// Build it with an app name after the configuration, such as platforms/macos/run.sh release
// particle_fountain (see AGENTS.md).
//
// An emitter (sr_3d_particles_emitter_t) says how they are
// born and change, a system holds those alive, and sr_3d_draw_sprites draws
// them:
// - The emitter is a constant to start from. The app changes the system's copy of it each frame:
//   its acceleration, which every particle takes, for the wind; and its sprite, which those born
//   from then on take, for the colour.
// - A particle's sprite is an animated sheet, a glow that cools from white to its colour. Its
//   pixels are added to what is behind it (SR_3D_BLEND_ADD), so black adds nothing, and the order
//   the sparks are drawn in doesn't show.
// - The bursts are a second system, with no rate, that sr_3d_particles_burst adds to.
//
// The systems are allocated once, at the start.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "proggy_clean_8pt_7b.h"
#include "app.h"
#include "platform.h"
#include <assert.h>

// A floor 8 units square, one strip facing up, dark at its corners. Its positions reach from -4 to
// 4 (a range of 2^2), less the last step, which 16 bits can't hold.
#define FLOOR_EDGE 32767
static const int16_t floor_positions[] = {
    -FLOOR_EDGE, 0, -FLOOR_EDGE,    -FLOOR_EDGE, 0, FLOOR_EDGE,
     FLOOR_EDGE, 0, -FLOOR_EDGE,     FLOOR_EDGE, 0, FLOOR_EDGE,
};
static const int8_t floor_normals[] = { 0, 127, 0,    0, 127, 0,    0, 127, 0,    0, 127, 0 };
static const uint8_t floor_colors[] = {
    26, 30, 50, 255,    46, 52, 80, 255,    34, 40, 62, 255,    60, 66, 98, 255,
};
static const uint8_t floor_vertex_colors[] = { 0, 1, 2, 3 };
static const uint16_t floor_strip[] = { 0, 1, 2, 3 };
static const uint16_t floor_strip_lengths[] = { 4 };
static const sr_3d_material_t floor_material = {
    .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
};
static const sr_3d_submesh_t floor_submesh = {
    .strips = floor_strip, .strips_count = 4,
    .strip_lengths = floor_strip_lengths, .strip_lengths_count = 1,
    .material = &floor_material,
};
static const sr_3d_mesh_t floor_mesh = {
    .positions = floor_positions, .vertices_count = 4,
    .positions_range_log2 = 2,
    .normals = floor_normals,
    .colors = floor_colors, .colors_count = sizeof(floor_colors) / sizeof(floor_colors[0]) / 4,
    .vertex_colors = floor_vertex_colors,
    .submeshes = &floor_submesh, .submeshes_count = 1,
    .positions_extents = { 4 * SR_FIXED_1, 0, 4 * SR_FIXED_1 },
};

// The sparks' image: a row of frames for each colour, each frame a soft disc that shrinks and turns
// from white to the row's colour.
#define GLOW_SIZE 16
#define GLOW_FRAMES 8
#define GLOW_COLORS 6
static const uint8_t glow_colors[GLOW_COLORS][3] = {
    { 200, 145, 30 }, { 210, 80, 60 }, { 170, 70, 160 }, { 70, 100, 220 }, { 30, 145, 200 }, { 90, 180, 80 },
};
static sr_backbuffer_t* glow_image;
static sr_sprite_frame_t glow_frames[GLOW_COLORS][GLOW_FRAMES];
static sr_sprite_sheet_t glow_sheets[GLOW_COLORS];
static sr_3d_sprite_t glow_sprites[GLOW_COLORS];

// The fountain: 60 sparks a second that live for 2 to 3 seconds, so up to 180 alive.
#define FOUNTAIN_RATE 60
#define FOUNTAIN_CAPACITY (FOUNTAIN_RATE * 3)
static const sr_3d_particles_emitter_t fountain_emitter = {
    .rate = SR_INT32_TO_FIXED(FOUNTAIN_RATE),
    .lifetime = SR_FLOAT_TO_FIXED(2.4f), .lifetime_variation = SR_FLOAT_TO_FIXED(0.4f),
    .velocity = { 0, SR_FLOAT_TO_FIXED(9.5f), 0 },
    .velocity_variation = { SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.7f) },
    .acceleration = { 0, SR_FLOAT_TO_FIXED(-9.8f), 0 },
    .scale_birth = SR_FIXED_1 / 2, .scale_death = SR_FIXED_1, .scale_variation = SR_FIXED_1 / 3,
    .fade_death = 255,
};
// A burst: sparks out in every direction, slowly falling.
#define BURST_SPARKS 40
#define BURST_CAPACITY (BURST_SPARKS * 3)
static const sr_3d_particles_emitter_t burst_emitter = {
    .lifetime = SR_FLOAT_TO_FIXED(1.0f), .lifetime_variation = SR_FLOAT_TO_FIXED(0.3f),
    .velocity_variation = { SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(3) },
    .acceleration = { 0, SR_INT32_TO_FIXED(-3), 0 },
    .scale_birth = SR_FIXED_1, .scale_death = SR_FIXED_1 / 4,
    .fade_death = 200,
};
static sr_3d_particles_t* fountain;
static sr_3d_particles_t* bursts;

// How long each colour lasts, and the wind's sway, side to side: its strength and its period.
#define COLOR_MS 1500u
#define WIND SR_FLOAT_TO_FIXED(2.5f)
#define WIND_PERIOD_MS 6000u

static const char text[] = "Tap for a burst";
#define TEXT_LENGTH (sizeof(text) - 1)

static sr_display_t* display;
static const sr_font_t* const font = &proggy_clean_8pt_7b;
static sr_3d_lighting_t no_lights;
static uint32_t start_ms;
static uint32_t last_ms;

// What depends on the backbuffer's size.
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static int32_t text_x;
static int32_t text_y;

static void resize(const sr_backbuffer_t* backbuffer)
{
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(z_buffer != NULL);

    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(50), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 4, SR_INT32_TO_FIXED(60));

    int16_t text_width;
    int16_t text_height;
    sr_font_text_size(font, TEXT_LENGTH, text, &text_width, &text_height);
    text_x = (backbuffer->width - text_width) / 2;
    text_y = backbuffer->height - text_height * 2 + font->baseline;
}

static void glow_create(sr_allocator_t allocator)
{
    glow_image = sr_pixmap_create(GLOW_SIZE * GLOW_FRAMES, GLOW_SIZE * GLOW_COLORS, NULL, allocator, allocator);
    assert(glow_image != NULL);
    sr_clear(glow_image, SR_PIXEL_BLACK);
    for (int32_t color = 0; color < GLOW_COLORS; ++color)
    {
        for (int32_t frame = 0; frame < GLOW_FRAMES; ++frame)
        {
            // Squared distances from the frame's centre, in half texels.
            const int32_t radius = GLOW_SIZE - frame;
            const int32_t edge = radius * radius;
            for (int32_t i = 0; i < GLOW_SIZE * GLOW_SIZE; ++i)
            {
                const int32_t x = i % GLOW_SIZE;
                const int32_t y = i / GLOW_SIZE;
                const int32_t dx = 2 * x + 1 - GLOW_SIZE;
                const int32_t dy = 2 * y + 1 - GLOW_SIZE;
                const int32_t distance = dx * dx + dy * dy;
                if (distance >= edge) { continue; }
                const int32_t bright = 255 * (edge - distance) / edge;
                uint8_t rgb[3];
                for (int32_t k = 0; k < 3; ++k)
                {
                    const int32_t hot = (230 * (GLOW_FRAMES - 1 - frame) + glow_colors[color][k] * frame) / (GLOW_FRAMES - 1);
                    rgb[k] = (uint8_t)(hot * bright / 255 * bright / 255);
                }
                sr_fill_rect(glow_image, SR_CLIP_CHECKED_NONE, (int16_t)(frame * GLOW_SIZE + x), (int16_t)(color * GLOW_SIZE + y), 1, 1, sr_pack_pixel(rgb[0], rgb[1], rgb[2]));
            }
            // The square round the disc: the black outside it adds nothing, so it isn't drawn.
            const int16_t edge_size = (int16_t)((frame + 1) / 2);
            const int16_t disc_size = (int16_t)(GLOW_SIZE - edge_size * 2);
            glow_frames[color][frame] = (sr_sprite_frame_t){ (int16_t)(frame * GLOW_SIZE + edge_size), (int16_t)(color * GLOW_SIZE + edge_size), disc_size, disc_size, edge_size, edge_size };
        }
        glow_sheets[color] = (sr_sprite_sheet_t){ .image = glow_image, .w = GLOW_SIZE, .h = GLOW_SIZE, .count = GLOW_FRAMES, .frames = glow_frames[color] };
        glow_sprites[color] = (sr_3d_sprite_t){ .sheet = &glow_sheets[color], .size = { SR_FIXED_1 / 2, SR_FIXED_1 / 2 }, .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
    }
}

// A burst round the top of the fountain, in the colour after its own.
static void burst(void)
{
    bursts->emitter.sprite = &glow_sprites[((platform_millis() - start_ms) / COLOR_MS + 1) % GLOW_COLORS];
    bursts->transform.t[1] = SR_INT32_TO_FIXED(4);
    sr_3d_particles_burst(bursts, BURST_SPARKS);
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 480;
    config->height = 320;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    glow_create(display->allocator);
    fountain = sr_3d_particles_create(&fountain_emitter, FOUNTAIN_CAPACITY, 1, display->allocator);
    bursts = sr_3d_particles_create(&burst_emitter, BURST_CAPACITY, 2, display->allocator);
    assert(fountain != NULL && bursts != NULL);
    resize(display->backbuffer);
    start_ms = platform_millis();
    last_ms = start_ms;
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    uint32_t ms = now - last_ms;
    last_ms = now;
    if (ms > 100) { ms = 100; }
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;

    // The wind and the colour, then the particles.
    const uint32_t elapsed = now - start_ms;
    sr_fixed_t sway;
    sr_fixed_t unused;
    sr_maths_trig(SR_INT32_TO_FIXED((int32_t)(elapsed % WIND_PERIOD_MS)) / (int32_t)(WIND_PERIOD_MS / 360u) % SR_FIXED_360, &sway, &unused);
    fountain->emitter.acceleration[0] = SR_FIXED_MUL(WIND, sway);
    fountain->emitter.sprite = &glow_sprites[elapsed / COLOR_MS % GLOW_COLORS];
    sr_3d_particles_advance(fountain, seconds);
    sr_3d_particles_advance(bursts, seconds);

    // The camera goes slowly round, once in 36 seconds.
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_INT32_TO_FIXED((int32_t)(elapsed % 36000u)) / 100, &sina, &cosa);
    const sr_fixed_t eye[3] = { 9 * sina, SR_FLOAT_TO_FIXED(3.2f), 9 * cosa };
    const sr_fixed_t target[3] = { 0, SR_FLOAT_TO_FIXED(2.3f), 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);

    // These write no pixels until the text is drawn, so they go before the wait for the last frame
    // to be sent, which prepares them meanwhile.
    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(10, 12, 24));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &no_lights, &floor_mesh, NULL, &model);
    sr_3d_draw_sprites(backbuffer, z_buffer, &camera, fountain->sprites, fountain->count);
    sr_3d_draw_sprites(backbuffer, z_buffer, &camera, bursts->sprites, bursts->count);
    sr_display_wait(display);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, TEXT_LENGTH, text, (int16_t)text_x, (int16_t)text_y, 0, 0, font, sr_pack_pixel(150, 160, 190));
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_particles_destroy(fountain);
    fountain = NULL;
    sr_3d_particles_destroy(bursts);
    bursts = NULL;
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
    sr_backbuffer_destroy(glow_image);
    glow_image = NULL;
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        if (event->key.key == APP_KEY_SPACE || event->key.key == APP_KEY_BUTTON_1) { burst(); }
        break;
    case APP_EVENT_MOUSE_DOWN:
    case APP_EVENT_TOUCH_DOWN:
        burst();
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

// The font's code: compiled once, in this file, after the app so that its own code can't lean on
// what the implementation includes. The libraries' is apps/shared's, which sources.txt names.
#define PROGGY_CLEAN_8PT_7B_IMPLEMENTATION
#include "proggy_clean_8pt_7b.h"
