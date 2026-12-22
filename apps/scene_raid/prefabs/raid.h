// scene_raid's prefabs and scene, written by hand as an exporter would write them: the source of
// resources/raid.srpack and raid_assets.h. The app doesn't include it, so a change here needs both
// made again, from the repository's root, in one line:
//
//   tools/assets/make_pack.py RAID apps/scene_raid/resources/raid.srpack apps/scene_raid/raid_assets.h
//       apps/scene_raid/prefabs/raid.h apps/content/meshes/character_male_g.h
//
// The raider is character-male-g from Mini Characters 2.0 by Kenney (www.kenney.nl, CC0:
// apps/content/meshes/kenney_mini_characters_license.txt). Everything else is boxes.

#ifndef RAID_H_
#define RAID_H_

#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "character_male_g.h"

#ifdef  __cplusplus
extern "C" {
#endif

// What make_pack.py packs: each X(<prefab>) is <prefab>_prefab and each X(<scene>) is <scene>_scene.
#define RAID_PREFABS(X) X(gate) X(raider) X(sword)
#define RAID_SCENES(X) X(yard)

// The names whose sr_assets_hash() the nodes' ids are, and those of the gate's clips.
#define RAID_NODE_NAMES "gate", "hand"
#define GATE_PREFAB_CLIP_NAMES "shut", "opening", "shutting"

extern const sr_3d_prefab_t gate_prefab;
extern const sr_3d_prefab_t raider_prefab;
extern const sr_3d_prefab_t sword_prefab;
extern const sr_3d_scene_t yard_scene;

#ifdef  __cplusplus
}
#endif

#endif // RAID_H_

// Compiled once in the file that defines RAID_IMPLEMENTATION, however many of its includes reach
// this header.
#if defined(RAID_IMPLEMENTATION) && !defined(RAID_IMPLEMENTED_)
#define RAID_IMPLEMENTED_

#define F(f) SR_FLOAT_TO_FIXED(f)
#define Q(f) ((int32_t)((f) * SR_3D_QUATERNION_ONE))

// sr_assets_hash() of the nodes' names.
#define RAID_ID_GATE 0x1660eb12u
#define RAID_ID_HAND 0xc4ba2f20u

// What is seen, and what the game picks: the boxes round the raiders alone (SCOPE_TARGET in app.c
// too).
#define SCOPE_SCENERY 1u
#define SCOPE_TARGET 2u

// The meshes: boxes 2 units across, a colour each, and the raider.
static const int16_t raid_box_positions[] PROGMEM = {
    -16384, -16384, -16384,
    -16384,  16384, -16384,
     16384, -16384, -16384,
     16384,  16384, -16384,
     16384, -16384,  16384,
     16384,  16384,  16384,
    -16384, -16384,  16384,
    -16384,  16384,  16384,
     16384,  16384, -16384,
    -16384,  16384, -16384,
     16384,  16384,  16384,
    -16384,  16384,  16384,
    -16384, -16384, -16384,
     16384, -16384, -16384,
    -16384, -16384,  16384,
     16384, -16384,  16384,
    -16384, -16384,  16384,
    -16384,  16384,  16384,
    -16384, -16384, -16384,
    -16384,  16384, -16384,
     16384, -16384, -16384,
     16384,  16384, -16384,
     16384, -16384,  16384,
     16384,  16384,  16384,
};
static const int8_t raid_box_normals[] PROGMEM = {
       0,    0, -127,
       0,    0, -127,
       0,    0, -127,
       0,    0, -127,
       0,    0,  127,
       0,    0,  127,
       0,    0,  127,
       0,    0,  127,
       0,  127,    0,
       0,  127,    0,
       0,  127,    0,
       0,  127,    0,
       0, -127,    0,
       0, -127,    0,
       0, -127,    0,
       0, -127,    0,
    -127,    0,    0,
    -127,    0,    0,
    -127,    0,    0,
    -127,    0,    0,
     127,    0,    0,
     127,    0,    0,
     127,    0,    0,
     127,    0,    0,
};
static const uint16_t raid_box_strips[] PROGMEM = {
       0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   10,   11,   12,   13,   14,   15,
      16,   17,   18,   19,   20,   21,   22,   23,
};
static const uint16_t raid_box_strip_lengths[] PROGMEM = {
    4,
    4,
    4,
    4,
    4,
    4,
};
static const sr_3d_material_t raid_box_material = { .emissive = { F(0.4f), F(0.4f), F(0.4f) }, .diffuse = { F(0.6f), F(0.6f), F(0.6f) } };
static const sr_3d_submesh_t raid_box_submesh =
{
    .strips = raid_box_strips, .strips_count = sizeof(raid_box_strips) / sizeof(*raid_box_strips),
    .strip_lengths = raid_box_strip_lengths, .strip_lengths_count = sizeof(raid_box_strip_lengths) / sizeof(*raid_box_strip_lengths),
    .material = &raid_box_material,
};
#define RAID_BOX_MESH(...) { .positions = raid_box_positions, .vertices_count = sizeof(raid_box_positions) / sizeof(*raid_box_positions) / 3, .positions_range_log2 = 1, \
    .positions_extents = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .normals = raid_box_normals, .color = { __VA_ARGS__ }, .submeshes = &raid_box_submesh, .submeshes_count = 1 }
