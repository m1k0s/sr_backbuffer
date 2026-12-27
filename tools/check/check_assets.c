// Part of the check driver (check.c): sr_assets.h's prefabs and scenes. Written and loaded they are
// what they were, and a pack with any field damaged that a world would follow isn't loaded. What
// they draw is for test_scene_graph (apps/demo/tests_scene_graph.c).
//
// A pack's records are internal to the library, so this file builds an implementation of its own to
// reach them. Its public functions take other names here, as the driver links the demo's
// implementation too: one added to the library is renamed below.
#define sr_assets_load_with_args check_assets_load_with_args
#define sr_assets_error_text check_assets_error_text
#define sr_assets_unload check_assets_unload
#define sr_assets_get check_assets_get
#define sr_assets_count check_assets_count
#define sr_assets_at check_assets_at
#define sr_assets_hash check_assets_hash
#define sr_assets_write check_assets_write
#define sr_assets_write_with_args check_assets_write_with_args
#define sr_assets_name check_assets_name
#define SR_ASSETS_IMPLEMENTATION
#define SR_ASSETS_WRITER 1
#include "sr_assets.h"
#include "check_assets.h"
#include "cube.h"
#include "meshes/test_character.h"
#include <stdio.h>
#include <stdlib.h>

static bool failed;

// Fails the countdown'th allocation (0: the next), and counts the blocks not freed.
static int32_t countdown;
static int32_t live_blocks;

static void* assets_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    if (countdown-- == 0) { return NULL; }
    ++live_blocks;
    void* p = malloc(size);
    if (p != NULL) { memset(p, 0xa5, size); }
    return p;
}

static void assets_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    if (p == NULL) { return; }
    --live_blocks;
    free(p);
}

static const sr_allocator_t assets_allocator = { { NULL }, &assets_allocate, &assets_free, NULL };

static void expect(bool right, const char* what)
{
    if (right) { return; }
    fprintf(stderr, "sr_assets.h: %s\n", what);
    failed = true;
}

#define F(f) SR_FLOAT_TO_FIXED(f)
#define UPRIGHT { 0, 0, 0, SR_3D_QUATERNION_ONE }
#define AT(x, y, z) { { F(x), F(y), F(z) }, UPRIGHT, { SR_FIXED_1, F(2.0f), F(-0.5f) } }

enum { NODE_INSTANCE, NODE_GROUP, NODE_BOX, NODE_BODY, NODE_SPRITE, NODE_CAMERA, NODE_ORTHOGRAPHIC, NODE_LIGHT, NODE_CAMERA_AGAIN, NODE_FIRE, NODES_COUNT };
enum { CHANNEL_TRANSLATION, CHANNEL_ROTATION, CHANNEL_SCALE, CHANNEL_VISIBLE, CHANNEL_FADE, CHANNEL_FRAME, CHANNEL_PICKABLE, CHANNEL_TEXCOORD_SCALE, CHANNEL_EMISSIVE, CHANNEL_TEXCOORD_OFFSET,
    CHANNEL_LIGHT_COLOR, CHANNEL_CAMERA_FOVY, CHANNEL_CAMERA_PLANES, CHANNEL_FLAT_PLANES, CHANNEL_RATE, CHANNEL_VELOCITY, CHANNEL_SCALES, CHANNELS_COUNT };
enum { VALUE_ROTATION = 3, VALUE_SCALE = 7, VALUE_FADE = 11, VALUE_FRAME = 12, VALUE_TEXCOORD_SCALE = 14, VALUE_FOVY = 24, VALUE_PLANES = 25, VALUE_FLAT_PLANES = 27, VALUE_RATE = 29, VALUE_VELOCITY = 30, VALUE_SCALES = 33, VALUES_COUNT = 35, FRAMES_COUNT = 3 };

static uint8_t star_bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };
static sr_pixel_t sky_pixels[4];
static sr_backbuffer_t star_image;
static sr_backbuffer_t sky_image;
static const sr_sprite_sheet_t star_sheet = { .image = &star_image, .w = 2, .h = 8, .count = 4 };
static const sr_3d_sprite_t star = { .sheet = &star_sheet, .size = { SR_FIXED_1, SR_FIXED_1 } };
static sr_3d_mesh_t box;    // With no skin.
static sr_3d_mesh_t body;   // With a skin and one clip.
static sr_3d_mesh_t runner; // With a skin and two clips.

enum { CAMERA_PERSPECTIVE, CAMERA_ORTHOGRAPHIC, CAMERAS_COUNT };
static const sr_3d_node_camera_t cameras[CAMERAS_COUNT] =
{
    { .fovy = SR_INT32_TO_FIXED(60), .near = F(0.5f), .far = SR_INT32_TO_FIXED(100), .scope = 5, .type = SR_3D_PROJECTION_PERSPECTIVE },
    { .fovy = SR_INT32_TO_FIXED(10), .near = 0, .far = SR_INT32_TO_FIXED(50), .scope = 6, .type = SR_3D_PROJECTION_ORTHOGRAPHIC },
};
static const sr_3d_node_light_t light = { .color = { F(0.1f), F(0.2f), F(0.3f) }, .attenuation = { 1, 2, 3 }, .spot_angle = 4, .spot_exponent = 5, .scope = 7, .type = SR_3D_NODE_LIGHT_SPOT };
enum { MESH_BODY, MESH_BOX, MESHES_COUNT };
static const sr_3d_mesh_t* const meshes[MESHES_COUNT] = { &body, &box };
static const sr_3d_sprite_t* const sprites[1] = { &star };
// The second's sprite is no node's, so that it is in the pack for its particles alone.
static const sr_3d_sprite_t spark = { .sheet = &star_sheet, .size = { SR_FIXED_1 / 2, SR_FIXED_1 / 4 }, .compositing = SR_3D_BLEND_ADD, .layer = 3 };
enum { PARTICLES_FIRE, PARTICLES_POP, PARTICLES_COUNT };
static const sr_3d_node_particles_t particles[PARTICLES_COUNT] =
{
    { .emitter = { .sprite = &star, .rate = 1, .lifetime = 20, .lifetime_variation = 3, .position_variation = { 4, 5, 6 }, .velocity = { 7, -8, 9 }, .velocity_variation = { 10, 11, 12 },
        .acceleration = { -13, 14, 15 }, .scale_birth = 16, .scale_death = 17, .scale_variation = 18, .fade_birth = 19, .fade_death = 20, .flags = SR_3D_PARTICLES_FLIP }, .capacity = 21, .burst = 22 },
    { .emitter = { .sprite = &spark, .lifetime = SR_FIXED_1 }, .burst = 5 },
};

#define NODE(kind_, object_, parent_, ...) .placement = __VA_ARGS__, .object = (object_), .scope = SR_3D_NODE_SCOPE_ALL, .parent = (parent_), .kind = (kind_)
static const sr_3d_node_t nodes[NODES_COUNT] =
{
    [NODE_GROUP] = { NODE(SR_3D_NODE_KIND_GROUP, 0, NODE_INSTANCE, AT(1.0f, 2.0f, 3.0f)), .id = 11 },
    { NODE(SR_3D_NODE_KIND_MESH, MESH_BOX, NODE_GROUP, AT(4.0f, 5.0f, 6.0f)), .id = 12, .flags = SR_3D_NODE_HIDDEN | SR_3D_NODE_UNPICKABLE },
    { NODE(SR_3D_NODE_KIND_MESH, MESH_BODY, NODE_GROUP, AT(0.0f, 0.0f, 0.0f)), .id = 13, .animation = 1, .flags = SR_3D_NODE_SKIN_POSED_BY_ANIMATION, .fade = 20 },
    { NODE(SR_3D_NODE_KIND_SPRITE, 0, NODE_BODY, AT(0.0f, 1.0f, 0.0f)), .id = 14, .frame = 3, .bone = TEST_CHARACTER_BONE_ARM_RIGHT, .flags = SR_3D_NODE_ON_BONE },
    { NODE(SR_3D_NODE_KIND_CAMERA, CAMERA_PERSPECTIVE, NODE_INSTANCE, AT(0.0f, 0.0f, 9.0f)) },
    { NODE(SR_3D_NODE_KIND_CAMERA, CAMERA_ORTHOGRAPHIC, NODE_CAMERA, AT(0.0f, 0.0f, 0.0f)) },
    { .placement.position[1] = F(9.0f), .kind = SR_3D_NODE_KIND_LIGHT }, // The rest left to its defaults.
    { NODE(SR_3D_NODE_KIND_CAMERA, CAMERA_PERSPECTIVE, NODE_INSTANCE, AT(9.0f, 0.0f, 0.0f)) },
    { NODE(SR_3D_NODE_KIND_PARTICLES, PARTICLES_POP, NODE_BOX, AT(0.0f, 0.0f, 0.0f)) },
};

