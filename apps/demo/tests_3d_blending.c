#include "tests.h"
#include "sr_3d.h"
#include "cube.h"
#include "utah_teapot.h"
#include <string.h>

/*
 * test_3d_blending: blended sprites around a cube on a checkered floor, the camera circling
 * with the angle:
 *
 * - Bushes, alpha pixmaps with soft edges and texels of alpha 0 around them, standing on the
 *   floor and writing depth, every other one mirrored.
 * - Keyed trees faded by 0, 80 and 160, and one fading in and out with the frame, from not at
 *   all to invisible.
 * - Over the ring, with depth writes off: a glow (an alpha pixmap of graded alpha) blended and
 *   added (SR_3D_BLEND_ADD), a spark (an opaque pixmap on black) added, and a star (a bitmap)
 *   added and faded. Over the cube, an added glow pulsing with the frame.
 * - Beyond the ring, in fog that thickens with the distance: a bush, a faded tree and an added
 *   glow, which fades towards black.
 * - Blended meshes inside the ring, one of each scanline kind: a glass cube (transparency, depth
 *   writes off), a cube textured with the keyed tree and some specular (transparency, writing
 *   depth), a cube of texels as they are faded by half with depth testing off, a flat textured
 *   cube drawn without perspective correction, a teapot fading in and out with the frame (the
 *   Utah Teapot, from the University of Utah: see tests_3d_teapot.c), and a flat cube added
 *   with depth testing and writing off. In the fog, a see-through cube and an
 *   added one.
 * - Meshes textured with alpha pixmaps, higher up: a cube of the bush, seen through to its back
 *   faces; a cube of the glow as it is, added; the bush flat and without perspective correction,
 *   with a highlight and a little see-through; the glow with a highlight, fading in and out with
 *   the frame. Then the bush drawn as depth alone, faded by half (which changes nothing there),
 *   around a cube that shows only through the bush's texels of alpha 0.
 *
 * The meshes and sprites go to the backbuffer in four calls; the halves prepare the same into a
 * triangle list of band_count bands, which draws the same pixels. Laid out from the backbuffer's
 * size; panning moves the eye. Its images, z-buffer and list are made on first use through the
 * backbuffer's allocator, the z-buffer again when the backbuffer's size changes.
 */

#define BLENDING_RING 12
#define BLENDING_FAR 3
#define BLENDING_GLOW 16
#define BLENDING_BUSH_W 24
#define BLENDING_BUSH_H 28
#define BLENDING_SPARK 12
#define BLENDING_EYE_DISTANCE SR_INT32_TO_FIXED(9)
#define BLENDING_MESHES 14

static sr_alpha_texel_t blending_glow_texels[BLENDING_GLOW][BLENDING_GLOW];
static sr_alpha_texel_t blending_bush_texels[BLENDING_BUSH_H][BLENDING_BUSH_W];
static sr_backbuffer_t blending_glow;
static sr_backbuffer_t blending_bush;
static sr_backbuffer_t* blending_tree;
static sr_backbuffer_t* blending_spark;
static sr_backbuffer_t* blending_star;
static sr_3d_z_buffer_t* blending_z_buffer;
static sr_3d_triangle_list_t* blending_list;
static uint16_t blending_bands;
// The fog beyond the ring: sr_3d reads it until the sprites are drawn, after the calls return.
static const sr_3d_fog_t blending_fog = { .color = { 90, 140, 200 }, .near_distance = SR_INT32_TO_FIXED(8), .far_distance = SR_INT32_TO_FIXED(22) };

// A star, 8 by 8, a byte a row, bit 0 leftmost.
static uint8_t blending_star_bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };

// The alpha of a soft disc at a texel: 255 inside radius - soft, falling to 0 at radius, from
// squared distances in half texels, so that the disc is centred between texels.
static uint32_t blending_disc(int32_t x2, int32_t y2, int32_t cx2, int32_t cy2, int32_t radius2, int32_t soft2)
{
    const int32_t dx = x2 - cx2;
    const int32_t dy = y2 - cy2;
    const int32_t d = dx * dx + dy * dy;
    const int32_t outer = radius2 * radius2;
    const int32_t inner = (radius2 - soft2) * (radius2 - soft2);
    if (d >= outer) { return 0; }
    if (d <= inner) { return 255; }
    return (uint32_t)(255 * (outer - d) / (outer - inner));
}

