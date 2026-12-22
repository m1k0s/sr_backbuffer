#include "tests.h"
#include "sr_3d.h"
#include "utah_teapot.h"

/*
 * test_3d_shading: the shading a material can have, side by side, as three Utah Teapots
 * (utah_teapot.c, from the University of Utah: see tests_3d_teapot.c) in the same red glaze
 * under a warm light: matte (smooth, no specular), glossy (smooth, with a specular
 * highlight) and flat (glossy, lit once per triangle). They turn together with the angle.
 *
 * Side by side, the middle one is scaled a little more along y than across, so that its
 * normals are transformed into view space and lit there; the others are scaled uniformly, so
 * the light goes into model space instead (see sr_3d_draw_mesh()). Both paths light the specular
 * term. A teapot prepared alone (one bit of TEST_3D_SHADING_ALL) is centred and scaled
 * uniformly, whichever it is, so that the three can be timed on the same geometry.
 *
 * It is laid out across the backbuffer's width, with a 60 degree horizontal field of view,
 * and panned by ox, oy. It comes in two halves, as test_3d_scene does: the prepare writes no
 * pixels, so it can run while the last frame is being sent.
 */

#define SHADING_EYE_Z       SR_INT32_TO_FIXED(8)
#define SHADING_NEAR        SR_FLOAT_TO_FIXED(0.2f)
#define SHADING_FAR         SR_INT32_TO_FIXED(20)
#define SHADING_SPACING     SR_FLOAT_TO_FIXED(2.9f)
#define SHADING_SCALE       SR_FLOAT_TO_FIXED(0.42f)
// utah_teapot.c is 3.15 tall, its base at y = 0.
#define SHADING_CENTRE      SR_FLOAT_TO_FIXED(1.575f)

#define SHADING_AMBIENT     { SR_FLOAT_TO_FIXED(0.1027f), SR_FLOAT_TO_FIXED(0.0149f), SR_FLOAT_TO_FIXED(0.0207f) }
#define SHADING_DIFFUSE     { SR_FLOAT_TO_FIXED(0.7171f), SR_FLOAT_TO_FIXED(0.0771f), SR_FLOAT_TO_FIXED(0.0771f) }
#define SHADING_SPECULAR    { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.8f) }

static const sr_3d_material_t shading_materials[3] = {
    {
        .emissive = SHADING_AMBIENT,
        .diffuse = SHADING_DIFFUSE,
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
    },
    {
        .emissive = SHADING_AMBIENT,
        .diffuse = SHADING_DIFFUSE,
        .specular = SHADING_SPECULAR,
        .shininess = SR_INT32_TO_FIXED(16),
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
    },
    {
        .emissive = SHADING_AMBIENT,
        .diffuse = SHADING_DIFFUSE,
        .specular = SHADING_SPECULAR,
        .shininess = SR_INT32_TO_FIXED(16),
        .shading = SR_3D_SHADE_FLAT,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
    },
};
static sr_3d_submesh_t shading_submeshes[3];
static sr_3d_mesh_t shading_meshes[3];

static sr_3d_camera_t shading_camera;
static sr_3d_z_buffer_t* shading_z_buffer;
static sr_3d_triangle_list_t* shading_triangles;
static uint16_t shading_bands;

