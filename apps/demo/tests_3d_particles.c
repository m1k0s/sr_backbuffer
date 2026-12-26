#include "tests.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "cube.h"
#include <string.h>

/*
 * test_3d_particles: particle systems (sr_3d_particles_t) on a dark floor around a cube, the
 * camera circling with the angle:
 *
 * - A fire on the cube: added sprites (SR_3D_BLEND_ADD) that play a sheet of four frames from
 *   white to red, mirrored at random, shrinking to nothing.
 * - Smoke over the fire: an alpha pixmap that grows, drifts in a wind and fades out.
 * - A fountain leaning over beside it, its emitter turned: sparks that fall by gravity.
 * - Bursts on the other side, one every BURST_PERIOD steps, from an emitter with no rate.
 * - A comet, an emitter that circles over the cube and leaves its particles behind it, in fog.
 *
 * The systems depend on the frame alone: each frame is a step of a thirtieth of a second, and
 * going back to an earlier one starts them again. Laid out from the backbuffer's size; panning
 * moves the eye. The images, systems and z-buffer are made on first use through the backbuffer's
 * allocator, the z-buffer again when the backbuffer's size changes.
 */

#define PARTICLES_FLAME 16
#define PARTICLES_FLAME_FRAMES 4
#define PARTICLES_SMOKE 16
#define PARTICLES_SPARK 8
#define PARTICLES_EYE_DISTANCE SR_INT32_TO_FIXED(8)
#define PARTICLES_STEP (SR_FIXED_1 / 30)
// How many steps have gone by at frame 0, so that every system has particles by then, and the
// most taken at once: more than the longest life here.
#define PARTICLES_FIRST_STEP 60u
#define PARTICLES_MAX_STEPS 160u
#define BURST_PERIOD 25u

enum { PARTICLES_SMOKES, PARTICLES_FIRE, PARTICLES_FOUNTAIN, PARTICLES_BURSTS, PARTICLES_COMET, PARTICLES_SYSTEMS };

static sr_backbuffer_t* particles_flame;
static sr_backbuffer_t* particles_spark;
static sr_alpha_texel_t particles_smoke_texels[PARTICLES_SMOKE][PARTICLES_SMOKE];
static sr_backbuffer_t particles_smoke;
static sr_sprite_sheet_t particles_sheets[3];
static sr_3d_z_buffer_t* particles_z_buffer;
static sr_3d_particles_t* particles_systems[PARTICLES_SYSTEMS];
static uint32_t particles_steps;
// sr_3d reads it until the sprites are drawn, after the calls return.
static const sr_3d_fog_t particles_fog = { .color = { 16, 20, 34 }, .near_distance = SR_INT32_TO_FIXED(5), .far_distance = SR_INT32_TO_FIXED(14) };

static const sr_3d_sprite_t particles_sprites[3] = {
    { .sheet = &particles_sheets[0], .size = { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f) }, .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD },
    { .sheet = &particles_sheets[1], .size = { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f) }, .compositing = SR_3D_DEPTH_WRITE_OFF },
    { .sheet = &particles_sheets[2], .size = { SR_FLOAT_TO_FIXED(0.25f), SR_FLOAT_TO_FIXED(0.25f) }, .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD },
};

