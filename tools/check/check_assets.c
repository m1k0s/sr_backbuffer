// Part of the check driver (check.c): sr_assets.h's prefabs and scenes. Written and loaded they are
// what they were, and a pack with any field damaged that a world would follow isn't loaded. What
// they draw is for test_scene_graph (apps/demo/tests_scene_graph.c).
//
// A pack's records are internal to the library, so this file builds an implementation of its own to
// reach them. Its public functions take other names here, as the driver links the demo's
// implementation too: one added to the library is renamed below.
#define sr_assets_load check_assets_load
#define sr_assets_unload check_assets_unload
#define sr_assets_get check_assets_get
#define sr_assets_hash check_assets_hash
#define sr_assets_write check_assets_write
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

enum { NODE_GROUP, NODE_BOX, NODE_BODY, NODE_SPRITE, NODE_CAMERA, NODE_ORTHOGRAPHIC, NODE_LIGHT, NODE_CAMERA_AGAIN, NODES_COUNT };
enum { CHANNEL_TRANSLATION, CHANNEL_ROTATION, CHANNEL_SCALE, CHANNEL_VISIBLE, CHANNEL_ALPHA, CHANNEL_FRAME, CHANNELS_COUNT };
enum { VALUE_ROTATION = 3, VALUE_SCALE = 7, VALUE_ALPHA = 11, VALUE_FRAME = 12, VALUES_COUNT = 13, FRAMES_COUNT = 3 };

static uint8_t star_bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };
static sr_pixel_t sky_pixels[4];
static sr_backbuffer_t star_image;
static sr_backbuffer_t sky_image;
static const sr_sprite_sheet_t star_sheet = { .image = &star_image, .w = 2, .h = 8, .count = 4 };
static const sr_3d_sprite_t star = { .sheet = &star_sheet, .size = { SR_FIXED_1, SR_FIXED_1 } };
static sr_3d_mesh_t box;    // With no skin.
static sr_3d_mesh_t body;   // With a skin and one clip.

static const sr_3d_node_camera_t camera = { .fovy = SR_INT32_TO_FIXED(60), .near = F(0.5f), .far = SR_INT32_TO_FIXED(100), .scope = 5, .type = SR_3D_PROJECTION_PERSPECTIVE };
static const sr_3d_node_camera_t orthographic = { .fovy = SR_INT32_TO_FIXED(10), .near = 0, .far = SR_INT32_TO_FIXED(50), .scope = 6, .type = SR_3D_PROJECTION_ORTHOGRAPHIC };
static const sr_3d_node_light_t light = { .color = { F(0.1f), F(0.2f), F(0.3f) }, .attenuation = { 1, 2, 3 }, .spot_angle = 4, .spot_exponent = 5, .scope = 7, .type = SR_3D_NODE_LIGHT_SPOT };

#define NODE(kind_, object_, parent_, ...) .placement = __VA_ARGS__, .object = (object_), .scope = SR_3D_NODE_SCOPE_ALL, .parent = (parent_), .kind = (kind_), .alpha = 255
static const sr_3d_node_t nodes[NODES_COUNT] =
{
    { NODE(SR_3D_NODE_KIND_GROUP, NULL, SR_3D_PREFAB_NONE, AT(1.0f, 2.0f, 3.0f)), .id = 11, .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE },
    { NODE(SR_3D_NODE_KIND_MESH, &box, NODE_GROUP, AT(4.0f, 5.0f, 6.0f)), .id = 12, .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE, .flags = SR_3D_NODE_HIDDEN | SR_3D_NODE_UNPICKABLE },
    { NODE(SR_3D_NODE_KIND_MESH, &body, NODE_GROUP, AT(0.0f, 0.0f, 0.0f)), .id = 13, .animation = 1, .bone = SR_3D_NODE_NO_BONE },
    { NODE(SR_3D_NODE_KIND_SPRITE, &star, NODE_BODY, AT(0.0f, 1.0f, 0.0f)), .id = 14, .frame = 3, .animation = SR_3D_PREFAB_NONE, .bone = TEST_CHARACTER_BONE_ARM_RIGHT },
    { NODE(SR_3D_NODE_KIND_CAMERA, &camera, SR_3D_PREFAB_NONE, AT(0.0f, 0.0f, 9.0f)), .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE },
    { NODE(SR_3D_NODE_KIND_CAMERA, &orthographic, NODE_CAMERA, AT(0.0f, 0.0f, 0.0f)), .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE },
    { NODE(SR_3D_NODE_KIND_LIGHT, &light, SR_3D_PREFAB_NONE, AT(0.0f, 9.0f, 0.0f)), .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE },
    { NODE(SR_3D_NODE_KIND_CAMERA, &camera, SR_3D_PREFAB_NONE, AT(9.0f, 0.0f, 0.0f)), .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE },
};

