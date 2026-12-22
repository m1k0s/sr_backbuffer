#include "tests.h"
#include "sr_3d.h"
#include "cube.h"

/*
 * test_3d_materials: every scanline function a material can pick, a cube for each, in a grid:
 * a column per kind (smooth glossy, smooth textured, smooth textured glossy, textured
 * SR_3D_TEXTURE_REPLACE, flat glossy, flat textured, flat textured glossy, depth only) and a
 * row per depth mode (testing and writing, not testing, not writing, neither), top to bottom.
 * A glossy textured cube's highlight is added after the texel, so it shows on the
 * checkerboard's black squares too. A depth-only cube (SR_3D_COLOR_WRITE_OFF) isn't seen: where
 * it writes depth, it hides the small cube drawn after it and leaves the slab drawn before it.
 *
 * A last row culls: cubes with their top open (the cube without its top face's strip),
 * tilted so that the opening faces the eye, drawn with SR_3D_CULL_BACK (only the outside),
 * SR_3D_CULL_FRONT (only the inside) and SR_3D_CULL_NONE (both, the inside lit from its
 * own side), then mirrored (a negative scale along x), which must look the same, mirrored:
 * SR_3D_CULL_NONE smooth, flat textured and smooth textured (glossy, so that the reversed
 * half vector is used too), a closed cube mirrored, and a depth-only open cube drawn on both
 * sides, which shows nothing. That row has no slab or small cube.
 *
 * The row after it has the kinds again, testing and writing, drawn SR_3D_PERSPECTIVE_AFFINE:
 * the checkerboard bends where the cubes' sides turn away from the eye, most where the near
 * plane cuts in, against the rows above, which are perspective-correct.
 *
 * The last two rows have the kinds with the checkerboard keyed (sr_backbuffer_type_keyed, its
 * first texel's colour the key), so that every other square is cut out: perspective-correct,
 * testing and writing, then affine and not testing. A cut-out square writes no depth, so the
 * slab and the small cube show through it, the depth-only cube's too.
 *
 * In each cell the cube turns with the angle between two pieces that depth-test and write as
 * usual: a blue slab across its front half, drawn before it, and a small checkered cube in
 * its lower right corner, drawn after it. The small cube is unlit (SR_3D_TEXTURE_MODULATE,
 * white emissive and vertex colours, drawn with a black light), so sr_3d.h draws its
 * triangles as SR_3D_TEXTURE_REPLACE (see SR_3D_SHADE_SMOOTH). Testing and writing, both cut into the cube where they
 * meet it. A cube that doesn't test is drawn whole over the slab; one that doesn't write
 * leaves the small cube to draw whole over it. The slab is narrower than the turning cube,
 * so that a cube that tests without writing has spans that cross from the slab's depth into
 * the z-buffer's untouched segments, where it isn't tested.
 *
 * The near plane is closer to the cubes' centres than their corners reach, so it cuts a corner
 * off each now and then as it turns (open where back faces aren't drawn): every kind is
 * clipped against it, flat triangles included, and in the last row back faces too.
 *
 * It is laid out to fit the backbuffer, centred and panned by ox, oy, and draws every pixel
 * of the scissor. Its materials and meshes are allocated (through the backbuffer's allocator)
 * on first use, not static, as on the ESP32 static data takes internal RAM.
 */

#define MATERIALS_KINDS         8
#define MATERIALS_DEPTH_MODES   4
#define MATERIALS_CULLING_ROW   MATERIALS_DEPTH_MODES
#define MATERIALS_AFFINE_ROW    (MATERIALS_DEPTH_MODES + 1)
#define MATERIALS_KEYED_ROW     (MATERIALS_DEPTH_MODES + 2)
#define MATERIALS_KEYED_AFFINE_ROW (MATERIALS_DEPTH_MODES + 3)
#define MATERIALS_ROWS          (MATERIALS_DEPTH_MODES + 4)
#define MATERIALS_CELLS         (MATERIALS_KINDS * MATERIALS_ROWS)
// The cube's strips without its top face's (the third of six, four vertices each).
#define MATERIALS_TOP_STRIP     2
#define MATERIALS_OPEN_STRIPS   5
#define MATERIALS_SPACING       SR_INT32_TO_FIXED(3)
#define MATERIALS_EYE_Z         SR_INT32_TO_FIXED(20)
// The turning cube is 1.5 across, so its corners reach 1.3 from its centre.
#define MATERIALS_NEAR          (MATERIALS_EYE_Z - SR_FLOAT_TO_FIXED(1.05f))
#define MATERIALS_FAR           SR_INT32_TO_FIXED(30)