void test_3d_shading_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint32_t teapots, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    assert(band_count >= 1);
    assert(teapots != 0 && (teapots & ~(uint32_t)TEST_3D_SHADING_ALL) == 0);

    // A warm key light from the upper left, in front: turned 35 degrees to the left of +z,
    // then 35 up.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FLOAT_TO_FIXED(0.95f);
    lighting.lights[0].color.b = SR_FLOAT_TO_FIXED(0.85f);
    sr_fixed_t light_s, light_c;
    sr_maths_trig(SR_INT32_TO_FIXED(35), &light_s, &light_c);
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, -light_s, light_c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -light_s, light_c);

    // The teapot with each material in place of the exported one.
    if (shading_meshes[0].submeshes == NULL)
    {
        const sr_3d_mesh_t* mesh = &utah_teapot_mesh;
        assert(mesh->submeshes_count == 1);
        for (int32_t i = 0; i < 3; ++i)
        {
            shading_meshes[i] = *mesh;
            shading_submeshes[i] = mesh->submeshes[0];
            shading_submeshes[i].material = &shading_materials[i];
            shading_meshes[i].submeshes = &shading_submeshes[i];
        }
    }

    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (shading_z_buffer == NULL || shading_z_buffer->width != backbuffer->width || shading_z_buffer->height != backbuffer->height)
    {
        if (shading_z_buffer != NULL) { sr_3d_z_buffer_destroy(shading_z_buffer); }
        shading_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(shading_z_buffer != NULL);
    }
    // A new list for a new number of bands; a list that wasn't drawn starts again.
    if (shading_triangles == NULL || band_count != shading_bands)
    {
        sr_3d_triangle_list_destroy(shading_triangles);
        shading_triangles = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
        assert(shading_triangles != NULL);
        shading_bands = band_count;
    }
    sr_3d_triangle_list_clear(shading_triangles);

    // Centred in the backbuffer, panned by ox, oy, with a focal length of half the width /
    // tan(30 degrees) pixels.
    sr_3d_camera_t* camera = &shading_camera;
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2 + ox;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2 + oy;
    const sr_fixed_t focal = SR_FIXED_MUL(SR_INT32_TO_FIXED(backbuffer->width) / 2, SR_FLOAT_TO_FIXED(1.7320508f));
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SHADING_NEAR, SHADING_FAR);
    camera->projection.x_scale = SR_FIXED_DIV(focal, camera->half_width);
    camera->projection.y_scale = SR_FIXED_DIV(focal, camera->half_height);
    sr_3d_transform_identity(&camera->transform);
    sr_3d_transform_translate(&camera->transform, 0, 0, SHADING_EYE_Z);

    sr_3d_z_buffer_clear(shading_z_buffer);
    // One alone is centred and scaled uniformly (see above).
    const bool alone = (teapots & (teapots - 1)) == 0;
    sr_3d_mesh_instance_t instances[3];
    uint32_t count = 0;
    for (int32_t i = 0; i < 3; ++i)
    {
        if ((teapots & (1u << i)) == 0) { continue; }
        sr_fixed_t s, c;
        sr_3d_transform_t* model = &instances[count].model;
        instances[count].mesh = &shading_meshes[i];
        instances[count].material = NULL;
        instances[count].fog = NULL;
        instances[count].fade = 0;
        instances[count].submeshes = 0;
        instances[count].lighting = NULL;
        ++count;
        sr_3d_transform_identity(model);
        sr_3d_transform_translate(model, alone ? 0 : (i - 1) * SHADING_SPACING, 0, 0);
        sr_maths_trig(SR_INT32_TO_FIXED(20), &s, &c);
        sr_3d_transform_rotate_x(model, s, c);
        sr_3d_transform_rotate_y(model, sina, cosa);
        sr_3d_transform_scale(model, SHADING_SCALE, i == 1 && !alone ? SR_FIXED_MUL(SHADING_SCALE, SR_FLOAT_TO_FIXED(1.1f)) : SHADING_SCALE, SHADING_SCALE);
        sr_3d_transform_translate(model, 0, -SHADING_CENTRE, 0);
    }
    // Prepared and drawn as a list, which a banded display draws a band at a time (where
    // sr_3d_draw_mesh would render each mesh again in every band).
    sr_3d_prepare_meshes(shading_triangles, backbuffer, shading_z_buffer, camera, &lighting, instances, count, .run = run);
}

void test_3d_shading_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    if (shading_triangles == NULL)
    {
        return;
    }

    // The background, every pixel of the scissor (a banded display keeps none).
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1), sr_pack_pixel(24, 32, 48));
    sr_3d_draw_triangle_list(shading_triangles, backbuffer, .run = run);
}

void test_3d_shading(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_shading_prepare(backbuffer, sina, cosa, ox, oy, TEST_3D_SHADING_ALL, 1, &sr_run_serial);
    test_3d_shading_draw(backbuffer, &sr_run_serial);
}
