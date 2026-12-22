#include "tests.h"
#include "sr_3d.h"
#include "cube.h"
#include <string.h>

/*
 * test_3d_orthographic: an isometric view through an orthographic camera (sr_3d_orthographic_init),
 * turning about the scene's vertical axis with the angle, looking down at 35.26 degrees.
 *
 * - A floor: a flattened cube, its checkerboard repeated, drawn with the cube's material, which
 *   corrects perspective: under an orthographic projection it is drawn affine, so the squares
 *   stay square and straight.
 * - A grid of 3 by 3 cubes on it: textured (the cube's own material), smooth glossy and flat, in
 *   turn, the untextured ones in fog, which thickens with the distance along the view. Their
 *   size on the screen is the same near and far.
 * - A pillar at one corner of the grid, tall enough to stand in front of what is behind it as it
 *   turns.
 * - A decal on the middle cube's top face, a thin orange slab whose top lies in that face,
 *   pulled forward by a depth offset of -1 factor and -1 unit.
 * - Trees, keyed pixmap sprites a world size each, standing at the floor's edges: as large far
 *   as near.
 *
 * The near and far planes enclose the whole scene at every angle, its size on the screen being
 * the same at any distance, so that nothing is cut and every depth is its own.
 *
 * It is laid out to fit the backbuffer, centred and panned by ox, oy, and draws every pixel of
 * the scissor. Its meshes, materials and image are allocated (through the backbuffer's display's
 * allocator) on first use, as the draw calls keep pointers to them until they are drawn.
 */

#define ORTHOGRAPHIC_GRID           3
#define ORTHOGRAPHIC_SPACING        SR_INT32_TO_FIXED(3)
#define ORTHOGRAPHIC_CUBE_SIZE      SR_FLOAT_TO_FIXED(0.6f)
#define ORTHOGRAPHIC_PILLAR_HEIGHT  SR_FLOAT_TO_FIXED(2.6f)
#define ORTHOGRAPHIC_FLOOR_SIZE     SR_FLOAT_TO_FIXED(4.8f)
#define ORTHOGRAPHIC_TREES          4
// The box the camera sees: this wide, as tall as the backbuffer's aspect makes it.
#define ORTHOGRAPHIC_VIEW_WIDTH     SR_INT32_TO_FIXED(18)
#define ORTHOGRAPHIC_EYE_DISTANCE   SR_INT32_TO_FIXED(20)
#define ORTHOGRAPHIC_NEAR           SR_INT32_TO_FIXED(8)
#define ORTHOGRAPHIC_FAR            SR_INT32_TO_FIXED(32)
// The decal's thickness, and its half width.
#define ORTHOGRAPHIC_DECAL_DEPTH    SR_FLOAT_TO_FIXED(0.01f)
#define ORTHOGRAPHIC_DECAL_SIZE     SR_FLOAT_TO_FIXED(0.3f)

// What the draw calls point to, which must stay valid until they are drawn.
typedef struct
{
    sr_3d_material_t floor_material;
    sr_3d_submesh_t floor_submesh;
    sr_3d_mesh_t floor;
    sr_3d_mesh_t plain;             // The cube in one colour, which its materials give.
    sr_3d_material_t glossy;
    sr_3d_material_t flat;
    sr_3d_material_t decal;
    sr_3d_fog_t fog;
    sr_backbuffer_t* tree_image;
    sr_sprite_sheet_t tree_sheet;
    sr_3d_sprite_t tree;
    sr_3d_sprite_instance_t trees[ORTHOGRAPHIC_TREES];
} orthographic_scene_t;

static orthographic_scene_t* orthographic_scene;
static sr_3d_z_buffer_t* orthographic_z_buffer;

// The meshes the last frame drew, its camera and the direction towards its light, for
// test_3d_orthographic_picking.
#define ORTHOGRAPHIC_MESHES 11
static struct
{
    const sr_3d_mesh_t* mesh;
    sr_3d_transform_t model;
} orthographic_drawn[ORTHOGRAPHIC_MESHES];
static uint32_t orthographic_drawn_count;
static sr_3d_camera_t orthographic_camera;
static sr_fixed_t orthographic_towards_light[3];

