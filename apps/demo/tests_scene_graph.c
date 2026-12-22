#include "tests.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#define SR_ASSETS_WRITER 1
#include "sr_assets.h"
#include "cube.h"
#include "meshes/test_character.h"
#include <string.h>

/*
 * test_scene_graph: a world (sr_3d_scene.h) drawn by sr_3d_world_draw(), in fog, seen by a camera
 * that swings with the angle on a boom:
 *
 * - The environment, a prefab: a floor, a box turning with a smaller one hanging from it, which
 *   the box's scale shears, and a ring of stars (sprites), one faded. The boom is scaled, which
 *   mustn't show.
 * - Two instances of another prefab, a character walking with a sword on its arm's bone. The
 *   second is faded, its sword more so, and out of the light's scope.
 * - Nodes that mustn't be drawn: one hidden, one under a hidden group, one of another scope and
 *   one under a group of alpha 0. Lights that mustn't light: one hidden and one of another scope.
 *   Those that do: an ambient one, two directional ones and a lamp (omni) by the first character.
 * - Then a second world over the first, with no clear of its own, drawn through the first's
 *   camera: a red box beside the first character.
 * - With from_pack, the same from an asset pack (sr_assets.h) of them, written and loaded on first
 *   use, which must draw the same pixels.
 *
 * test_scene_order: a world whose order shows, seen from a camera that goes all the way round it.
 * The car is one node, its body opaque and its windows glass. Each thing's index is out of order:
 *
 * - A fir (opaque) and a bush either side of the car (alpha sprites, one before the car by index
 *   and one after) show through its windows, and the bush on the camera's side is over them.
 * - A crate that fades, between the car and a bush, is blended in its place among them.
 * - A halo of layer -1 is behind everything though it adds and has no depth, and a marker of layer 1,
 *   with no depth either, is over the glass though it is opaque.
 *
 * test_scene_over: the same world over a background image of a few pixels, stretched, with a second
 * world over it, a 3D HUD that clears the z-buffer alone. Its own camera is further from its things
 * than the car is from the first's, so that without its clear the car would hide them.
 *
 * test_scene_animation: a world whose nodes its animations move, at a time from 0 to 2 seconds that
 * goes with sina. Each frame plays it again from the start, in steps:
 *
 * - A door turns on its hinge and fades, and a lamp over it moves and goes out. Once it has opened,
 *   that event plays the clip that shuts it, blended into.
 * - Two instances of one character, whose skins their animations pose, at different speeds, each
 *   with its sword on its arm. One blends from a walk into a kick.
 *
 * test_scene_materials: four crates of one mesh, in the same level, at a time as
 * test_scene_animation's. The first two are instances whose animation scrolls and scales the
 * texture of their bodies and makes their sides glow and go from opaque to nearly clear, at two
 * speeds. The third has its side's colour and its body's shading changed by the game. The last
 * shares the mesh's materials, so nothing done to the others may show on it.
 *
 * The _by_hand functions draw the same with sr_3d's own calls, each transform multiplied out from
 * the same placements and each fade, layer and kind written down, so the two must draw the same
 * pixels: with sr_3d_draw_mesh() and sr_3d_draw_sprites(), or with bands, through a triangle list
 * of that many.
 *
 * Laid out from the backbuffer's size; panning moves the camera on its boom. The worlds, the
 * stars' image, the z-buffer and the list are made on first use through the backbuffer's
 * allocator, the z-buffer again when the backbuffer's size changes.
 */

#define GRAPH_STARS 10      // More than sr_3d_world_draw() hands on at a time.
#define GRAPH_CHARACTER_SCALE SR_INT32_TO_FIXED(3)

#define GRAPH_SCOPE_LIT 1u
#define GRAPH_SCOPE_UNLIT 2u
#define GRAPH_SCOPE_UNSEEN 4u

#define GRAPH_F(f) SR_FLOAT_TO_FIXED(f)
#define GRAPH_Q(f) ((int32_t)((f) * SR_3D_QUATERNION_ONE))
#define GRAPH_UPRIGHT { 0, 0, 0, SR_3D_QUATERNION_ONE }
#define GRAPH_IDENTITY { { 0, 0, 0 }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }
// A prefab's first node isn't given, as it is its instance's group's: 0 is the parent of those at the top.
#define GRAPH_NODE(kind_, object_, parent_, scope_, flags_, fade_, ...) \
    { .placement = __VA_ARGS__, .object = (object_), .scope = (scope_), .parent = (parent_), .kind = (kind_), .flags = (flags_), .fade = (fade_) }

// The boxes are made from the cube on first use, so that the nodes can be constant.
static sr_3d_mesh_t graph_box;
static sr_3d_mesh_t graph_red_box;
static sr_3d_mesh_t graph_sword;
static sr_sprite_sheet_t graph_star_sheet;
static const sr_3d_sprite_t graph_star = { .sheet = &graph_star_sheet, .size = { GRAPH_F(0.8f), GRAPH_F(0.8f) }, .color = SR_PIXEL_YELLOW };
static uint8_t graph_star_bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };

static const sr_3d_node_camera_t graph_cameras[1] =
{
    { .fovy = SR_INT32_TO_FIXED(60), .near = GRAPH_F(0.5f), .far = SR_INT32_TO_FIXED(100), .scope = GRAPH_SCOPE_LIT | GRAPH_SCOPE_UNLIT },
};
enum { GRAPH_LIGHT_SUN, GRAPH_LIGHT_RED, GRAPH_LIGHT_UNSEEN, GRAPH_LIGHT_AMBIENT, GRAPH_LIGHT_LAMP, GRAPH_LIGHT_COUNT };
static const sr_3d_node_light_t graph_lights[GRAPH_LIGHT_COUNT] =
{
    { .color = { GRAPH_F(1.0f), GRAPH_F(0.95f), GRAPH_F(0.8f) }, .scope = GRAPH_SCOPE_LIT, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
    { .color = { GRAPH_F(0.3f), 0, 0 }, .scope = GRAPH_SCOPE_LIT, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
    { .color = { SR_FIXED_1, 0, 0 }, .scope = GRAPH_SCOPE_UNSEEN, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
    { .color = { GRAPH_F(0.1f), GRAPH_F(0.12f), GRAPH_F(0.25f) }, .scope = SR_3D_NODE_SCOPE_ALL, .type = SR_3D_NODE_LIGHT_AMBIENT },
    { .color = { GRAPH_F(0.3f), GRAPH_F(0.9f), GRAPH_F(0.3f) }, .attenuation = { GRAPH_F(0.5f), 0, GRAPH_F(0.3f) }, .scope = GRAPH_SCOPE_LIT, .type = SR_3D_NODE_LIGHT_OMNI },
};

// What the nodes of each prefab below hold, by index.
static const sr_3d_mesh_t* const graph_level_meshes[1] = { &graph_box };
enum { GRAPH_WALKER_MESH_CHARACTER, GRAPH_WALKER_MESH_SWORD, GRAPH_WALKER_MESH_COUNT };
static const sr_3d_mesh_t* const graph_walker_meshes[GRAPH_WALKER_MESH_COUNT] = { &test_character_mesh, &graph_sword };

enum
{
    GRAPH_LEVEL_GROUP, GRAPH_LEVEL_AMBIENT, GRAPH_LEVEL_HIDDEN_LIGHT, GRAPH_LEVEL_UNSEEN_LIGHT, GRAPH_LEVEL_SUN, GRAPH_LEVEL_SECOND_LIGHT, GRAPH_LEVEL_LAMP,
    GRAPH_LEVEL_BOOM, GRAPH_LEVEL_CAMERA, GRAPH_LEVEL_FLOOR, GRAPH_LEVEL_BOX, GRAPH_LEVEL_SMALL_BOX,
    GRAPH_LEVEL_HIDDEN, GRAPH_LEVEL_HIDDEN_GROUP, GRAPH_LEVEL_IN_HIDDEN, GRAPH_LEVEL_UNSEEN, GRAPH_LEVEL_CLEAR_GROUP, GRAPH_LEVEL_IN_CLEAR,
    GRAPH_LEVEL_COUNT
};

static const sr_3d_node_t graph_level_nodes[GRAPH_LEVEL_COUNT] =
{
    [GRAPH_LEVEL_AMBIENT] = GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_AMBIENT, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_RED, 0, SR_3D_NODE_SCOPE_ALL, SR_3D_NODE_HIDDEN, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_UNSEEN, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, GRAPH_IDENTITY),
    // Turned 50 degrees down about x.
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_SUN, 0, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, 0, 0 }, { GRAPH_Q(-0.422618), 0, 0, GRAPH_Q(0.906308) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_RED, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_LAMP, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, { { GRAPH_F(-2.0f), GRAPH_F(1.5f), GRAPH_F(1.5f) }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, 0, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, { { 0, 0, 0 }, GRAPH_UPRIGHT, { GRAPH_F(2.0f), GRAPH_F(2.0f), GRAPH_F(2.0f) } }),
    // 9 units back and 3.5 up once scaled, turned 15 degrees down.
    GRAPH_NODE(SR_3D_NODE_KIND_CAMERA, 0, GRAPH_LEVEL_BOOM, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, GRAPH_F(1.75f), GRAPH_F(4.5f) }, { GRAPH_Q(-0.130526), 0, 0, GRAPH_Q(0.991445) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, 0, 0, { { 0, GRAPH_F(-0.1f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(4.5f), GRAPH_F(0.1f), GRAPH_F(4.5f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, 0, 0, { { 0, GRAPH_F(1.2f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(0.5f), GRAPH_F(1.0f), GRAPH_F(0.5f) } }),
    // Turned 30 degrees about z.
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, GRAPH_LEVEL_BOX, GRAPH_SCOPE_LIT, 0, 0,
        { { GRAPH_F(2.0f), GRAPH_F(0.6f), 0 }, { 0, 0, GRAPH_Q(0.258819), GRAPH_Q(0.965926) }, { GRAPH_F(0.5f), GRAPH_F(0.25f), GRAPH_F(0.5f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, SR_3D_NODE_HIDDEN, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, 0, 0, GRAPH_SCOPE_LIT, SR_3D_NODE_HIDDEN, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, GRAPH_LEVEL_HIDDEN_GROUP, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_UNSEEN, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, 0, 0, GRAPH_SCOPE_LIT, 0, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, GRAPH_LEVEL_CLEAR_GROUP, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY),
};
static const sr_3d_prefab_t graph_level = { .nodes = graph_level_nodes, .meshes = graph_level_meshes, .cameras = graph_cameras, .lights = graph_lights,
    .nodes_count = GRAPH_LEVEL_COUNT, .meshes_count = 1, .cameras_count = 1, .lights_count = GRAPH_LIGHT_COUNT };
static const sr_3d_fog_t graph_fog = { { 90, 110, 150 }, SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(18) };
static const sr_3d_scene_t graph_scene = { .environment = &graph_level, .fog = &graph_fog, .camera = GRAPH_LEVEL_CAMERA,
    .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 90, 110, 150 } };

enum { GRAPH_WALKER_GROUP, GRAPH_WALKER_BODY, GRAPH_WALKER_SWORD, GRAPH_WALKER_COUNT };

static const sr_3d_node_t graph_walker_nodes[GRAPH_WALKER_COUNT] =
{
    [GRAPH_WALKER_BODY] = GRAPH_NODE(SR_3D_NODE_KIND_MESH, GRAPH_WALKER_MESH_CHARACTER, 0, GRAPH_SCOPE_LIT, 0, 0,
        { { 0, 0, 0 }, GRAPH_UPRIGHT, { GRAPH_CHARACTER_SCALE, GRAPH_CHARACTER_SCALE, GRAPH_CHARACTER_SCALE } }),
    // Against the mesh at rest, its arms out to the sides: the fist is about (0.32, 0.29, -0.04), and
    // the sword points forwards from it, along -z, its grip inside.
    { .placement = { { GRAPH_F(0.32f), GRAPH_F(0.29f), GRAPH_F(-0.22f) }, GRAPH_UPRIGHT, { GRAPH_F(0.02f), GRAPH_F(0.02f), GRAPH_F(0.22f) } },
        .object = GRAPH_WALKER_MESH_SWORD, .scope = GRAPH_SCOPE_LIT, .parent = GRAPH_WALKER_BODY,
        .bone = TEST_CHARACTER_BONE_ARM_RIGHT, .kind = SR_3D_NODE_KIND_MESH, .flags = SR_3D_NODE_ON_BONE },
};
static const sr_3d_prefab_t graph_walker = { .nodes = graph_walker_nodes, .meshes = graph_walker_meshes,
    .nodes_count = GRAPH_WALKER_COUNT, .meshes_count = GRAPH_WALKER_MESH_COUNT };

// What moves with the frame, the same for the world and by hand.
typedef struct
{
    sr_3d_placement_t boom;
    sr_3d_placement_t camera;
    sr_3d_placement_t box;
    sr_3d_placement_t stars[GRAPH_STARS];
    sr_3d_placement_t walkers[2];
    sr_3d_pose_t poses[2];
    sr_3d_placement_t red_box;
} graph_frame_t;

static sr_3d_z_buffer_t* graph_z_buffer;

// Makes what isn't made yet: the meshes, the stars' image and a z-buffer of the backbuffer's size.
static void graph_prepare(sr_backbuffer_t* backbuffer)
{
    static const sr_3d_material_t matte = { .emissive = { GRAPH_F(0.35f), GRAPH_F(0.35f), GRAPH_F(0.35f) }, .diffuse = { GRAPH_F(0.65f), GRAPH_F(0.65f), GRAPH_F(0.65f) } };
    static sr_3d_submesh_t submesh;
    const sr_allocator_t allocator = backbuffer->display->allocator;
    if (graph_box.submeshes == NULL)
    {
        const sr_3d_mesh_t* cube = &cube_mesh;
        submesh = cube->submeshes[0];
        submesh.material = &matte;
        graph_box = *cube;
        graph_box.submeshes = &submesh;
        graph_box.vertex_colors = NULL;
        graph_box.color[0] = 120; graph_box.color[1] = 200; graph_box.color[2] = 140;
        graph_red_box = graph_box;
        graph_red_box.color[0] = 230; graph_red_box.color[1] = 60; graph_red_box.color[2] = 50;
        graph_sword = graph_box;
        graph_sword.color[0] = 225; graph_sword.color[1] = 230; graph_sword.color[2] = 240;
        graph_star_sheet.image = sr_bitmap_create(8, 8, graph_star_bits, allocator, allocator);
        assert(graph_star_sheet.image != NULL);
    }
    if (graph_z_buffer == NULL || graph_z_buffer->width != backbuffer->width || graph_z_buffer->height != backbuffer->height)
    {
        if (graph_z_buffer != NULL) { sr_3d_z_buffer_destroy(graph_z_buffer); }
        graph_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, allocator);
        assert(graph_z_buffer != NULL);
    }
}

static void graph_move(graph_frame_t* frame, const sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    // Back and forth, 135 degrees either way.
    frame->boom = graph_level_nodes[GRAPH_LEVEL_BOOM].placement;
    sr_3d_quaternion_rotation(&frame->boom.rotation, sina * 135, 0, SR_FIXED_1, 0);
    // About 10 units high where the box is, and the boom doubles it.
    const sr_fixed_t pixels_per_unit = SR_INT32_TO_FIXED(backbuffer->height) / 5;
    frame->camera = graph_level_nodes[GRAPH_LEVEL_CAMERA].placement;
    frame->camera.position[0] -= SR_FIXED_DIV(ox, pixels_per_unit * 4);
    frame->camera.position[1] += SR_FIXED_DIV(oy, pixels_per_unit * 4);
    frame->box = graph_level_nodes[GRAPH_LEVEL_BOX].placement;
    sr_3d_quaternion_rotation(&frame->box.rotation, cosa * 180, 0, SR_FIXED_1, 0);

    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    for (int32_t i = 0; i < GRAPH_STARS; ++i)
    {
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED(i * 360 / GRAPH_STARS), &s, &c);
        frame->stars[i] = identity;
        frame->stars[i].position[0] = 4 * s;
        frame->stars[i].position[1] = GRAPH_F(2.6f) + SR_FIXED_MUL(sina, s) / 2;
        frame->stars[i].position[2] = 4 * c;
    }
    const sr_3d_animation_clip_t* walk = &test_character_mesh.clips[TEST_CHARACTER_CLIP_WALK];
    for (int32_t i = 0; i < 2; ++i)
    {
        frame->walkers[i] = identity;
        frame->walkers[i].position[0] = GRAPH_F(2.2f) * (i == 0 ? -1 : 1);
        frame->walkers[i].position[2] = GRAPH_F(1.5f);
        sr_3d_quaternion_rotation(&frame->walkers[i].rotation, SR_INT32_TO_FIXED(i == 0 ? 30 : -40), 0, SR_FIXED_1, 0);
        sr_3d_animation_pose(walk, i == 0 ? 2 * sina : 2 * cosa, &frame->poses[i]);
    }
    frame->red_box = identity;
    frame->red_box.position[0] = GRAPH_F(-3.4f);
    frame->red_box.position[1] = GRAPH_F(0.4f);
    frame->red_box.position[2] = GRAPH_F(1.5f);
    for (int32_t i = 0; i < 3; ++i) { frame->red_box.scale[i] = GRAPH_F(0.4f); }
}

// What test_scene_graph's worlds are made of.
typedef struct
{
    const sr_3d_scene_t* scene;
    const sr_3d_prefab_t* walker;
    const sr_3d_sprite_t* star;
    const sr_3d_mesh_t* red_box;
} graph_assets_t;

static const graph_assets_t graph_structs = { &graph_scene, &graph_walker, &graph_star, &graph_red_box };

// The same from an asset pack of them, which is never unloaded.
static graph_assets_t graph_pack(sr_allocator_t allocator)
{
    const sr_assets_entry_t entries[] =
    {
        { SR_ASSETS_TYPE_SCENE, "level", graph_structs.scene },
        { SR_ASSETS_TYPE_PREFAB, "walker", graph_structs.walker },
        { SR_ASSETS_TYPE_SPRITE, "star", graph_structs.star },
        { SR_ASSETS_TYPE_MESH, "red_box", graph_structs.red_box },
    };
    void* pack;
    uint32_t size;
    const bool written = sr_assets_write(entries, sizeof(entries) / sizeof(*entries), allocator, &pack, &size);
    assert(written);
    SR_UNUSED(written);
    const sr_assets_t* assets = sr_assets_load(pack, size, allocator);
    assert(assets != NULL);
    return (graph_assets_t){
        .scene = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("level")),
        .walker = (const sr_3d_prefab_t*)sr_assets_get(assets, SR_ASSETS_TYPE_PREFAB, sr_assets_hash("walker")),
        .star = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("star")),
        .red_box = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("red_box")) };
}

// Two worlds, the second drawn over the first, with what moves in them.
typedef struct
{
    sr_3d_world_t* world;
    sr_3d_world_t* overlay;
    sr_3d_world_node_handle_t stars[GRAPH_STARS];
    sr_3d_world_node_handle_t walkers[2];
    sr_3d_world_node_handle_t red_box;
} graph_worlds_t;

static void graph_worlds_make(graph_worlds_t* worlds, const graph_assets_t* assets, sr_allocator_t allocator)
{
    sr_3d_world_t* world = sr_3d_world_create(assets->scene, allocator);
    sr_3d_world_t* overlay = sr_3d_world_create(NULL, allocator);
    assert(world != NULL && overlay != NULL);
    worlds->world = world;
    worlds->overlay = overlay;
    for (int32_t i = 0; i < GRAPH_STARS; ++i) { worlds->stars[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, assets->star, world->root); }
    sr_3d_world_node(world, worlds->stars[0])->fade = 155;
    for (int32_t i = 0; i < 2; ++i) { worlds->walkers[i] = sr_3d_world_instantiate(world, assets->walker, world->root); }
    sr_3d_world_node(world, worlds->walkers[1])->fade = 95;
    const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, worlds->walkers[1], GRAPH_WALKER_BODY);
    const sr_3d_world_node_handle_t sword = sr_3d_world_instance_node(world, worlds->walkers[1], GRAPH_WALKER_SWORD);
    sr_3d_world_node(world, body)->scope = GRAPH_SCOPE_UNLIT;
    sr_3d_world_node(world, sword)->scope = GRAPH_SCOPE_UNLIT;
    sr_3d_world_node(world, sword)->fade = 127;
    worlds->red_box = sr_3d_world_node_add(overlay, SR_3D_NODE_KIND_MESH, assets->red_box, overlay->root);
}

void test_scene_graph(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool from_pack)
{
    assert(backbuffer != NULL);
    static graph_worlds_t made[2];
    graph_prepare(backbuffer);
    graph_worlds_t* worlds = &made[from_pack ? 1 : 0];
    if (worlds->world == NULL)
    {
        const sr_allocator_t allocator = backbuffer->display->allocator;
        const graph_assets_t assets = from_pack ? graph_pack(allocator) : graph_structs;
        graph_worlds_make(worlds, &assets, allocator);
    }

    graph_frame_t frame;
    graph_move(&frame, backbuffer, sina, cosa, ox, oy);
    sr_3d_world_t* world = worlds->world;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_BOOM))->placement = frame.boom;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_CAMERA))->placement = frame.camera;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_BOX))->placement = frame.box;
    for (int32_t i = 0; i < GRAPH_STARS; ++i) { sr_3d_world_node(world, worlds->stars[i])->placement = frame.stars[i]; }
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_world_node(world, worlds->walkers[i])->placement = frame.walkers[i];
        sr_3d_world_node(world, sr_3d_world_instance_node(world, worlds->walkers[i], GRAPH_WALKER_BODY))->pose = frame.poses[i];
    }
    sr_3d_world_node(worlds->overlay, worlds->red_box)->placement = frame.red_box;

    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
    sr_3d_world_draw(worlds->overlay, backbuffer, graph_z_buffer, .camera = &world->drawn_camera);
}

