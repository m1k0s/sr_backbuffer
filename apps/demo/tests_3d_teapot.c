#include "tests.h"
#include "mesh_3d.h"

extern const mesh_t* utah_teapot_mesh(void);

/*
 * test_3d_teapot: the Utah teapot (utah_teapot.c), lit per vertex with a depth buffer, over a
 * vertical gradient, rocking and turning with time, as a benchmark of one big lit mesh; turned
 * on top of that by a rotation of the caller's, to turn it by hand.
 *
 * It is laid out for a 480x320 viewport, with a 60 degree horizontal field of view. half draws
 * it at half the size in each direction instead, a 240x160 viewport with the projection scaled
 * to match, a quarter of the pixels with the same triangles. Either is centred in the
 * backbuffer and panned by ox, oy (480x320 doesn't fit the T-Display's 240 rows, but the teapot
 * does).
 *
 * The model: the Utah Teapot, the historic teapot developed at the University of Utah, from
 * https://graphics.cs.utah.edu/teapot/ (version 1987 - Frank Crow, triangle mesh resolution 5:
 * 1,560 triangles). Its files are free for any use, including commercial use; Utah asks that the
 * model, and anything substantially derived from it, be identified as a Utah Teapot (or Modified
 * Utah Teapot) and its origin at the University of Utah acknowledged. The files come "as is",
 * without warranty of any kind.
 *
 * It was downloaded with the site's custom settings: handle, spout, lid and body; Blinn scale on;
 * circular, trimmed, chamfer and curvature continuous off; bottom round; interior version none;
 * spout cap none, lid cap off; texture coordinates in the injective layout; symmetric
 * triangulation on; match edge normals and flipped triangulation off. Unity imported the OBJ with
 * a scale factor of 1 (not 0.01, which left positions too coarse in fixed point), its normals
 * imported from the file and its vertices welded, and mesh_3d_unity_exporter/MeshExporter.cs
 * exported it into utah_teapot.c: 821 positions in the model's own units, one submesh of
 * strips, with the exporter's default grey material (replaced below).
 */

#define TEAPOT_WIDTH        480
#define TEAPOT_HEIGHT       320

// utah_teapot.c is in the model's own units: 6.4 long and 3.15 tall, its base at y = 0, its
// spout towards -x.
#define TEAPOT_MODEL_CENTRE SR_FLOAT_TO_FIXED(1.575f)  // half its height

// The camera, 7.8125 units in front of the teapot's centre.
#define TEAPOT_EYE_Z        SR_FLOAT_TO_FIXED(7.8125f)
#define TEAPOT_NEAR         SR_FLOAT_TO_FIXED(0.2f)
#define TEAPOT_FAR          SR_INT32_TO_FIXED(20)

static camera_t teapot_camera;
static z_buffer_t* teapot_z_buffer;
static triangle_list_t* teapot_triangles;
static uint16_t teapot_bands;
static int16_t teapot_viewport[4];         // x, y, w, h
static int16_t teapot_saved_scissor[4];    // the caller's: x0, y0, x1, y1 (inclusive)
static uint16_t teapot_row_scale;          // rows of the 480x320 layout per drawn row

// The mesh with a glaze of its own in place of the exported grey.
static const material_t teapot_glaze = {
    { SR_FLOAT_TO_FIXED(0.1027f), SR_FLOAT_TO_FIXED(0.0149f), SR_FLOAT_TO_FIXED(0.0207f) },
    { SR_FLOAT_TO_FIXED(0.7171f), SR_FLOAT_TO_FIXED(0.0771f), SR_FLOAT_TO_FIXED(0.0771f) },
    { 0, 0, 0 },
    0,
    SR_FIXED_1,
    NULL,
    0,
    0,
    0,
    MESH_3D_SHADE_SMOOTH,
    MESH_3D_CULL_BACK,
    MESH_3D_PERSPECTIVE_AFFINE,
};
static mesh_t teapot_mesh;
static submesh_t teapot_submesh;

static const mesh_t* teapot_glazed_mesh(void)
{
    if (teapot_mesh.submeshes == NULL)
    {
        const mesh_t* mesh = utah_teapot_mesh();
        assert(mesh->submeshes_count == 1);
        teapot_mesh = *mesh;
        teapot_submesh = mesh->submeshes[0];
        teapot_submesh.material = &teapot_glaze;
        teapot_mesh.submeshes = &teapot_submesh;
    }
    return &teapot_mesh;
}

