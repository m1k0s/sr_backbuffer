#include "tests.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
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
 *   one under a group of alpha 0. Lights that mustn't light: one ambient, one hidden and one of
 *   another scope before the one that does, and one after it.
 * - Then a second world over the first, with no clear of its own, drawn through the first's
 *   camera: a red box beside the first character.
 *
 * test_scene_graph_by_hand draws the same with sr_3d's own calls, each transform multiplied out
 * from the same placements and each fade worked out on paper, so the two must draw the same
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
#define GRAPH_NODE(kind_, object_, parent_, scope_, flags_, alpha_, ...) \
    { .placement = __VA_ARGS__, .object = (object_), .scope = (scope_), .parent = (parent_), .animation = SR_3D_PREFAB_NONE, \
        .bone = SR_3D_NODE_NO_BONE, .kind = (kind_), .flags = (flags_), .alpha = (alpha_) }

// The meshes are made from others on first use, so that the nodes can be constant.
static sr_3d_mesh_t graph_box;
static sr_3d_mesh_t graph_red_box;
static sr_3d_mesh_t graph_sword;
static sr_3d_mesh_t graph_character;
static sr_sprite_sheet_t graph_star_sheet;
static const sr_3d_sprite_t graph_star = { .sheet = &graph_star_sheet, .size = { GRAPH_F(0.8f), GRAPH_F(0.8f) }, .color = SR_PIXEL_YELLOW };
static uint8_t graph_star_bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };

static const sr_3d_node_camera_t graph_camera = { .fovy = SR_INT32_TO_FIXED(60), .near = GRAPH_F(0.5f), .far = SR_INT32_TO_FIXED(100),
    .scope = GRAPH_SCOPE_LIT | GRAPH_SCOPE_UNLIT };