// Sets a mesh to draw by hand: its model transform is parent * placement, or placement alone.
static void graph_mesh(sr_3d_mesh_instance_t* instance, const sr_3d_mesh_t* mesh, const sr_3d_transform_t* parent, const sr_3d_placement_t* placement, int32_t alpha)
{
    memset(instance, 0, sizeof(*instance));
    instance->mesh = mesh;
    instance->fog = &graph_fog;
    instance->fade = (255 - alpha) * SR_FIXED_1 / 255;
    sr_3d_transform_from_placement(&instance->model, placement);
    if (parent != NULL) { sr_3d_transform_multiply(&instance->model, parent, &instance->model); }
}

// What is drawn by hand: a mesh, or some of its submeshes, or a sprite, with what orders it.
typedef struct
{
    const sr_3d_mesh_instance_t* mesh;      // Or NULL for a sprite.
    const sr_3d_lighting_t* lighting;       // A mesh's.
    uint32_t submeshes;                     // A mesh's, or 0 for all.
    const sr_3d_material_t* const* materials;   // A mesh's, as sr_3d_draw_mesh_args_t::materials. Not through a list.
    const sr_3d_sprite_instance_t* sprite;
    int32_t layer;
    bool blends;
} graph_item_t;

#define GRAPH_MAX_ITEMS 24

// Draws items by layer, what doesn't blend first, from front to back, then what does, from back to
// front, and what is left equal as it is given. What doesn't blend must test and write depth, or be
// alone in its layer.
static void graph_draw_items(sr_backbuffer_t* backbuffer, sr_3d_triangle_list_t* list, const sr_3d_camera_t* camera, const sr_3d_fog_t* fog,
    const graph_item_t* items, uint32_t count, sr_run_parallel_t run)
{
    bool drawn[GRAPH_MAX_ITEMS] = { false };
    int64_t distances[GRAPH_MAX_ITEMS] = { 0 };     // Ahead of the camera, negative for what doesn't blend.
    assert(count <= GRAPH_MAX_ITEMS);
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_fixed_t* at = items[i].mesh != NULL ? items[i].mesh->model.t : items[i].sprite->position;
        for (uint32_t k = 0; k < 3; ++k) { distances[i] += ((int64_t)camera->transform.t[k] - at[k]) * camera->transform.m[k][2]; }
        if (!items[i].blends) { distances[i] = -distances[i]; }
    }
    for (uint32_t n = 0; n < count; ++n)
    {
        uint32_t next = count;
        for (uint32_t i = 0; i < count; ++i)
        {
            if (drawn[i]) { continue; }
            if (next == count || items[i].layer < items[next].layer || (items[i].layer == items[next].layer
                && (items[i].blends < items[next].blends || (items[i].blends == items[next].blends && distances[i] > distances[next])))) { next = i; }
        }
        drawn[next] = true;
        const graph_item_t* item = &items[next];
        if (item->mesh != NULL && list != NULL)
        {
            assert(item->materials == NULL);
            sr_3d_mesh_instance_t instance = *item->mesh;
            instance.submeshes = item->submeshes;
            sr_3d_prepare_meshes(list, backbuffer, graph_z_buffer, camera, item->lighting, &instance, 1, .run = run);
        }
        else if (item->mesh != NULL)
        {
            sr_3d_draw_mesh(backbuffer, graph_z_buffer, camera, item->lighting, item->mesh->mesh, &item->mesh->pose, &item->mesh->model,
                .materials = item->materials, .fog = item->mesh->fog, .fade = item->mesh->fade, .submeshes = item->submeshes);
        }
        else if (list != NULL) { sr_3d_prepare_sprites(list, backbuffer, graph_z_buffer, camera, item->sprite, 1, .fog = fog); }
        else { sr_3d_draw_sprites(backbuffer, graph_z_buffer, camera, item->sprite, 1, .fog = fog); }
    }
}

// Sets a camera to graph_cameras[0] at a placement on a boom, less the boom's scale.
static void graph_camera_by_hand(sr_3d_camera_t* camera, const sr_backbuffer_t* backbuffer, const sr_3d_placement_t* on, const sr_3d_placement_t* placement)
{
    sr_3d_transform_t boom, placed;
    sr_3d_transform_from_placement(&boom, on);
    sr_3d_transform_from_placement(&placed, placement);
    sr_3d_transform_multiply(&placed, &boom, &placed);
    const sr_fixed_t target[3] = { placed.t[0] - placed.m[0][2], placed.t[1] - placed.m[1][2], placed.t[2] - placed.m[2][2] };
    const sr_fixed_t up[3] = { placed.m[0][1], placed.m[1][1], placed.m[2][1] };
    sr_3d_transform_look_at(&camera->transform, placed.t, target, up);
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(backbuffer->width, backbuffer->height), GRAPH_F(0.5f), SR_INT32_TO_FIXED(100));
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
}

// Clears to a background. Returns the triangle list to draw through, or NULL for no bands.
static sr_3d_triangle_list_t* graph_begin_by_hand(sr_backbuffer_t* backbuffer, uint16_t band_count, sr_pixel_t background)
{
    static sr_3d_triangle_list_t* kept;
    static uint16_t kept_bands;
    if (band_count == 0)
    {
        sr_3d_clear(backbuffer, graph_z_buffer, background);
        return NULL;
    }
    if (kept == NULL || kept_bands != band_count)
    {
        sr_3d_triangle_list_destroy(kept);
        kept = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
        assert(kept != NULL);
        kept_bands = band_count;
    }
    sr_3d_triangle_list_clear(kept);
    sr_3d_z_buffer_clear(graph_z_buffer);
    sr_clear(backbuffer, background);
    return kept;
}

