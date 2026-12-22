#include "tests.h"
#include "sr_3d.h"
#include "cube.h"

/*
 * test_3d_edge_cases: meshes that the other 3D scenes don't draw, turning with the angle:
 *
 * - A cube with its checkerboard repeated three times along each side (SR_3D_TEXTURE_REPEAT_U
 *   and _V, a texture coordinate scale of 3), perspective-correct, on the left.
 * - Turning cubes flattened by their model transforms: onto the world's z = 0 plane (the
 *   linear part's last row zeroed, so two of the normal matrix's rows are zero and every
 *   normal points along z: the cube's outline, lit evenly), in the middle, and onto a line along x
 *   (its last two rows zeroed, so the whole normal matrix is), which
 *   draws nothing.
 * - Two small affine cubes under a light 20 times white, the right one with a white specular,
 *   below the top row's ends: their lit colour is held where modulating a texel by it wouldn't
 *   fit in 32 bits.
 * - A row of twenty small cubes along the top, prepared one at a time into a triangle list
 *   (more segments than its first block holds), then drawn.
 * - A big cube far off to the right, beyond where the projection's multiply fits (it divides
 *   instead), which draws nothing.
 * - A floor 2000 units across, its checkerboard repeated 16 times along each side, 2 units
 *   from the eye, turned 20 degrees and rolling about the view's axis with the angle (a
 *   ceiling half the time). The near plane cuts it beside the eye, where the vertices it makes
 *   project far beyond the guard band, so its triangles are clipped against the guard band's
 *   sides too, each of them leading at some angle.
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

    static sr_3d_z_buffer_t* z_buffer;
    static sr_3d_triangle_list_t* list;
    static sr_3d_material_t repeated_material;
    static sr_3d_submesh_t repeated_submesh;
    static sr_3d_mesh_t repeated_cube;
    static sr_3d_mesh_t floor_slab;
    static sr_3d_material_t bright_materials[2];
    static sr_3d_submesh_t bright_submeshes[2];
    static sr_3d_mesh_t bright_cubes[2];

    const sr_3d_mesh_t* cube = &cube_mesh;
    if (list == NULL)
    {
        list = sr_3d_triangle_list_create(backbuffer->display->allocator, 1);
        assert(list != NULL);
        assert(cube->submeshes_count == 1);
        repeated_material = *cube->submeshes[0].material;
        repeated_material.texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        repeated_material.perspective = SR_3D_PERSPECTIVE_CORRECT;
        repeated_submesh = cube->submeshes[0];
        repeated_submesh.material = &repeated_material;
        repeated_cube = *cube;
        repeated_cube.submeshes = &repeated_submesh;
        repeated_cube.texcoords0_scale = SR_INT32_TO_FIXED(3);
        floor_slab = repeated_cube;
        floor_slab.texcoords0_scale = SR_INT32_TO_FIXED(16);
        for (int32_t i = 0; i < 2; ++i)
        {
            bright_materials[i] = *cube->submeshes[0].material;
            bright_materials[i].perspective = SR_3D_PERSPECTIVE_AFFINE;
            const sr_fixed_t specular = i == 0 ? 0 : SR_FIXED_1;
            bright_materials[i].specular = (sr_3d_color_t){ specular, specular, specular };
            bright_submeshes[i] = cube->submeshes[0];
            bright_submeshes[i].material = &bright_materials[i];
            bright_cubes[i] = *cube;
            bright_cubes[i].submeshes = &bright_submeshes[i];
        }
    }
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(z_buffer != NULL);
    }

    // The backbuffer's height in pixels per unit at a unit's distance: the cubes' plane, 10
    // units away, is 10 units high.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    // Panning moves the eye, by as much as moves the cubes' plane by ox and oy pixels.
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(EDGE_3D_EYE_Z);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, SR_FIXED_DIV(-ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), EDGE_3D_EYE_Z);

    // A white light from above, to the right and in front.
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

    sr_3d_z_buffer_clear(z_buffer);
    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(25), &tilt_s, &tilt_c);
    sr_3d_transform_t model;

    // The repeated checkerboard.
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(-3), 0, 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_transform_scale(&model, SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(1.2f));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &repeated_cube, NULL, &model);

    // Flattened onto the plane, then the line: world z, then y and z, zeroed (sr_3d_transform_scale
    // takes no zero scale, and flattens model space, not the world's).
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_FIXED_1 / 2, 0, 0);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    for (int32_t column = 0; column < 3; ++column) { model.m[2][column] = 0; }
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, cube, NULL, &model);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(3), 0, 0);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    for (int32_t column = 0; column < 3; ++column) { model.m[1][column] = 0; model.m[2][column] = 0; }
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, cube, NULL, &model);

    // The cube far off to the right: 2500 units across, 500 further away than the cubes.
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(2500), 0, SR_INT32_TO_FIXED(-500));
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_transform_scale(&model, SR_INT32_TO_FIXED(100), SR_INT32_TO_FIXED(100), SR_INT32_TO_FIXED(100));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, cube, NULL, &model);

    // The floor: a slab 2 units thick, its top 2 units below the eye (whatever the panning)
    // before the roll, centred under it. At the near plane, half a unit out, it reaches about
    // 1000 units either side, which projects to some 2000 times the focal length (the guard
    // band is 2^16 pixels).
    sr_fixed_t turn_s, turn_c;
    sr_maths_trig(SR_INT32_TO_FIXED(20), &turn_s, &turn_c);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, camera.transform.t[0], camera.transform.t[1], EDGE_3D_EYE_Z);
    sr_3d_transform_rotate_z(&model, sina, cosa);
    sr_3d_transform_rotate_y(&model, turn_s, turn_c);
    sr_3d_transform_translate(&model, 0, SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_scale(&model, SR_INT32_TO_FIXED(1000), SR_FIXED_1, SR_INT32_TO_FIXED(1000));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &floor_slab, NULL, &model);

    // The over-lit cubes, affine, without specular and with: a light 20 times white takes their
    // lit colour past what modulating a texel fits in 32 bits (SR_3D_LIT_MAX and
    // SR_3D_LIT_MAX_SPECULAR), where it is held.
    sr_3d_lighting_t bright = lighting;
    bright.lights[0].color.r = SR_INT32_TO_FIXED(20);
    bright.lights[0].color.g = SR_INT32_TO_FIXED(20);
    bright.lights[0].color.b = SR_INT32_TO_FIXED(20);
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_transform_identity(&model);
        sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(i == 0 ? -5 : 5), SR_FLOAT_TO_FIXED(2.2f), 0);
        sr_3d_transform_rotate_y(&model, sina, cosa);
        sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
        sr_3d_transform_scale(&model, SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2);
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &bright, &bright_cubes[i], NULL, &model);
    }

    // The row, through the triangle list.
    sr_3d_triangle_list_clear(list);
    for (int32_t i = 0; i < EDGE_3D_ROW_CUBES; ++i)
    {
        sr_3d_transform_identity(&model);
        sr_3d_transform_translate(&model, (2 * i - (EDGE_3D_ROW_CUBES - 1)) * SR_FIXED_1 / 4, SR_FLOAT_TO_FIXED(3.2f), 0);
        sr_3d_transform_rotate_y(&model, (i & 1) != 0 ? -sina : sina, cosa);
        sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
        sr_3d_transform_scale(&model, SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 5);
        sr_3d_prepare_mesh(list, backbuffer, z_buffer, &camera, &lighting, cube, NULL, &model);
    }
    sr_3d_draw_triangle_list(list, backbuffer);
}