static const struct
{
    uint32_t capacity;
    sr_3d_particles_emitter_t emitter;
} particles_emitters[PARTICLES_SYSTEMS] = {
    [PARTICLES_SMOKES] = { 12, {
        .sprite = &particles_sprites[1], .rate = SR_INT32_TO_FIXED(3), .lifetime = SR_INT32_TO_FIXED(3), .lifetime_variation = SR_FIXED_1 / 2,
        .position_variation = { SR_FIXED_1 / 5, 0, SR_FIXED_1 / 5 },
        .velocity = { 0, SR_FLOAT_TO_FIXED(0.7f), 0 }, .velocity_variation = { SR_FIXED_1 / 8, SR_FIXED_1 / 8, SR_FIXED_1 / 8 },
        .acceleration = { SR_FLOAT_TO_FIXED(0.2f), 0, 0 },
        .scale_birth = SR_FIXED_1 / 2, .scale_death = 2 * SR_FIXED_1, .scale_variation = SR_FIXED_1 / 4,
        .fade_birth = 60, .fade_death = 255, .flags = SR_3D_PARTICLES_FLIP } },
    [PARTICLES_FIRE] = { 48, {
        .sprite = &particles_sprites[0], .rate = SR_INT32_TO_FIXED(36), .lifetime = SR_FIXED_1, .lifetime_variation = SR_FIXED_1 / 4,
        .position_variation = { SR_FIXED_1 / 4, 0, SR_FIXED_1 / 4 },
        .velocity = { 0, SR_FLOAT_TO_FIXED(1.2f), 0 }, .velocity_variation = { SR_FIXED_1 / 5, SR_FIXED_1 / 3, SR_FIXED_1 / 5 },
        .scale_birth = SR_FIXED_1, .scale_death = 0, .scale_variation = SR_FIXED_1 / 3,
        .flags = SR_3D_PARTICLES_FLIP } },
    // Fuller than it can be: some births are left out.
    [PARTICLES_FOUNTAIN] = { 80, {
        .sprite = &particles_sprites[2], .rate = SR_INT32_TO_FIXED(60), .lifetime = SR_FLOAT_TO_FIXED(1.5f), .lifetime_variation = SR_FIXED_1 / 8,
        .velocity = { 0, SR_FLOAT_TO_FIXED(6.0f), 0 }, .velocity_variation = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 },
        .acceleration = { 0, SR_FLOAT_TO_FIXED(-9.8f), 0 },
        .fade_death = 160 } },
    [PARTICLES_BURSTS] = { 64, {
        .sprite = &particles_sprites[2], .lifetime = SR_FLOAT_TO_FIXED(0.8f), .lifetime_variation = SR_FIXED_1 / 5,
        .velocity_variation = { 3 * SR_FIXED_1, 3 * SR_FIXED_1, 3 * SR_FIXED_1 },
        .acceleration = { 0, SR_INT32_TO_FIXED(-3), 0 },
        .scale_birth = 2 * SR_FIXED_1, .scale_death = SR_FIXED_1 / 2, .fade_death = 255 } },
    [PARTICLES_COMET] = { 64, {
        .sprite = &particles_sprites[0], .rate = SR_INT32_TO_FIXED(40), .lifetime = SR_FLOAT_TO_FIXED(1.2f),
        .velocity_variation = { SR_FIXED_1 / 8, SR_FIXED_1 / 8, SR_FIXED_1 / 8 },
        .scale_birth = SR_FIXED_1 / 2, .scale_death = SR_FIXED_1 / 8, .fade_death = 255 } },
};

// How bright a soft disc size texels across is at a texel, from 255 at its centre to 0 at its edge.
static int32_t particles_glow(int32_t x, int32_t y, int32_t size)
{
    const int32_t dx = 2 * x + 1 - size;
    const int32_t dy = 2 * y + 1 - size;
    const int32_t d = dx * dx + dy * dy;
    return d >= size * size ? 0 : 255 * (size * size - d) / (size * size);
}