enum { BOX_FLOOR, BOX_STONE, BOX_WOOD, BOX_GOLD, BOX_STEEL, BOX_COUNT };
static const sr_3d_mesh_t raid_boxes[BOX_COUNT] =
{
    [BOX_FLOOR] = RAID_BOX_MESH(104, 132, 88),
    [BOX_STONE] = RAID_BOX_MESH(150, 146, 140),
    [BOX_WOOD] = RAID_BOX_MESH(134, 88, 50),
    [BOX_GOLD] = RAID_BOX_MESH(240, 190, 60),
    [BOX_STEEL] = RAID_BOX_MESH(214, 222, 232),
};
enum { MESH_RAIDER = BOX_COUNT, MESH_COUNT };
static const sr_3d_mesh_t* const raid_meshes[MESH_COUNT] = { &raid_boxes[BOX_FLOOR], &raid_boxes[BOX_STONE], &raid_boxes[BOX_WOOD], &raid_boxes[BOX_GOLD], &raid_boxes[BOX_STEEL], &character_male_g_mesh };

// A box: the placement comes last, as AT() or written out. Each prefab's first node is its
// instance's group, which isn't given, and the parent of what has none here.
#define BOX(box_, parent_, ...) { .placement = __VA_ARGS__, .object = (box_), .parent = (parent_), .kind = SR_3D_NODE_KIND_MESH, .scope = SCOPE_SCENERY }
#define UPRIGHT { 0, 0, 0, SR_3D_QUATERNION_ONE }
#define AT(x, y, z, sx, sy, sz) { { F(x), F(y), F(z) }, UPRIGHT, { F(sx), F(sy), F(sz) } }
#define TURNED(x, y, z, ...) { { F(x), F(y), F(z) }, __VA_ARGS__, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }

// The yard. Each gate's placeholder faces the chest, down its own -z.
#define GATE_DISTANCE 6.0f
enum { YARD, YARD_SUN, YARD_CAMERA, YARD_FLOOR, YARD_CHEST, YARD_CHEST_BODY, YARD_CHEST_LID, YARD_GATE_LEFT, YARD_GATE_BACK, YARD_GATE_RIGHT, YARD_COUNT };
#define GATE_PLACE(x, z, ...) { .placement = TURNED(x, 0, z, __VA_ARGS__), .id = RAID_ID_GATE }
static const sr_3d_node_t yard_nodes[YARD_COUNT] =
{
    // 50 degrees down, from over the camera's right shoulder.
    [YARD_SUN] = { .placement.rotation = { Q(-0.403058), Q(0.272532), Q(0.127084), Q(0.864361) }, .kind = SR_3D_NODE_KIND_LIGHT },
    // 40 degrees down. resize() moves it back until the yard fits.
    [YARD_CAMERA] = { .placement = TURNED(0, 8, 10, { Q(-0.342020), 0, 0, Q(0.939693) }), .kind = SR_3D_NODE_KIND_CAMERA },
    [YARD_FLOOR] = BOX(BOX_FLOOR, YARD, AT(0, -0.1f, 3, 8.4f, 0.1f, 11.4f)),
    [YARD_CHEST] = { .kind = SR_3D_NODE_KIND_GROUP },
    [YARD_CHEST_BODY] = BOX(BOX_WOOD, YARD_CHEST, AT(0, 0.35f, 0, 0.6f, 0.35f, 0.4f)),
    [YARD_CHEST_LID] = BOX(BOX_GOLD, YARD_CHEST, AT(0, 0.8f, 0, 0.64f, 0.1f, 0.44f)),
    [YARD_GATE_LEFT] = GATE_PLACE(-GATE_DISTANCE, 0, { 0, Q(-0.707107), 0, Q(0.707107) }),
    [YARD_GATE_BACK] = GATE_PLACE(0, -GATE_DISTANCE, { 0, SR_3D_QUATERNION_ONE, 0, 0 }),
    [YARD_GATE_RIGHT] = GATE_PLACE(GATE_DISTANCE, 0, { 0, Q(0.707107), 0, Q(0.707107) }),
};
static const sr_3d_node_camera_t yard_camera = { .fovy = SR_INT32_TO_FIXED(50), .near = SR_FIXED_1, .far = SR_INT32_TO_FIXED(60) };
static const sr_3d_node_light_t yard_sun = { .color = { F(1.0f), F(0.96f), F(0.88f) }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_prefab_t yard = { .nodes = yard_nodes, .meshes = raid_meshes, .cameras = &yard_camera, .lights = &yard_sun,
    .nodes_count = YARD_COUNT, .meshes_count = MESH_COUNT, .cameras_count = 1, .lights_count = 1 };
const sr_3d_scene_t yard_scene = { .environment = &yard, .camera = YARD_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 52, 66, 84 } };