static const sr_3d_node_channel_t channels[CHANNELS_COUNT] =
{
    { NODE_GROUP, SR_3D_NODE_CHANNEL_TRANSLATION, 0 }, { NODE_GROUP, SR_3D_NODE_CHANNEL_ROTATION, 0 }, { NODE_BOX, SR_3D_NODE_CHANNEL_SCALE, 0 },
    { NODE_BOX, SR_3D_NODE_CHANNEL_VISIBLE, 0 }, { NODE_BODY, SR_3D_NODE_CHANNEL_ALPHA, 0 }, { NODE_SPRITE, SR_3D_NODE_CHANNEL_FRAME, 0 },
};
static const int32_t frames[FRAMES_COUNT * VALUES_COUNT] =
{
    0, 0, 0,            0, 0, 0, SR_3D_QUATERNION_ONE,  SR_FIXED_1, SR_FIXED_1, SR_FIXED_1, 1, 255, 0,
    F(1.0f), 0, 0,      0, SR_3D_QUATERNION_ONE, 0, 0,  F(2.0f), SR_FIXED_1, SR_FIXED_1,    0, 128, 1,
    F(2.0f), 0, 0,      -SR_3D_QUATERNION_ONE, 0, 0, 0, F(3.0f), SR_FIXED_1, SR_FIXED_1,    1, 0, 3,
};
static const sr_fixed_t times[2] = { 0, SR_FIXED_1 };
static const sr_3d_animation_clip_t clips[2] =
{
    { .frame_times = times, .first_frame = 0, .frames_count = 2 },
    { .frames_per_second = SR_INT32_TO_FIXED(4), .first_frame = 1, .frames_count = 2, .loops = true },
};
static const sr_3d_animation_clip_t followed_clip = { .frames_per_second = SR_INT32_TO_FIXED(8), .frames_count = 6 };
static const sr_3d_prefab_animation_t animations[2] =
{
    { .channels = channels, .frames = frames, .clips = clips, .channels_count = CHANNELS_COUNT, .values_count = VALUES_COUNT, .frames_count = FRAMES_COUNT, .clips_count = 2, .node = SR_3D_PREFAB_NONE },
    // One that only a skin follows.
    { .clips = &followed_clip, .frames_count = 6, .clips_count = 1, .node = NODE_BODY },
};
static const sr_3d_prefab_t prefab = { nodes, animations, NODES_COUNT, 2 };
static const sr_3d_fog_t fog = { { 10, 20, 30 }, SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(20) };
static const sr_3d_scene_t scene = { .environment = &prefab, .background_image = &sky_image, .fog = &fog, .camera = NODE_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 1, 2, 3 } };
static const sr_3d_scene_t empty_scene = { .camera = SR_3D_PREFAB_NONE, .clear = SR_3D_SCENE_CLEAR_Z_BUFFER };