static const sr_3d_node_channel_t channels[CHANNELS_COUNT] =
{
    { NODE_GROUP, SR_3D_NODE_CHANNEL_TRANSLATION, 0 }, { NODE_GROUP, SR_3D_NODE_CHANNEL_ROTATION, 0 }, { NODE_BOX, SR_3D_NODE_CHANNEL_SCALE, 0 },
    { NODE_BOX, SR_3D_NODE_CHANNEL_VISIBLE, 0 }, { NODE_BODY, SR_3D_NODE_CHANNEL_FADE, 0 }, { NODE_SPRITE, SR_3D_NODE_CHANNEL_FRAME, 0 },
    { NODE_BOX, SR_3D_NODE_CHANNEL_PICKABLE, 0 },
    { NODE_BOX, SR_3D_NODE_CHANNEL_TEXCOORD_SCALE, 0 }, { NODE_BODY, SR_3D_NODE_CHANNEL_EMISSIVE, 0 }, { NODE_BOX, SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET, 0 },
    { NODE_LIGHT, SR_3D_NODE_CHANNEL_LIGHT_COLOR, 0 }, { NODE_CAMERA, SR_3D_NODE_CHANNEL_CAMERA_FOVY, 0 }, { NODE_CAMERA, SR_3D_NODE_CHANNEL_CAMERA_PLANES, 0 },
    { NODE_ORTHOGRAPHIC, SR_3D_NODE_CHANNEL_CAMERA_PLANES, 0 },
    { NODE_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_RATE, 0 }, { NODE_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY, 0 }, { NODE_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_SCALES, 0 },
};
static const int32_t frames[FRAMES_COUNT * VALUES_COUNT] =
{
    0, 0, 0,            0, 0, 0, SR_3D_QUATERNION_ONE,  SR_FIXED_1, SR_FIXED_1, SR_FIXED_1, 1, 255, 0, 0,  SR_FIXED_1, SR_FIXED_1,     0, 0, 0,            0, 0,
        SR_FIXED_1, 0, F(-1.0f),    F(60.0f), F(0.5f), F(100.0f),   0, F(50.0f),    0, 0, 0, 0,             0, 0,
    F(1.0f), 0, 0,      0, SR_3D_QUATERNION_ONE, 0, 0,  F(2.0f), SR_FIXED_1, SR_FIXED_1,    0, 128, 1, 1,  F(2.0f), F(-1.0f),          SR_FIXED_1, 0, 0,   F(-5.0f), F(0.5f),
        0, F(20.0f), 0,             F(20.0f), F(1.0f), F(200.0f),   0, F(25.0f),    F(9.0f), 1, -2, 3,      F(2.0f), 0,
    F(2.0f), 0, 0,      -SR_3D_QUATERNION_ONE, 0, 0, 0, F(3.0f), SR_FIXED_1, SR_FIXED_1,    1, 0, 3, 0,    1, F(4.0f),                 0, F(0.5f), 0,      0, SR_FIXED_1,
        0, 0, 0,                    F(90.0f), F(2.0f), F(300.0f),   F(1.0f), F(50.0f), F(4095.0f), 0, 0, 0, 0, F(3.0f),
};
static const sr_fixed_t times[2] = { 0, SR_FIXED_1 };
static const sr_3d_animation_clip_t clips[2] =
{
    { .frame_times = times, .first_frame = 0, .frames_count = 2 },
    { .frames_per_second = SR_INT32_TO_FIXED(4), .first_frame = 1, .frames_count = 2, .loops = true },
};
static const sr_3d_animation_clip_t posed_clip = { .frames_per_second = SR_INT32_TO_FIXED(8), .frames_count = 6 };
static const sr_3d_prefab_animation_t animations[2] =
{
    { .channels = channels, .frames = frames, .clips = clips, .channels_count = CHANNELS_COUNT, .values_count = VALUES_COUNT, .frames_count = FRAMES_COUNT, .clips_count = 2, .node = NODE_INSTANCE },
    // One that only poses a skin.
    { .clips = &posed_clip, .frames_count = 6, .clips_count = 1, .node = NODE_BODY },
};
static const sr_3d_prefab_t prefab = { .nodes = nodes, .meshes = meshes, .sprites = sprites, .cameras = cameras, .lights = &light, .animations = animations, .particles = particles,
    .nodes_count = NODES_COUNT, .meshes_count = MESHES_COUNT, .sprites_count = 1, .cameras_count = CAMERAS_COUNT, .lights_count = 1, .animations_count = 2, .particles_count = PARTICLES_COUNT };
static const sr_3d_fog_t fog = { { 10, 20, 30 }, SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(20) };
static const sr_3d_scene_t scene = { .environment = &prefab, .background_image = &sky_image, .fog = &fog, .camera = NODE_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 1, 2, 3 } };
// Two skins posed by an animation with no clips, so it plays those of the first, which are fewer.
enum { POSED_INSTANCE, POSED_BODY, POSED_RUNNER, POSED_COUNT };
static const sr_3d_node_t posed_nodes[POSED_COUNT] =
{
    [POSED_BODY] = { .object = 0, .kind = SR_3D_NODE_KIND_MESH, .flags = SR_3D_NODE_SKIN_POSED_BY_ANIMATION },
    [POSED_RUNNER] = { .object = 1, .kind = SR_3D_NODE_KIND_MESH, .flags = SR_3D_NODE_SKIN_POSED_BY_ANIMATION },
};
static const sr_3d_mesh_t* const posed_meshes[2] = { &body, &runner };
static const sr_3d_prefab_animation_t posed_animation = { .node = POSED_INSTANCE };
static const sr_3d_prefab_t posed_prefab = { .nodes = posed_nodes, .meshes = posed_meshes, .animations = &posed_animation,
    .nodes_count = POSED_COUNT, .meshes_count = 2, .animations_count = 1 };
static const sr_3d_scene_t posed_scene = { .environment = &posed_prefab };
static const sr_3d_scene_t empty_scene = { .clear = SR_3D_SCENE_CLEAR_Z_BUFFER };

// The scenes by name, and the prefab, its clips and all it holds through them.
static const sr_assets_entry_t entries[] =
{
    { SR_ASSETS_TYPE_SCENE, "scene", &scene },
    { SR_ASSETS_TYPE_SCENE, "empty", &empty_scene },
    { SR_ASSETS_TYPE_SCENE, "posed", &posed_scene },
};
enum { SCENE, EMPTY_SCENE, POSED_SCENE, ENTRIES_COUNT };
enum { PREFAB, POSED_PREFAB, PREFABS_COUNT };    // In the pack, by the scenes' order.

static uint8_t* pack;
static uint32_t pack_size;

static bool clips_equal(const sr_3d_animation_clip_t* a, const sr_3d_animation_clip_t* b)
{
    return a->frames_per_second == b->frames_per_second && a->first_frame == b->first_frame && a->frames_count == b->frames_count && a->loops == b->loops &&
        (a->frame_times == NULL) == (b->frame_times == NULL) && (a->frame_times == NULL || memcmp(a->frame_times, b->frame_times, a->frames_count * sizeof(sr_fixed_t)) == 0);
}