static void blending_images(sr_backbuffer_t* backbuffer)
{
    if (blending_tree != NULL) { return; }
    sr_allocator_t allocator = backbuffer->display->allocator;
    const sr_backbuffer_type_t alpha_type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external);

    // The glow: a warm disc whose alpha falls from its centre to 0 at its edge.
    for (int32_t y = 0; y < BLENDING_GLOW; ++y)
    {
        for (int32_t x = 0; x < BLENDING_GLOW; ++x)
        {
            const uint32_t a = blending_disc(2 * x + 1, 2 * y + 1, BLENDING_GLOW, BLENDING_GLOW, BLENDING_GLOW, BLENDING_GLOW);
            blending_glow_texels[y][x] = sr_alpha_texel(255, (uint8_t)(160 + a * 95 / 255), (uint8_t)(60 + a * 120 / 255), (uint8_t)(a * a / 255));
        }
    }
    blending_glow = (sr_backbuffer_t){ .buffer = (uint8_t*)blending_glow_texels, .width = BLENDING_GLOW, .height = BLENDING_GLOW,
        .pitch = BLENDING_GLOW * sizeof(sr_alpha_texel_t), .scissor_x1 = BLENDING_GLOW - 1, .scissor_y1 = BLENDING_GLOW - 1, .type = alpha_type };

    // The bush: three soft discs of leaves over a trunk, alpha 0 around them.
    for (int32_t y = 0; y < BLENDING_BUSH_H; ++y)
    {
        for (int32_t x = 0; x < BLENDING_BUSH_W; ++x)
        {
            const int32_t x2 = 2 * x + 1;
            const int32_t y2 = 2 * y + 1;
            uint32_t a = blending_disc(x2, y2, 14, 22, 14, 6);
            const uint32_t b = blending_disc(x2, y2, 34, 24, 13, 6);
            const uint32_t c = blending_disc(x2, y2, 24, 12, 12, 5);
            a = a > b ? a : b;
            a = a > c ? a : c;
            sr_alpha_texel_t texel = sr_alpha_texel((uint8_t)(40 + x * 3), (uint8_t)(150 - y * 2), 50, (uint8_t)a);
            if (a < 255 && x >= 10 && x < 14 && y >= 18) { texel = sr_alpha_texel(110, 70, 30, 255); }
            blending_bush_texels[y][x] = texel;
        }
    }
    blending_bush = (sr_backbuffer_t){ .buffer = (uint8_t*)blending_bush_texels, .width = BLENDING_BUSH_W, .height = BLENDING_BUSH_H,
        .pitch = BLENDING_BUSH_W * sizeof(sr_alpha_texel_t), .scissor_x1 = BLENDING_BUSH_W - 1, .scissor_y1 = BLENDING_BUSH_H - 1, .type = alpha_type };

    // The tree: a keyed pixmap, a trunk under a canopy of circles.
    blending_tree = sr_pixmap_create(24, 40, NULL, allocator, allocator);
    assert(blending_tree != NULL);
    blending_tree->type = (sr_backbuffer_type_t)(blending_tree->type | sr_backbuffer_type_keyed);
    sr_clear(blending_tree, blending_tree->key);
    sr_fill_rect(blending_tree, SR_CLIP_CHECKED_NONE, 10, 26, 4, 14, sr_pack_pixel(110, 70, 30));
    sr_fill_circle(blending_tree, SR_CLIP_CHECKED_NONE, 2, 10, 20, 20, sr_pack_pixel(30, 120, 40));
    sr_fill_circle(blending_tree, SR_CLIP_CHECKED_NONE, 5, 1, 14, 14, sr_pack_pixel(50, 160, 60));

    // The spark: an opaque pixmap, a cross of light on black, which adds nothing.
    blending_spark = sr_pixmap_create(BLENDING_SPARK, BLENDING_SPARK, NULL, allocator, allocator);
    assert(blending_spark != NULL);
    sr_clear(blending_spark, SR_PIXEL_BLACK);
    sr_fill_rect(blending_spark, SR_CLIP_CHECKED_NONE, 5, 0, 2, BLENDING_SPARK, sr_pack_pixel(80, 140, 255));
    sr_fill_rect(blending_spark, SR_CLIP_CHECKED_NONE, 0, 5, BLENDING_SPARK, 2, sr_pack_pixel(80, 140, 255));
    sr_fill_rect(blending_spark, SR_CLIP_CHECKED_NONE, 4, 4, 4, 4, sr_pack_pixel(200, 230, 255));

    blending_star = sr_bitmap_create(8, 8, blending_star_bits, allocator, allocator);
    assert(blending_star != NULL);
}