typedef struct
{
    // A cell's cube, then the slab and the small cube.
    sr_3d_material_t materials[MATERIALS_CELLS + 2];
    sr_3d_submesh_t submeshes[MATERIALS_CELLS + 2];
    sr_3d_mesh_t meshes[MATERIALS_CELLS + 2];
    uint16_t open_strips[MATERIALS_OPEN_STRIPS * 4];
    uint16_t open_strip_lengths[MATERIALS_OPEN_STRIPS];
    sr_backbuffer_t keyed;          // The checkerboard's pixels, keyed.
} materials_scene_t;

static materials_scene_t* materials_scene;
static sr_3d_z_buffer_t* materials_z_buffer;

// Each column's kind.
#define MATERIALS_TEXTURED      0x1
#define MATERIALS_REPLACE       0x2
#define MATERIALS_FLAT          0x4
#define MATERIALS_GLOSSY        0x8
#define MATERIALS_DEPTH_ONLY    0x10
static const uint8_t materials_kinds[MATERIALS_KINDS] = {
    MATERIALS_GLOSSY,
    MATERIALS_TEXTURED,
    MATERIALS_TEXTURED | MATERIALS_GLOSSY,
    MATERIALS_TEXTURED | MATERIALS_REPLACE,
    MATERIALS_FLAT | MATERIALS_GLOSSY,
    MATERIALS_FLAT | MATERIALS_TEXTURED,
    MATERIALS_FLAT | MATERIALS_TEXTURED | MATERIALS_GLOSSY,
    MATERIALS_DEPTH_ONLY | MATERIALS_TEXTURED | MATERIALS_GLOSSY,
};

// The culling row's cells.
typedef struct
{
    uint8_t kind;
    uint8_t culling;
    bool mirrored;
    bool open;
} materials_culling_t;

static const materials_culling_t materials_culling[MATERIALS_KINDS] = {
    { MATERIALS_GLOSSY, SR_3D_CULL_BACK, false, true },
    { MATERIALS_GLOSSY, SR_3D_CULL_FRONT, false, true },
    { MATERIALS_GLOSSY, SR_3D_CULL_NONE, false, true },
    { MATERIALS_GLOSSY, SR_3D_CULL_NONE, true, true },
    { MATERIALS_FLAT | MATERIALS_TEXTURED | MATERIALS_GLOSSY, SR_3D_CULL_NONE, false, true },
    { MATERIALS_TEXTURED | MATERIALS_GLOSSY, SR_3D_CULL_NONE, true, true },
    { MATERIALS_GLOSSY, SR_3D_CULL_BACK, true, false },
    { MATERIALS_DEPTH_ONLY | MATERIALS_GLOSSY, SR_3D_CULL_NONE, false, true },
};