// The loaded scenes against those written.
static void check_loaded(const sr_assets_t* assets)
{
    const sr_3d_scene_t* loaded = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("scene"));
    const sr_3d_scene_t* empty = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("empty"));
    expect(loaded != NULL && empty != NULL, "a scene isn't found");
    if (loaded == NULL || empty == NULL) { return; }
    expect(empty->environment == NULL && empty->background_image == NULL && empty->fog == NULL && empty->camera == 0 && empty->clear == SR_3D_SCENE_CLEAR_Z_BUFFER,
        "an empty scene");
    expect(loaded->camera == scene.camera && loaded->clear == scene.clear && memcmp(loaded->background_color, scene.background_color, 3) == 0, "a scene's fields");
    expect(loaded->fog != NULL && memcmp(loaded->fog->color, fog.color, 3) == 0 && loaded->fog->near_distance == fog.near_distance && loaded->fog->far_distance == fog.far_distance, "a scene's fog");
    expect(loaded->background_image != NULL && loaded->background_image->width == 2 && memcmp(loaded->background_image->buffer, sky_pixels, sizeof(sky_pixels)) == 0, "a scene's background image");

    // Listed: the named scenes alone, in increasing order of id, as found by it.
    expect(sr_assets_count(assets, SR_ASSETS_TYPE_SCENE) == ENTRIES_COUNT && sr_assets_count(assets, SR_ASSETS_TYPE_PREFAB) == 0 &&
        sr_assets_count(assets, (sr_assets_type_t)SR_ASSETS_TYPES) == 0, "a pack's assets counted");
    uint32_t last_id = 0;
    for (uint32_t i = 0; i < ENTRIES_COUNT; ++i)
    {
        uint32_t id = 0;
        const void* listed = sr_assets_at(assets, SR_ASSETS_TYPE_SCENE, i, &id);
        expect(listed != NULL && listed == sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, id) && (i == 0 || id > last_id), "a pack's assets listed");
        last_id = id;
    }
    uint32_t untouched = 7;
    expect(sr_assets_at(assets, SR_ASSETS_TYPE_SCENE, ENTRIES_COUNT, &untouched) == NULL && untouched == 7 &&
        sr_assets_at(assets, SR_ASSETS_TYPE_PREFAB, 0, NULL) == NULL, "an asset listed past the end");

    const sr_3d_prefab_t* environment = loaded->environment;
    const bool counted = environment != NULL && environment->nodes_count == NODES_COUNT && environment->meshes_count == MESHES_COUNT && environment->sprites_count == 1 &&
        environment->cameras_count == CAMERAS_COUNT && environment->lights_count == 1 && environment->animations_count == 2 &&
        environment->particles_count == PARTICLES_COUNT;
    expect(counted, "a scene's environment");
    if (!counted) { return; }
    expect(memcmp(environment->nodes, nodes, sizeof(nodes)) == 0, "a prefab's nodes");
    expect(memcmp(environment->cameras, cameras, sizeof(cameras)) == 0, "a prefab's cameras");
    expect(memcmp(environment->lights, &light, sizeof(light)) == 0, "a prefab's lights");
    const sr_3d_mesh_t* mesh = environment->meshes[MESH_BODY];
    expect(mesh->vertices_count == body.vertices_count && mesh->skin != NULL && mesh->clips_count == 1 && clips_equal(mesh->clips, body.clips), "a prefab's mesh");
    expect(environment->meshes[MESH_BOX]->vertices_count == box.vertices_count && environment->meshes[MESH_BOX]->skin == NULL, "a prefab's other mesh");
    expect(environment->sprites[0]->sheet->count == 4, "a prefab's sprite");
    for (uint32_t i = 0; i < PARTICLES_COUNT; ++i)
    {
        // The same but for its sprite's address.
        sr_3d_node_particles_t held = environment->particles[i];
        const sr_3d_sprite_t* sprite = held.emitter.sprite;
        expect(sprite->sheet->count == 4 && sprite->size[1] == particles[i].emitter.sprite->size[1] && sprite->layer == particles[i].emitter.sprite->layer, "particles' sprite");
        expect((sprite == environment->sprites[0]) == (i == PARTICLES_FIRE), "a sprite that particles don't share with a node");
        held.emitter.sprite = particles[i].emitter.sprite;
        const sr_3d_particles_emitter_t* a = &held.emitter;
        const sr_3d_particles_emitter_t* b = &particles[i].emitter;
        expect(a->rate == b->rate && a->lifetime == b->lifetime && a->lifetime_variation == b->lifetime_variation && memcmp(a->position_variation, b->position_variation, sizeof(a->position_variation)) == 0 &&
            memcmp(a->velocity, b->velocity, sizeof(a->velocity)) == 0 && memcmp(a->velocity_variation, b->velocity_variation, sizeof(a->velocity_variation)) == 0 &&
            memcmp(a->acceleration, b->acceleration, sizeof(a->acceleration)) == 0 && a->scale_birth == b->scale_birth && a->scale_death == b->scale_death && a->scale_variation == b->scale_variation &&
            a->fade_birth == b->fade_birth && a->fade_death == b->fade_death && a->flags == b->flags && held.capacity == particles[i].capacity && held.burst == particles[i].burst, "a prefab's particles");
    }
    // Read in place.
    const uintptr_t at = (uintptr_t)environment->nodes;
    expect(at >= (uintptr_t)pack && at < (uintptr_t)pack + pack_size, "a prefab's nodes copied out of the pack");

    for (uint32_t i = 0; i < 2; ++i)
    {
        const sr_3d_prefab_animation_t* played = &environment->animations[i];
        const sr_3d_prefab_animation_t* written = &animations[i];
        expect(played->channels_count == written->channels_count && played->values_count == written->values_count && played->frames_count == written->frames_count &&
            played->clips_count == written->clips_count && played->node == written->node, "an animation's fields");
        for (uint32_t k = 0; k < written->clips_count; ++k) { expect(clips_equal(&played->clips[k], &written->clips[k]), "an animation's clips"); }
    }
    expect(memcmp(environment->animations[0].channels, channels, sizeof(channels)) == 0, "an animation's channels");
    expect(memcmp(environment->animations[0].frames, frames, sizeof(frames)) == 0, "an animation's key frames");

    // An animation with no clips stays so, and plays the first mesh's.
    const sr_3d_scene_t* posed = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("posed"));
    const bool bare = posed != NULL && posed->environment != NULL && posed->environment->animations_count == 1 && posed->environment->animations[0].clips_count == 0;
    expect(bare, "an animation with no clips");
    if (!bare) { return; }
    sr_3d_world_t* world = sr_3d_world_create(NULL, assets_allocator);
    const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, sr_3d_world_instantiate(world, posed->environment, world->root));
    expect(animator != NULL && animator->clips == posed->environment->meshes[0]->clips && animator->clips_count == 1, "an animation that doesn't play its mesh's clips");
    sr_3d_world_destroy(world);
}

// The type of asset that expect_load()'s packs are refused for.
static sr_assets_type_t refused_type;

// Loads the pack with a field of it changed, then changes it back: it must load, or not, and say so.
static void expect_load(bool loads, void* field, const void* value, size_t size, const char* what)
{
    uint8_t before[8];
    assert(size <= sizeof(before));
    memcpy(before, field, size);
    memcpy(field, value, size);
    sr_assets_error_t error;
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator, .error = &error);
    char text[160];
    sr_assets_error_text(&error, text, sizeof(text));
    if ((assets != NULL) != loads)
    {
        fprintf(stderr, "sr_assets.h: a pack with %s %s: %s\n", what, loads ? "doesn't load" : "loads", text);
        failed = true;
    }
    else if (loads ? error.kind != SR_ASSETS_ERROR_NONE || error.reason != NULL :
        error.kind != SR_ASSETS_ERROR_INVALID || error.type != refused_type || error.reason == NULL)
    {
        fprintf(stderr, "sr_assets.h: a pack with %s has the wrong error: %s\n", what, text);
        failed = true;
    }
    sr_assets_unload(assets);
    memcpy(field, before, size);
}

#define REFUSED(field, type, value) { const type changed = (type)(value); assert(sizeof(field) == sizeof(type)); expect_load(false, &(field), &changed, sizeof(changed), #field " = " #value); }
#define LOADED(field, type, value) { const type changed = (type)(value); assert(sizeof(field) == sizeof(type)); expect_load(true, &(field), &changed, sizeof(changed), #field " = " #value); }

static sr_assets_file_section_t* pack_section(uint32_t type)
{
    const sr_assets_file_header_t* header = (const sr_assets_file_header_t*)(void*)pack;
    return (sr_assets_file_section_t*)(void*)(pack + header->sections_offset) + type;
}

static void* pack_at(uint32_t offset)
{
    return pack + offset;
}

// Loads size bytes of the pack with a field of it changed, then changes it back: the error it gives,
// as text, must be the one expected.
static void expect_error(sr_assets_error_kind_t kind, const char* expected, uint32_t size, void* field, uint32_t value, size_t field_size)
{
    uint8_t before[4];
    assert(field_size <= sizeof(before));
    memcpy(before, field, field_size);
    memcpy(field, &value, field_size);  // Little-endian, as packs are.
    sr_assets_error_t error;
    sr_assets_t* assets = sr_assets_load(pack, size, assets_allocator, .error = &error);
    char text[160];
    sr_assets_error_text(&error, text, sizeof(text));
    if (assets != NULL || error.kind != kind || strcmp(text, expected) != 0)
    {
        fprintf(stderr, "sr_assets.h: an error of kind %d, \"%s\", not \"%s\"\n", (int)error.kind, text, expected);
        failed = true;
    }
    sr_assets_unload(assets);
    memcpy(field, before, field_size);
}

#define ERROR(kind, expected, field, value) expect_error(SR_ASSETS_ERROR_##kind, expected, pack_size, &(field), (uint32_t)(value), sizeof(field))

