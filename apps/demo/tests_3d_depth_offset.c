#include "tests.h"
#include "sr_3d.h"
#include "cube.h"

/*
 * test_3d_depth_offset: decals on walls, as sr_3d_material_t's depth offset draws them. Each
 * wall is the cube, grey; its decal is the cube again, orange, squashed to a slab half its
 * width and height and a fiftieth of its depth, whose front face lies in the wall's front face
 * and the rest just inside the wall. The decal is drawn after the wall. Both take their material from the draw call
 * (sr_3d_draw_mesh_args_t::material).
 *
 * A column per offset, left to right: none, so that wherever the decal's triangles round their
 * depths below the wall's the wall shows through in specks; units -1; factor -1; both -1; and
 * both +1, which pushes the decal behind the wall and hides it. The cubes are tilted towards
 * the eye and turn with the angle, so their faces slant every way.
 *
 * The second row is four times as far from the eye as the first and four times as large, so it
 * looks the same while the z-buffer tells depths apart 16 times more coarsely there: a unit of
 * offset still covers it, as a unit is a z-buffer step wherever it is.
 *
 * It is laid out to fit the backbuffer, centred and panned by ox, oy, and draws every pixel of
 * the scissor. Its meshes and materials are allocated (through the backbuffer's allocator) on
 * first use, as the draw calls keep pointers to them until they are drawn.
 */

#define DEPTH_OFFSET_COLUMNS    5
#define DEPTH_OFFSET_ROWS       2
#define DEPTH_OFFSET_SPACING    SR_INT32_TO_FIXED(3)
#define DEPTH_OFFSET_EYE_Z      SR_INT32_TO_FIXED(20)
// The far row: this many times as far from the eye, and as large.
#define DEPTH_OFFSET_FAR_SCALE  4
#define DEPTH_OFFSET_NEAR       SR_INT32_TO_FIXED(15)
#define DEPTH_OFFSET_FAR        SR_INT32_TO_FIXED(100)
// The decal's scale along z: half its depth, as the cube is 2 deep.
#define DEPTH_OFFSET_DECAL_DEPTH SR_FLOAT_TO_FIXED(0.02f)

// Each column's factor and units.
static const sr_fixed_t depth_offsets[DEPTH_OFFSET_COLUMNS][2] = {
    { 0, 0 },
    { 0, -SR_FIXED_1 },
    { -SR_FIXED_1, 0 },
    { -SR_FIXED_1, -SR_FIXED_1 },
    { SR_FIXED_1, SR_FIXED_1 },
};

// What the draw calls point to, which must stay valid until they are drawn: the cube in one
// colour, which its materials give, then the wall's material and a decal's for each column.
typedef struct
{
    sr_3d_mesh_t cube;
    sr_3d_material_t wall;
    sr_3d_material_t decals[DEPTH_OFFSET_COLUMNS];
} depth_offset_scene_t;

static depth_offset_scene_t* depth_offset_scene;
static sr_3d_z_buffer_t* depth_offset_z_buffer;

static void depth_offset_scene_create(const sr_allocator_t* allocator)
{
    depth_offset_scene_t* scene = (depth_offset_scene_t*)allocator->allocate(allocator->data, sizeof(depth_offset_scene_t));
    assert(scene != NULL);
    scene->cube = cube_mesh;
    scene->cube.vertex_colors = NULL;
    for (uint32_t c = 0; c < 4; ++c) { scene->cube.color[c] = 255; }
    static const sr_3d_material_t wall = {
        .emissive = { SR_FLOAT_TO_FIXED(0.15f), SR_FLOAT_TO_FIXED(0.15f), SR_FLOAT_TO_FIXED(0.15f) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f) },
    };
    static const sr_3d_material_t decal = {
        .emissive = { SR_FLOAT_TO_FIXED(0.25f), SR_FLOAT_TO_FIXED(0.1f), 0 },
        .diffuse = { SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.1f) },
    };
    scene->wall = wall;
    for (uint32_t column = 0; column < DEPTH_OFFSET_COLUMNS; ++column)
    {
        scene->decals[column] = decal;
        scene->decals[column].depth_offset_factor = depth_offsets[column][0];
        scene->decals[column].depth_offset_units = depth_offsets[column][1];
    }
    depth_offset_scene = scene;
}