void test_scene_graph_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    graph_prepare(backbuffer);
    graph_frame_t frame;
    graph_move(&frame, backbuffer, sina, cosa, ox, oy);

    sr_3d_camera_t camera;
    graph_camera_by_hand(&camera, backbuffer, &frame.boom, &frame.camera);
    const sr_3d_lighting_t unlit = { 0 };
    const sr_3d_lighting_t shaded = { .ambient = graph_lights[GRAPH_LIGHT_AMBIENT].color };
    sr_3d_lighting_t sun = shaded;
    sr_3d_transform_from_placement(&sun.lights[0].transform, &graph_level_nodes[GRAPH_LEVEL_SUN].placement);
    sun.lights[0].color = graph_lights[GRAPH_LIGHT_SUN].color;
    sr_3d_transform_from_placement(&sun.lights[1].transform, &graph_level_nodes[GRAPH_LEVEL_SECOND_LIGHT].placement);
    sun.lights[1].color = graph_lights[GRAPH_LIGHT_RED].color;
    sr_3d_transform_from_placement(&sun.lights[2].transform, &graph_level_nodes[GRAPH_LEVEL_LAMP].placement);
    sun.lights[2].color = graph_lights[GRAPH_LIGHT_LAMP].color;
    memcpy(sun.lights[2].attenuation, graph_lights[GRAPH_LIGHT_LAMP].attenuation, sizeof(sun.lights[2].attenuation));
    sun.lights[2].type = SR_3D_LIGHT_OMNI;

    sr_3d_mesh_instance_t level[3];
    graph_mesh(&level[0], &graph_box, NULL, &graph_level_nodes[GRAPH_LEVEL_FLOOR].placement, 255);
    graph_mesh(&level[1], &graph_box, NULL, &frame.box, 255);
    graph_mesh(&level[2], &graph_box, &level[1].model, &graph_level_nodes[GRAPH_LEVEL_SMALL_BOX].placement, 255);

    sr_3d_sprite_instance_t stars[GRAPH_STARS];
    memset(stars, 0, sizeof(stars));
    for (int32_t i = 0; i < GRAPH_STARS; ++i)
    {
        stars[i].sprite = &graph_star;
        memcpy(stars[i].position, frame.stars[i].position, sizeof(stars[i].position));
        stars[i].fade = i == 0 ? 255 - 100 : 0;
    }

    // The second walker is left 255 - 95 = 160 of 255, and its sword 160 * (255 - 127) / 255 = 80.
    static const int32_t alphas[2][2] = { { 255, 255 }, { 160, 80 } };
    sr_3d_mesh_instance_t walkers[2][2];
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_transform_t walker, bone;
        sr_3d_transform_from_placement(&walker, &frame.walkers[i]);
        graph_mesh(&walkers[i][0], &test_character_mesh, &walker, &graph_walker_nodes[GRAPH_WALKER_BODY].placement, alphas[i][0]);
        walkers[i][0].pose = frame.poses[i];
        sr_3d_skin_bone_transform(&test_character_mesh, &frame.poses[i], TEST_CHARACTER_BONE_ARM_RIGHT, &bone);
        sr_3d_transform_multiply(&bone, &walkers[i][0].model, &bone);
        graph_mesh(&walkers[i][1], &graph_sword, &bone, &graph_walker_nodes[GRAPH_WALKER_SWORD].placement, alphas[i][1]);
    }
    sr_3d_mesh_instance_t red_box;
    graph_mesh(&red_box, &graph_red_box, NULL, &frame.red_box, 255);
    red_box.fog = NULL;

    // What is faded blends: a star, and the second walker with its sword.
    graph_item_t items[3 + GRAPH_STARS + 4];
    uint32_t count = 0;
    for (int32_t i = 0; i < 3; ++i) { items[count++] = (graph_item_t) { .mesh = &level[i], .lighting = &sun }; }
    for (int32_t i = 0; i < GRAPH_STARS; ++i) { items[count++] = (graph_item_t) { .sprite = &stars[i], .blends = i == 0 }; }
    for (int32_t i = 0; i < 4; ++i) { items[count++] = (graph_item_t) { .mesh = &walkers[i / 2][i % 2], .lighting = i < 2 ? &sun : &shaded, .blends = i >= 2 }; }
    const graph_item_t over = { .mesh = &red_box, .lighting = &unlit };

    sr_3d_triangle_list_t* list = graph_begin_by_hand(backbuffer, band_count, sr_pack_pixel(90, 110, 150));
    graph_draw_items(backbuffer, list, &camera, &graph_fog, items, count, run);
    graph_draw_items(backbuffer, list, &camera, NULL, &over, 1, run);
    if (list != NULL) { sr_3d_draw_triangle_list(list, backbuffer, .run = run); }
}

// test_scene_order. The car's corners: a box, and a cabin on it that narrows upwards. A corner's
// index is 1 for its right, 2 for its top and 4 for its front, and the cabin's 8 more.
#define ORDER_AT(x, y, z) SR_3D_FLOAT_TO_POSITION(x, 1), SR_3D_FLOAT_TO_POSITION(y, 1), SR_3D_FLOAT_TO_POSITION(z, 1)