static void orthographic_drawn_add(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* model)
{
    assert(orthographic_drawn_count < ORTHOGRAPHIC_MESHES);
    orthographic_drawn[orthographic_drawn_count].mesh = mesh;
    orthographic_drawn[orthographic_drawn_count].model = *model;
    ++orthographic_drawn_count;
}

static void orthographic_scene_create(sr_backbuffer_t* backbuffer)
{
    const sr_allocator_t* allocator = &backbuffer->display->allocator;
    orthographic_scene_t* scene = (orthographic_scene_t*)allocator->allocate(allocator->data, sizeof(orthographic_scene_t));
    assert(scene != NULL);
    memset(scene, 0, sizeof(*scene));
    const sr_3d_mesh_t* cube = &cube_mesh;

    scene->floor_material = *cube->submeshes[0].material;
    assert(scene->floor_material.perspective == SR_3D_PERSPECTIVE_CORRECT);
    scene->floor_material.texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
    scene->floor_submesh = cube->submeshes[0];
    scene->floor_submesh.material = &scene->floor_material;
    scene->floor = *cube;
    scene->floor.submeshes = &scene->floor_submesh;
    scene->floor.texcoords0_scale = SR_INT32_TO_FIXED(6);

    scene->plain = *cube;
    scene->plain.vertex_colors = NULL;
    for (uint32_t c = 0; c < 4; ++c) { scene->plain.color[c] = 255; }
    static const sr_3d_material_t glossy = {
        .emissive = { SR_FLOAT_TO_FIXED(0.1f), SR_FLOAT_TO_FIXED(0.15f), SR_FLOAT_TO_FIXED(0.25f) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.9f) },
        .specular = { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f) },
        .shininess = SR_INT32_TO_FIXED(16),
        .shading = SR_3D_SHADE_SMOOTH,
    };
    static const sr_3d_material_t flat = {
        .emissive = { SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.12f), SR_FLOAT_TO_FIXED(0.1f) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.45f), SR_FLOAT_TO_FIXED(0.35f) },
        .shading = SR_3D_SHADE_FLAT,
    };
    static const sr_3d_material_t decal = {
        .emissive = { SR_FLOAT_TO_FIXED(0.25f), SR_FLOAT_TO_FIXED(0.1f), 0 },
        .diffuse = { SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.1f) },
        .depth_offset_factor = -SR_FIXED_1,
        .depth_offset_units = -SR_FIXED_1,
    };
    scene->glossy = glossy;
    scene->flat = flat;
    scene->decal = decal;
    scene->fog = (sr_3d_fog_t){ .color = { 24, 32, 48 }, .near_distance = SR_INT32_TO_FIXED(19), .far_distance = SR_INT32_TO_FIXED(25) };

    // A tree, 24 by 40: a trunk under a canopy of three circles.
    sr_backbuffer_t* tree = sr_pixmap_create(24, 40, NULL, backbuffer->display->allocator, backbuffer->display->allocator);
    assert(tree != NULL);
    tree->type = (sr_backbuffer_type_t)(tree->type | sr_backbuffer_type_keyed);
    sr_clear(tree, tree->key);
    sr_fill_rect(tree, SR_CLIP_CHECKED_NONE, 10, 26, 4, 14, sr_pack_pixel(110, 70, 30));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 2, 10, 20, 20, sr_pack_pixel(30, 120, 40));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 5, 1, 14, 14, sr_pack_pixel(50, 160, 60));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 12, 12, 9, 9, sr_pack_pixel(90, 190, 80));
    scene->tree_image = tree;
    scene->tree_sheet = (sr_sprite_sheet_t){ .image = tree };
    scene->tree = (sr_3d_sprite_t){ .sheet = &scene->tree_sheet, .size = { SR_FLOAT_TO_FIXED(1.2f), SR_INT32_TO_FIXED(2) }, .anchor = SR_3D_SPRITE_BOTTOM };
    static const sr_fixed_t tree_positions[ORTHOGRAPHIC_TREES][2] = {
        { SR_FLOAT_TO_FIXED(-4.3f), SR_FLOAT_TO_FIXED(1.5f) },
        { SR_FLOAT_TO_FIXED(4.3f), SR_FLOAT_TO_FIXED(-1.5f) },
        { SR_FLOAT_TO_FIXED(1.5f), SR_FLOAT_TO_FIXED(4.3f) },
        { SR_FLOAT_TO_FIXED(-1.5f), SR_FLOAT_TO_FIXED(-4.3f) },
    };
    for (uint32_t i = 0; i < ORTHOGRAPHIC_TREES; ++i)
    {
        sr_3d_sprite_instance_t* instance = &scene->trees[i];
        instance->sprite = &scene->tree;
        instance->position[0] = tree_positions[i][0];
        instance->position[1] = 0;
        instance->position[2] = tree_positions[i][1];
        instance->flags = (uint8_t)((i & 1) != 0 ? SR_SPRITE_FLIP_X : 0);
    }
    orthographic_scene = scene;
}