void test_3d_depth_offset(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    if (depth_offset_scene == NULL)
    {
        depth_offset_scene_create(&backbuffer->display->allocator);
    }
    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (depth_offset_z_buffer == NULL || depth_offset_z_buffer->width != backbuffer->width || depth_offset_z_buffer->height != backbuffer->height)
    {
        if (depth_offset_z_buffer != NULL) { sr_3d_z_buffer_destroy(depth_offset_z_buffer); }
        depth_offset_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(depth_offset_z_buffer != NULL);
    }

    // Centred in the backbuffer, panned by ox, oy, with the near row's grid (15 by 6 units, and
    // a unit more each way for the corners that turn towards the eye) as large as fits in its
    // plane.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2 + ox;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2 + oy;
    const sr_fixed_t across = SR_INT32_TO_FIXED(backbuffer->width) / (DEPTH_OFFSET_COLUMNS * 3 + 1);
    const sr_fixed_t down = SR_INT32_TO_FIXED(backbuffer->height) / (DEPTH_OFFSET_ROWS * 3 + 1);
    const sr_fixed_t focal = SR_FIXED_MUL(across < down ? across : down, DEPTH_OFFSET_EYE_Z);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, DEPTH_OFFSET_NEAR, DEPTH_OFFSET_FAR);
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, DEPTH_OFFSET_EYE_Z);

    // A white light from above, to the right and in front.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FIXED_1;
    lighting.lights[0].color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(40), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);

    // The background, every pixel of the scissor (a banded display keeps none).
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1), sr_pack_pixel(24, 32, 48));
    sr_3d_z_buffer_clear(depth_offset_z_buffer);

    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(30), &tilt_s, &tilt_c);
    for (int32_t row = 0; row < DEPTH_OFFSET_ROWS; ++row)
    {
        // The far row is DEPTH_OFFSET_FAR_SCALE times as far from the eye and as large.
        const int32_t scale = row == 0 ? 1 : DEPTH_OFFSET_FAR_SCALE;
        const sr_fixed_t z = DEPTH_OFFSET_EYE_Z - scale * DEPTH_OFFSET_EYE_Z;
        for (int32_t column = 0; column < DEPTH_OFFSET_COLUMNS; ++column)
        {
            const sr_fixed_t x = scale * (2 * column - (DEPTH_OFFSET_COLUMNS - 1)) * DEPTH_OFFSET_SPACING / 2;
            const sr_fixed_t y = scale * (DEPTH_OFFSET_ROWS - 1 - 2 * row) * DEPTH_OFFSET_SPACING / 2;
            const sr_fixed_t size = scale * SR_FIXED_1;
            sr_3d_transform_t model;
            sr_3d_transform_identity(&model);
            sr_3d_transform_translate(&model, x, y, z);
            sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
            sr_3d_transform_rotate_y(&model, sina, cosa);
            sr_3d_transform_scale(&model, size, size, size);
            sr_3d_draw_mesh(backbuffer, depth_offset_z_buffer, &camera, &lighting, &depth_offset_scene->cube, NULL, &model, .material = &depth_offset_scene->wall);
            // The decal: a thin slab whose front face lies in the wall's (the cube's is at z = 1).
            sr_3d_transform_translate(&model, 0, 0, SR_FIXED_1 - DEPTH_OFFSET_DECAL_DEPTH);
            sr_3d_transform_scale(&model, SR_FIXED_1 / 2, SR_FIXED_1 / 2, DEPTH_OFFSET_DECAL_DEPTH);
            sr_3d_draw_mesh(backbuffer, depth_offset_z_buffer, &camera, &lighting, &depth_offset_scene->cube, NULL, &model, .material = &depth_offset_scene->decals[column]);
        }
    }
}