static void materials_scene_create(const sr_allocator_t* allocator)
{
    materials_scene_t* scene = (materials_scene_t*)allocator->allocate(allocator->data, sizeof(materials_scene_t));
    assert(scene != NULL);
    const sr_3d_mesh_t* cube = &cube_mesh;
    assert(cube->submeshes_count == 1);
    assert(cube->submeshes[0].triangle_colors == NULL);
    const sr_backbuffer_t* checkerboard = cube->submeshes[0].material->diffuse_map;
    scene->keyed = *checkerboard;
    scene->keyed.type = (sr_backbuffer_type_t)(scene->keyed.type | sr_backbuffer_type_keyed);
    scene->keyed.key = *(const sr_pixel_t*)checkerboard->buffer;
    const sr_3d_submesh_t* whole = &cube->submeshes[0];
    assert(whole->strip_lengths_count == MATERIALS_OPEN_STRIPS + 1);
    for (uint32_t strip = 0, open = 0; strip < whole->strip_lengths_count; ++strip)
    {
        assert(whole->strip_lengths[strip] == 4);
        if (strip == MATERIALS_TOP_STRIP) { continue; }
        for (uint32_t k = 0; k < 4; ++k) { scene->open_strips[open * 4 + k] = whole->strips[strip * 4 + k]; }
        scene->open_strip_lengths[open++] = 4;
    }

    static const sr_3d_material_t lit = {
        .emissive = { SR_FLOAT_TO_FIXED(0.15f), SR_FLOAT_TO_FIXED(0.15f), SR_FLOAT_TO_FIXED(0.15f) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f) },
        .specular = { SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f) },
        .shininess = SR_INT32_TO_FIXED(16),
        .shading = SR_3D_SHADE_SMOOTH,
    };
    static const sr_3d_material_t slab = {
        .emissive = { SR_FLOAT_TO_FIXED(0.08f), SR_FLOAT_TO_FIXED(0.12f), SR_FLOAT_TO_FIXED(0.2f) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.25f), SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.7f) },
        .shading = SR_3D_SHADE_SMOOTH,
    };
    // The small cube's diffuse map is set below: a static initialiser can't take it.
    const sr_3d_material_t unlit = {
        .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .diffuse_map = checkerboard,
        .shading = SR_3D_SHADE_SMOOTH,
    };

    for (uint32_t i = 0; i < MATERIALS_CELLS + 2; ++i)
    {
        sr_3d_material_t* material = &scene->materials[i];
        const uint32_t row = i / MATERIALS_KINDS;
        const bool culling = i < MATERIALS_CELLS && row == MATERIALS_CULLING_ROW;
        const bool keyed = row == MATERIALS_KEYED_ROW || row == MATERIALS_KEYED_AFFINE_ROW;
        if (i < MATERIALS_CELLS)
        {
            const uint32_t kind = culling ? materials_culling[i % MATERIALS_KINDS].kind : materials_kinds[i % MATERIALS_KINDS];
            *material = lit;
            material->compositing = (uint8_t)((row < MATERIALS_DEPTH_MODES ? row : row == MATERIALS_KEYED_AFFINE_ROW ? SR_3D_DEPTH_TEST_OFF : 0) | ((kind & MATERIALS_DEPTH_ONLY) != 0 ? SR_3D_COLOR_WRITE_OFF : 0));
            material->culling = culling ? materials_culling[i % MATERIALS_KINDS].culling : SR_3D_CULL_BACK;
            material->diffuse_map = (kind & MATERIALS_TEXTURED) == 0 ? NULL : keyed ? &scene->keyed : checkerboard;
            material->texture_blend = (kind & MATERIALS_REPLACE) != 0 ? SR_3D_TEXTURE_REPLACE : SR_3D_TEXTURE_MODULATE;
            material->shading = (kind & MATERIALS_FLAT) != 0 ? SR_3D_SHADE_FLAT : SR_3D_SHADE_SMOOTH;
            material->perspective = row == MATERIALS_AFFINE_ROW || row == MATERIALS_KEYED_AFFINE_ROW ? SR_3D_PERSPECTIVE_AFFINE : SR_3D_PERSPECTIVE_CORRECT;
            if ((kind & MATERIALS_GLOSSY) == 0)
            {
                material->specular.r = 0;
                material->specular.g = 0;
                material->specular.b = 0;
                material->shininess = 0;
            }
        }
        else
        {
            *material = i == MATERIALS_CELLS ? slab : unlit;
        }
        scene->submeshes[i] = cube->submeshes[0];
        scene->submeshes[i].material = material;
        if (culling && materials_culling[i % MATERIALS_KINDS].open)
        {
            scene->submeshes[i].strips = scene->open_strips;
            scene->submeshes[i].strips_count = MATERIALS_OPEN_STRIPS * 4;
            scene->submeshes[i].strip_lengths = scene->open_strip_lengths;
            scene->submeshes[i].strip_lengths_count = MATERIALS_OPEN_STRIPS;
        }
        scene->meshes[i] = *cube;
        scene->meshes[i].submeshes = &scene->submeshes[i];
        if (i >= MATERIALS_CELLS)
        {
            // The slab and the small cube are white, in place of the cube's vertex colours.
            scene->meshes[i].vertex_colors = NULL;
            for (uint32_t c = 0; c < 4; ++c) { scene->meshes[i].color[c] = 255; }
        }
    }
    materials_scene = scene;
}