static const int16_t order_car_positions[] =
{
    ORDER_AT(-1.8f, 0.2f, -0.8f), ORDER_AT(1.8f, 0.2f, -0.8f), ORDER_AT(-1.8f, 0.8f, -0.8f), ORDER_AT(1.8f, 0.8f, -0.8f),
    ORDER_AT(-1.8f, 0.2f, 0.8f), ORDER_AT(1.8f, 0.2f, 0.8f), ORDER_AT(-1.8f, 0.8f, 0.8f), ORDER_AT(1.8f, 0.8f, 0.8f),
    ORDER_AT(-1.3f, 0.8f, -0.75f), ORDER_AT(1.2f, 0.8f, -0.75f), ORDER_AT(-1.0f, 1.7f, -0.6f), ORDER_AT(0.8f, 1.7f, -0.6f),
    ORDER_AT(-1.3f, 0.8f, 0.75f), ORDER_AT(1.2f, 0.8f, 0.75f), ORDER_AT(-1.0f, 1.7f, 0.6f), ORDER_AT(0.8f, 1.7f, 0.6f),
};
// Front, back, right, left and top, each a strip. Then the roof.
static const uint16_t order_body_strips[] = { 6, 4, 7, 5, 3, 1, 2, 0, 7, 5, 3, 1, 2, 0, 6, 4, 2, 6, 3, 7, 10, 14, 11, 15 };
static const uint16_t order_window_strips[] = { 14, 12, 15, 13, 11, 9, 10, 8, 15, 13, 11, 9, 10, 8, 14, 12 };
static const uint16_t order_strip_lengths[] = { 4, 4, 4, 4, 4, 4 };
static const uint8_t order_car_colors[] = { 200, 50, 45, 255, 120, 170, 220, 255 };
static const uint8_t order_body_colors[12] = { 0 };
static const uint8_t order_window_colors[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
#define ORDER_LIT .emissive = { GRAPH_F(0.35f), GRAPH_F(0.35f), GRAPH_F(0.35f) }, .diffuse = { GRAPH_F(0.65f), GRAPH_F(0.65f), GRAPH_F(0.65f) }, .shading = SR_3D_SHADE_FLAT
static const sr_3d_material_t order_paint = { ORDER_LIT };
static const sr_3d_material_t order_glass = { ORDER_LIT, .transparency = GRAPH_F(0.6f), .compositing = SR_3D_DEPTH_WRITE_OFF };
static const sr_3d_material_t order_over = { ORDER_LIT, .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF, .layer = 1 };
// The windows first, so that the submeshes' own order is wrong too.
static const sr_3d_submesh_t order_car_submeshes[2] =
{
    { order_window_strips, 16, order_strip_lengths, 4, order_window_colors, &order_glass },
    { order_body_strips, 24, order_strip_lengths, 6, order_body_colors, &order_paint },
};
static const sr_3d_mesh_t order_car = { .positions = order_car_positions, .vertices_count = 16, .positions_range_log2 = 1,
    .colors = order_car_colors, .colors_count = 2, .submeshes = order_car_submeshes, .submeshes_count = 2 };
static sr_3d_mesh_t order_marker;   // graph_red_box with order_over.

static sr_alpha_texel_t order_bush_texels[16 * 16];
static const sr_backbuffer_t order_bush_image = { .buffer = (uint8_t*)order_bush_texels, .width = 16, .height = 16, .pitch = 16 * sizeof(sr_alpha_texel_t),
    .scissor_x1 = 15, .scissor_y1 = 15, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
static const sr_sprite_sheet_t order_bush_sheet = { .image = &order_bush_image };
static const sr_3d_sprite_t order_bush = { .sheet = &order_bush_sheet, .size = { GRAPH_F(1.4f), GRAPH_F(1.9f) }, .anchor = SR_3D_SPRITE_BOTTOM,
    .compositing = SR_3D_DEPTH_WRITE_OFF };
static const sr_3d_sprite_t order_halo = { .sheet = &graph_star_sheet, .size = { GRAPH_F(5.0f), GRAPH_F(5.0f) },
    .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD, .color = sr_pack_pixel(70, 50, 20), .layer = -1 };

enum
{
    ORDER_GROUP, ORDER_SUN, ORDER_BOOM, ORDER_CAMERA, ORDER_MARKER, ORDER_CRATE, ORDER_FRONT_BUSH, ORDER_CAR, ORDER_BACK_BUSH, ORDER_FIR, ORDER_FLOOR, ORDER_HALO,
    ORDER_COUNT
};

enum { ORDER_MESH_MARKER, ORDER_MESH_CRATE, ORDER_MESH_CAR, ORDER_MESH_FIR, ORDER_MESH_FLOOR, ORDER_MESH_COUNT };
static const sr_3d_mesh_t* const order_meshes[ORDER_MESH_COUNT] = { &order_marker, &graph_red_box, &order_car, &graph_box, &graph_sword };
enum { ORDER_SPRITE_BUSH, ORDER_SPRITE_HALO, ORDER_SPRITE_COUNT };
static const sr_3d_sprite_t* const order_sprites[ORDER_SPRITE_COUNT] = { &order_bush, &order_halo };

static const sr_3d_node_t order_nodes[ORDER_COUNT] =
{
    // Turned 50 degrees down about x.
    [ORDER_SUN] = GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_SUN, 0, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, 0, 0 }, { GRAPH_Q(-0.422618), 0, 0, GRAPH_Q(0.906308) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, 0, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, GRAPH_IDENTITY),
    // Turned 6 degrees down.
    GRAPH_NODE(SR_3D_NODE_KIND_CAMERA, 0, ORDER_BOOM, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, GRAPH_F(1.7f), GRAPH_F(4.8f) }, { GRAPH_Q(-0.052336), 0, 0, GRAPH_Q(0.998630) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, ORDER_MESH_MARKER, 0, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(0.4f), GRAPH_F(1.1f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(0.12f), GRAPH_F(0.12f), GRAPH_F(0.12f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, ORDER_MESH_CRATE, 0, GRAPH_SCOPE_LIT, 0, 125, { { GRAPH_F(-0.2f), GRAPH_F(0.6f), GRAPH_F(1.25f) }, GRAPH_UPRIGHT, { GRAPH_F(0.4f), GRAPH_F(0.6f), GRAPH_F(0.2f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, ORDER_SPRITE_BUSH, 0, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(-1.1f), 0, GRAPH_F(1.7f) }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, ORDER_MESH_CAR, 0, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, ORDER_SPRITE_BUSH, 0, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(0.9f), 0, GRAPH_F(-1.7f) }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, ORDER_MESH_FIR, 0, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(-0.5f), GRAPH_F(1.1f), GRAPH_F(-2.0f) }, GRAPH_UPRIGHT, { GRAPH_F(0.12f), GRAPH_F(1.1f), GRAPH_F(0.12f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, ORDER_MESH_FLOOR, 0, GRAPH_SCOPE_LIT, 0, 0, { { 0, GRAPH_F(-0.1f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(3.2f), GRAPH_F(0.1f), GRAPH_F(3.2f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, ORDER_SPRITE_HALO, 0, GRAPH_SCOPE_LIT, 0, 0, { { 0, GRAPH_F(1.8f), 0 }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
};
static const sr_3d_prefab_t order_level = { .nodes = order_nodes, .meshes = order_meshes, .sprites = order_sprites, .cameras = graph_cameras, .lights = graph_lights,
    .nodes_count = ORDER_COUNT, .meshes_count = ORDER_MESH_COUNT, .sprites_count = ORDER_SPRITE_COUNT, .cameras_count = 1, .lights_count = GRAPH_LIGHT_COUNT };
static const sr_3d_scene_t order_scene = { .environment = &order_level, .camera = ORDER_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 40, 60, 110 } };

// What graph_prepare() makes, the bushes' image and the marker, and where the boom and the camera
// are.
static void order_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy, sr_3d_placement_t* boom, sr_3d_placement_t* camera)
{
    static sr_3d_submesh_t over;
    graph_prepare(backbuffer);
    if (order_marker.submeshes == NULL)
    {
        // Round, solid in the middle and clear at the edge.
        for (int32_t i = 0; i < 16 * 16; ++i)
        {
            const int32_t x = 2 * (i % 16) - 15, y = 2 * (i / 16) - 15;
            const int32_t alpha = 400 - 2 * (x * x + y * y);
            order_bush_texels[i] = sr_alpha_texel(60, 150 + 4 * y, 50, alpha < 0 ? 0 : alpha > 255 ? 255 : alpha);
        }
        over = graph_red_box.submeshes[0];
        over.material = &order_over;
        order_marker = graph_red_box;
        order_marker.submeshes = &over;
    }
    // Half a turn either way.
    *boom = order_nodes[ORDER_BOOM].placement;
    sr_3d_quaternion_rotation(&boom->rotation, sina * 180, 0, SR_FIXED_1, 0);
    const sr_fixed_t pixels_per_unit = SR_INT32_TO_FIXED(backbuffer->height) / 7;
    *camera = order_nodes[ORDER_CAMERA].placement;
    camera->position[0] -= SR_FIXED_DIV(ox, pixels_per_unit);
    camera->position[1] += SR_FIXED_DIV(oy, pixels_per_unit);
}

void test_scene_order(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    static sr_3d_world_t* world;
    sr_3d_placement_t boom, camera;
    order_prepare(backbuffer, sina, ox, oy, &boom, &camera);
    if (world == NULL)
    {
        world = sr_3d_world_create(&order_scene, backbuffer->display->allocator);
        assert(world != NULL);
    }
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, ORDER_BOOM))->placement = boom;
    sr_3d_world_node(world, world->camera)->placement = camera;
    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
}

// Draws the world by hand, once the frame is cleared, through a list or directly (NULL).
static void order_draw_by_hand(sr_backbuffer_t* backbuffer, sr_3d_triangle_list_t* list, const sr_3d_placement_t* boom, const sr_3d_placement_t* placement, sr_run_parallel_t run)
{
    sr_3d_camera_t camera;
    graph_camera_by_hand(&camera, backbuffer, boom, placement);
    sr_3d_lighting_t sun = { 0 };
    sr_3d_transform_from_placement(&sun.lights[0].transform, &order_nodes[ORDER_SUN].placement);
    sun.lights[0].color = graph_lights[GRAPH_LIGHT_SUN].color;

    sr_3d_mesh_instance_t marker, crate, car, fir, floor;
    graph_mesh(&marker, &order_marker, NULL, &order_nodes[ORDER_MARKER].placement, 255);
    graph_mesh(&crate, &graph_red_box, NULL, &order_nodes[ORDER_CRATE].placement, 130);
    graph_mesh(&car, &order_car, NULL, &order_nodes[ORDER_CAR].placement, 255);
    graph_mesh(&fir, &graph_box, NULL, &order_nodes[ORDER_FIR].placement, 255);
    graph_mesh(&floor, &graph_sword, NULL, &order_nodes[ORDER_FLOOR].placement, 255);
    marker.fog = crate.fog = car.fog = fir.fog = floor.fog = NULL;
    sr_3d_sprite_instance_t front_bush = { .sprite = &order_bush }, back_bush = { .sprite = &order_bush }, halo = { .sprite = &order_halo };
    memcpy(front_bush.position, order_nodes[ORDER_FRONT_BUSH].placement.position, sizeof(front_bush.position));
    memcpy(back_bush.position, order_nodes[ORDER_BACK_BUSH].placement.position, sizeof(back_bush.position));
    memcpy(halo.position, order_nodes[ORDER_HALO].placement.position, sizeof(halo.position));

    const graph_item_t items[] =
    {
        { .sprite = &halo, .layer = -1, .blends = true },
        { .mesh = &car, .lighting = &sun, .submeshes = 1u << 1 },
        { .mesh = &fir, .lighting = &sun },
        { .mesh = &floor, .lighting = &sun },
        { .mesh = &crate, .lighting = &sun, .blends = true },
        { .sprite = &front_bush, .blends = true },
        { .mesh = &car, .lighting = &sun, .submeshes = 1u << 0, .blends = true },
        { .sprite = &back_bush, .blends = true },
        { .mesh = &marker, .lighting = &sun, .layer = 1 },
    };
    graph_draw_items(backbuffer, list, &camera, NULL, items, sizeof(items) / sizeof(items[0]), run);
}

void test_scene_order_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    sr_3d_placement_t boom, camera;
    order_prepare(backbuffer, sina, ox, oy, &boom, &camera);
    sr_3d_triangle_list_t* list = graph_begin_by_hand(backbuffer, band_count, sr_pack_pixel(40, 60, 110));
    order_draw_by_hand(backbuffer, list, &boom, &camera, run);
    if (list != NULL) { sr_3d_draw_triangle_list(list, backbuffer, .run = run); }
}

// test_scene_over. The sky is dusk: darker upwards, and in two columns so that its width shows too.
#define OVER_SKY(r, g, b) sr_pack_pixel(r, g, b), sr_pack_pixel((r) + 24, (g) + 16, b)
static sr_pixel_t over_sky_pixels[] =
{
    OVER_SKY(20, 24, 70), OVER_SKY(45, 40, 95), OVER_SKY(90, 60, 110), OVER_SKY(150, 85, 100), OVER_SKY(205, 120, 80), OVER_SKY(60, 70, 60),
};
static const sr_backbuffer_t over_sky = { .buffer = (uint8_t*)over_sky_pixels, .width = 2, .height = 6, .pitch = 2 * sizeof(sr_pixel_t),
    .scissor_x1 = 1, .scissor_y1 = 5, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external) };
static const sr_3d_scene_t over_scene = { .environment = &order_level, .background_image = &over_sky, .camera = ORDER_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR };

enum { OVER_GROUP, OVER_SUN, OVER_CAMERA, OVER_BOX, OVER_STAR, OVER_SECOND_STAR, OVER_COUNT };
#define OVER_AT(x, y, scale) { { GRAPH_F(x), GRAPH_F(y), 0 }, GRAPH_UPRIGHT, { GRAPH_F(scale), GRAPH_F(scale), GRAPH_F(scale) } }

static const sr_3d_mesh_t* const over_hud_meshes[1] = { &graph_red_box };
static const sr_3d_sprite_t* const over_hud_sprites[1] = { &graph_star };
static const sr_3d_node_t over_hud_nodes[OVER_COUNT] =
{
    [OVER_SUN] = GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_SUN, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_CAMERA, 0, 0, SR_3D_NODE_SCOPE_ALL, 0, 0, { { 0, 0, GRAPH_F(12.0f) }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, 0, 0, OVER_AT(0, -2.0f, 1.2f)),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, 0, 0, GRAPH_SCOPE_LIT, 0, 0, OVER_AT(-2.2f, -2.0f, 1.0f)),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, 0, 0, GRAPH_SCOPE_LIT, 0, 0, OVER_AT(2.2f, -2.0f, 1.0f)),
};
static const sr_3d_prefab_t over_hud = { .nodes = over_hud_nodes, .meshes = over_hud_meshes, .sprites = over_hud_sprites, .cameras = graph_cameras, .lights = graph_lights,
    .nodes_count = OVER_COUNT, .meshes_count = 1, .sprites_count = 1, .cameras_count = 1, .lights_count = GRAPH_LIGHT_COUNT };
static const sr_3d_scene_t over_hud_scene = { .environment = &over_hud, .camera = OVER_CAMERA, .clear = SR_3D_SCENE_CLEAR_Z_BUFFER };

void test_scene_over(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    static sr_3d_world_t* world;
    static sr_3d_world_t* hud;
    sr_3d_placement_t boom, camera;
    order_prepare(backbuffer, sina, ox, oy, &boom, &camera);
    if (world == NULL)
    {
        world = sr_3d_world_create(&over_scene, backbuffer->display->allocator);
        hud = sr_3d_world_create(&over_hud_scene, backbuffer->display->allocator);
        assert(world != NULL && hud != NULL);
    }
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, ORDER_BOOM))->placement = boom;
    sr_3d_world_node(world, world->camera)->placement = camera;
    sr_3d_placement_t* box = &sr_3d_world_node(hud, sr_3d_world_instance_node(hud, hud->root, OVER_BOX))->placement;
    sr_3d_quaternion_rotation(&box->rotation, cosa * 180, 0, SR_FIXED_1, 0);
    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
    sr_3d_world_draw(hud, backbuffer, graph_z_buffer);
}

void test_scene_over_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    sr_3d_placement_t boom, placement;
    order_prepare(backbuffer, sina, ox, oy, &boom, &placement);
    sr_3d_clear(backbuffer, graph_z_buffer, SR_PIXEL_BLACK, .image = (sr_backbuffer_t*)&over_sky);
    order_draw_by_hand(backbuffer, NULL, &boom, &placement, 0);

    sr_3d_camera_t camera;
    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    graph_camera_by_hand(&camera, backbuffer, &identity, &over_hud_nodes[OVER_CAMERA].placement);
    sr_3d_lighting_t sun = { 0 };
    sr_3d_transform_identity(&sun.lights[0].transform);
    sun.lights[0].color = graph_lights[GRAPH_LIGHT_SUN].color;
    sr_3d_placement_t turned = over_hud_nodes[OVER_BOX].placement;
    sr_3d_quaternion_rotation(&turned.rotation, cosa * 180, 0, SR_FIXED_1, 0);
    sr_3d_mesh_instance_t box;
    graph_mesh(&box, &graph_red_box, NULL, &turned, 255);
    sr_3d_sprite_instance_t stars[2] = { { .sprite = &graph_star }, { .sprite = &graph_star } };
    for (int32_t i = 0; i < 2; ++i) { memcpy(stars[i].position, over_hud_nodes[OVER_STAR + i].placement.position, sizeof(stars[i].position)); }
    sr_3d_clear(backbuffer, graph_z_buffer, 0, .z_buffer_only = true);
    sr_3d_draw_mesh(backbuffer, graph_z_buffer, &camera, &sun, box.mesh, NULL, &box.model);
    sr_3d_draw_sprites(backbuffer, graph_z_buffer, &camera, stars, 2);
}