// What an error says of each kind, and of each way to name what is refused.
static void check_errors(void)
{
    sr_assets_file_header_t* header = (sr_assets_file_header_t*)(void*)pack;
    sr_assets_file_mesh_t* mesh = (sr_assets_file_mesh_t*)pack_at(pack_section(SR_ASSETS_TYPE_MESH)->records_offset);
    sr_assets_file_submesh_t* submesh = (sr_assets_file_submesh_t*)pack_at(mesh->submeshes_offset);
    sr_assets_file_prefab_t* file = (sr_assets_file_prefab_t*)pack_at(pack_section(SR_ASSETS_TYPE_PREFAB)->records_offset);
    sr_3d_node_t* node = (sr_3d_node_t*)pack_at(file->nodes_offset);
    const sr_assets_file_animation_t* animation = (const sr_assets_file_animation_t*)pack_at(file->animations_offset);
    sr_3d_node_channel_t* channel = (sr_3d_node_channel_t*)pack_at(animation->channels_offset);
    sr_assets_file_scene_t* scenes = (sr_assets_file_scene_t*)pack_at(pack_section(SR_ASSETS_TYPE_SCENE)->records_offset);

    ERROR(NOT_A_PACK, "not an asset pack", header->magic[0], 'X');
    ERROR(VERSION, "a format version that this build can't read (3)", header->version, 3);
    ERROR(FIXED_SHIFT, "an SR_FIXED_SHIFT that isn't this build's (16)", header->fixed_shift, 16);
    char truncated[64];
    snprintf(truncated, sizeof(truncated), "a size larger than the bytes given (%u)", (unsigned)pack_size);
    expect_error(SR_ASSETS_ERROR_TRUNCATED, truncated, pack_size - 1u, header, 'S', 1);
    expect_error(SR_ASSETS_ERROR_NOT_A_PACK, "not an asset pack", sizeof(*header) - 1u, header, 'S', 1);
    ERROR(NOT_A_PACK, "sections outside the pack or misaligned (2)", header->sections_offset, 2);
    countdown = 0;
    ERROR(MEMORY, "not enough memory", header->magic[0], 'S');
    countdown = INT32_MAX;

    ERROR(INVALID, "mesh section: a record size that it can't have (4)", pack_section(SR_ASSETS_TYPE_MESH)->record_size, 4);
    ERROR(INVALID, "mesh 0: more than 256 colors (300)", mesh[0].colors_count, 300);
    ERROR(INVALID, "mesh 0, submesh 0: a material that isn't in the pack (99)", submesh[0].material, 99);
    ERROR(INVALID, "prefab 0, node 2: a parent that isn't before it (3)", node[NODE_BOX].parent, NODE_BODY);
    ERROR(INVALID, "prefab 0, animation 0: a camera's channel of a node that isn't a camera (12)", channel[CHANNEL_CAMERA_PLANES].node, NODE_GROUP);
    char unnamed[64];
    snprintf(unnamed, sizeof(unnamed), "scene 0 (0x%08x): an unknown clear (9)", (unsigned)sr_assets_hash("scene"));
    ERROR(INVALID, unnamed, scenes[SCENE].clear, 9);

    // Cut to fit.
    const sr_assets_error_t error = { .kind = SR_ASSETS_ERROR_NOT_A_PACK, .reason = "not an asset pack", .index = -1 };
    char cut[4] = { 'x', 'x', 'x', 'x' };
    sr_assets_error_text(&error, cut, 3);
    expect(strcmp(cut, "no") == 0 && cut[3] == 'x', "an error's text cut to fit");
}

// A pack written with names: without them it is the pack written by sr_assets_write(), byte for
// byte; with them, each is found by its hash once, and a names section that would read outside the
// pack, or is out of order, doesn't load.
static void check_names(void)
{
    static const char* const extra_names[] = { "camera", "scene", "camera" };
    void* plain = NULL;
    uint32_t plain_size = 0;
    expect(sr_assets_write_with_args(entries, ENTRIES_COUNT, assets_allocator, &plain, &plain_size, (sr_assets_write_args_t){ .names = false }) &&
        plain_size == pack_size && memcmp(plain, pack, pack_size) == 0, "a pack written without names that isn't sr_assets_write()'s");
    assets_free((sr_handle_t){ NULL }, plain);

    void* named = NULL;
    uint32_t named_size = 0;
    const sr_assets_write_args_t args = { .names = true, .extra_names = extra_names, .extra_names_count = 3 };
    const int32_t blocks_before = live_blocks;  // The pack being checked.
    for (int32_t i = 0; named == NULL && i < 1000; ++i)
    {
        countdown = i;
        const bool right = sr_assets_write_with_args(entries, ENTRIES_COUNT, assets_allocator, &named, &named_size, args);
        expect(right == (named != NULL) && right == (countdown >= 0), "a write of names with an allocation failing");
        expect(live_blocks == blocks_before + (right ? 1 : 0), "a write of names that leaves memory allocated");
    }
    countdown = INT32_MAX;
    if (named == NULL)
    {
        expect(false, "a pack with names isn't written");
        return;
    }
    sr_assets_t* assets = sr_assets_load(named, named_size, assets_allocator);
    expect(assets != NULL, "a pack with names doesn't load");
    if (assets != NULL)
    {
        const char* scene_name = sr_assets_name(assets, sr_assets_hash("scene"));
        const char* camera_name = sr_assets_name(assets, sr_assets_hash("camera"));
        expect(scene_name != NULL && strcmp(scene_name, "scene") == 0 && camera_name != NULL && strcmp(camera_name, "camera") == 0 &&
            sr_assets_name(assets, sr_assets_hash("posed")) != NULL && sr_assets_name(assets, sr_assets_hash("missing")) == NULL, "a pack's names");
        expect(sr_assets_get(assets, SR_ASSETS_TYPE_NAMES, sr_assets_hash("scene")) == NULL && sr_assets_count(assets, SR_ASSETS_TYPE_NAMES) == 0,
            "a pack's names as an asset");
        sr_assets_unload(assets);
    }
    assets = sr_assets_load(pack, pack_size, assets_allocator);
    expect(assets != NULL && sr_assets_name(assets, sr_assets_hash("scene")) == NULL, "a name in a pack without names");
    sr_assets_unload(assets);

    // Damaged, through the globals that expect_load() loads.
    uint8_t* const saved = pack;
    const uint32_t saved_size = pack_size;
    pack = (uint8_t*)named;
    pack_size = named_size;
    sr_assets_file_section_t* section = pack_section(SR_ASSETS_TYPE_NAMES);
    expect(section->type == SR_ASSETS_TYPE_NAMES && section->count == ENTRIES_COUNT + 1u, "a pack's names section");
    sr_assets_file_name_t* name = (sr_assets_file_name_t*)pack_at(section->records_offset);
    sr_assets_file_scene_t* scenes = (sr_assets_file_scene_t*)pack_at(pack_section(SR_ASSETS_TYPE_SCENE)->records_offset);
    ERROR(INVALID, "scene 0 \"scene\": an unknown clear (9)", scenes[SCENE].clear, 9);
    refused_type = SR_ASSETS_TYPE_NAMES;
    REFUSED(section->record_size, uint16_t, sizeof(sr_assets_file_name_t) - 4u);
    REFUSED(section->ids_count, uint32_t, 1);
    REFUSED(section->count, uint32_t, named_size);
    REFUSED(name[0].offset, uint32_t, 0);
    REFUSED(name[0].offset, uint32_t, named_size - name[0].length);
    REFUSED(name[0].length, uint32_t, name[0].length + 1u);
    REFUSED(name[1].hash, uint32_t, name[0].hash);
    // Just within: an empty name, its 0 another's.
    const uint32_t empty_offset = name[1].offset + name[1].length;
    sr_assets_file_name_t empty_name = name[0];
    empty_name.offset = empty_offset;
    empty_name.length = 0;
    expect_load(true, &name[0].offset, &empty_name.offset, 2 * sizeof(uint32_t), "an empty name");
    pack = saved;
    pack_size = saved_size;
    assets_free((sr_handle_t){ NULL }, named);
}

// A pack written before particles, whose prefabs' records are shorter: it loads, its prefabs with no
// particles, and its nodes can hold none.
static void check_short_prefabs(void)
{
    uint8_t* const saved = pack;
    pack = (uint8_t*)malloc(pack_size);
    if (pack == NULL) { pack = saved; expect(false, "no memory for a pack"); return; }
    memcpy(pack, saved, pack_size);
    sr_assets_file_section_t* section = pack_section(SR_ASSETS_TYPE_PREFAB);
    uint8_t* records = (uint8_t*)pack_at(section->records_offset);
    for (uint32_t i = 1; i < section->count; ++i) { memmove(records + (size_t)i * SR_ASSETS_PREFAB_SIZE_NO_PARTICLES, records + (size_t)i * section->record_size, SR_ASSETS_PREFAB_SIZE_NO_PARTICLES); }
    section->record_size = SR_ASSETS_PREFAB_SIZE_NO_PARTICLES;
    sr_assets_file_prefab_t* file = (sr_assets_file_prefab_t*)(void*)records;
    sr_3d_node_t* node = (sr_3d_node_t*)pack_at(file->nodes_offset);
    file->animations_count = 0;     // They change the particles, and pose the body.
    node[NODE_BODY].animation = 0;
    node[NODE_BODY].flags = 0;
    refused_type = SR_ASSETS_TYPE_PREFAB;
    REFUSED(node[NODE_FIRE].scope, uint32_t, 1);
    node[NODE_FIRE].kind = SR_3D_NODE_KIND_GROUP;
    node[NODE_FIRE].object = 0;
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
    const sr_3d_scene_t* loaded = assets != NULL ? (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("scene")) : NULL;
    expect(loaded != NULL && loaded->environment->particles_count == 0 && loaded->environment->nodes_count == NODES_COUNT, "a pack from before particles");
    sr_assets_unload(assets);
    free(pack);
    pack = saved;
}