static void teapot_rotate(transform_t* model, void (*rotate)(transform_t*, sr_fixed_t, sr_fixed_t), int32_t degrees)
{
    sr_fixed_t s, c;
    sr_maths_trig(SR_INT32_TO_FIXED(((degrees % 360) + 360) % 360), &s, &c);
    rotate(model, s, c);
}

// The teapot's model transform at ms: turning about y at 25 degrees a second and rocking in
// pitch and roll, in whole degrees, centred on its middle, spout towards +x at rest; then
// turned by turn (a rotation, row-major), if not NULL.
static void teapot_pose(uint32_t ms, const sr_fixed_t* turn, transform_t* model)
{
    // It repeats after an hour. Pitch and roll rock at 1.8 and 1.4 radians a second: in
    // degrees a second, 103.1324 and 80.2141. Each is truncated to whole degrees, as the float
    // version this replaced did (whose poses this matches, but for a degree in about 3% of
    // them, where the sine table's precision tips one over).
    const int64_t t = ms % 3600000u;
    sr_fixed_t s, c;
    sr_maths_trig((sr_fixed_t)(t * SR_FLOAT_TO_FIXED(103.1324f) / 1000 % SR_FIXED_360), &s, &c);
    const int32_t pitch = (-14 * SR_FIXED_1 + 20 * s) / SR_FIXED_1;
    const int32_t yaw = (int32_t)((25000 + t * 25) / 1000 % 360);
    sr_maths_trig((sr_fixed_t)(t * SR_FLOAT_TO_FIXED(80.2141f) / 1000 % SR_FIXED_360), &s, &c);
    const int32_t roll = 10 * s / SR_FIXED_1;

    transform_identity(model);
    if (turn != NULL)
    {
        for (int32_t row = 0; row < 3; ++row)
        {
            for (int32_t column = 0; column < 3; ++column) { model->m[row][column] = turn[row * 3 + column]; }
        }
    }
    teapot_rotate(model, &transform_rotate_z, roll);
    teapot_rotate(model, &transform_rotate_y, -yaw);
    teapot_rotate(model, &transform_rotate_x, -pitch);
    transform_translate(model, 0, -TEAPOT_MODEL_CENTRE, 0);
    teapot_rotate(model, &transform_rotate_y, 180);
}

// Sets the scissor to x0, y0 to x1, y1 inclusive, or to an empty one if that is (a negative
// width or height would select the pixels on the other side).
static void teapot_set_scissor(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    if (x1 < x0 || y1 < y0)
    {
        sr_scissor(backbuffer, x0, y0, 0, 0);
        return;
    }
    sr_scissor(backbuffer, x0, y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1));
}

static void teapot_save_scissor(const sr_backbuffer_t* backbuffer)
{
    teapot_saved_scissor[0] = backbuffer->scissor_x0;
    teapot_saved_scissor[1] = backbuffer->scissor_y0;
    teapot_saved_scissor[2] = backbuffer->scissor_x1;
    teapot_saved_scissor[3] = backbuffer->scissor_y1;
}

static void teapot_restore_scissor(sr_backbuffer_t* backbuffer)
{
    teapot_set_scissor(backbuffer, teapot_saved_scissor[0], teapot_saved_scissor[1], teapot_saved_scissor[2], teapot_saved_scissor[3]);
}

// Narrows the scissor to the viewport, within the caller's (which the caller restores).
static void teapot_scissor(sr_backbuffer_t* backbuffer)
{
    int32_t x0 = teapot_viewport[0];
    int32_t y0 = teapot_viewport[1];
    int32_t x1 = x0 + teapot_viewport[2] - 1;
    int32_t y1 = y0 + teapot_viewport[3] - 1;
    if (x0 < backbuffer->scissor_x0) { x0 = backbuffer->scissor_x0; }
    if (y0 < backbuffer->scissor_y0) { y0 = backbuffer->scissor_y0; }
    if (x1 > backbuffer->scissor_x1) { x1 = backbuffer->scissor_x1; }
    if (y1 > backbuffer->scissor_y1) { y1 = backbuffer->scissor_y1; }
    teapot_set_scissor(backbuffer, x0, y0, x1, y1);
}