static void particles_images(sr_allocator_t allocator)
{
    if (particles_flame != NULL) { return; }

    // Opaque pixmaps on black, which adds nothing: the flame's frames cool as they go, and the spark.
    static const uint8_t flame_colors[PARTICLES_FLAME_FRAMES][3] = { { 170, 150, 90 }, { 170, 110, 30 }, { 140, 60, 10 }, { 80, 24, 8 } };
    particles_flame = sr_pixmap_create(PARTICLES_FLAME * PARTICLES_FLAME_FRAMES, PARTICLES_FLAME, NULL, allocator, allocator);
    assert(particles_flame != NULL);
    for (int32_t y = 0; y < PARTICLES_FLAME; ++y)
    {
        for (int32_t x = 0; x < PARTICLES_FLAME * PARTICLES_FLAME_FRAMES; ++x)
        {
            const uint8_t* color = flame_colors[x / PARTICLES_FLAME];
            const int32_t glow = particles_glow(x % PARTICLES_FLAME, y, PARTICLES_FLAME);
            sr_fill_rect(particles_flame, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, 1, 1, sr_pack_pixel((uint8_t)(color[0] * glow / 255), (uint8_t)(color[1] * glow / 255), (uint8_t)(color[2] * glow / 255)));
        }
    }
    particles_spark = sr_pixmap_create(PARTICLES_SPARK, PARTICLES_SPARK, NULL, allocator, allocator);
    assert(particles_spark != NULL);
    for (int32_t y = 0; y < PARTICLES_SPARK; ++y)
    {
        for (int32_t x = 0; x < PARTICLES_SPARK; ++x)
        {
            const int32_t glow = particles_glow(x, y, PARTICLES_SPARK);
            sr_fill_rect(particles_spark, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, 1, 1, sr_pack_pixel((uint8_t)(120 * glow / 255), (uint8_t)(180 * glow / 255), (uint8_t)glow));
        }
    }

    // The smoke: an alpha pixmap, a pale disc, few and dense, as 565 rounds each faint layer to
    // one of its steps.
    for (int32_t y = 0; y < PARTICLES_SMOKE; ++y)
    {
        for (int32_t x = 0; x < PARTICLES_SMOKE; ++x)
        {
            const uint8_t grey = (uint8_t)(210 - 4 * y);
            particles_smoke_texels[y][x] = sr_alpha_texel(grey, grey, grey, (uint8_t)(particles_glow(x, y, PARTICLES_SMOKE) * 3 / 4));
        }
    }
    particles_smoke = (sr_backbuffer_t){ .buffer = (uint8_t*)particles_smoke_texels, .width = PARTICLES_SMOKE, .height = PARTICLES_SMOKE,
        .pitch = PARTICLES_SMOKE * sizeof(sr_alpha_texel_t), .scissor_x1 = PARTICLES_SMOKE - 1, .scissor_y1 = PARTICLES_SMOKE - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };

    particles_sheets[0] = (sr_sprite_sheet_t){ .image = particles_flame, .w = PARTICLES_FLAME, .h = PARTICLES_FLAME, .count = PARTICLES_FLAME_FRAMES };
    particles_sheets[1] = (sr_sprite_sheet_t){ .image = &particles_smoke };
    particles_sheets[2] = (sr_sprite_sheet_t){ .image = particles_spark };
}

// Takes the systems to a frame.
static void particles_advance_to(sr_allocator_t allocator, uint32_t frame)
{
    const uint32_t steps = frame + PARTICLES_FIRST_STEP;
    if (particles_systems[0] == NULL || steps < particles_steps || steps - particles_steps > PARTICLES_MAX_STEPS)
    {
        for (uint32_t i = 0; i < PARTICLES_SYSTEMS; ++i)
        {
            sr_3d_particles_destroy(particles_systems[i]);
            particles_systems[i] = sr_3d_particles_create(&particles_emitters[i].emitter, particles_emitters[i].capacity, i, allocator);
            assert(particles_systems[i] != NULL);
        }
        // Up the cube's fire and smoke, over to one side the fountain, to the other the bursts.
        sr_3d_transform_translate(&particles_systems[PARTICLES_FIRE]->transform, 0, SR_FLOAT_TO_FIXED(1.3f), 0);
        sr_3d_transform_translate(&particles_systems[PARTICLES_SMOKES]->transform, 0, SR_FLOAT_TO_FIXED(2.2f), 0);
        sr_3d_transform_t* fountain = &particles_systems[PARTICLES_FOUNTAIN]->transform;
        sr_3d_transform_translate(fountain, SR_INT32_TO_FIXED(-3), 0, 0);
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED(12), &s, &c);
        sr_3d_transform_rotate_z(fountain, s, c);
        sr_3d_transform_translate(&particles_systems[PARTICLES_BURSTS]->transform, SR_INT32_TO_FIXED(3), SR_FLOAT_TO_FIXED(1.6f), 0);
        particles_steps = steps > PARTICLES_MAX_STEPS ? steps - PARTICLES_MAX_STEPS : 0;
    }
    for (; particles_steps < steps; ++particles_steps)
    {
        // The comet, once round in 90 steps.
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED((int32_t)(particles_steps % 90u) * 4), &s, &c);
        sr_3d_transform_t* comet = &particles_systems[PARTICLES_COMET]->transform;
        comet->t[0] = SR_FIXED_MUL(s, SR_FLOAT_TO_FIXED(2.5f));
        comet->t[1] = SR_FLOAT_TO_FIXED(2.6f);
        comet->t[2] = SR_FIXED_MUL(c, SR_FLOAT_TO_FIXED(2.5f));
        for (uint32_t i = 0; i < PARTICLES_SYSTEMS; ++i) { sr_3d_particles_advance(particles_systems[i], PARTICLES_STEP); }
        if (particles_steps % BURST_PERIOD == 0) { sr_3d_particles_burst(particles_systems[PARTICLES_BURSTS], 40); }
    }
}