// The camera, circling with the angle, the light, the meshes and the sprites in the groups they
// are drawn in: the ring standing on the floor, what floats over it, and what is in fog.
typedef struct
{
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    sr_3d_mesh_instance_t floor;
    sr_3d_mesh_instance_t cube;
    sr_3d_mesh_instance_t blended[BLENDING_MESHES];
    sr_3d_sprite_instance_t standing[8];
    sr_3d_sprite_instance_t floating[5];
    sr_3d_sprite_instance_t far[BLENDING_FAR];
} blending_scene_t;

static void blending_scene(blending_scene_t* scene, sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    static sr_3d_material_t floor_material;
    static sr_3d_submesh_t floor_submesh;
    static sr_3d_mesh_t floor_mesh;
    static sr_sprite_sheet_t sheets[5];
    static sr_3d_sprite_t sprites[7];
    // The blended cubes' materials, submeshes and meshes, in the order of scene->blended (the
    // teapot, the fifth, keeps its own material).
    static sr_3d_material_t blended_materials[BLENDING_MESHES];
    static sr_3d_submesh_t blended_submeshes[BLENDING_MESHES];
    static sr_3d_mesh_t blended_meshes[BLENDING_MESHES];
    const sr_3d_mesh_t* cube = &cube_mesh;
    if (floor_mesh.submeshes == NULL)
    {
        floor_material = *cube->submeshes[0].material;
        floor_material.texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        floor_submesh = cube->submeshes[0];
        floor_submesh.material = &floor_material;
        floor_mesh = *cube;
        floor_mesh.submeshes = &floor_submesh;
        floor_mesh.texcoords0_scale = SR_INT32_TO_FIXED(8);
        sheets[0] = (sr_sprite_sheet_t){ .image = &blending_bush };
        sheets[1] = (sr_sprite_sheet_t){ .image = blending_tree };
        sheets[2] = (sr_sprite_sheet_t){ .image = &blending_glow };
        sheets[3] = (sr_sprite_sheet_t){ .image = blending_spark };
        sheets[4] = (sr_sprite_sheet_t){ .image = blending_star };
        const uint8_t floating = SR_3D_DEPTH_WRITE_OFF;
        sprites[0] = (sr_3d_sprite_t){ .sheet = &sheets[0], .size = { SR_FLOAT_TO_FIXED(1.4f), SR_FLOAT_TO_FIXED(1.6f) }, .anchor = SR_3D_SPRITE_BOTTOM };
        sprites[1] = (sr_3d_sprite_t){ .sheet = &sheets[1], .size = { SR_FLOAT_TO_FIXED(1.2f), SR_INT32_TO_FIXED(2) }, .anchor = SR_3D_SPRITE_BOTTOM };
        sprites[2] = (sr_3d_sprite_t){ .sheet = &sheets[2], .size = { SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(1.3f) }, .compositing = floating };
        sprites[3] = (sr_3d_sprite_t){ .sheet = &sheets[2], .size = { SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(1.3f) }, .compositing = floating | SR_3D_BLEND_ADD };
        sprites[4] = (sr_3d_sprite_t){ .sheet = &sheets[3], .size = { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(1.1f) }, .compositing = floating | SR_3D_BLEND_ADD };
        sprites[5] = (sr_3d_sprite_t){ .sheet = &sheets[4], .compositing = floating | SR_3D_BLEND_ADD, .color = sr_pack_pixel(255, 120, 200) };
        sprites[6] = (sr_3d_sprite_t){ .sheet = &sheets[2], .size = { SR_FLOAT_TO_FIXED(2.2f), SR_FLOAT_TO_FIXED(2.2f) }, .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };

        for (int32_t i = 0; i < BLENDING_MESHES; ++i)
        {
            sr_3d_material_t* material = &blended_materials[i];
            *material = *cube->submeshes[0].material;
            blended_submeshes[i] = cube->submeshes[0];
            blended_submeshes[i].material = material;
            blended_meshes[i] = *cube;
            blended_meshes[i].submeshes = &blended_submeshes[i];
        }
        // Glass: the checkerboard modulated, half see-through, behind what it covers.
        blended_materials[0].transparency = SR_FIXED_1 / 2;
        blended_materials[0].compositing = SR_3D_DEPTH_WRITE_OFF;
        // The keyed tree with a highlight, a quarter see-through, its key cut out of its depth.
        blended_materials[1].diffuse_map = blending_tree;
        blended_materials[1].specular = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f) };
        blended_materials[1].transparency = SR_FIXED_1 / 4;
        // Texels as they are, faded by the instance, over everything drawn before them.
        blended_materials[2].texture_blend = SR_3D_TEXTURE_REPLACE;
        blended_materials[2].compositing = SR_3D_DEPTH_TEST_OFF;
        // Flat and affine, more see-through than not.
        blended_materials[3].shading = SR_3D_SHADE_FLAT;
        blended_materials[3].perspective = SR_3D_PERSPECTIVE_AFFINE;
        blended_materials[3].transparency = SR_FLOAT_TO_FIXED(0.6f);
        // The teapot keeps its own: blended_meshes[4] is unused. The last, the cube inside the bush's
    // depth, keeps the cube's.
        // Untextured and flat, a blue light added over everything.
        blended_materials[5].diffuse_map = NULL;
        blended_materials[5].shading = SR_3D_SHADE_FLAT;
        blended_materials[5].diffuse = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.9f) };
        blended_materials[5].compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD;
        // In the fog, untextured: see-through, and added.
        blended_materials[6].diffuse_map = NULL;
        blended_materials[6].diffuse = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.3f) };
        blended_materials[6].transparency = SR_FLOAT_TO_FIXED(0.4f);
        blended_materials[6].compositing = SR_3D_DEPTH_WRITE_OFF;
        blended_materials[7].diffuse_map = NULL;
        blended_materials[7].diffuse = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.3f) };
        blended_materials[7].compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD;
        // Alpha pixmaps. The bush, seen through to its back faces where its alpha is 0 or soft.
        blended_materials[8].diffuse_map = &blending_bush;
        blended_materials[8].culling = SR_3D_CULL_NONE;
        // The glow as it is, added over everything behind it.
        blended_materials[9].diffuse_map = &blending_glow;
        blended_materials[9].texture_blend = SR_3D_TEXTURE_REPLACE;
        blended_materials[9].compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD;
        // The bush flat and affine, with a highlight, a little see-through.
        blended_materials[10].diffuse_map = &blending_bush;
        blended_materials[10].shading = SR_3D_SHADE_FLAT;
        blended_materials[10].perspective = SR_3D_PERSPECTIVE_AFFINE;
        blended_materials[10].specular = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.9f) };
        blended_materials[10].transparency = SR_FLOAT_TO_FIXED(0.3f);
        // The glow with a highlight, faded by the instance.
        blended_materials[11].diffuse_map = &blending_glow;
        blended_materials[11].specular = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.9f) };
        blended_materials[11].culling = SR_3D_CULL_NONE;
        // The bush's depth alone, with its texels of alpha 0 left open; then the cube inside it,
        // which shows only through them.
        blended_materials[12].diffuse_map = &blending_bush;
        blended_materials[12].compositing = SR_3D_COLOR_WRITE_OFF;
    }

    // The backbuffer's height in pixels per unit at a unit's distance.
    sr_3d_camera_t* camera = &scene->camera;
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera->projection.x_scale = SR_FIXED_DIV(focal, camera->half_width);
    camera->projection.y_scale = SR_FIXED_DIV(focal, camera->half_height);
    // Panning moves the eye and what it looks at, roughly by ox and oy pixels at the centre.
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(BLENDING_EYE_DISTANCE);
    const sr_fixed_t pan_x = SR_FIXED_DIV(-ox, pixels_per_unit);
    const sr_fixed_t pan_y = SR_FIXED_DIV(oy, pixels_per_unit);
    const sr_fixed_t eye[3] = { SR_FIXED_MUL(sina, BLENDING_EYE_DISTANCE) + SR_FIXED_MUL(cosa, pan_x), SR_INT32_TO_FIXED(3) + pan_y, SR_FIXED_MUL(cosa, BLENDING_EYE_DISTANCE) - SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t target[3] = { SR_FIXED_MUL(cosa, pan_x), SR_FIXED_1 + pan_y, -SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera->transform, eye, target, up);

    memset(&scene->lighting, 0, sizeof(scene->lighting));
    sr_3d_light_t* light = &scene->lighting.lights[0];
    light->color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    sr_fixed_t s, c;
    sr_3d_transform_identity(&light->transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&light->transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(50), &s, &c);
    sr_3d_transform_rotate_x(&light->transform, -s, c);

    // The floor's top at y = 0, 14 units across; the cube on it, turning.
    const sr_fixed_t* extents = cube->positions_extents;
    memset(&scene->floor, 0, sizeof(scene->floor));
    scene->floor.mesh = &floor_mesh;
    sr_3d_transform_identity(&scene->floor.model);
    sr_3d_transform_translate(&scene->floor.model, 0, -SR_FIXED_MUL(extents[1], SR_FIXED_1 / 10), 0);
    sr_3d_transform_scale(&scene->floor.model, SR_FIXED_DIV(SR_INT32_TO_FIXED(7), extents[0]), SR_FIXED_1 / 10, SR_FIXED_DIV(SR_INT32_TO_FIXED(7), extents[2]));
    memset(&scene->cube, 0, sizeof(scene->cube));
    scene->cube.mesh = cube;
    const sr_fixed_t cube_scale = SR_FIXED_DIV(SR_FLOAT_TO_FIXED(0.6f), extents[1]);
    sr_3d_transform_identity(&scene->cube.model);
    sr_3d_transform_translate(&scene->cube.model, 0, SR_FLOAT_TO_FIXED(0.6f), 0);
    sr_3d_transform_rotate_y(&scene->cube.model, cosa, sina);
    sr_3d_transform_scale(&scene->cube.model, cube_scale, cube_scale, cube_scale);

    // The ring, 3.5 units out, a position every 30 degrees: four bushes, four trees, then four
    // floating sprites a unit and a half up.
    sr_fixed_t ring[BLENDING_RING][3];
    for (int32_t i = 0; i < BLENDING_RING; ++i)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(i * 30), &s, &c);
        ring[i][0] = SR_FIXED_MUL(s, SR_FLOAT_TO_FIXED(3.5f));
        ring[i][1] = i < 8 ? 0 : SR_FLOAT_TO_FIXED(1.5f);
        ring[i][2] = SR_FIXED_MUL(c, SR_FLOAT_TO_FIXED(3.5f));
    }
    // The fourth tree's fade goes up and back down with the frame, reaching 255.
    const uint32_t phase = (frame * 32u) % 512u;
    const uint8_t pulse = (uint8_t)(phase < 256u ? phase : 511u - phase);
    const uint8_t tree_fades[4] = { 0, 80, 160, pulse };
    memset(scene->standing, 0, sizeof(scene->standing));
    for (int32_t i = 0; i < 8; ++i)
    {
        sr_3d_sprite_instance_t* instance = &scene->standing[i];
        instance->sprite = &sprites[i < 4 ? 0 : 1];
        memcpy(instance->position, ring[i], sizeof(ring[i]));
        instance->flags = (i & 1) != 0 ? SR_SPRITE_FLIP_X : 0;
        instance->fade = i < 4 ? 0 : tree_fades[i - 4];
    }
    const sr_3d_sprite_instance_t floating[5] = {
        { &sprites[2], { ring[8][0], ring[8][1], ring[8][2] }, 0, 0, 0 },
        { &sprites[3], { ring[9][0], ring[9][1], ring[9][2] }, 0, SR_SPRITE_FLIP_Y, 0 },
        { &sprites[4], { ring[10][0], ring[10][1], ring[10][2] }, 0, 0, 0 },
        { &sprites[5], { ring[11][0], ring[11][1], ring[11][2] }, 0, 0, 100 },
        // Over the cube, pulsing.
        { &sprites[6], { 0, SR_FLOAT_TO_FIXED(1.4f), 0 }, 0, 0, (uint8_t)(pulse / 2) },
    };
    memcpy(scene->floating, floating, sizeof(floating));
    // Beyond the ring, from 9 to 15 units out, in fog.
    const sr_3d_sprite_instance_t far[BLENDING_FAR] = {
        { &sprites[0], { SR_INT32_TO_FIXED(-9), 0, SR_INT32_TO_FIXED(-2) }, 0, 0, 0 },
        { &sprites[1], { SR_INT32_TO_FIXED(4), 0, SR_INT32_TO_FIXED(-12) }, 0, SR_SPRITE_FLIP_X, 60 },
        { &sprites[3], { SR_INT32_TO_FIXED(11), SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(5) }, 0, 0, 0 },
    };
    memcpy(scene->far, far, sizeof(far));

    // The blended meshes, inside the ring (in fog beyond it, the seventh and eighth), each
    // turning, the teapot's and the alpha-mapped glow's fades going up and back down with the
    // frame, the teapot's reaching invisible.
    static const sr_fixed_t places[BLENDING_MESHES][4] = {
        { SR_FLOAT_TO_FIXED(-1.8f), SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(1.0f), SR_FLOAT_TO_FIXED(0.7f) },
        { SR_FLOAT_TO_FIXED(1.8f), SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(1.0f), SR_FLOAT_TO_FIXED(0.7f) },
        { 0, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-2.0f), SR_FLOAT_TO_FIXED(0.6f) },
        { SR_FLOAT_TO_FIXED(-1.8f), SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-1.3f), SR_FLOAT_TO_FIXED(0.6f) },
        { SR_FLOAT_TO_FIXED(1.7f), SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(-1.2f), SR_FLOAT_TO_FIXED(0.7f) },
        { 0, SR_FLOAT_TO_FIXED(2.3f), SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.35f) },
        { SR_INT32_TO_FIXED(-7), SR_INT32_TO_FIXED(1), SR_INT32_TO_FIXED(-8), SR_INT32_TO_FIXED(1) },
        { SR_INT32_TO_FIXED(8), SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(-7), SR_INT32_TO_FIXED(1) },
        { SR_FLOAT_TO_FIXED(-0.9f), SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(-1.6f), SR_FLOAT_TO_FIXED(0.6f) },
        { SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(-1.6f), SR_FLOAT_TO_FIXED(0.5f) },
        { SR_FLOAT_TO_FIXED(-2.4f), SR_FLOAT_TO_FIXED(1.6f), 0, SR_FLOAT_TO_FIXED(0.5f) },
        { SR_FLOAT_TO_FIXED(2.4f), SR_FLOAT_TO_FIXED(1.6f), 0, SR_FLOAT_TO_FIXED(0.5f) },
        { 0, SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(0.6f) },
        { 0, SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(0.35f) },
    };
    const sr_3d_mesh_t* teapot = &utah_teapot_mesh;
    memset(scene->blended, 0, sizeof(scene->blended));
    for (int32_t i = 0; i < BLENDING_MESHES; ++i)
    {
        sr_3d_mesh_instance_t* instance = &scene->blended[i];
        instance->mesh = i == 4 ? teapot : &blended_meshes[i];
        instance->fog = i == 6 || i == 7 ? &blending_fog : NULL;
        const sr_fixed_t size = SR_FIXED_DIV(places[i][3], instance->mesh->positions_extents[1]);
        sr_3d_transform_identity(&instance->model);
        sr_3d_transform_translate(&instance->model, places[i][0], places[i][1], places[i][2]);
        sr_3d_transform_rotate_y(&instance->model, sina, cosa);
        sr_3d_transform_rotate_x(&instance->model, SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.866f));
        sr_3d_transform_scale(&instance->model, size, size, size);
    }
    scene->blended[2].fade = SR_FIXED_1 / 2;
    scene->blended[4].fade = SR_FIXED_DIV(SR_INT32_TO_FIXED(pulse), SR_INT32_TO_FIXED(255));
    scene->blended[11].fade = SR_FIXED_DIV(SR_INT32_TO_FIXED(pulse), SR_INT32_TO_FIXED(400));
    scene->blended[12].fade = SR_FIXED_1 / 2;
}

