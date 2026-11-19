#include "mesh_3d.h"

extern void render_cube(sr_backbuffer_t* backbuffer, depth_t* z_buffer, const camera_t* camera, const light_t* light, const transform_t* model);
extern void render_buckyball(sr_backbuffer_t* backbuffer, depth_t* z_buffer, const camera_t* camera, const light_t* light, const transform_t* model);
extern void render_crash(sr_backbuffer_t* backbuffer, depth_t* z_buffer, const camera_t* camera, const light_t* light, const transform_t* model);

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static camera_t camera = { 0 };
    static light_t light = {
        { SR_FLOAT_TO_FIXED(0.333251953125f), SR_FLOAT_TO_FIXED(0.66650390625f), SR_FLOAT_TO_FIXED(0.66650390625f) },
        { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    };

    static depth_t* z_buffer = NULL;
    const size_t z_buffer_count = (size_t)backbuffer->width * backbuffer->height;

    // The eye is 3 units back from the meshes
    const sr_fixed_t eye_z = SR_FIXED_1 * 3;

    // One-off prep
    if (camera.half_width == 0)
    {
        // One z-buffer shared by every mesh in the scene, sized to the backbuffer
        z_buffer = (depth_t*)backbuffer->allocator.allocate(backbuffer->allocator.data, sizeof(depth_t) * z_buffer_count);
        assert(z_buffer != NULL);

        // Prepare the camera details
        camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
        camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
        perspective_projection_matrix_init(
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

    // The camera only moves; its view is the inverse of that.
    transform_identity(&camera.view);
    transform_translate(&camera.view, -eye_x, -eye_y, -eye_z);

    z_buffer_clear(z_buffer, z_buffer_count);

    // Each mesh spins about its own y axis (clockwise from above), at its place in the row.
    transform_t model;

    transform_identity(&model);
    transform_translate(&model, SR_FIXED_1 * 3, 0, 0);
    transform_rotate_y(&model, -sina, cosa);
    render_buckyball(backbuffer, z_buffer, &camera, &light, &model);

    transform_identity(&model);
    transform_translate(&model, -SR_FIXED_1 * 3, 0, 0);
    transform_rotate_y(&model, -sina, cosa);
    render_cube(backbuffer, z_buffer, &camera, &light, &model);

    transform_identity(&model);
    transform_translate(&model, eye_x, -SR_FIXED_1, SR_FIXED_1);
    transform_rotate_y(&model, -sina, cosa);
    render_crash(backbuffer, z_buffer, &camera, &light, &model);
}

#define MESH_3D_IMPLEMENTATION
#include "mesh_3d.h"