// Makes the z-buffer, again when the backbuffer's size changes.
static void particles_z_buffer_fit(const sr_backbuffer_t* backbuffer)
{
    if (particles_z_buffer != NULL && particles_z_buffer->width == backbuffer->width && particles_z_buffer->height == backbuffer->height) { return; }
    sr_3d_z_buffer_destroy(particles_z_buffer);
    particles_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(particles_z_buffer != NULL);
}

// The camera that circles with the angle.
static void particles_camera(const sr_backbuffer_t* backbuffer, sr_3d_camera_t* camera, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    // The backbuffer's height in pixels per unit at a unit's distance. Panning moves the eye and
    // what it looks at, roughly by ox and oy pixels at the centre.
    memset(camera, 0, sizeof(*camera));
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera->projection.x_scale = SR_FIXED_DIV(focal, camera->half_width);
    camera->projection.y_scale = SR_FIXED_DIV(focal, camera->half_height);
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(PARTICLES_EYE_DISTANCE);
    const sr_fixed_t pan_x = SR_FIXED_DIV(-ox, pixels_per_unit);
    const sr_fixed_t pan_y = SR_FIXED_DIV(oy, pixels_per_unit);
    const sr_fixed_t eye[3] = { SR_FIXED_MUL(sina, PARTICLES_EYE_DISTANCE) + SR_FIXED_MUL(cosa, pan_x), SR_INT32_TO_FIXED(3) + pan_y, SR_FIXED_MUL(cosa, PARTICLES_EYE_DISTANCE) - SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t target[3] = { SR_FIXED_MUL(cosa, pan_x), SR_FLOAT_TO_FIXED(1.6f) + pan_y, -SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera->transform, eye, target, up);
}

void test_3d_particles(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    const sr_allocator_t allocator = backbuffer->display->allocator;
    particles_images(allocator);
    particles_advance_to(allocator, frame);
    particles_z_buffer_fit(backbuffer);

    sr_3d_camera_t camera;
    particles_camera(backbuffer, &camera, sina, cosa, ox, oy);

    // A dim light from above.
    sr_3d_lighting_t lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 };
    const sr_fixed_t light_position[3] = { SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(5), SR_INT32_TO_FIXED(3) };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    const sr_fixed_t origin[3] = { 0, 0, 0 };
    sr_3d_transform_look_at(&lighting.lights[0].transform, light_position, origin, up);

    // The floor, a flattened cube with its top at y = 0, 10 units across, and the cube on it.
    const sr_3d_mesh_t* cube = &cube_mesh;
    const sr_fixed_t* extents = cube->positions_extents;
    sr_3d_transform_t floor;
    sr_3d_transform_identity(&floor);
    sr_3d_transform_translate(&floor, 0, -SR_FIXED_MUL(extents[1], SR_FIXED_1 / 10), 0);
    sr_3d_transform_scale(&floor, SR_FIXED_DIV(SR_INT32_TO_FIXED(5), extents[0]), SR_FIXED_1 / 10, SR_FIXED_DIV(SR_INT32_TO_FIXED(5), extents[2]));
    sr_3d_transform_t crate;
    sr_3d_transform_identity(&crate);
    sr_3d_transform_translate(&crate, 0, SR_FLOAT_TO_FIXED(0.5f), 0);
    const sr_fixed_t crate_scale = SR_FIXED_DIV(SR_FLOAT_TO_FIXED(0.5f), extents[1]);
    sr_3d_transform_scale(&crate, crate_scale, crate_scale, crate_scale);

    sr_3d_clear(backbuffer, particles_z_buffer, sr_pack_pixel(16, 20, 34));
    sr_3d_draw_mesh(backbuffer, particles_z_buffer, &camera, &lighting, cube, NULL, &floor);
    sr_3d_draw_mesh(backbuffer, particles_z_buffer, &camera, &lighting, cube, NULL, &crate);
    // The smoke first, as what is added over it in any order looks the same.
    for (uint32_t i = 0; i < PARTICLES_SYSTEMS; ++i)
    {
        const sr_3d_particles_t* particles = particles_systems[i];
        sr_3d_draw_sprites(backbuffer, particles_z_buffer, &camera, particles->sprites, particles->count, .fog = i == PARTICLES_COMET ? &particles_fog : NULL);
    }
}