// The scenes by name, and the prefab, its clips and all it holds through them.
static const sr_assets_entry_t entries[] =
{
    { SR_ASSETS_TYPE_SCENE, "scene", &scene },
    { SR_ASSETS_TYPE_SCENE, "empty", &empty_scene },
};
enum { SCENE, EMPTY_SCENE, ENTRIES_COUNT };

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
    expect(empty->environment == NULL && empty->background_image == NULL && empty->fog == NULL && empty->camera == SR_3D_PREFAB_NONE && empty->clear == SR_3D_SCENE_CLEAR_Z_BUFFER,
        "an empty scene");
    expect(loaded->camera == scene.camera && loaded->clear == scene.clear && memcmp(loaded->background_color, scene.background_color, 3) == 0, "a scene's fields");
    expect(loaded->fog != NULL && memcmp(loaded->fog->color, fog.color, 3) == 0 && loaded->fog->near_distance == fog.near_distance && loaded->fog->far_distance == fog.far_distance, "a scene's fog");
    expect(loaded->background_image != NULL && loaded->background_image->width == 2 && memcmp(loaded->background_image->buffer, sky_pixels, sizeof(sky_pixels)) == 0, "a scene's background image");

    const sr_3d_prefab_t* environment = loaded->environment;
    expect(environment != NULL && environment->nodes_count == NODES_COUNT && environment->animations_count == 2, "a scene's environment");
    if (environment == NULL || environment->nodes_count != NODES_COUNT || environment->animations_count != 2) { return; }
    for (uint32_t i = 0; i < NODES_COUNT; ++i)
    {
        const sr_3d_node_t* a = &environment->nodes[i];
        const sr_3d_node_t* b = &nodes[i];
        expect(memcmp(&a->placement, &b->placement, sizeof(a->placement)) == 0 && a->id == b->id && a->scope == b->scope && a->parent == b->parent && a->frame == b->frame &&
            a->animation == b->animation && a->bone == b->bone && a->kind == b->kind && a->flags == b->flags && a->alpha == b->alpha && (a->object == NULL) == (b->object == NULL), "a node's fields");
    }
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)environment->nodes[NODE_BODY].object;
    expect(mesh->vertices_count == body.vertices_count && mesh->skin != NULL && mesh->clips_count == 1 && clips_equal(mesh->clips, body.clips), "a node's mesh");
    expect(((const sr_3d_mesh_t*)environment->nodes[NODE_BOX].object)->vertices_count == box.vertices_count, "another node's mesh");
    expect(((const sr_3d_sprite_t*)environment->nodes[NODE_SPRITE].object)->sheet->count == 4, "a node's sprite");
    const sr_3d_node_camera_t* a = (const sr_3d_node_camera_t*)environment->nodes[NODE_CAMERA].object;
    const sr_3d_node_camera_t* b = (const sr_3d_node_camera_t*)environment->nodes[NODE_ORTHOGRAPHIC].object;
    expect(a->fovy == camera.fovy && a->near == camera.near && a->far == camera.far && a->scope == camera.scope && a->type == camera.type, "a node's camera");
    expect(b->fovy == orthographic.fovy && b->near == orthographic.near && b->far == orthographic.far && b->scope == orthographic.scope && b->type == orthographic.type, "a node's orthographic camera");
    expect(environment->nodes[NODE_CAMERA_AGAIN].object == a, "a camera of two nodes is written twice");
    const sr_3d_node_light_t* lit = (const sr_3d_node_light_t*)environment->nodes[NODE_LIGHT].object;
    expect(lit->color.r == light.color.r && lit->color.g == light.color.g && lit->color.b == light.color.b && memcmp(lit->attenuation, light.attenuation, sizeof(light.attenuation)) == 0 &&
        lit->spot_angle == light.spot_angle && lit->spot_exponent == light.spot_exponent && lit->scope == light.scope && lit->type == light.type, "a node's light");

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
}

static uint8_t* pack;
static uint32_t pack_size;