void test_3d_orthographic(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    if (orthographic_scene == NULL) { orthographic_scene_create(backbuffer); }
    const orthographic_scene_t* scene = orthographic_scene;
    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (orthographic_z_buffer == NULL || orthographic_z_buffer->width != backbuffer->width || orthographic_z_buffer->height != backbuffer->height)
    {
        if (orthographic_z_buffer != NULL) { sr_3d_z_buffer_destroy(orthographic_z_buffer); }
        orthographic_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(orthographic_z_buffer != NULL);
    }

    // Turning about the vertical axis with the angle, looking down at the isometric angle,
    // atan(1 / sqrt(2)), from ORTHOGRAPHIC_EYE_DISTANCE away; the box as tall as the backbuffer's
    // aspect makes it. Panning moves the camera across the view by ox, oy pixels' worth.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    // A z-buffer is at most 16383 pixels across, and so is the backbuffer: this fits 32 bits.
    const sr_fixed_t view_height = ORTHOGRAPHIC_VIEW_WIDTH * backbuffer->height / backbuffer->width;
    sr_3d_orthographic_init(&camera.projection, ORTHOGRAPHIC_VIEW_WIDTH, view_height, ORTHOGRAPHIC_NEAR, ORTHOGRAPHIC_FAR);
    const sr_fixed_t pixels_per_unit = SR_FIXED_DIV(SR_INT32_TO_FIXED(backbuffer->width), ORTHOGRAPHIC_VIEW_WIDTH);
    sr_fixed_t s, c;
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_rotate_y(&camera.transform, sina, cosa);
    sr_maths_trig(SR_FLOAT_TO_FIXED(35.26f), &s, &c);
    sr_3d_transform_rotate_x(&camera.transform, -s, c);
    sr_3d_transform_translate(&camera.transform, -SR_FIXED_DIV(ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), ORTHOGRAPHIC_EYE_DISTANCE);

    // A white light from above, to the right and in front.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FIXED_1;
    lighting.lights[0].color.b = SR_FIXED_1;
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(50), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);
    orthographic_camera = camera;
    for (int32_t i = 0; i < 3; ++i) { orthographic_towards_light[i] = lighting.lights[0].transform.m[i][2]; }
    orthographic_drawn_count = 0;

    // The background, every pixel of the scissor (a banded display keeps none), in the fog's colour.
    const sr_3d_fog_t* fog = &scene->fog;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1),
        sr_pack_pixel(fog->color[0], fog->color[1], fog->color[2]));
    sr_3d_z_buffer_clear(orthographic_z_buffer);

    // The floor: its top at y = 0.
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, -SR_FIXED_1 / 10, 0);
    sr_3d_transform_scale(&model, ORTHOGRAPHIC_FLOOR_SIZE, SR_FIXED_1 / 10, ORTHOGRAPHIC_FLOOR_SIZE);
    sr_3d_draw_mesh(backbuffer, orthographic_z_buffer, &camera, &lighting, &scene->floor, NULL, &model);
    orthographic_drawn_add(&scene->floor, &model);

    for (int32_t row = 0; row < ORTHOGRAPHIC_GRID; ++row)
    {
        for (int32_t column = 0; column < ORTHOGRAPHIC_GRID; ++column)
        {
            const int32_t cell = row * ORTHOGRAPHIC_GRID + column;
            const sr_fixed_t x = (column - (ORTHOGRAPHIC_GRID - 1) / 2) * ORTHOGRAPHIC_SPACING;
            const sr_fixed_t z = (row - (ORTHOGRAPHIC_GRID - 1) / 2) * ORTHOGRAPHIC_SPACING;
            // The last cell is the pillar.
            const sr_fixed_t height = cell == ORTHOGRAPHIC_GRID * ORTHOGRAPHIC_GRID - 1 ? ORTHOGRAPHIC_PILLAR_HEIGHT : ORTHOGRAPHIC_CUBE_SIZE;
            sr_3d_transform_identity(&model);
            sr_3d_transform_translate(&model, x, height, z);
            sr_3d_transform_scale(&model, ORTHOGRAPHIC_CUBE_SIZE, height, ORTHOGRAPHIC_CUBE_SIZE);
            switch (cell % 3)
            {
            case 0: sr_3d_draw_mesh(backbuffer, orthographic_z_buffer, &camera, &lighting, &cube_mesh, NULL, &model, .fog = fog); break;
            case 1: sr_3d_draw_mesh(backbuffer, orthographic_z_buffer, &camera, &lighting, &scene->plain, NULL, &model, .material = &scene->glossy, .fog = fog); break;
            default: sr_3d_draw_mesh(backbuffer, orthographic_z_buffer, &camera, &lighting, &scene->plain, NULL, &model, .material = &scene->flat, .fog = fog); break;
            }
            orthographic_drawn_add(cell % 3 == 0 ? &cube_mesh : &scene->plain, &model);
        }
    }

    // The decal on the middle cube's top face (at y = 2 * ORTHOGRAPHIC_CUBE_SIZE): a slab whose
    // top lies in it.
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, 2 * ORTHOGRAPHIC_CUBE_SIZE - ORTHOGRAPHIC_DECAL_DEPTH, 0);
    sr_3d_transform_scale(&model, ORTHOGRAPHIC_DECAL_SIZE, ORTHOGRAPHIC_DECAL_DEPTH, ORTHOGRAPHIC_DECAL_SIZE);
    sr_3d_draw_mesh(backbuffer, orthographic_z_buffer, &camera, &lighting, &scene->plain, NULL, &model, .material = &scene->decal, .fog = fog);
    orthographic_drawn_add(&scene->plain, &model);

    sr_3d_draw_sprites(backbuffer, orthographic_z_buffer, &camera, scene->trees, ORTHOGRAPHIC_TREES);
}

void test_3d_orthographic_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_orthographic(backbuffer, sina, cosa, ox, oy);
    // The decal's top lies in the middle cube's top face: where both are met at the same depth,
    // the one picked first, the cube, keeps the hit, and the decal only where rounding puts it
    // nearer. Depth offsets are drawing's alone.
    for (int32_t y = 4; y < backbuffer->height; y += 8)
    {
        for (int32_t x = 4; x < backbuffer->width; x += 8)
        {
            sr_3d_ray_t ray;
            sr_3d_camera_ray(&ray, &orthographic_camera, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y));
            sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
            int32_t picked = -1;
            for (uint32_t i = 0; i < orthographic_drawn_count; ++i)
            {
                if (sr_3d_pick_mesh(&ray, orthographic_drawn[i].mesh, NULL, &orthographic_drawn[i].model, &hit)) { picked = (int32_t)i; }
            }
            test_3d_pick_dot(backbuffer, x, y, 3, picked, &hit, orthographic_towards_light);
        }
    }
}