/*
 * test_scene_particles: particles that nodes of a world (sr_3d_scene.h) hold, seen from the same
 * camera:
 *
 * - A brazier: a crate with the fire and the smoke above, from one prefab. A second one, at half
 *   the scale, turned and faded, whose particles are too.
 * - A pane of glass before the first: what is behind it as the camera circles is drawn before it.
 * - A comet whose animation moves it and changes its rate, velocity and scales.
 * - An explosion that is hidden and shown again, which starts it again.
 */

enum { BRAZIER_GROUP, BRAZIER_CRATE, BRAZIER_FIRE, BRAZIER_SMOKE, BRAZIER_COUNT };
enum { SPARKLE_GROUP, SPARKLE_COMET, SPARKLE_BURST, SPARKLE_COUNT };
enum { HELD_FIRE, HELD_SMOKE, HELD_COMET, HELD_BURST, HELD_COUNT };

#define SPARKLE_VALUES 9
#define SPARKLE_AT(x, y, z) { { SR_FLOAT_TO_FIXED(x), SR_FLOAT_TO_FIXED(y), SR_FLOAT_TO_FIXED(z) }, { 0, 0, 0, 0 }, { 0, 0, 0 } }

static sr_3d_node_particles_t scene_particles_held[HELD_COUNT];
static const sr_3d_mesh_t* const scene_particles_meshes[1] = { &cube_mesh };
static const sr_3d_node_t brazier_nodes[BRAZIER_COUNT] =
{
    [BRAZIER_CRATE] = { .placement = SPARKLE_AT(0.0f, 0.5f, 0.0f), .kind = SR_3D_NODE_KIND_MESH },
    [BRAZIER_FIRE] = { .placement = SPARKLE_AT(0.0f, 1.3f, 0.0f), .object = HELD_FIRE, .kind = SR_3D_NODE_KIND_PARTICLES },
    [BRAZIER_SMOKE] = { .placement = SPARKLE_AT(0.0f, 2.2f, 0.0f), .object = HELD_SMOKE, .kind = SR_3D_NODE_KIND_PARTICLES },
};
static const sr_3d_prefab_t brazier_prefab = { .nodes = brazier_nodes, .meshes = scene_particles_meshes, .particles = scene_particles_held,
    .nodes_count = BRAZIER_COUNT, .meshes_count = 1, .particles_count = HELD_COUNT };