// test_scene_animation. The door's key frames: its hinge turning about y, its panel fading, and the
// lamp over it moving and going out.
enum { ANIMATION_DOOR_OPENING, ANIMATION_DOOR_SHUTTING, ANIMATION_DOOR_CLIPS };
enum { ANIMATION_DOOR_GROUP, ANIMATION_DOOR_HINGE, ANIMATION_DOOR_PANEL, ANIMATION_DOOR_LAMP, ANIMATION_DOOR_COUNT };
#define ANIMATION_DOOR_VALUES 9
static const sr_3d_node_channel_t animation_door_channels[4] =
{
    { ANIMATION_DOOR_HINGE, SR_3D_NODE_CHANNEL_ROTATION, 0 },
    { ANIMATION_DOOR_PANEL, SR_3D_NODE_CHANNEL_FADE, 0 },
    { ANIMATION_DOOR_LAMP, SR_3D_NODE_CHANNEL_TRANSLATION, 0 },
    { ANIMATION_DOOR_LAMP, SR_3D_NODE_CHANNEL_VISIBLE, 0 },
};
static const int32_t animation_door_frames[5][ANIMATION_DOOR_VALUES] =
{
    // Opening: 0, 50 then 100 degrees.
    { 0, 0, 0, GRAPH_Q(1), 0, GRAPH_F(-0.8f), GRAPH_F(3.2f), 0, 1 },
    { 0, GRAPH_Q(0.422618), 0, GRAPH_Q(0.906308), 0, 0, GRAPH_F(3.6f), 0, 1 },
    { 0, GRAPH_Q(0.766044), 0, GRAPH_Q(0.642788), 145, GRAPH_F(0.8f), GRAPH_F(3.2f), 0, 0 },
    // Shutting.
    { 0, GRAPH_Q(0.766044), 0, GRAPH_Q(0.642788), 145, GRAPH_F(0.8f), GRAPH_F(3.2f), 0, 1 },
    { 0, 0, 0, GRAPH_Q(1), 0, GRAPH_F(-0.8f), GRAPH_F(3.2f), 0, 1 },
};
static const sr_fixed_t animation_opening_times[3] = { 0, GRAPH_F(0.25f), GRAPH_F(0.75f) };
static const sr_3d_animation_clip_t animation_door_clips[ANIMATION_DOOR_CLIPS] =
{
    { .frame_times = animation_opening_times, .first_frame = 0, .frames_count = 3 },
    { .frames_per_second = GRAPH_F(1.25f), .first_frame = 3, .frames_count = 2 },
};
static const sr_3d_prefab_animation_t animation_door_animation = { .channels = animation_door_channels, .frames = animation_door_frames[0], .clips = animation_door_clips,
    .channels_count = 4, .values_count = ANIMATION_DOOR_VALUES, .frames_count = 5, .clips_count = ANIMATION_DOOR_CLIPS, .node = ANIMATION_DOOR_HINGE };