// Loads the pack with a field of it changed, then changes it back: it must load, or not.
static void expect_load(bool loads, void* field, const void* value, size_t size, const char* what)
{
    uint8_t before[8];
    assert(size <= sizeof(before));
    memcpy(before, field, size);
    memcpy(field, value, size);
    sr_assets_t* assets = sr_assets_load(pack, pack_size, assets_allocator);
    if ((assets != NULL) != loads)
    {
        fprintf(stderr, "sr_assets.h: a pack with %s %s\n", what, loads ? "doesn't load" : "loads");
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

// Each check of a load, by a pack that fails it alone, and what is just within some.
static void check_damaged(void)
{
    sr_assets_file_header_t* header = (sr_assets_file_header_t*)(void*)pack;
    sr_assets_file_scene_t* scenes = (sr_assets_file_scene_t*)pack_at(pack_section(SR_ASSETS_TYPE_SCENE)->records_offset);
    sr_assets_file_prefab_t* file = (sr_assets_file_prefab_t*)pack_at(pack_section(SR_ASSETS_TYPE_PREFAB)->records_offset);
    sr_assets_file_node_t* node = (sr_assets_file_node_t*)pack_at(file->nodes_offset);
    sr_assets_file_camera_t* cameras = (sr_assets_file_camera_t*)pack_at(file->cameras_offset);
    sr_assets_file_light_t* lights = (sr_assets_file_light_t*)pack_at(file->lights_offset);
    sr_assets_file_animation_t* animation = (sr_assets_file_animation_t*)pack_at(file->animations_offset);
    sr_3d_node_channel_t* channel = (sr_3d_node_channel_t*)pack_at(animation[0].channels_offset);
    int32_t* value = (int32_t*)pack_at(animation[0].frames_offset) + VALUES_COUNT;  // The second key frame's.
    sr_assets_file_clip_t* clip = (sr_assets_file_clip_t*)pack_at(pack_section(SR_ASSETS_TYPE_CLIP)->records_offset) + animation[0].first_clip;
    const uint32_t meshes_count = pack_section(SR_ASSETS_TYPE_MESH)->count;
    const uint32_t sprites_count = pack_section(SR_ASSETS_TYPE_SPRITE)->count;
    const uint32_t textures_count = pack_section(SR_ASSETS_TYPE_TEXTURE)->count;
    const uint32_t clips_count = pack_section(SR_ASSETS_TYPE_CLIP)->count;
    expect(file->cameras_count == 2 && file->lights_count == 1 && pack_section(SR_ASSETS_TYPE_PREFAB)->count == 1, "what is written of a prefab");

    // A pack from before there were prefabs.
    LOADED(header->sections_count, uint32_t, SR_ASSETS_TYPE_PREFAB);
    // Scenes without the prefabs' section.
    REFUSED(pack_section(SR_ASSETS_TYPE_PREFAB)->type, uint16_t, 1000);

    // The prefab's arrays.
    REFUSED(file->nodes_offset, uint32_t, 0);
    REFUSED(file->nodes_offset, uint32_t, pack_size - 4);
    REFUSED(file->nodes_offset, uint32_t, file->nodes_offset + 2);
    REFUSED(file->cameras_offset, uint32_t, 0);
    REFUSED(file->cameras_offset, uint32_t, pack_size - 4);
    REFUSED(file->lights_offset, uint32_t, 0);
    REFUSED(file->lights_offset, uint32_t, pack_size - 4);
    REFUSED(file->animations_offset, uint32_t, 0);
    REFUSED(file->animations_offset, uint32_t, pack_size - 4);

    // Parents before children, and what a bone hangs from.
    REFUSED(node[NODE_GROUP].parent, uint16_t, NODE_GROUP);
    REFUSED(node[NODE_BOX].parent, uint16_t, NODE_BODY);
    REFUSED(node[NODE_BOX].parent, uint16_t, NODES_COUNT);
    LOADED(node[NODE_BODY].parent, uint16_t, NODE_BOX);
    LOADED(node[NODE_SPRITE].bone, uint8_t, body.skin->bones_count - 1);
    REFUSED(node[NODE_SPRITE].bone, uint8_t, body.skin->bones_count);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, NODE_GROUP);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, NODE_BOX);
    REFUSED(node[NODE_SPRITE].parent, uint16_t, SR_3D_PREFAB_NONE);

    // Objects.
    REFUSED(node[NODE_GROUP].kind, uint8_t, SR_3D_NODE_KIND_LIGHT + 1);
    REFUSED(node[NODE_GROUP].object, uint32_t, 0);
    REFUSED(node[NODE_BOX].object, uint32_t, meshes_count);
    REFUSED(node[NODE_BOX].object, uint32_t, SR_ASSETS_NONE);
    REFUSED(node[NODE_SPRITE].object, uint32_t, sprites_count);
    REFUSED(node[NODE_CAMERA].object, uint32_t, 2);
    REFUSED(node[NODE_LIGHT].object, uint32_t, 1);
    REFUSED(node[NODE_SPRITE].frame, uint16_t, 4);

    // Placements.
    REFUSED(node[NODE_GROUP].scale[0], int32_t, 0);
    REFUSED(node[NODE_GROUP].scale[1], int32_t, 0);
    REFUSED(node[NODE_GROUP].scale[2], int32_t, 0);
    REFUSED(node[NODE_GROUP].rotation[3], int32_t, 0);
    REFUSED(node[NODE_GROUP].rotation[3], int32_t, INT32_MIN);
    REFUSED(node[NODE_GROUP].rotation[0], int32_t, SR_3D_QUATERNION_ONE);

    // A skin that follows an animation: one there is, with no more clips than its mesh, and a skin.
    REFUSED(node[NODE_BODY].animation, uint16_t, 2);
    REFUSED(node[NODE_BODY].animation, uint16_t, 0);
    REFUSED(node[NODE_BOX].animation, uint16_t, 1);
    REFUSED(node[NODE_SPRITE].animation, uint16_t, 1);

    // Cameras and lights.
    REFUSED(cameras[0].type, uint8_t, SR_3D_PROJECTION_ORTHOGRAPHIC + 1);
    REFUSED(cameras[0].fovy, int32_t, 0);
    REFUSED(cameras[0].fovy, int32_t, 1);
    REFUSED(cameras[0].fovy, int32_t, SR_INT32_TO_FIXED(180));
    LOADED(cameras[0].near_distance, int32_t, SR_FIXED_1 / 128);
    REFUSED(cameras[0].near_distance, int32_t, SR_FIXED_1 / 128 - 1);
    REFUSED(cameras[0].far_distance, int32_t, camera.near);
    REFUSED(cameras[1].fovy, int32_t, 0);
    REFUSED(cameras[1].fovy, int32_t, SR_FIXED_MAX);
    REFUSED(cameras[1].near_distance, int32_t, -1);
    LOADED(cameras[1].far_distance, int32_t, SR_FIXED_1 / 64);
    REFUSED(cameras[1].far_distance, int32_t, SR_FIXED_1 / 64 - 1);
    REFUSED(lights[0].type, uint8_t, SR_3D_NODE_LIGHT_SPOT + 1);

    // Animations: where they are played, their arrays, their clips and their channels.
    LOADED(animation[0].node, uint16_t, NODE_GROUP);
    REFUSED(animation[0].node, uint16_t, NODES_COUNT);
    REFUSED(animation[0].node, uint16_t, NODE_BODY);
    REFUSED(animation[1].node, uint16_t, SR_3D_PREFAB_NONE);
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
    REFUSED(channel[CHANNEL_FRAME].property, uint8_t, SR_3D_NODE_CHANNEL_FRAME + 1);
    REFUSED(channel[CHANNEL_FRAME].property, uint8_t, SR_3D_NODE_CHANNEL_TRANSLATION);
    REFUSED(channel[CHANNEL_FRAME].node, uint16_t, NODE_BOX);
    REFUSED(value[VALUE_ROTATION + 1], int32_t, 0);
    REFUSED(value[VALUE_SCALE + 2], int32_t, 0);
    REFUSED(value[VALUE_ALPHA], int32_t, 256);
    REFUSED(value[VALUE_ALPHA], int32_t, -1);
    REFUSED(value[VALUE_FRAME], int32_t, 4);
    REFUSED(value[VALUE_FRAME], int32_t, -1);

    // Scenes. The sprite's image is a bitmap, which can't be a background.
    const sr_assets_file_sheet_t* sheet = (const sr_assets_file_sheet_t*)pack_at(pack_section(SR_ASSETS_TYPE_SHEET)->records_offset);
    REFUSED(scenes[SCENE].environment, uint32_t, 1);
    REFUSED(scenes[SCENE].environment, uint32_t, SR_ASSETS_NONE);
    REFUSED(scenes[SCENE].background_texture, uint32_t, textures_count);
    REFUSED(scenes[SCENE].background_texture, uint32_t, sheet->texture);
    LOADED(scenes[SCENE].camera, uint16_t, SR_3D_PREFAB_NONE);
    REFUSED(scenes[SCENE].camera, uint16_t, NODE_GROUP);
    REFUSED(scenes[SCENE].camera, uint16_t, NODES_COUNT);
    REFUSED(scenes[EMPTY_SCENE].camera, uint16_t, 0);
    REFUSED(scenes[SCENE].clear, uint8_t, SR_3D_SCENE_CLEAR_COLOR + 1);
    LOADED(scenes[SCENE].fog_far, int32_t, 0);
    REFUSED(scenes[SCENE].fog_near, int32_t, -1);
    REFUSED(scenes[SCENE].fog_far, int32_t, fog.near_distance);
}