static const sr_3d_node_t sparkle_nodes[SPARKLE_COUNT] =
{
    [SPARKLE_COMET] = { .object = HELD_COMET, .kind = SR_3D_NODE_KIND_PARTICLES },
    [SPARKLE_BURST] = { .placement = SPARKLE_AT(3.0f, 1.6f, -1.0f), .object = HELD_BURST, .kind = SR_3D_NODE_KIND_PARTICLES },
};
static const sr_3d_node_channel_t sparkle_channels[4] =
{
    { SPARKLE_COMET, SR_3D_NODE_CHANNEL_TRANSLATION, 0 },
    { SPARKLE_COMET, SR_3D_NODE_CHANNEL_PARTICLES_RATE, 0 },
    { SPARKLE_COMET, SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY, 0 },
    { SPARKLE_COMET, SR_3D_NODE_CHANNEL_PARTICLES_SCALES, 0 },
};
static const int32_t sparkle_frames[4 * SPARKLE_VALUES] =
{
    SR_FLOAT_TO_FIXED(-2.5f), SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(-2.5f), SR_INT32_TO_FIXED(40), 0, 0, 0, SR_FIXED_1 / 2, SR_FIXED_1 / 8,
    SR_FLOAT_TO_FIXED(2.5f), SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(-2.5f), SR_INT32_TO_FIXED(10), 0, SR_FIXED_1, 0, SR_FIXED_1, SR_FIXED_1 / 8,
    SR_FLOAT_TO_FIXED(2.5f), SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(2.5f), SR_INT32_TO_FIXED(40), 0, 0, 0, SR_FIXED_1 / 2, SR_FIXED_1 / 8,
    SR_FLOAT_TO_FIXED(-2.5f), SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(2.5f), SR_INT32_TO_FIXED(20), 0, -SR_FIXED_1, 0, SR_FIXED_1 / 4, SR_FIXED_1,
};
static const sr_3d_animation_clip_t sparkle_clip = { .frames_per_second = SR_FIXED_1, .frames_count = 4, .loops = true };
static const sr_3d_prefab_animation_t sparkle_animation = { .channels = sparkle_channels, .frames = sparkle_frames, .clips = &sparkle_clip,
    .channels_count = 4, .values_count = SPARKLE_VALUES, .frames_count = 4, .clips_count = 1 };
static const sr_3d_prefab_t sparkle_prefab = { .nodes = sparkle_nodes, .animations = &sparkle_animation, .particles = scene_particles_held,
    .nodes_count = SPARKLE_COUNT, .animations_count = 1, .particles_count = HELD_COUNT };

static const sr_3d_node_light_t scene_particles_sun = { .color = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };

static sr_3d_world_t* scene_particles_world;
static sr_3d_world_node_handle_t scene_particles_burst;
static uint32_t scene_particles_steps;

// A node of the cube, its half size given, centred at a height.
static sr_3d_world_node_t* scene_particles_box(sr_fixed_t height, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z, sr_3d_world_node_handle_t* handle)
{
    *handle = sr_3d_world_node_add(scene_particles_world, SR_3D_NODE_KIND_MESH, &cube_mesh, scene_particles_world->root);
    sr_3d_world_node_t* node = sr_3d_world_node(scene_particles_world, *handle);
    assert(node != NULL);
    const sr_fixed_t half[3] = { x, y, z };
    for (uint32_t i = 0; i < 3; ++i) { node->placement.scale[i] = SR_FIXED_DIV(half[i], cube_mesh.positions_extents[i]); }
    node->placement.position[1] = height;
    return node;
}