static const sr_3d_mesh_t* const animation_door_meshes[1] = { &graph_red_box };
static const sr_3d_sprite_t* const animation_door_sprites[1] = { &graph_star };
static const sr_3d_node_t animation_door_nodes[ANIMATION_DOOR_COUNT] =
{
    [ANIMATION_DOOR_HINGE] = GRAPH_NODE(SR_3D_NODE_KIND_GROUP, 0, 0, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(-1.0f), 0, 0 }, GRAPH_UPRIGHT, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, ANIMATION_DOOR_HINGE, GRAPH_SCOPE_LIT, 0, 0, { { GRAPH_F(1.0f), GRAPH_F(1.4f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(1.0f), GRAPH_F(1.4f), GRAPH_F(0.08f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_SPRITE, 0, 0, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY),
};
static const sr_3d_prefab_t animation_door = { .nodes = animation_door_nodes, .meshes = animation_door_meshes, .sprites = animation_door_sprites,
    .animations = &animation_door_animation, .nodes_count = ANIMATION_DOOR_COUNT, .meshes_count = 1, .sprites_count = 1, .animations_count = 1 };

enum { ANIMATION_GROUP, ANIMATION_SUN, ANIMATION_CAMERA, ANIMATION_FLOOR, ANIMATION_COUNT };
static const sr_3d_node_t animation_nodes[ANIMATION_COUNT] =
{
    // Turned 50 degrees down about x.
    [ANIMATION_SUN] = GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, GRAPH_LIGHT_SUN, 0, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, 0, 0 }, { GRAPH_Q(-0.422618), 0, 0, GRAPH_Q(0.906308) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    // Turned 15 degrees down.
    GRAPH_NODE(SR_3D_NODE_KIND_CAMERA, 0, 0, SR_3D_NODE_SCOPE_ALL, 0, 0,
        { { 0, GRAPH_F(3.6f), GRAPH_F(7.0f) }, { GRAPH_Q(-0.130526), 0, 0, GRAPH_Q(0.991445) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, 0, 0, { { 0, GRAPH_F(-0.1f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(4.5f), GRAPH_F(0.1f), GRAPH_F(3.0f) } }),
};
static const sr_3d_prefab_t animation_level = { .nodes = animation_nodes, .meshes = graph_level_meshes, .cameras = graph_cameras, .lights = graph_lights,
    .nodes_count = ANIMATION_COUNT, .meshes_count = 1, .cameras_count = 1, .lights_count = GRAPH_LIGHT_COUNT };
static const sr_3d_scene_t animation_scene = { .environment = &animation_level, .camera = ANIMATION_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 50, 60, 90 } };

// graph_walker, its character posed by an animation that plays its mesh's clips.
static sr_3d_node_t animation_walker_nodes[GRAPH_WALKER_COUNT];
static const sr_3d_prefab_animation_t animation_walker_animation = { .node = GRAPH_WALKER_GROUP };
static const sr_3d_prefab_t animation_walker = { .nodes = animation_walker_nodes, .meshes = graph_walker_meshes, .animations = &animation_walker_animation,
    .nodes_count = GRAPH_WALKER_COUNT, .meshes_count = GRAPH_WALKER_MESH_COUNT, .animations_count = 1 };

#define ANIMATION_STEP GRAPH_F(0.0625f)
#define ANIMATION_KICK_STEP 12

// Where the camera and an instance are: the walkers, then the door.
static void animation_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy, sr_3d_placement_t* camera, sr_3d_placement_t* instances)
{
    graph_prepare(backbuffer);
    memcpy(animation_walker_nodes, graph_walker_nodes, sizeof(animation_walker_nodes));
    animation_walker_nodes[GRAPH_WALKER_BODY].flags = SR_3D_NODE_SKIN_POSED_BY_ANIMATION;
    const sr_fixed_t pixels_per_unit = SR_INT32_TO_FIXED(backbuffer->height) / 8;
    *camera = animation_nodes[ANIMATION_CAMERA].placement;
    camera->position[0] -= SR_FIXED_DIV(ox, pixels_per_unit);
    camera->position[1] += SR_FIXED_DIV(oy, pixels_per_unit);
    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    for (int32_t i = 0; i < 3; ++i) { instances[i] = identity; }
    instances[0].position[0] = GRAPH_F(-2.4f);
    instances[1].position[0] = GRAPH_F(2.4f);
    instances[0].position[2] = instances[1].position[2] = GRAPH_F(1.0f);
    sr_3d_quaternion_rotation(&instances[0].rotation, SR_INT32_TO_FIXED(120), 0, SR_FIXED_1, 0);
    sr_3d_quaternion_rotation(&instances[1].rotation, SR_INT32_TO_FIXED(-150), 0, SR_FIXED_1, 0);
    instances[2].position[2] = GRAPH_F(-1.0f);
}

void test_scene_animation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    static sr_3d_world_t* world;
    static sr_3d_world_node_handle_t instances[3];
    static sr_3d_world_node_handle_t door;  // The node that its animation is played on.
    sr_3d_placement_t camera, placements[3];
    animation_prepare(backbuffer, ox, oy, &camera, placements);
    if (world == NULL)
    {
        world = sr_3d_world_create(&animation_scene, backbuffer->display->allocator);
        assert(world != NULL);
        for (int32_t i = 0; i < 3; ++i) { instances[i] = sr_3d_world_instantiate(world, i < 2 ? &animation_walker : &animation_door, world->root); }
        door = sr_3d_world_instance_node(world, instances[2], ANIMATION_DOOR_HINGE);
        sr_3d_world_node_animator(world, instances[1])->speed = GRAPH_F(1.5f);
    }
    for (int32_t i = 0; i < 3; ++i) { sr_3d_world_node(world, instances[i])->placement = placements[i]; }
    sr_3d_world_node(world, world->camera)->placement = camera;

    sr_3d_world_node_play(world, instances[0], TEST_CHARACTER_CLIP_WALK, 0, SR_3D_PLAY_FROM_START);
    sr_3d_world_node_play(world, instances[1], TEST_CHARACTER_CLIP_WALK, 0, SR_3D_PLAY_FROM_START);
    sr_3d_world_node_play(world, door, ANIMATION_DOOR_OPENING, 0, SR_3D_PLAY_FROM_START);
    int32_t step = 0;
    for (sr_fixed_t left = sina + SR_FIXED_1; left > 0; left -= ANIMATION_STEP)
    {
        sr_3d_world_advance(world, left < ANIMATION_STEP ? left : ANIMATION_STEP);
        if (++step == ANIMATION_KICK_STEP) { sr_3d_world_node_play(world, instances[1], TEST_CHARACTER_CLIP_ATTACK_KICK_RIGHT, GRAPH_F(0.4f), SR_3D_PLAY_ONCE); }
        if (sr_3d_world_node_animator(world, door)->events & SR_3D_ANIMATOR_FINISHED) { sr_3d_world_node_play(world, door, ANIMATION_DOOR_SHUTTING, GRAPH_F(0.2f), SR_3D_PLAY_FROM_START); }
    }
    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
}

void test_scene_animation_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    sr_3d_placement_t placement, placements[3];
    animation_prepare(backbuffer, ox, oy, &placement, placements);

    // The meshes' own animators, and the door's.
    sr_3d_animator_t walkers[2], door;
    for (int32_t i = 0; i < 2; ++i) { sr_3d_animator_init(&walkers[i], test_character_mesh.clips, test_character_mesh.clips_count, TEST_CHARACTER_CLIP_WALK); }
    walkers[1].speed = GRAPH_F(1.5f);
    sr_3d_animator_init(&door, animation_door_clips, ANIMATION_DOOR_CLIPS, ANIMATION_DOOR_OPENING);
    int32_t step = 0;
    for (sr_fixed_t left = sina + SR_FIXED_1; left > 0; left -= ANIMATION_STEP)
    {
        const sr_fixed_t seconds = left < ANIMATION_STEP ? left : ANIMATION_STEP;
        sr_3d_animator_advance(&walkers[0], seconds);
        sr_3d_animator_advance(&walkers[1], seconds);
        if (++step == ANIMATION_KICK_STEP) { sr_3d_animator_play(&walkers[1], TEST_CHARACTER_CLIP_ATTACK_KICK_RIGHT, GRAPH_F(0.4f), SR_3D_PLAY_ONCE); }
        if (sr_3d_animator_advance(&door, seconds) & SR_3D_ANIMATOR_FINISHED) { sr_3d_animator_play(&door, ANIMATION_DOOR_SHUTTING, GRAPH_F(0.2f), SR_3D_PLAY_FROM_START); }
    }

    sr_3d_camera_t camera;
    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    graph_camera_by_hand(&camera, backbuffer, &identity, &placement);
    sr_3d_lighting_t sun = { 0 };
    sr_3d_transform_from_placement(&sun.lights[0].transform, &animation_nodes[ANIMATION_SUN].placement);
    sun.lights[0].color = graph_lights[GRAPH_LIGHT_SUN].color;

    sr_3d_pose_t pose;
    sr_3d_animator_pose(&door, &pose);
    const int32_t* from = animation_door_frames[pose.frame];
    const int32_t* to = animation_door_frames[pose.next_frame];
    sr_3d_placement_t hinge = animation_door_nodes[ANIMATION_DOOR_HINGE].placement;
    const sr_3d_quaternion_t turned_from = { from[0], from[1], from[2], from[3] };
    const sr_3d_quaternion_t turned_to = { to[0], to[1], to[2], to[3] };
    sr_3d_quaternion_interpolate(&hinge.rotation, &turned_from, &turned_to, pose.blend);
    sr_fixed_t fade;
    sr_3d_linear_interpolate(&fade, &from[4], &to[4], pose.blend, 1);
    sr_3d_transform_t doorway, hinged;
    sr_3d_transform_from_placement(&doorway, &placements[2]);
    sr_3d_transform_from_placement(&hinged, &hinge);
    sr_3d_transform_multiply(&hinged, &doorway, &hinged);
    sr_3d_mesh_instance_t floor, panel, characters[2][2];
    graph_mesh(&floor, &graph_box, NULL, &animation_nodes[ANIMATION_FLOOR].placement, 255);
    graph_mesh(&panel, &graph_red_box, &hinged, &animation_door_nodes[ANIMATION_DOOR_PANEL].placement, 255 - fade);
    sr_3d_sprite_instance_t lamp = { .sprite = &graph_star };
    sr_3d_linear_interpolate(lamp.position, &from[5], &to[5], pose.blend, 3);
    lamp.position[2] += placements[2].position[2];

    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_transform_t walker, bone;
        sr_3d_transform_from_placement(&walker, &placements[i]);
        graph_mesh(&characters[i][0], &test_character_mesh, &walker, &graph_walker_nodes[GRAPH_WALKER_BODY].placement, 255);
        sr_3d_animator_pose(&walkers[i], &characters[i][0].pose);
        sr_3d_skin_bone_transform(&test_character_mesh, &characters[i][0].pose, TEST_CHARACTER_BONE_ARM_RIGHT, &bone);
        sr_3d_transform_multiply(&bone, &characters[i][0].model, &bone);
        graph_mesh(&characters[i][1], &graph_sword, &bone, &graph_walker_nodes[GRAPH_WALKER_SWORD].placement, 255);
        characters[i][0].fog = characters[i][1].fog = NULL;
    }
    floor.fog = panel.fog = NULL;

    graph_item_t items[7];
    uint32_t count = 0;
    items[count++] = (graph_item_t) { .mesh = &floor, .lighting = &sun };
    for (int32_t i = 0; i < 4; ++i) { items[count++] = (graph_item_t) { .mesh = &characters[i / 2][i % 2], .lighting = &sun }; }
    items[count++] = (graph_item_t) { .mesh = &panel, .lighting = &sun, .blends = fade != 0 };
    if (from[8] != 0) { items[count++] = (graph_item_t) { .sprite = &lamp }; }
    sr_3d_clear(backbuffer, graph_z_buffer, sr_pack_pixel(50, 60, 90));
    graph_draw_items(backbuffer, NULL, &camera, NULL, items, count, 0);
}

// test_scene_materials. A crate's key frames: its body's texture moving and shrinking, and its side
// fading and glowing.
enum { MATERIALS_BODY, MATERIALS_SIDE, MATERIALS_SUBMESHES };
enum { MATERIALS_CRATE_GROUP, MATERIALS_CRATE, MATERIALS_CRATE_COUNT };
enum { MATERIALS_ANIMATED, MATERIALS_FASTER, MATERIALS_GAME, MATERIALS_SHARING, MATERIALS_CRATES };
#define MATERIALS_VALUES 11
static const sr_3d_node_channel_t materials_channels[5] =
{
    { MATERIALS_CRATE, SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET, MATERIALS_BODY },
    { MATERIALS_CRATE, SR_3D_NODE_CHANNEL_TEXCOORD_SCALE, MATERIALS_BODY },
    { MATERIALS_CRATE, SR_3D_NODE_CHANNEL_TRANSPARENCY, MATERIALS_SIDE },
    { MATERIALS_CRATE, SR_3D_NODE_CHANNEL_DIFFUSE, MATERIALS_SIDE },
    { MATERIALS_CRATE, SR_3D_NODE_CHANNEL_EMISSIVE, MATERIALS_SIDE },
};
static const int32_t materials_frames[4][MATERIALS_VALUES] =
{
    { 0, 0, SR_FIXED_1, SR_FIXED_1, 0, GRAPH_F(0.7f), GRAPH_F(0.7f), GRAPH_F(0.7f), 0, 0, 0 },
    { SR_FIXED_1 / 2, SR_FIXED_1, GRAPH_F(2.0f), SR_FIXED_1, 0, GRAPH_F(0.2f), GRAPH_F(0.7f), GRAPH_F(0.7f), GRAPH_F(0.8f), GRAPH_F(0.3f), 0 },
    { SR_FIXED_1, GRAPH_F(2.0f), GRAPH_F(2.0f), GRAPH_F(3.0f), GRAPH_F(0.8f), GRAPH_F(0.2f), GRAPH_F(0.2f), GRAPH_F(0.7f), 0, 0, GRAPH_F(0.6f) },
    { GRAPH_F(2.0f), GRAPH_F(3.0f), SR_FIXED_1, SR_FIXED_1, 0, GRAPH_F(0.7f), GRAPH_F(0.7f), GRAPH_F(0.7f), 0, 0, 0 },
};
static const sr_3d_animation_clip_t materials_clip = { .frames_per_second = GRAPH_F(1.5f), .frames_count = 4 };
static const sr_3d_prefab_animation_t materials_animation = { .channels = materials_channels, .frames = materials_frames[0], .clips = &materials_clip,
    .channels_count = 5, .values_count = MATERIALS_VALUES, .frames_count = 4, .clips_count = 1 };
static sr_3d_material_t materials_shared[MATERIALS_SUBMESHES];
static sr_3d_submesh_t materials_submeshes[MATERIALS_SUBMESHES];
static sr_3d_mesh_t materials_mesh;
static const sr_3d_mesh_t* const materials_meshes[1] = { &materials_mesh };
static const sr_3d_node_t materials_nodes[MATERIALS_CRATE_COUNT] = { [MATERIALS_CRATE] = GRAPH_NODE(SR_3D_NODE_KIND_MESH, 0, 0, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY) };
static const sr_3d_prefab_t materials_prefab = { .nodes = materials_nodes, .meshes = materials_meshes, .animations = &materials_animation,
    .nodes_count = MATERIALS_CRATE_COUNT, .meshes_count = 1, .animations_count = 1 };

// Makes the crates' mesh, the cube with three faces a submesh, and gives where the camera and each
// crate are.
static void materials_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy, sr_3d_placement_t* camera, sr_3d_placement_t* crates)
{
    sr_3d_placement_t instances[3];
    animation_prepare(backbuffer, ox, oy, camera, instances);
    const sr_3d_mesh_t* cube = &cube_mesh;
    if (materials_mesh.submeshes == NULL)
    {
        materials_shared[MATERIALS_BODY] = *cube->submeshes[0].material;
        materials_shared[MATERIALS_BODY].texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        materials_shared[MATERIALS_SIDE] = (sr_3d_material_t){ .emissive = { GRAPH_F(0.1f), GRAPH_F(0.1f), GRAPH_F(0.1f) }, .diffuse = { GRAPH_F(0.6f), GRAPH_F(0.6f), GRAPH_F(0.3f) } };
        for (uint32_t i = 0; i < MATERIALS_SUBMESHES; ++i)
        {
            // A face is a strip of 4.
            materials_submeshes[i] = cube->submeshes[0];
            materials_submeshes[i].strips += i * 12;
            materials_submeshes[i].strips_count = 12;
            materials_submeshes[i].strip_lengths += i * 3;
            materials_submeshes[i].strip_lengths_count = 3;
            materials_submeshes[i].material = &materials_shared[i];
        }
        materials_mesh = *cube;
        materials_mesh.vertex_colors = NULL;
        for (uint32_t i = 0; i < 3; ++i) { materials_mesh.color[i] = 255; }
        materials_mesh.submeshes_count = MATERIALS_SUBMESHES;
        materials_mesh.submeshes = materials_submeshes;
    }
    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    for (int32_t i = 0; i < MATERIALS_CRATES; ++i)
    {
        crates[i] = identity;
        crates[i].position[0] = GRAPH_F(1.7f) * i - GRAPH_F(2.6f);
        crates[i].position[1] = GRAPH_F(1.0f);
        crates[i].position[2] = GRAPH_F(1.0f) - i * GRAPH_F(0.75f);
        for (int32_t k = 0; k < 3; ++k) { crates[i].scale[k] = GRAPH_F(0.8f); }
        sr_3d_quaternion_rotation(&crates[i].rotation, SR_INT32_TO_FIXED(35 + 60 * i) + sina * 90, GRAPH_F(0.3f), SR_FIXED_1, 0);
    }
}