// Every byte of some records changed in turn: what loads makes a world, with nothing asserted or,
// under the sanitizers, read out of bounds.
static void check_bytes(uint32_t offset, size_t size)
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
            sr_3d_world_destroy(sr_3d_world_create((const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("scene")), assets_allocator));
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
    box = *cube_mesh();
    body = *test_character_mesh();
    body.clips_count = 1;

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
        check_damaged();

        const sr_assets_file_section_t* prefabs = pack_section(SR_ASSETS_TYPE_PREFAB);
        const sr_assets_file_prefab_t file = *(const sr_assets_file_prefab_t*)pack_at(prefabs->records_offset);
        check_bytes(prefabs->records_offset, sizeof(file));
        check_bytes(file.nodes_offset, file.nodes_count * sizeof(sr_assets_file_node_t));
        check_bytes(file.cameras_offset, file.cameras_count * sizeof(sr_assets_file_camera_t));
        check_bytes(file.animations_offset, file.animations_count * sizeof(sr_assets_file_animation_t));
        check_bytes(((const sr_assets_file_animation_t*)pack_at(file.animations_offset))->channels_offset, sizeof(channels));
        check_bytes(pack_section(SR_ASSETS_TYPE_SCENE)->records_offset, ENTRIES_COUNT * sizeof(sr_assets_file_scene_t));
    }
    assets_free((sr_handle_t){ NULL }, pack);
    expect(live_blocks == 0, "memory left allocated");
    return !failed;
}