static void blending_z_buffer_for(sr_backbuffer_t* backbuffer)
{
    if (blending_z_buffer == NULL || blending_z_buffer->width != backbuffer->width || blending_z_buffer->height != backbuffer->height)
    {
        if (blending_z_buffer != NULL) { sr_3d_z_buffer_destroy(blending_z_buffer); }
        blending_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(blending_z_buffer != NULL);
    }
}

void test_3d_blending(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    blending_images(backbuffer);
    blending_z_buffer_for(backbuffer);
    blending_scene_t scene;
    blending_scene(&scene, backbuffer, sina, cosa, frame, ox, oy);
    sr_3d_clear(backbuffer, blending_z_buffer, sr_pack_pixel(90, 140, 200));
    sr_3d_draw_mesh(backbuffer, blending_z_buffer, &scene.camera, &scene.lighting, scene.floor.mesh, NULL, &scene.floor.model);
    sr_3d_draw_mesh(backbuffer, blending_z_buffer, &scene.camera, &scene.lighting, scene.cube.mesh, NULL, &scene.cube.model);
    for (int32_t i = 0; i < BLENDING_MESHES; ++i)
    {
        const sr_3d_mesh_instance_t* instance = &scene.blended[i];
        sr_3d_draw_mesh(backbuffer, blending_z_buffer, &scene.camera, &scene.lighting, instance->mesh, NULL, &instance->model, .fog = instance->fog, .fade = instance->fade);
    }
    sr_3d_draw_sprites(backbuffer, blending_z_buffer, &scene.camera, scene.far, BLENDING_FAR, .fog = &blending_fog);
    sr_3d_draw_sprites(backbuffer, blending_z_buffer, &scene.camera, scene.standing, 8);
    sr_3d_draw_sprites(backbuffer, blending_z_buffer, &scene.camera, scene.floating, 5);
}

