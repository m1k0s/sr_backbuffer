#include "sr_3d.h"
#include "meshes/buckyball.h"
#include "cube.h"
#include "meshes/test_character.h"

// Kenney's character is 0.67 tall: this makes it 1.7, a person's height in the scenes' units.
#define CHARACTER_SCALE SR_FLOAT_TO_FIXED(2.5f)

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static sr_3d_camera_t camera = { 0 };

    static sr_3d_z_buffer_t* z_buffer = NULL;

    // The eye is 3 units back from the meshes
    const sr_fixed_t eye_z = SR_FIXED_1 * 3;

    // Prep, again whenever the backbuffer's size changes (a desktop window's can)
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        // One z-buffer shared by every mesh in the scene, sized to the backbuffer
        if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(z_buffer != NULL);

        // Prepare the camera details
        camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
        camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
        sr_3d_perspective_init(
            &camera.projection,
            // A wide lens, which keeps all three meshes in view from 3 units away
            SR_FLOAT_TO_FIXED(87.86f),
            SR_FIXED_DIV(camera.half_width, camera.half_height),
            SR_FLOAT_TO_FIXED(0.3f),
            SR_FLOAT_TO_FIXED(3.0f)
        );
    }

    // Panning moves the eye, by as much as moves the meshes' plane by ox and oy pixels
    const sr_fixed_t eye_x = SR_FIXED_DIV(-ox, SR_FIXED_DIV(camera.half_width, eye_z));
    // View-space +y is up the screen, so moving the scene down by oy moves the eye up
    const sr_fixed_t eye_y = SR_FIXED_DIV(oy, SR_FIXED_DIV(camera.half_height, eye_z));

    // The camera only moves.
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, eye_x, eye_y, eye_z);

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

    sr_3d_z_buffer_clear(z_buffer);

    // Each mesh spins about its own y axis (clockwise from above), at its place in the row.
    sr_3d_transform_t model;

    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_FIXED_1 * 3, 0, 0);
    sr_3d_transform_rotate_y(&model, -sina, cosa);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &buckyball_mesh, NULL, &model);

    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, -SR_FIXED_1 * 3, 0, 0);
    sr_3d_transform_rotate_y(&model, -sina, cosa);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &cube_mesh, NULL, &model);

    // The character faces -z, the others +z: half a turn more, so that it starts facing the
    // camera. Scaled from 0.67 tall to 1.7. Its NULL pose is its first key frame, idle's first.
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, -SR_FIXED_1, SR_FIXED_1);
    sr_3d_transform_rotate_y(&model, sina, -cosa);
    sr_3d_transform_scale(&model, CHARACTER_SCALE, CHARACTER_SCALE, CHARACTER_SCALE);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &test_character_mesh, NULL, &model);
}