// Each check of a load, by a pack that fails it alone, and what is just within some.
static void check_damaged(void)
{
    sr_assets_file_header_t* header = (sr_assets_file_header_t*)(void*)pack;
    sr_assets_file_scene_t* scenes = (sr_assets_file_scene_t*)pack_at(pack_section(SR_ASSETS_TYPE_SCENE)->records_offset);
    sr_assets_file_prefab_t* file = (sr_assets_file_prefab_t*)pack_at(pack_section(SR_ASSETS_TYPE_PREFAB)->records_offset);
    sr_3d_node_t* node = (sr_3d_node_t*)pack_at(file->nodes_offset);
    sr_3d_node_camera_t* camera = (sr_3d_node_camera_t*)pack_at(file->cameras_offset);
    sr_3d_node_light_t* lights = (sr_3d_node_light_t*)pack_at(file->lights_offset);
    uint32_t* mesh = (uint32_t*)pack_at(file->meshes_offset);
    uint32_t* sprite = (uint32_t*)pack_at(file->sprites_offset);
    sr_assets_file_animation_t* animation = (sr_assets_file_animation_t*)pack_at(file->animations_offset);
    sr_3d_node_channel_t* channel = (sr_3d_node_channel_t*)pack_at(animation[0].channels_offset);
    int32_t* value = (int32_t*)pack_at(animation[0].frames_offset) + VALUES_COUNT;  // The second key frame's.
    sr_assets_file_clip_t* clip = (sr_assets_file_clip_t*)pack_at(pack_section(SR_ASSETS_TYPE_CLIP)->records_offset) + animation[0].first_clip;
    const uint32_t meshes_count = pack_section(SR_ASSETS_TYPE_MESH)->count;
    const uint32_t sprites_count = pack_section(SR_ASSETS_TYPE_SPRITE)->count;
    const uint32_t textures_count = pack_section(SR_ASSETS_TYPE_TEXTURE)->count;
    const uint32_t clips_count = pack_section(SR_ASSETS_TYPE_CLIP)->count;
    expect(pack_section(SR_ASSETS_TYPE_PREFAB)->count == PREFABS_COUNT, "a scene's prefab written other than once");

    // A pack from before there were prefabs.
    LOADED(header->sections_count, uint32_t, SR_ASSETS_TYPE_PREFAB);
    // Scenes without the prefabs' section.
    refused_type = SR_ASSETS_TYPE_SCENE;
    REFUSED(pack_section(SR_ASSETS_TYPE_PREFAB)->type, uint16_t, 1000);
    refused_type = SR_ASSETS_TYPE_PREFAB;

    // The prefab's arrays.
    REFUSED(file->nodes_offset, uint32_t, 0);
    REFUSED(file->nodes_offset, uint32_t, pack_size - 4);
    REFUSED(file->nodes_offset, uint32_t, file->nodes_offset + 2);
    REFUSED(file->meshes_offset, uint32_t, 0);
    REFUSED(file->meshes_offset, uint32_t, pack_size - 4);
    REFUSED(file->sprites_offset, uint32_t, 0);
    REFUSED(file->sprites_offset, uint32_t, pack_size);
    REFUSED(file->cameras_offset, uint32_t, 0);
    REFUSED(file->cameras_offset, uint32_t, pack_size - 4);
    REFUSED(file->lights_offset, uint32_t, 0);
    REFUSED(file->lights_offset, uint32_t, pack_size - 4);
    REFUSED(file->animations_offset, uint32_t, 0);
    REFUSED(file->animations_offset, uint32_t, pack_size - 4);

    REFUSED(file->particles_offset, uint32_t, 0);
    REFUSED(file->particles_offset, uint32_t, pack_size - 4);

    // Particles.
    sr_assets_file_particles_t* emitting = (sr_assets_file_particles_t*)pack_at(file->particles_offset);
    REFUSED(emitting[1].sprite, uint32_t, sprites_count);
    LOADED(emitting[0].rate, int32_t, SR_INT32_TO_FIXED(4096) - 1);
    REFUSED(emitting[0].rate, int32_t, SR_INT32_TO_FIXED(4096));
    REFUSED(emitting[0].rate, int32_t, -1);
    LOADED(emitting[0].lifetime, int32_t, 4);
    REFUSED(emitting[0].lifetime, int32_t, 3);
    LOADED(emitting[0].lifetime, int32_t, SR_INT32_TO_FIXED(256) - 4);
    REFUSED(emitting[0].lifetime, int32_t, SR_INT32_TO_FIXED(256) - 3);
    REFUSED(emitting[0].lifetime, int32_t, INT32_MAX);
    REFUSED(emitting[0].lifetime_variation, int32_t, -1);
    REFUSED(emitting[0].scale_birth, int32_t, -1);
    REFUSED(emitting[0].scale_death, int32_t, -1);
    LOADED(emitting[0].scale_variation, int32_t, SR_FIXED_1);
    REFUSED(emitting[0].scale_variation, int32_t, SR_FIXED_1 + 1);
    REFUSED(emitting[0].scale_variation, int32_t, -1);

    // The first node, which is the instance's group's.
    REFUSED(node[NODE_INSTANCE].id, uint32_t, 1);
    REFUSED(node[NODE_INSTANCE].kind, uint8_t, SR_3D_NODE_KIND_LIGHT);
    REFUSED(node[NODE_INSTANCE].placement.position[0], int32_t, 1);
    REFUSED(node[NODE_INSTANCE].reserved, uint32_t, 1);

    // Parents before children, and what a bone hangs from.
    REFUSED(node[NODE_GROUP].parent, uint16_t, NODE_GROUP);
    REFUSED(node[NODE_BOX].parent, uint16_t, NODE_BODY);
    REFUSED(node[NODE_BOX].parent, uint16_t, NODES_COUNT);
    LOADED(node[NODE_BODY].parent, uint16_t, NODE_BOX);
    LOADED(node[NODE_SPRITE].bone, uint8_t, body.skin->bones_count - 1);
    REFUSED(node[NODE_SPRITE].bone, uint8_t, body.skin->bones_count);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, NODE_GROUP);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, NODE_BOX);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, NODE_INSTANCE);
    REFUSED(node[NODE_SPRITE].flags, uint8_t, 0);
    REFUSED(node[NODE_GROUP].flags, uint8_t, SR_3D_NODE_ON_BONE);

    // Objects.
    REFUSED(node[NODE_GROUP].kind, uint8_t, SR_3D_NODE_KIND_PARTICLES + 1);
    REFUSED(node[NODE_FIRE].object, uint16_t, PARTICLES_COUNT);
    REFUSED(mesh[MESH_BOX], uint32_t, meshes_count);
    REFUSED(mesh[MESH_BOX], uint32_t, SR_ASSETS_NONE);
    REFUSED(sprite[0], uint32_t, sprites_count);
    LOADED(node[NODE_GROUP].object, uint16_t, UINT16_MAX);
    REFUSED(node[NODE_BOX].object, uint16_t, MESHES_COUNT);
    REFUSED(node[NODE_SPRITE].object, uint16_t, 1);
    REFUSED(node[NODE_CAMERA].object, uint16_t, CAMERAS_COUNT);
    REFUSED(node[NODE_LIGHT].object, uint16_t, 1);
    REFUSED(node[NODE_SPRITE].frame, uint16_t, 4);

    // Placements.
    REFUSED(node[NODE_GROUP].placement.scale[0], int32_t, 0);
    REFUSED(node[NODE_GROUP].placement.scale[1], int32_t, 0);
    REFUSED(node[NODE_GROUP].placement.scale[2], int32_t, 0);
    LOADED(node[NODE_GROUP].placement.rotation.w, int32_t, 0);
    REFUSED(node[NODE_LIGHT].placement.scale[0], int32_t, SR_FIXED_1);
    REFUSED(node[NODE_LIGHT].placement.rotation.x, int32_t, SR_3D_QUATERNION_ONE / 2);
    REFUSED(node[NODE_GROUP].placement.rotation.w, int32_t, INT32_MIN);
    REFUSED(node[NODE_GROUP].placement.rotation.x, int32_t, SR_3D_QUATERNION_ONE);

    // A skin posed by an animation: one there is, with no more clips than its mesh, and a skin.
    REFUSED(node[NODE_BODY].animation, uint16_t, 2);
    REFUSED(node[NODE_BODY].animation, uint16_t, 0);
    REFUSED(node[NODE_BOX].animation, uint16_t, 1);
    REFUSED(node[NODE_SPRITE].animation, uint16_t, 1);
    REFUSED(node[NODE_BODY].flags, uint8_t, 0);
    REFUSED(node[NODE_BOX].flags, uint8_t, SR_3D_NODE_SKIN_POSED_BY_ANIMATION);
    REFUSED(node[NODE_LIGHT].flags, uint8_t, SR_3D_NODE_SKIN_POSED_BY_ANIMATION);

    // The same of an animation that plays the first mesh's: its clips, where the second has fewer.
    uint32_t* posed = (uint32_t*)pack_at(file[POSED_PREFAB].meshes_offset);
    const uint32_t swapped[2] = { posed[1], posed[0] };
    expect_load(false, posed, swapped, sizeof(swapped), "a second posed skin's mesh of fewer clips than the first");
    LOADED(posed[1], uint32_t, posed[0]);
    LOADED(animation[1].clips_count, uint16_t, 0);

    // Cameras and lights.
    REFUSED(camera[0].type, uint8_t, SR_3D_PROJECTION_ORTHOGRAPHIC + 1);
    REFUSED(camera[0].fovy, int32_t, 0);
    REFUSED(camera[0].fovy, int32_t, 1);
    REFUSED(camera[0].fovy, int32_t, SR_INT32_TO_FIXED(180));
    LOADED(camera[0].near, int32_t, SR_FIXED_1 / 128);
    REFUSED(camera[0].near, int32_t, SR_FIXED_1 / 128 - 1);
    REFUSED(camera[0].far, int32_t, cameras[0].near);
    REFUSED(camera[1].fovy, int32_t, 0);
    REFUSED(camera[1].fovy, int32_t, SR_FIXED_MAX);
    REFUSED(camera[1].near, int32_t, -1);
    LOADED(camera[1].far, int32_t, SR_FIXED_1 / 64);
    REFUSED(camera[1].far, int32_t, SR_FIXED_1 / 64 - 1);
    REFUSED(lights[0].type, uint8_t, SR_3D_NODE_LIGHT_SPOT + 1);

    // Animations: where they are played, their arrays, their clips and their channels.
    LOADED(animation[0].node, uint16_t, NODE_GROUP);
    REFUSED(animation[0].node, uint16_t, NODES_COUNT);
    REFUSED(animation[0].node, uint16_t, NODE_BODY);
    REFUSED(animation[1].node, uint16_t, NODE_INSTANCE);
    // Played on one node, they need as many clips: 2 and 1 above, 1 each here.
    assert(offsetof(sr_assets_file_animation_t, node) == offsetof(sr_assets_file_animation_t, clips_count) + sizeof(uint16_t));
    const uint16_t together[2] = { 1, NODE_BODY };
    expect_load(true, &animation[0].clips_count, together, sizeof(together), "two animations of a clip each on one node");
    REFUSED(animation[0].channels_offset, uint32_t, 0);
    REFUSED(animation[0].channels_offset, uint32_t, pack_size - 4);
    REFUSED(animation[0].frames_offset, uint32_t, 0);
    REFUSED(animation[0].frames_offset, uint32_t, pack_size - 4);
    REFUSED(animation[0].values_count, uint16_t, VALUES_COUNT - 1);
    REFUSED(animation[0].values_count, uint16_t, VALUES_COUNT + 1);
    REFUSED(animation[0].channels_count, uint16_t, CHANNELS_COUNT - 1);
    REFUSED(animation[0].frames_count, uint16_t, FRAMES_COUNT - 1);
    REFUSED(animation[0].first_clip, uint32_t, clips_count - 1);
    REFUSED(animation[0].first_clip, uint32_t, UINT32_MAX);
    REFUSED(clip[1].first_frame, uint16_t, 2);
    REFUSED(channel[CHANNEL_TRANSLATION].node, uint16_t, NODES_COUNT);
    REFUSED(channel[CHANNEL_TRANSLATION].node, uint16_t, NODE_INSTANCE);
    REFUSED(channel[CHANNEL_FLAT_PLANES].property, uint8_t, SR_3D_NODE_CHANNEL_PARTICLES_SCALES + 1);
    REFUSED(channel[CHANNEL_RATE].node, uint16_t, NODE_LIGHT);
    REFUSED(channel[CHANNEL_VELOCITY].node, uint16_t, NODE_SPRITE);
    REFUSED(value[VALUE_RATE], int32_t, -1);
    REFUSED(value[VALUE_RATE], int32_t, SR_INT32_TO_FIXED(4096));
    LOADED(value[VALUE_VELOCITY], int32_t, INT32_MIN);
    REFUSED(value[VALUE_SCALES], int32_t, -1);
    REFUSED(value[VALUE_SCALES + 1], int32_t, -1);
    // Stepped, each is as good, and its values are checked as they are blended.
    for (uint32_t i = 0; i < CHANNELS_COUNT; ++i) { LOADED(channel[i].property, uint8_t, channels[i].property | SR_3D_NODE_CHANNEL_STEPPED); }
    REFUSED(channel[CHANNEL_FLAT_PLANES].property, uint8_t, (SR_3D_NODE_CHANNEL_PARTICLES_SCALES + 1) | SR_3D_NODE_CHANNEL_STEPPED);
    REFUSED(channel[CHANNEL_FRAME].property, uint8_t, SR_3D_NODE_CHANNEL_TRANSLATION | SR_3D_NODE_CHANNEL_STEPPED);
    REFUSED(channel[CHANNEL_FADE].property, uint8_t, SR_3D_NODE_CHANNEL_SHININESS + 0x40);
    REFUSED(channel[CHANNEL_LIGHT_COLOR].node, uint16_t, NODE_CAMERA);
    REFUSED(channel[CHANNEL_LIGHT_COLOR].node, uint16_t, NODE_BOX);
    REFUSED(channel[CHANNEL_CAMERA_FOVY].node, uint16_t, NODE_LIGHT);
    REFUSED(channel[CHANNEL_CAMERA_PLANES].node, uint16_t, NODE_GROUP);
    LOADED(channel[CHANNEL_CAMERA_PLANES].node, uint16_t, NODE_CAMERA_AGAIN);
    REFUSED(channel[CHANNEL_TEXCOORD_OFFSET].node, uint16_t, NODE_GROUP);
    REFUSED(channel[CHANNEL_TEXCOORD_OFFSET].node, uint16_t, NODE_SPRITE);
    REFUSED(channel[CHANNEL_TEXCOORD_OFFSET].submesh, uint8_t, box.submeshes_count);
    LOADED(channel[CHANNEL_TEXCOORD_OFFSET].node, uint16_t, NODE_BODY);
    // Of a submesh without a material, which is otherwise fine.
    const sr_assets_file_mesh_t* box_record = (const sr_assets_file_mesh_t*)pack_at(pack_section(SR_ASSETS_TYPE_MESH)->records_offset) + mesh[MESH_BOX];
    sr_assets_file_submesh_t* box_submesh = (sr_assets_file_submesh_t*)pack_at(box_record->submeshes_offset);
    REFUSED(box_submesh->material, uint32_t, SR_ASSETS_NONE);
    REFUSED(channel[CHANNEL_FRAME].property, uint8_t, SR_3D_NODE_CHANNEL_TRANSLATION);
    REFUSED(channel[CHANNEL_FRAME].node, uint16_t, NODE_BOX);
    REFUSED(value[VALUE_ROTATION + 1], int32_t, 0);
    REFUSED(value[VALUE_SCALE + 2], int32_t, 0);
    REFUSED(value[VALUE_FADE], int32_t, 256);
    REFUSED(value[VALUE_FADE], int32_t, -1);
    REFUSED(value[VALUE_FRAME], int32_t, 4);
    REFUSED(value[VALUE_FRAME], int32_t, -1);
    REFUSED(value[VALUE_TEXCOORD_SCALE], int32_t, 0);
    REFUSED(value[VALUE_TEXCOORD_SCALE + 1], int32_t, 0);
    REFUSED(value[VALUE_FOVY], int32_t, 0);
    REFUSED(value[VALUE_FOVY], int32_t, SR_INT32_TO_FIXED(180));
    REFUSED(value[VALUE_PLANES], int32_t, SR_FIXED_1 / 128 - 1);
    REFUSED(value[VALUE_PLANES + 1], int32_t, F(0.5f));
    LOADED(value[VALUE_FLAT_PLANES + 1], int32_t, SR_FIXED_1 / 64);
    REFUSED(value[VALUE_FLAT_PLANES + 1], int32_t, SR_FIXED_1 / 64 - 1);
    REFUSED(value[VALUE_FLAT_PLANES], int32_t, -1);
    // The last key frame's too.
    REFUSED(value[VALUES_COUNT + VALUE_FOVY], int32_t, 0);

    // Scenes. The sprite's image is a bitmap, which can't be a background.
    const sr_assets_file_sheet_t* sheet = (const sr_assets_file_sheet_t*)pack_at(pack_section(SR_ASSETS_TYPE_SHEET)->records_offset);
    refused_type = SR_ASSETS_TYPE_SCENE;
    REFUSED(scenes[SCENE].environment, uint32_t, PREFABS_COUNT);
    REFUSED(scenes[SCENE].environment, uint32_t, SR_ASSETS_NONE);
    REFUSED(scenes[SCENE].background_texture, uint32_t, textures_count);
    REFUSED(scenes[SCENE].background_texture, uint32_t, sheet->texture);
    LOADED(scenes[SCENE].camera, uint16_t, 0);
    REFUSED(scenes[SCENE].camera, uint16_t, NODE_GROUP);
    REFUSED(scenes[SCENE].camera, uint16_t, NODES_COUNT);
    REFUSED(scenes[EMPTY_SCENE].camera, uint16_t, NODE_CAMERA);
    REFUSED(scenes[SCENE].clear, uint8_t, SR_3D_SCENE_CLEAR_COLOR + 1);
    LOADED(scenes[SCENE].fog.far_distance, int32_t, 0);
    REFUSED(scenes[SCENE].fog.near_distance, int32_t, -1);
    REFUSED(scenes[SCENE].fog.far_distance, int32_t, fog.near_distance);
}