static const sr_3d_node_light_t graph_sun = { .color = { GRAPH_F(1.0f), GRAPH_F(0.95f), GRAPH_F(0.8f) }, .scope = GRAPH_SCOPE_LIT, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_node_light_t graph_red_light = { .color = { SR_FIXED_1, 0, 0 }, .scope = GRAPH_SCOPE_LIT, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_node_light_t graph_unseen_light = { .color = { SR_FIXED_1, 0, 0 }, .scope = GRAPH_SCOPE_UNSEEN, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_node_light_t graph_ambient_light = { .color = { SR_FIXED_1, 0, 0 }, .scope = SR_3D_NODE_SCOPE_ALL, .type = SR_3D_NODE_LIGHT_AMBIENT };

enum
{
    GRAPH_LEVEL_AMBIENT, GRAPH_LEVEL_HIDDEN_LIGHT, GRAPH_LEVEL_UNSEEN_LIGHT, GRAPH_LEVEL_SUN, GRAPH_LEVEL_SECOND_LIGHT,
    GRAPH_LEVEL_BOOM, GRAPH_LEVEL_CAMERA, GRAPH_LEVEL_FLOOR, GRAPH_LEVEL_BOX, GRAPH_LEVEL_SMALL_BOX,
    GRAPH_LEVEL_HIDDEN, GRAPH_LEVEL_HIDDEN_GROUP, GRAPH_LEVEL_IN_HIDDEN, GRAPH_LEVEL_UNSEEN, GRAPH_LEVEL_CLEAR_GROUP, GRAPH_LEVEL_IN_CLEAR,
    GRAPH_LEVEL_COUNT
};

static const sr_3d_node_t graph_level_nodes[GRAPH_LEVEL_COUNT] =
{
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, &graph_ambient_light, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, 0, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, &graph_red_light, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, SR_3D_NODE_HIDDEN, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, &graph_unseen_light, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, 0, 255, GRAPH_IDENTITY),
    // Turned 50 degrees down about x.
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, &graph_sun, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, 0, 255,
        { { 0, 0, 0 }, { GRAPH_Q(-0.422618), 0, 0, GRAPH_Q(0.906308) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_LIGHT, &graph_red_light, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, 0, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, NULL, SR_3D_PREFAB_NONE, SR_3D_NODE_SCOPE_ALL, 0, 255, { { 0, 0, 0 }, GRAPH_UPRIGHT, { GRAPH_F(2.0f), GRAPH_F(2.0f), GRAPH_F(2.0f) } }),
    // 9 units back and 3.5 up once scaled, turned 15 degrees down.
    GRAPH_NODE(SR_3D_NODE_KIND_CAMERA, &graph_camera, GRAPH_LEVEL_BOOM, SR_3D_NODE_SCOPE_ALL, 0, 255,
        { { 0, GRAPH_F(1.75f), GRAPH_F(4.5f) }, { GRAPH_Q(-0.130526), 0, 0, GRAPH_Q(0.991445) }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, 0, 255, { { 0, GRAPH_F(-0.1f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(4.5f), GRAPH_F(0.1f), GRAPH_F(4.5f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, 0, 255, { { 0, GRAPH_F(1.2f), 0 }, GRAPH_UPRIGHT, { GRAPH_F(0.5f), GRAPH_F(1.0f), GRAPH_F(0.5f) } }),
    // Turned 30 degrees about z.
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, GRAPH_LEVEL_BOX, GRAPH_SCOPE_LIT, 0, 255,
        { { GRAPH_F(2.0f), GRAPH_F(0.6f), 0 }, { 0, 0, GRAPH_Q(0.258819), GRAPH_Q(0.965926) }, { GRAPH_F(0.5f), GRAPH_F(0.25f), GRAPH_F(0.5f) } }),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, SR_3D_NODE_HIDDEN, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, NULL, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, SR_3D_NODE_HIDDEN, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, GRAPH_LEVEL_HIDDEN_GROUP, GRAPH_SCOPE_LIT, 0, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, SR_3D_PREFAB_NONE, GRAPH_SCOPE_UNSEEN, 0, 255, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_GROUP, NULL, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, 0, 0, GRAPH_IDENTITY),
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_box, GRAPH_LEVEL_CLEAR_GROUP, GRAPH_SCOPE_LIT, 0, 255, GRAPH_IDENTITY),
};
static const sr_3d_prefab_t graph_level = { .nodes = graph_level_nodes, .nodes_count = GRAPH_LEVEL_COUNT };
static const sr_3d_fog_t graph_fog = { { 90, 110, 150 }, SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(18) };
static const sr_3d_scene_t graph_scene = { .environment = &graph_level, .fog = &graph_fog, .camera = GRAPH_LEVEL_CAMERA,
    .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 90, 110, 150 } };

enum { GRAPH_WALKER_BODY, GRAPH_WALKER_SWORD, GRAPH_WALKER_COUNT };

static const sr_3d_node_t graph_walker_nodes[GRAPH_WALKER_COUNT] =
{
    GRAPH_NODE(SR_3D_NODE_KIND_MESH, &graph_character, SR_3D_PREFAB_NONE, GRAPH_SCOPE_LIT, 0, 255,
        { { 0, 0, 0 }, GRAPH_UPRIGHT, { GRAPH_CHARACTER_SCALE, GRAPH_CHARACTER_SCALE, GRAPH_CHARACTER_SCALE } }),
    // Against the mesh at rest, its arms out to the sides: the fist is about (0.32, 0.29, -0.04), and
    // the sword points forwards from it, along -z, its grip inside.
    { .placement = { { GRAPH_F(0.32f), GRAPH_F(0.29f), GRAPH_F(-0.22f) }, GRAPH_UPRIGHT, { GRAPH_F(0.02f), GRAPH_F(0.02f), GRAPH_F(0.22f) } },
        .object = &graph_sword, .scope = GRAPH_SCOPE_LIT, .parent = GRAPH_WALKER_BODY, .animation = SR_3D_PREFAB_NONE,
        .bone = TEST_CHARACTER_BONE_ARM_RIGHT, .kind = SR_3D_NODE_KIND_MESH, .alpha = 255 },
};
static const sr_3d_prefab_t graph_walker = { .nodes = graph_walker_nodes, .nodes_count = GRAPH_WALKER_COUNT };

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
    static const sr_3d_material_t matte = { .ambient = { GRAPH_F(0.35f), GRAPH_F(0.35f), GRAPH_F(0.35f) }, .diffuse = { GRAPH_F(0.65f), GRAPH_F(0.65f), GRAPH_F(0.65f) } };
    static sr_3d_submesh_t submesh;
    const sr_allocator_t allocator = backbuffer->display->allocator;
    if (graph_box.submeshes == NULL)
    {
        const sr_3d_mesh_t* cube = cube_mesh();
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
        graph_character = *test_character_mesh();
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
    const sr_3d_animation_clip_t* walk = &graph_character.clips[TEST_CHARACTER_CLIP_WALK];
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

void test_scene_graph(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    static sr_3d_world_t* world;
    static sr_3d_world_t* overlay;
    static sr_3d_world_node_handle_t stars[GRAPH_STARS];
    static sr_3d_world_node_handle_t walkers[2];
    static sr_3d_world_node_handle_t red_box;
    graph_prepare(backbuffer);
    if (world == NULL)
    {
        world = sr_3d_world_create(&graph_scene, backbuffer->display->allocator);
        overlay = sr_3d_world_create(NULL, backbuffer->display->allocator);
        assert(world != NULL && overlay != NULL);
        for (int32_t i = 0; i < GRAPH_STARS; ++i) { stars[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &graph_star, world->root); }
        sr_3d_world_node(world, stars[0])->alpha = 100;
        for (int32_t i = 0; i < 2; ++i) { walkers[i] = sr_3d_world_instantiate(world, &graph_walker, world->root); }
        sr_3d_world_node(world, walkers[1])->alpha = 160;
        const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, walkers[1], GRAPH_WALKER_BODY);
        const sr_3d_world_node_handle_t sword = sr_3d_world_instance_node(world, walkers[1], GRAPH_WALKER_SWORD);
        sr_3d_world_node(world, body)->scope = GRAPH_SCOPE_UNLIT;
        sr_3d_world_node(world, sword)->scope = GRAPH_SCOPE_UNLIT;
        sr_3d_world_node(world, sword)->alpha = 128;
        red_box = sr_3d_world_node_add(overlay, SR_3D_NODE_KIND_MESH, &graph_red_box, overlay->root);
    }

    graph_frame_t frame;
    graph_move(&frame, backbuffer, sina, cosa, ox, oy);
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_BOOM))->placement = frame.boom;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_CAMERA))->placement = frame.camera;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, world->root, GRAPH_LEVEL_BOX))->placement = frame.box;
    for (int32_t i = 0; i < GRAPH_STARS; ++i) { sr_3d_world_node(world, stars[i])->placement = frame.stars[i]; }
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_world_node(world, walkers[i])->placement = frame.walkers[i];
        sr_3d_world_node(world, sr_3d_world_instance_node(world, walkers[i], GRAPH_WALKER_BODY))->pose = frame.poses[i];
    }
    sr_3d_world_node(overlay, red_box)->placement = frame.red_box;

    sr_3d_world_draw(world, backbuffer, graph_z_buffer);
    sr_3d_world_draw(overlay, backbuffer, graph_z_buffer, .camera = &world->drawn_camera);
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