// A gate, whose door sinks into the ground. It rests shut, its animation's first clip.
enum { GATE, GATE_LEFT_POST, GATE_RIGHT_POST, GATE_LINTEL, GATE_DOOR, GATE_COUNT };
static const sr_3d_node_t gate_nodes[GATE_COUNT] =
{
    [GATE_LEFT_POST] = BOX(BOX_STONE, GATE, AT(-1.0f, 1.2f, 0, 0.25f, 1.2f, 0.3f)),
    [GATE_RIGHT_POST] = BOX(BOX_STONE, GATE, AT(1.0f, 1.2f, 0, 0.25f, 1.2f, 0.3f)),
    [GATE_LINTEL] = BOX(BOX_STONE, GATE, AT(0, 2.55f, 0, 1.35f, 0.2f, 0.35f)),
    [GATE_DOOR] = BOX(BOX_WOOD, GATE, AT(0, 1.15f, 0, 0.75f, 1.15f, 0.08f)),
};
static const sr_3d_node_channel_t gate_channels[1] = { { GATE_DOOR, SR_3D_NODE_CHANNEL_TRANSLATION, 0 } };
static const int32_t gate_frames[3][3] = { { 0, F(1.15f), 0 }, { 0, F(-1.2f), 0 }, { 0, F(1.15f), 0 } };
static const sr_3d_animation_clip_t gate_clips[3] =
{
    { .frames_per_second = SR_FIXED_1, .first_frame = 0, .frames_count = 1 },
    { .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 0, .frames_count = 2 },
    { .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 1, .frames_count = 2 },
};
static const sr_3d_prefab_animation_t gate_animation = { .channels = gate_channels, .frames = gate_frames[0], .clips = gate_clips,
    .channels_count = 1, .values_count = 3, .frames_count = 3, .clips_count = 3, .node = GATE };
const sr_3d_prefab_t gate_prefab = { .nodes = gate_nodes, .meshes = raid_meshes, .animations = &gate_animation,
    .nodes_count = GATE_COUNT, .meshes_count = MESH_COUNT, .animations_count = 1 };

// A raider: the character, whose skin the instance's animation poses, the place in its hand for
// a sword, and the hidden box that taps are picked against.
enum { RAIDER, RAIDER_BODY, RAIDER_HAND, RAIDER_TARGET, RAIDER_COUNT };
static const sr_3d_node_t raider_nodes[RAIDER_COUNT] =
{
    [RAIDER_BODY] = { .placement = AT(0, 0, 0, 2, 2, 2), .object = MESH_RAIDER, .kind = SR_3D_NODE_KIND_MESH, .scope = SCOPE_SCENERY,
        .animation = 0, .flags = SR_3D_NODE_SKIN_POSED_BY_ANIMATION },
    // The fist, with the character at rest, its arms out to the sides.
    [RAIDER_HAND] = { .placement.position = { F(0.32f), F(0.29f), F(-0.04f) }, .parent = RAIDER_BODY, .id = RAID_ID_HAND,
        .bone = CHARACTER_MALE_G_BONE_ARM_RIGHT, .flags = SR_3D_NODE_ON_BONE },
    [RAIDER_TARGET] = { .placement = AT(0, 0.9f, 0, 0.8f, 1.0f, 0.8f), .object = BOX_STONE, .kind = SR_3D_NODE_KIND_MESH, .scope = SCOPE_TARGET,
        .flags = SR_3D_NODE_HIDDEN },
};
// With no channels and no clips, it plays those of the mesh whose skin it poses.
static const sr_3d_prefab_animation_t raider_animation = { .node = RAIDER };
const sr_3d_prefab_t raider_prefab = { .nodes = raider_nodes, .meshes = raid_meshes, .animations = &raider_animation,
    .nodes_count = RAIDER_COUNT, .meshes_count = MESH_COUNT, .animations_count = 1 };

// A sword, from its grip along -z.
enum { SWORD, SWORD_BLADE, SWORD_GUARD, SWORD_COUNT };
static const sr_3d_node_t sword_nodes[SWORD_COUNT] =
{
    [SWORD_BLADE] = BOX(BOX_STEEL, SWORD, AT(0, 0, -0.26f, 0.012f, 0.03f, 0.22f)),
    [SWORD_GUARD] = BOX(BOX_GOLD, SWORD, AT(0, 0, -0.05f, 0.02f, 0.08f, 0.02f)),
};
const sr_3d_prefab_t sword_prefab = { .nodes = sword_nodes, .meshes = raid_meshes, .nodes_count = SWORD_COUNT, .meshes_count = MESH_COUNT };

#undef AT
#undef BOX
#undef F
#undef GATE_DISTANCE
#undef GATE_PLACE
#undef Q
#undef RAID_BOX_MESH
#undef RAID_ID_GATE
#undef RAID_ID_HAND
#undef SCOPE_SCENERY
#undef SCOPE_TARGET
#undef TURNED
#undef UPRIGHT

#endif // RAID_IMPLEMENTATION