// Textures with mipmaps, and one whose size can't have them: loaded, the levels are what was written,
// and a record whose levels would be read outside the pack, or aren't laid out as they are drawn,
// doesn't load. The colours are exact in 565, so that every pixel format gives them back.
static void check_mipmaps_packed(void)
{
    enum { KEYED, ALPHA, BITS, ODD, TEXTURES };
    static sr_pixel_t keyed_pixels[8 * 2 + 4 + 2 + 1];
    static sr_alpha_texel_t alpha_texels[4 * 4 + 4 + 1];
    static sr_pixel_t odd_pixels[3 * 2];
    const uint32_t keyed_count = sizeof(keyed_pixels) / sizeof(keyed_pixels[0]);
    const uint32_t alpha_count = sizeof(alpha_texels) / sizeof(alpha_texels[0]);
    #define COLOR_565(i) sr_pack_pixel((uint8_t)(((i) & 31u) << 3 | ((i) & 31u) >> 2), (uint8_t)(((i) * 7u & 63u) << 2 | ((i) * 7u & 63u) >> 4), (uint8_t)(((i) * 3u & 31u) << 3 | ((i) * 3u & 31u) >> 2))
    for (uint32_t i = 0; i < keyed_count; ++i) { keyed_pixels[i] = COLOR_565(i + 1u); }
    for (uint32_t i = 0; i < alpha_count; ++i) { alpha_texels[i] = (sr_alpha_texel_t)COLOR_565(i + 40u) | (sr_alpha_texel_t)(i * 12u) << SR_ALPHA_TEXEL_SHIFT; }
    for (uint32_t i = 0; i < 6; ++i) { odd_pixels[i] = COLOR_565(i + 80u); }
    #undef COLOR_565
    #define IMAGE(pixels, w, h, texel, kind, ...) { .buffer = (uint8_t*)(pixels), .width = (w), .height = (h), .pitch = (w) * sizeof(texel), .scissor_x1 = (w) - 1, .scissor_y1 = (h) - 1, \
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external | (kind)), __VA_ARGS__ }
    const sr_backbuffer_t images[TEXTURES] =
    {
        [KEYED] = IMAGE(keyed_pixels, 8, 2, sr_pixel_t, sr_backbuffer_type_keyed, .key = keyed_pixels[3], .mipmaps_count = 3),
        [ALPHA] = IMAGE(alpha_texels, 4, 4, sr_alpha_texel_t, sr_backbuffer_type_alpha, .mipmaps_count = 2),
        [BITS] = star_image,
        [ODD] = IMAGE(odd_pixels, 3, 2, sr_pixel_t, 0, .mipmaps_count = 0),
    };
    #undef IMAGE
    static const char* const names[TEXTURES] = { "keyed", "alpha", "bits", "odd" };
    sr_assets_entry_t textures[TEXTURES];
    for (uint32_t i = 0; i < TEXTURES; ++i) { textures[i] = (sr_assets_entry_t){ SR_ASSETS_TYPE_TEXTURE, names[i], &images[i] }; }

    uint8_t* saved = pack;
    const uint32_t saved_size = pack_size;
    void* written = NULL;
    expect(sr_assets_write(textures, TEXTURES, assets_allocator, &written, &pack_size), "a pack of textures with mipmaps isn't written");
    if (written == NULL) { pack_size = saved_size; return; }
    pack = (uint8_t*)written;
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
    expect(assets != NULL, "a pack of textures with mipmaps doesn't load");
    for (uint32_t i = 0; assets != NULL && i < TEXTURES; ++i)
    {
        const sr_backbuffer_t* loaded = (const sr_backbuffer_t*)sr_assets_get(assets, SR_ASSETS_TYPE_TEXTURE, sr_assets_hash(names[i]));
        const bool right = loaded != NULL && loaded->width == images[i].width && loaded->height == images[i].height && loaded->type == images[i].type &&
            loaded->mipmaps_count == images[i].mipmaps_count && loaded->pitch == images[i].pitch;
        expect(right, "a texture with mipmaps loaded");
        if (!right) { continue; }
        const size_t size = i == KEYED ? sizeof(keyed_pixels) : i == ALPHA ? sizeof(alpha_texels) : (size_t)loaded->pitch * loaded->height;
        expect(memcmp(loaded->buffer, images[i].buffer, size) == 0, "a texture's mipmaps' pixels");
        expect(i != KEYED || loaded->key == images[i].key, "a texture with mipmaps' key");
    }
    sr_assets_unload(assets);

    sr_assets_file_texture_t* record = (sr_assets_file_texture_t*)pack_at(pack_section(SR_ASSETS_TYPE_TEXTURE)->records_offset);
    refused_type = SR_ASSETS_TYPE_TEXTURE;
    for (uint32_t i = 0; i < 4; ++i) { LOADED(record[KEYED].mipmaps_count, uint16_t, i); }
    REFUSED(record[KEYED].mipmaps_count, uint16_t, 4);
    REFUSED(record[KEYED].mipmaps_count, uint16_t, 32);
    REFUSED(record[KEYED].mipmaps_count, uint16_t, 256);
    REFUSED(record[KEYED].mipmaps_count, uint16_t, 65535);
    REFUSED(record[ALPHA].mipmaps_count, uint16_t, 3);
    REFUSED(record[BITS].mipmaps_count, uint16_t, 1);
    REFUSED(record[ODD].mipmaps_count, uint16_t, 1);
    REFUSED(record[KEYED].pitch, uint16_t, 18);
    REFUSED(record[ALPHA].pitch, uint16_t, 20);
    REFUSED(record[KEYED].width, uint16_t, 7);
    REFUSED(record[KEYED].height, uint16_t, 3);
    // Room for the image and all its levels but the last pixel, then for that too.
    const uint32_t keyed_bytes = keyed_count * 2u;
    REFUSED(record[KEYED].pixels_offset, uint32_t, pack_size - keyed_bytes + 2u);
    LOADED(record[KEYED].pixels_offset, uint32_t, pack_size - keyed_bytes);
    REFUSED(record[ALPHA].pixels_offset, uint32_t, pack_size - alpha_count * 4u + 4u);
    LOADED(record[ALPHA].pixels_offset, uint32_t, pack_size - alpha_count * 4u);
    pack = saved;
    pack_size = saved_size;
    assets_free((sr_handle_t){ NULL }, written);
}