static void graph_draw_meshes(sr_backbuffer_t* backbuffer, sr_3d_triangle_list_t* list, const sr_3d_camera_t* camera, const sr_3d_light_t* light,
    const sr_3d_mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run)
{
    if (list != NULL)
    {
        sr_3d_prepare_meshes(list, backbuffer, graph_z_buffer, camera, light, instances, count, .run = run);
        return;
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        sr_3d_draw_mesh(backbuffer, graph_z_buffer, camera, light, instances[i].mesh, &instances[i].pose, &instances[i].model, .fog = instances[i].fog, .fade = instances[i].fade);
    }
}

void test_scene_graph_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    static sr_3d_triangle_list_t* kept;
    static uint16_t kept_bands;
    graph_prepare(backbuffer);
    graph_frame_t frame;
    graph_move(&frame, backbuffer, sina, cosa, ox, oy);

    // The camera on its boom, less the boom's scale.
    sr_3d_transform_t boom, placed;
    sr_3d_transform_from_placement(&boom, &frame.boom);
    sr_3d_transform_from_placement(&placed, &frame.camera);
    sr_3d_transform_multiply(&placed, &boom, &placed);
    const sr_fixed_t target[3] = { placed.t[0] - placed.m[0][2], placed.t[1] - placed.m[1][2], placed.t[2] - placed.m[2][2] };
    const sr_fixed_t up[3] = { placed.m[0][1], placed.m[1][1], placed.m[2][1] };
    sr_3d_camera_t camera;
    sr_3d_transform_look_at(&camera.transform, placed.t, target, up);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(backbuffer->width, backbuffer->height), GRAPH_F(0.5f), SR_INT32_TO_FIXED(100));
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;

    sr_3d_light_t sun, unlit;
    memset(&unlit, 0, sizeof(unlit));
    sr_3d_transform_identity(&unlit.transform);
    sr_3d_transform_from_placement(&sun.transform, &graph_level_nodes[GRAPH_LEVEL_SUN].placement);
    sun.color = graph_sun.color;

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

    // The second walker's alpha is 160, and its sword's 160 * 128 / 255 = 80.
    static const int32_t alphas[2][2] = { { 255, 255 }, { 160, 80 } };
    sr_3d_mesh_instance_t walkers[2][2];
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_transform_t walker, bone;
        sr_3d_transform_from_placement(&walker, &frame.walkers[i]);
        graph_mesh(&walkers[i][0], &graph_character, &walker, &graph_walker_nodes[GRAPH_WALKER_BODY].placement, alphas[i][0]);
        walkers[i][0].pose = frame.poses[i];
        sr_3d_skin_bone_transform(&graph_character, &frame.poses[i], TEST_CHARACTER_BONE_ARM_RIGHT, &bone);
        sr_3d_transform_multiply(&bone, &walkers[i][0].model, &bone);
        graph_mesh(&walkers[i][1], &graph_sword, &bone, &graph_walker_nodes[GRAPH_WALKER_SWORD].placement, alphas[i][1]);
    }
    sr_3d_mesh_instance_t red_box;
    graph_mesh(&red_box, &graph_red_box, NULL, &frame.red_box, 255);
    red_box.fog = NULL;

    const sr_pixel_t background = sr_pack_pixel(90, 110, 150);
    sr_3d_triangle_list_t* list = NULL;
    if (band_count != 0)
    {
        if (kept == NULL || kept_bands != band_count)
        {
            sr_3d_triangle_list_destroy(kept);
            kept = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
            assert(kept != NULL);
            kept_bands = band_count;
        }
        list = kept;
        sr_3d_triangle_list_clear(list);
        sr_3d_z_buffer_clear(graph_z_buffer);
        sr_clear(backbuffer, background);
    }
    else
    {
        sr_3d_clear(backbuffer, graph_z_buffer, background);
    }
    graph_draw_meshes(backbuffer, list, &camera, &sun, level, 3, run);
    if (list != NULL) { sr_3d_prepare_sprites(list, backbuffer, graph_z_buffer, &camera, stars, GRAPH_STARS, .fog = &graph_fog); }
    else { sr_3d_draw_sprites(backbuffer, graph_z_buffer, &camera, stars, GRAPH_STARS, .fog = &graph_fog); }
    graph_draw_meshes(backbuffer, list, &camera, &sun, walkers[0], 2, run);
    graph_draw_meshes(backbuffer, list, &camera, &unlit, walkers[1], 2, run);
    graph_draw_meshes(backbuffer, list, &camera, &unlit, &red_box, 1, run);
    if (list != NULL) { sr_3d_draw_triangle_list(list, backbuffer, .run = run); }
}