void test_3d_materials(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    if (materials_scene == NULL)
    {
        materials_scene_create(&backbuffer->display->allocator);
    }
    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (materials_z_buffer == NULL || materials_z_buffer->width != backbuffer->width || materials_z_buffer->height != backbuffer->height)
    {
        if (materials_z_buffer != NULL) { sr_3d_z_buffer_destroy(materials_z_buffer); }
        materials_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(materials_z_buffer != NULL);
    }

    // Centred in the backbuffer, panned by ox, oy, with the grid (24 by 24 units, and a unit
    // more each way for the corners that turn towards the eye) as large as fits in the cubes'
    // plane.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2 + ox;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2 + oy;
    const sr_fixed_t across = SR_INT32_TO_FIXED(backbuffer->width) / (MATERIALS_KINDS * 3 + 1);
    const sr_fixed_t down = SR_INT32_TO_FIXED(backbuffer->height) / (MATERIALS_ROWS * 3 + 1);
    const sr_fixed_t focal = SR_FIXED_MUL(across < down ? across : down, MATERIALS_EYE_Z);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, MATERIALS_NEAR, MATERIALS_FAR);
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, MATERIALS_EYE_Z);

    // A white light from above, to the right and in front: turned 26.5 degrees to the right
    // of +z, then 42 up.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FIXED_1;
    lighting.lights[0].color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_FLOAT_TO_FIXED(26.5f), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(42), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);
    // The small cube's: black, so that its white emissive alone lights it.
    sr_3d_lighting_t unlit = lighting;
    unlit.lights[0].color.r = 0;
    unlit.lights[0].color.g = 0;
    unlit.lights[0].color.b = 0;

    // The background, every pixel of the scissor (a banded display keeps none).
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1), sr_pack_pixel(24, 32, 48));
    sr_3d_z_buffer_clear(materials_z_buffer);

    sr_fixed_t tilt_s, tilt_c, open_s, open_c;
    sr_maths_trig(SR_INT32_TO_FIXED(20), &tilt_s, &tilt_c);
    sr_maths_trig(SR_INT32_TO_FIXED(50), &open_s, &open_c);
    const sr_3d_mesh_t* meshes = materials_scene->meshes;
    for (int32_t i = 0; i < MATERIALS_CELLS; ++i)
    {
        const int32_t column = i % MATERIALS_KINDS;
        const int32_t row = i / MATERIALS_KINDS;
        const sr_fixed_t x = (2 * column - (MATERIALS_KINDS - 1)) * MATERIALS_SPACING / 2;
        const sr_fixed_t y = (MATERIALS_ROWS - 1 - 2 * row) * MATERIALS_SPACING / 2;
        const bool culling = row == MATERIALS_CULLING_ROW;
        sr_3d_transform_t model;

        // The slab, across the cube's front half.
        if (!culling)
        {
            const sr_3d_placement_t slab = { { x, y, SR_FLOAT_TO_FIXED(0.25f) }, { 0, 0, 0, SR_3D_QUATERNION_ONE }, { SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(0.06f) } };
            sr_3d_transform_from_placement(&model, &slab);
            sr_3d_draw_mesh(backbuffer, materials_z_buffer, &camera, &lighting, &meshes[MATERIALS_CELLS], NULL, &model);
        }

        // The cube, tilted towards the eye and turning; the culling row's further (50 degrees),
        // so that its open top faces the eye.
        const sr_fixed_t size = SR_FLOAT_TO_FIXED(0.75f);
        sr_3d_transform_identity(&model);
        sr_3d_transform_translate(&model, x, y, 0);
        sr_3d_transform_rotate_x(&model, culling ? open_s : tilt_s, culling ? open_c : tilt_c);
        sr_3d_transform_rotate_y(&model, sina, cosa);
        sr_3d_transform_scale(&model, culling && materials_culling[column].mirrored ? -size : size, size, size);
        sr_3d_draw_mesh(backbuffer, materials_z_buffer, &camera, &lighting, &meshes[i], NULL, &model);
        if (culling) { continue; }

        // The small cube, in its lower right corner, unlit.
        const sr_fixed_t small = SR_FLOAT_TO_FIXED(0.35f);
        sr_3d_placement_t corner = { { x + SR_FLOAT_TO_FIXED(0.55f), y - SR_FLOAT_TO_FIXED(0.55f), SR_FLOAT_TO_FIXED(0.5f) }, { 0, 0, 0, 0 }, { small, small, small } };
        sr_3d_quaternion_rotation(&corner.rotation, SR_INT32_TO_FIXED(45), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&model, &corner);
        sr_3d_draw_mesh(backbuffer, materials_z_buffer, &camera, &unlit, &meshes[MATERIALS_CELLS + 1], NULL, &model);
    }
}