// Sheets with a table of their frames, and one without: loaded, they are what was written, and one
// whose frames would be read outside the pack or its image doesn't load.
static void check_frames_packed(void)
{
    enum { TABLE, ONE, GRID, SHEETS, FRAMES = 3 };
    // Of an 8 by 8 image: a part of it, no pixels, and all of a frame of 7 by 6.
    static const sr_sprite_frame_t table[FRAMES] = { { 5, 2, 3, 6, 4, 0 }, { 0, 0, 0, 0, 0, 0 }, { 1, 2, 7, 6, 0, 0 } };
    const sr_sprite_sheet_t sheets[SHEETS] =
    {
        [TABLE] = { .image = &star_image, .w = 7, .h = 6, .count = FRAMES, .frames = table },
        [ONE] = { .image = &star_image, .w = 9, .h = 9, .frames = table },     // Larger than its image, and a count of 0 for 1.
        [GRID] = { .image = &star_image, .x = 1, .y = 2, .w = 3, .h = 6, .stride_x = 4, .count = 2 },
    };
    static const char* const names[SHEETS] = { "table", "one", "grid" };
    sr_assets_entry_t entries_of_sheets[SHEETS];
    for (uint32_t i = 0; i < SHEETS; ++i) { entries_of_sheets[i] = (sr_assets_entry_t){ SR_ASSETS_TYPE_SHEET, names[i], &sheets[i] }; }

    uint8_t* saved = pack;
    const uint32_t saved_size = pack_size;
    void* written = NULL;
    expect(sr_assets_write(entries_of_sheets, SHEETS, assets_allocator, &written, &pack_size), "a pack of sheets isn't written");
    if (written == NULL) { pack_size = saved_size; return; }
    pack = (uint8_t*)written;
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
    expect(assets != NULL, "a pack of sheets doesn't load");
    for (uint32_t i = 0; assets != NULL && i < SHEETS; ++i)
    {
        const sr_sprite_sheet_t* a = &sheets[i];
        const sr_sprite_sheet_t* b = (const sr_sprite_sheet_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SHEET, sr_assets_hash(names[i]));
        const bool right = b != NULL && a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h && a->stride_x == b->stride_x && a->stride_y == b->stride_y &&
            a->columns == b->columns && a->count == b->count && (a->frames == NULL) == (b->frames == NULL);
        expect(right, "a sheet loaded");
        if (!right || a->frames == NULL) { continue; }
        expect(memcmp(a->frames, b->frames, (a->count == 0 ? 1u : a->count) * sizeof(sr_sprite_frame_t)) == 0, "a sheet's table");
        const uintptr_t at = (uintptr_t)b->frames;
        expect(at >= (uintptr_t)pack && at < (uintptr_t)pack + pack_size, "a sheet's table copied out of the pack");
    }
    sr_assets_unload(assets);

    sr_assets_file_section_t* section = pack_section(SR_ASSETS_TYPE_SHEET);
    sr_assets_file_sheet_t* record = (sr_assets_file_sheet_t*)pack_at(section->records_offset);
    sr_sprite_frame_t* frame = (sr_sprite_frame_t*)pack_at(record[TABLE].frames_offset);
    refused_type = SR_ASSETS_TYPE_SHEET;
    REFUSED(record[TABLE].frames_offset, uint32_t, pack_size - sizeof(table) + 2);
    REFUSED(record[TABLE].frames_offset, uint32_t, record[TABLE].frames_offset + 1);
    REFUSED(record[TABLE].count, uint16_t, 65535);
    REFUSED(record[TABLE].w, int16_t, 0);
    REFUSED(record[TABLE].w, int16_t, -7);
    REFUSED(record[TABLE].h, int16_t, 0);
    REFUSED(record[TABLE].w, int16_t, 6);
    REFUSED(record[TABLE].h, int16_t, 5);
    LOADED(record[TABLE].w, int16_t, INT16_MAX);
    LOADED(frame[0].x, int16_t, 0);
    REFUSED(frame[0].x, int16_t, -1);
    REFUSED(frame[0].x, int16_t, 6);
    REFUSED(frame[0].y, int16_t, -1);
    REFUSED(frame[0].y, int16_t, 3);
    REFUSED(frame[0].w, int16_t, -1);
    REFUSED(frame[0].w, int16_t, INT16_MAX);
    REFUSED(frame[0].h, int16_t, -1);
    LOADED(frame[0].h, int16_t, 0);
    LOADED(frame[0].offset_x, int16_t, 0);
    REFUSED(frame[0].offset_x, int16_t, -1);
    REFUSED(frame[0].offset_x, int16_t, 5);
    REFUSED(frame[0].offset_y, int16_t, -1);
    REFUSED(frame[0].offset_y, int16_t, 1);
    REFUSED(frame[FRAMES - 1].y, int16_t, 3);
    // Without its table, as builds from before tables read its record: refused, not drawn as a grid.
    REFUSED(record[TABLE].frames_offset, uint32_t, 0);
    REFUSED(record[ONE].frames_offset, uint32_t, 0);

    // A pack from before tables, whose sheets' records are shorter.
    uint8_t* records = (uint8_t*)record;
    record[TABLE] = record[GRID];
    record[ONE] = record[GRID];
    for (uint32_t i = 1; i < SHEETS; ++i) { memmove(records + (size_t)i * SR_ASSETS_SHEET_SIZE_NO_FRAMES, records + (size_t)i * section->record_size, SR_ASSETS_SHEET_SIZE_NO_FRAMES); }
    section->record_size = SR_ASSETS_SHEET_SIZE_NO_FRAMES;
    assets = sr_assets_load(pack, pack_size, assets_allocator);
    const sr_sprite_sheet_t* grid = assets != NULL ? (const sr_sprite_sheet_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SHEET, sr_assets_hash("grid")) : NULL;
    expect(grid != NULL && grid->frames == NULL && grid->x == 1 && grid->count == 2, "a pack from before sheets had tables");
    sr_assets_unload(assets);

    pack = saved;
    pack_size = saved_size;
    assets_free((sr_handle_t){ NULL }, written);
}