static void scene_particles_make(sr_allocator_t allocator)
{
    static const uint32_t emitters[HELD_COUNT] = { PARTICLES_FIRE, PARTICLES_SMOKES, PARTICLES_COMET, PARTICLES_BURSTS };
    for (uint32_t i = 0; i < HELD_COUNT; ++i) { scene_particles_held[i] = (sr_3d_node_particles_t){ .emitter = particles_emitters[emitters[i]].emitter }; }
    scene_particles_held[HELD_COMET].capacity = 64;
    scene_particles_held[HELD_BURST].burst = 40;

    sr_3d_world_destroy(scene_particles_world);
    scene_particles_world = sr_3d_world_create(NULL, allocator);
    sr_3d_world_t* world = scene_particles_world;
    assert(world != NULL);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->background_color[0] = 16;
    world->background_color[1] = 20;
    world->background_color[2] = 34;
    world->fog = &particles_fog;

    const sr_3d_world_node_handle_t sun = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &scene_particles_sun, world->root);
    // Pitched down by 60 degrees.
    sr_3d_world_node(world, sun)->placement.rotation = (sr_3d_quaternion_t){ -SR_3D_QUATERNION_ONE / 2, 0, 0, SR_3D_QUATERNION_ONE / 1000 * 866 };

    sr_3d_world_node_handle_t box;
    scene_particles_box(-SR_FIXED_1 / 10, SR_INT32_TO_FIXED(5), SR_FIXED_1 / 10, SR_INT32_TO_FIXED(5), &box);
    sr_3d_world_node_t* pane = scene_particles_box(SR_FLOAT_TO_FIXED(1.5f), SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(1.5f), SR_FIXED_1 / 32, &box);
    pane->placement.position[2] = SR_FLOAT_TO_FIXED(1.5f);
    sr_3d_material_t* glass = sr_3d_world_node_unshare_material(world, box, 0);
    assert(glass != NULL);
    glass->transparency = SR_FIXED_1 / 2;
    glass->compositing |= SR_3D_DEPTH_WRITE_OFF;

    for (uint32_t i = 0; i < 2; ++i)
    {
        const sr_3d_world_node_handle_t brazier = sr_3d_world_instantiate(world, &brazier_prefab, world->root);
        assert(brazier != SR_3D_WORLD_NODE_NONE);
        sr_3d_world_node_t* crate = sr_3d_world_node(world, sr_3d_world_instance_node(world, brazier, BRAZIER_CRATE));
        for (uint32_t k = 0; k < 3; ++k) { crate->placement.scale[k] = SR_FIXED_DIV(SR_FIXED_1 / 2, cube_mesh.positions_extents[1]); }
        if (i == 0) { continue; }
        sr_3d_world_node_t* small = sr_3d_world_node(world, brazier);
        small->placement = (sr_3d_placement_t){ { SR_INT32_TO_FIXED(-3), 0, SR_INT32_TO_FIXED(1) }, { 0, SR_3D_QUATERNION_ONE / 2, 0, SR_3D_QUATERNION_ONE / 1000 * 866 },
            { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        small->fade = 100;
    }
    const sr_3d_world_node_handle_t sparkle = sr_3d_world_instantiate(world, &sparkle_prefab, world->root);
    assert(sparkle != SR_3D_WORLD_NODE_NONE);
    scene_particles_burst = sr_3d_world_instance_node(world, sparkle, SPARKLE_BURST);
}

void test_scene_particles(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    const sr_allocator_t allocator = backbuffer->display->allocator;
    particles_images(allocator);
    const uint32_t steps = frame + PARTICLES_FIRST_STEP;
    if (scene_particles_world == NULL || steps < scene_particles_steps || steps - scene_particles_steps > PARTICLES_MAX_STEPS)
    {
        scene_particles_make(allocator);
        scene_particles_steps = steps > PARTICLES_MAX_STEPS ? steps - PARTICLES_MAX_STEPS : 0;
    }
    for (; scene_particles_steps < steps; ++scene_particles_steps)
    {
        // Hidden for a step, and then shown.
        sr_3d_world_node(scene_particles_world, scene_particles_burst)->visible = scene_particles_steps % BURST_PERIOD != 0;
        sr_3d_world_advance(scene_particles_world, PARTICLES_STEP);
    }
    particles_z_buffer_fit(backbuffer);
    sr_3d_camera_t camera;
    particles_camera(backbuffer, &camera, sina, cosa, ox, oy);
    sr_3d_world_draw(scene_particles_world, backbuffer, particles_z_buffer, .camera = &camera);
}