void test_3d_teapot_prepare(sr_backbuffer_t* backbuffer, uint32_t ms, const sr_fixed_t* turn, bool half, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    assert(band_count >= 1);

    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (teapot_z_buffer == NULL || teapot_z_buffer->width != backbuffer->width || teapot_z_buffer->height != backbuffer->height)
    {
        if (teapot_z_buffer != NULL) { z_buffer_destroy(teapot_z_buffer); }
        teapot_z_buffer = z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
        assert(teapot_z_buffer != NULL);
    }
    if (teapot_triangles == NULL || band_count != teapot_bands)
    {
        triangle_list_destroy(teapot_triangles);
        teapot_triangles = triangle_list_create(backbuffer->allocator, band_count);
        assert(teapot_triangles != NULL);
        teapot_bands = band_count;
    }
    triangle_list_clear(teapot_triangles);

    // The viewport, centred in the backbuffer and panned by ox, oy.
    const int32_t scale = half ? 2 : 1;
    const int32_t w = TEAPOT_WIDTH / scale;
    const int32_t h = TEAPOT_HEIGHT / scale;
    teapot_viewport[0] = (int16_t)((backbuffer->width - w) / 2 + SR_FIXED_TO_INT32(ox));
    teapot_viewport[1] = (int16_t)((backbuffer->height - h) / 2 + SR_FIXED_TO_INT32(oy));
    teapot_viewport[2] = w;
    teapot_viewport[3] = h;
    teapot_row_scale = (uint16_t)scale;

    // The projection's centre is (half_width, half_height) in the backbuffer, so put it at the
    // viewport's centre, and scale x and y to a focal length of 240 / tan(30 degrees) pixels
    // (60 degrees across 480), halved for half.
    const sr_fixed_t focal_fixed = SR_FLOAT_TO_FIXED(415.69219f) / scale; // 240 * sqrt(3)
    teapot_camera.half_width = SR_INT32_TO_FIXED(teapot_viewport[0]) + SR_INT32_TO_FIXED(w) / 2;
    teapot_camera.half_height = SR_INT32_TO_FIXED(teapot_viewport[1]) + SR_INT32_TO_FIXED(h) / 2;
    perspective_projection_init(&teapot_camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, TEAPOT_NEAR, TEAPOT_FAR);
    teapot_camera.projection.x_scale = SR_FIXED_DIV(focal_fixed, teapot_camera.half_width);
    teapot_camera.projection.y_scale = SR_FIXED_DIV(focal_fixed, teapot_camera.half_height);
    transform_identity(&teapot_camera.transform);
    transform_translate(&teapot_camera.transform, 0, 0, TEAPOT_EYE_Z);

    // A key light from the upper left, in front: turned 35 degrees to the left of +z, then
    // 35 up.
    light_t light;
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_maths_trig(SR_INT32_TO_FIXED(35), &s, &c);
    transform_identity(&light.transform);
    transform_rotate_y(&light.transform, -s, c);
    transform_rotate_x(&light.transform, -s, c);

    z_buffer_clear(teapot_z_buffer);

    mesh_instance_t instance;
    instance.mesh = teapot_glazed_mesh();
    teapot_pose(ms, turn, &instance.model);

    teapot_save_scissor(backbuffer);
    teapot_scissor(backbuffer);
    prepare_meshes(teapot_triangles, backbuffer, teapot_z_buffer, &teapot_camera, &light, &instance, 1, run);
    teapot_restore_scissor(backbuffer);
}

void test_3d_teapot_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    if (teapot_triangles == NULL)
    {
        return;
    }
    teapot_save_scissor(backbuffer);
    teapot_scissor(backbuffer);

    // The background: a vertical gradient over the layout's 320 rows.
    for (int32_t y = backbuffer->scissor_y0; y <= backbuffer->scissor_y1; ++y)
    {
        const int32_t layout_y = (y - teapot_viewport[1]) * teapot_row_scale;
        const int32_t r = 12 + layout_y * 24 / TEAPOT_HEIGHT;
        const int32_t g = 28 + layout_y * 56 / TEAPOT_HEIGHT;
        const int32_t b = 54 + layout_y * 72 / TEAPOT_HEIGHT;
        const sr_pixel_t color = sr_pack_pixel_fixed(SR_INT32_TO_FIXED(r), SR_INT32_TO_FIXED(g), SR_INT32_TO_FIXED(b));
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, y, (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), 1, color);
    }

    draw_triangle_list(teapot_triangles, backbuffer, run);
    teapot_restore_scissor(backbuffer);
}

void test_3d_teapot(sr_backbuffer_t* backbuffer, uint32_t ms, const sr_fixed_t* turn, bool half, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_teapot_prepare(backbuffer, ms, turn, half, ox, oy, 1, NULL);
    test_3d_teapot_draw(backbuffer, NULL);
}