// Every byte of some records changed in turn: what loads makes a world, with nothing asserted or,
// under the sanitizers, read out of bounds.
static void check_bytes(const char* scene_name, uint32_t offset, size_t size)
{
    static const uint8_t flips[] = { 0x01, 0x80, 0xff };
    for (size_t i = 0; i < size * sizeof(flips); ++i)
    {
        uint8_t* byte = &pack[offset + i / sizeof(flips)];
        const uint8_t before = *byte;
        *byte ^= flips[i % sizeof(flips)];
        sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
        if (assets != NULL)
        {
            sr_3d_world_destroy(sr_3d_world_create((const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash(scene_name)), assets_allocator));
            sr_assets_unload(assets);
        }
        *byte = before;
    }
}

bool check_assets(void)
{
    failed = false;
    countdown = INT32_MAX;
    live_blocks = 0;
    star_image = (sr_backbuffer_t){ .buffer = star_bits, .width = 8, .height = 8, .pitch = 1, .scissor_x1 = 7, .scissor_y1 = 7,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_external) };
    sky_image = (sr_backbuffer_t){ .buffer = (uint8_t*)sky_pixels, .width = 2, .height = 2, .pitch = 2 * sizeof(sr_pixel_t), .scissor_x1 = 1, .scissor_y1 = 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external) };
    sky_pixels[0] = SR_PIXEL_RED;
    sky_pixels[1] = SR_PIXEL_GREEN;
    sky_pixels[2] = SR_PIXEL_BLUE;
    sky_pixels[3] = SR_PIXEL_WHITE;
    box = cube_mesh;
    body = test_character_mesh;
    body.clips_count = 1;
    runner = test_character_mesh;
    runner.clips_count = 2;

    // Each allocation of the write failing in turn, then none, and the same of the load.
    void* written = NULL;
    for (int32_t i = 0; written == NULL && i < 1000; ++i)
    {
        countdown = i;
        const bool right = sr_assets_write(entries, ENTRIES_COUNT, assets_allocator, &written, &pack_size);
        expect(right == (written != NULL) && right == (countdown >= 0), "a write with an allocation failing");
        expect(live_blocks == (right ? 1 : 0), "a write that leaves memory allocated");
    }
    if (written == NULL)
    {
        expect(false, "a pack isn't written");
        return false;
    }
    pack = (uint8_t*)written;
    countdown = 0;
    expect(sr_assets_load(pack, pack_size, assets_allocator) == NULL, "a load with its allocation failing");
    countdown = INT32_MAX;
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
    expect(assets != NULL, "a pack of scenes doesn't load");
    if (assets != NULL)
    {
        check_loaded(assets);
        sr_assets_unload(assets);
        check_errors();
        check_damaged();
    check_short_prefabs();
        check_names();
        check_mipmaps_packed();
        check_frames_packed();

        const sr_assets_file_section_t* prefabs = pack_section(SR_ASSETS_TYPE_PREFAB);
        const sr_assets_file_prefab_t file = *(const sr_assets_file_prefab_t*)pack_at(prefabs->records_offset);
        check_bytes("scene", prefabs->records_offset, sizeof(file));
        check_bytes("scene", file.nodes_offset, file.nodes_count * sizeof(sr_3d_node_t));
        check_bytes("scene", file.meshes_offset, file.meshes_count * sizeof(uint32_t));
        check_bytes("scene", file.cameras_offset, file.cameras_count * sizeof(sr_3d_node_camera_t));
        check_bytes("scene", file.animations_offset, file.animations_count * sizeof(sr_assets_file_animation_t));
        check_bytes("scene", ((const sr_assets_file_animation_t*)pack_at(file.animations_offset))->channels_offset, sizeof(channels));
        const sr_assets_file_prefab_t posed = ((const sr_assets_file_prefab_t*)pack_at(prefabs->records_offset))[POSED_PREFAB];
        check_bytes("posed", posed.nodes_offset, posed.nodes_count * sizeof(sr_3d_node_t));
        check_bytes("posed", posed.meshes_offset, posed.meshes_count * sizeof(uint32_t));
        check_bytes("posed", posed.animations_offset, posed.animations_count * sizeof(sr_assets_file_animation_t));
        check_bytes("scene", pack_section(SR_ASSETS_TYPE_SCENE)->records_offset, ENTRIES_COUNT * sizeof(sr_assets_file_scene_t));
    }
    assets_free((sr_handle_t){ NULL }, pack);
    expect(live_blocks == 0, "memory left allocated");
    return !failed;
}