void test_3d_blending_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    blending_images(backbuffer);
    blending_z_buffer_for(backbuffer);
    if (blending_list == NULL || band_count != blending_bands)
    {
        sr_3d_triangle_list_destroy(blending_list);
        blending_list = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
        assert(blending_list != NULL);
        blending_bands = band_count;
    }
    sr_3d_triangle_list_clear(blending_list);
    blending_scene_t scene;
    blending_scene(&scene, backbuffer, sina, cosa, frame, ox, oy);
    sr_3d_z_buffer_clear(blending_z_buffer);
    sr_3d_mesh_instance_t meshes[2 + BLENDING_MESHES] = { scene.floor, scene.cube };
    memcpy(&meshes[2], scene.blended, sizeof(scene.blended));
    sr_3d_prepare_meshes(blending_list, backbuffer, blending_z_buffer, &scene.camera, &scene.lighting, meshes, 2 + BLENDING_MESHES, .run = run);
    sr_3d_prepare_sprites(blending_list, backbuffer, blending_z_buffer, &scene.camera, scene.far, BLENDING_FAR, .fog = &blending_fog);
    sr_3d_prepare_sprites(blending_list, backbuffer, blending_z_buffer, &scene.camera, scene.standing, 8);
    sr_3d_prepare_sprites(blending_list, backbuffer, blending_z_buffer, &scene.camera, scene.floating, 5);
}

void test_3d_blending_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    assert(backbuffer != NULL && blending_list != NULL);
    sr_clear(backbuffer, sr_pack_pixel(90, 140, 200));
    sr_3d_draw_triangle_list(blending_list, backbuffer, .run = run);
}