// What the game changes of its crate's materials.
static void materials_change(sr_3d_material_t* body, sr_3d_material_t* side)
{
    body->texture_blend = SR_3D_TEXTURE_REPLACE;
    side->diffuse = (sr_3d_color_t){ GRAPH_F(0.8f), 0, GRAPH_F(0.1f) };
}

void test_scene_materials(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    static sr_3d_world_t* world;
    static sr_3d_world_node_handle_t crates[MATERIALS_CRATES];
    sr_3d_placement_t camera, placements[MATERIALS_CRATES];
    materials_prepare(backbuffer, sina, ox, oy, &camera, placements);
    if (world == NULL)
    {
        world = sr_3d_world_create(&animation_scene, backbuffer->display->allocator);
        assert(world != NULL);
        for (int32_t i = 0; i < MATERIALS_CRATES; ++i)
        {
            crates[i] = i <= MATERIALS_FASTER ? sr_3d_world_instantiate(world, &materials_prefab, world->root)
                : sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &materials_mesh, world->root);
            sr_3d_world_node(world, crates[i])->scope = GRAPH_SCOPE_LIT;
        }
        sr_3d_world_node_animator(world, crates[MATERIALS_FASTER])->speed = GRAPH_F(1.5f);
        materials_change(sr_3d_world_node_unshare_material(world, crates[MATERIALS_GAME], MATERIALS_BODY), sr_3d_world_node_unshare_material(world, crates[MATERIALS_GAME], MATERIALS_SIDE));
    }
    for (int32_t i = 0; i < MATERIALS_CRATES; ++i) { sr_3d_world_node(world, crates[i])->placement = placements[i]; }
    sr_3d_world_node(world, world->camera)->placement = camera;
    for (int32_t i = 0; i <= MATERIALS_FASTER; ++i) { sr_3d_world_node_play(world, crates[i], 0, 0, SR_3D_PLAY_FROM_START); }
    sr_3d_world_advance(world, sina + SR_FIXED_1);
    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
}

void test_scene_materials_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    sr_3d_placement_t placement, placements[MATERIALS_CRATES];
    materials_prepare(backbuffer, sina, ox, oy, &placement, placements);
    sr_3d_material_t own[MATERIALS_CRATES][MATERIALS_SUBMESHES];
    const sr_3d_material_t* materials[MATERIALS_CRATES][MATERIALS_SUBMESHES] = { { NULL } };
    for (int32_t i = 0; i < MATERIALS_SHARING; ++i)
    {
        for (int32_t k = 0; k < MATERIALS_SUBMESHES; ++k)
        {
            own[i][k] = materials_shared[k];
            materials[i][k] = &own[i][k];
        }
    }
    materials_change(&own[MATERIALS_GAME][MATERIALS_BODY], &own[MATERIALS_GAME][MATERIALS_SIDE]);
    for (int32_t i = 0; i <= MATERIALS_FASTER; ++i)
    {
        sr_3d_animator_t animator;
        sr_3d_animator_init(&animator, &materials_clip, 1, 0);
        if (i == MATERIALS_FASTER) { animator.speed = GRAPH_F(1.5f); }
        sr_3d_animator_advance(&animator, sina + SR_FIXED_1);
        sr_3d_pose_t pose;
        sr_3d_animator_pose(&animator, &pose);
        sr_fixed_t v[MATERIALS_VALUES];
        sr_3d_linear_interpolate(v, materials_frames[pose.frame], materials_frames[pose.next_frame], pose.blend, MATERIALS_VALUES);
        sr_3d_material_t* body = &own[i][MATERIALS_BODY];
        sr_3d_material_t* side = &own[i][MATERIALS_SIDE];
        for (int32_t k = 0; k < 2; ++k) { body->texcoord_offset[k] = v[k]; body->texcoord_scale[k] = v[2 + k]; }
        side->transparency = v[4];
        side->diffuse = (sr_3d_color_t){ v[5], v[6], v[7] };
        side->emissive = (sr_3d_color_t){ v[8], v[9], v[10] };
    }

    sr_3d_camera_t camera;
    static const sr_3d_placement_t identity = GRAPH_IDENTITY;
    graph_camera_by_hand(&camera, backbuffer, &identity, &placement);
    sr_3d_lighting_t sun = { 0 };
    sr_3d_transform_from_placement(&sun.lights[0].transform, &animation_nodes[ANIMATION_SUN].placement);
    sun.lights[0].color = graph_lights[GRAPH_LIGHT_SUN].color;

    graph_item_t items[1 + 2 * MATERIALS_CRATES];
    uint32_t count = 0;
    sr_3d_mesh_instance_t floor, crates[MATERIALS_CRATES];
    graph_mesh(&floor, &graph_box, NULL, &animation_nodes[ANIMATION_FLOOR].placement, 255);
    floor.fog = NULL;
    items[count++] = (graph_item_t) { .mesh = &floor, .lighting = &sun };
    for (int32_t i = 0; i < MATERIALS_CRATES; ++i)
    {
        graph_mesh(&crates[i], &materials_mesh, NULL, &placements[i], 255);
        crates[i].fog = NULL;
        const bool parts = i <= MATERIALS_FASTER && own[i][MATERIALS_SIDE].transparency != 0;
        items[count++] = (graph_item_t) { .mesh = &crates[i], .lighting = &sun, .materials = materials[i], .submeshes = parts ? 1u << MATERIALS_BODY : 0 };
        if (parts) { items[count++] = (graph_item_t) { .mesh = &crates[i], .lighting = &sun, .materials = materials[i], .submeshes = 1u << MATERIALS_SIDE, .blends = true }; }
    }
    sr_3d_clear(backbuffer, graph_z_buffer, sr_pack_pixel(50, 60, 90));
    graph_draw_items(backbuffer, NULL, &camera, NULL, items, count, 0);
}
