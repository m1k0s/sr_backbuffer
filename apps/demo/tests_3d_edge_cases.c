#include "tests.h"
#include "mesh_3d.h"

extern const mesh_t* cube_mesh(void);

/*
 * test_3d_edge_cases: meshes that the other 3D scenes don't draw, turning with the angle:
 *
 * - A cube with its checkerboard repeated three times along each side (MESH_3D_TEXTURE_REPEAT_U
 *   and _V, a texture coordinate scale of 3), perspective-correct, on the left.
 * - Turning cubes flattened by their model transforms: onto the world's z = 0 plane (the
 *   linear part's last row zeroed, so two of the normal matrix's rows are zero and every
 *   normal points along z: the cube's outline, lit evenly), in the middle, and onto a line along x
 *   (its last two rows zeroed, so the whole normal matrix is), which
 *   draws nothing.
 * - A row of twenty small cubes along the top, prepared one at a time into a triangle list
 *   (more segments than its first block holds), then drawn.
 * - A big cube far off to the right, beyond where the projection's multiply fits (it divides
 *   instead), which draws nothing.
 *
 * Laid out from the backbuffer's size; panning moves the eye. Its z-buffer and triangle list
 * are made on first use, through the backbuffer's allocator, and the z-buffer again when the
 * backbuffer's size changes.
 */

#define EDGE_3D_ROW_CUBES 20
#define EDGE_3D_EYE_Z SR_INT32_TO_FIXED(10)

void test_3d_edge_cases(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static z_buffer_t* z_buffer;
    static triangle_list_t* list;
    static material_t repeated_material;
    static submesh_t repeated_submesh;
    static mesh_t repeated_cube;

    const mesh_t* cube = cube_mesh();
    if (list == NULL)
    {
        list = triangle_list_create(backbuffer->allocator, 1);
        assert(list != NULL);
        assert(cube->submeshes_count == 1);
        repeated_material = *cube->submeshes[0].material;
        repeated_material.texture_wrap = MESH_3D_TEXTURE_REPEAT_U | MESH_3D_TEXTURE_REPEAT_V;
        repeated_material.perspective = MESH_3D_PERSPECTIVE_CORRECT;
        repeated_submesh = cube->submeshes[0];
        repeated_submesh.material = &repeated_material;
        repeated_cube = *cube;
        repeated_cube.submeshes = &repeated_submesh;
        repeated_cube.texcoords0_scale = SR_INT32_TO_FIXED(3);
    }
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL) { z_buffer_destroy(z_buffer); }
        z_buffer = z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
        assert(z_buffer != NULL);
    }

    // The backbuffer's height in pixels per unit at a unit's distance: the cubes' plane, 10
    // units away, is 10 units high.
    camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    perspective_projection_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    // Panning moves the eye, by as much as moves the cubes' plane by ox and oy pixels.
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(EDGE_3D_EYE_Z);
    transform_identity(&camera.transform);
    transform_translate(&camera.transform, SR_FIXED_DIV(-ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), EDGE_3D_EYE_Z);

    // A white light from above, to the right and in front.
    light_t light;
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    transform_identity(&light.transform);
    sr_maths_trig(SR_FLOAT_TO_FIXED(26.5f), &s, &c);
    transform_rotate_y(&light.transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(42), &s, &c);
    transform_rotate_x(&light.transform, -s, c);

    z_buffer_clear(z_buffer);
    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(25), &tilt_s, &tilt_c);
    transform_t model;

    // The repeated checkerboard.
    transform_identity(&model);
    transform_translate(&model, SR_INT32_TO_FIXED(-3), 0, 0);
    transform_rotate_x(&model, tilt_s, tilt_c);
    transform_rotate_y(&model, sina, cosa);
    transform_scale(&model, SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(1.2f));
    render_mesh(backbuffer, z_buffer, &camera, &light, &repeated_cube, &model);

    // Flattened onto the plane, then the line: world z, then y and z, zeroed (transform_scale
    // takes no zero scale, and flattens model space, not the world's).
    transform_identity(&model);
    transform_translate(&model, SR_FIXED_1 / 2, 0, 0);
    transform_rotate_y(&model, sina, cosa);
    transform_rotate_x(&model, tilt_s, tilt_c);
    for (int32_t column = 0; column < 3; ++column) { model.m[2][column] = 0; }
    render_mesh(backbuffer, z_buffer, &camera, &light, cube, &model);
    transform_identity(&model);
    transform_translate(&model, SR_INT32_TO_FIXED(3), 0, 0);
    transform_rotate_y(&model, sina, cosa);
    for (int32_t column = 0; column < 3; ++column) { model.m[1][column] = 0; model.m[2][column] = 0; }
    render_mesh(backbuffer, z_buffer, &camera, &light, cube, &model);

    // The cube far off to the right: 2500 units across, 500 further away than the cubes.
    transform_identity(&model);
    transform_translate(&model, SR_INT32_TO_FIXED(2500), 0, SR_INT32_TO_FIXED(-500));
    transform_rotate_y(&model, sina, cosa);
    transform_scale(&model, SR_INT32_TO_FIXED(100), SR_INT32_TO_FIXED(100), SR_INT32_TO_FIXED(100));
    render_mesh(backbuffer, z_buffer, &camera, &light, cube, &model);

    // The row, through the triangle list.
    triangle_list_clear(list);
    for (int32_t i = 0; i < EDGE_3D_ROW_CUBES; ++i)
    {
        transform_identity(&model);
        transform_translate(&model, (2 * i - (EDGE_3D_ROW_CUBES - 1)) * SR_FIXED_1 / 4, SR_FLOAT_TO_FIXED(3.2f), 0);
        transform_rotate_y(&model, (i & 1) != 0 ? -sina : sina, cosa);
        transform_rotate_x(&model, tilt_s, tilt_c);
        transform_scale(&model, SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 5);
        prepare_mesh(list, backbuffer, z_buffer, &camera, &light, cube, &model);
    }
    draw_triangle_list(list, backbuffer, NULL);
}
