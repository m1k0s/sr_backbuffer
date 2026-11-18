#include "mesh_3d.h"

extern void render_cube(sr_backbuffer_t* backbuffer, sr_fixed_t* z_buffer, const camera_t* camera, const light_t* light, sr_fixed_t sina, sr_fixed_t cosa);
extern void render_buckyball(sr_backbuffer_t* backbuffer, sr_fixed_t* z_buffer, const camera_t* camera, const light_t* light, sr_fixed_t sina, sr_fixed_t cosa);
extern void render_crash(sr_backbuffer_t* backbuffer, sr_fixed_t* z_buffer, const camera_t* camera, const light_t* light, sr_fixed_t sina, sr_fixed_t cosa);

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static camera_t camera = { 0 };
    static light_t light = {
        { SR_FLOAT_TO_FIXED(0.333251953125f), SR_FLOAT_TO_FIXED(0.66650390625f), SR_FLOAT_TO_FIXED(0.66650390625f) },
        { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    };

    static sr_fixed_t* z_buffer = NULL;
    const size_t z_buffer_count = (size_t)backbuffer->width * backbuffer->height;

    // One-off prep
    if (camera.half_width == 0)
    {
        // One z-buffer shared by every mesh in the scene, sized to the backbuffer
        z_buffer = (sr_fixed_t*)backbuffer->allocator.allocate(backbuffer->allocator.data, sizeof(sr_fixed_t) * z_buffer_count);
        assert(z_buffer != NULL);

        // Prepare the camera details
        camera.eye[0] = 0;
        camera.eye[1] = 0;
        camera.eye[2] = SR_FIXED_1 * 3;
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

    camera.eye[0] = SR_FIXED_DIV(-ox, SR_FIXED_DIV(camera.half_width, camera.eye[2]));
    // View-space +y is up the screen, so moving the scene down by oy moves the eye up
    camera.eye[1] = SR_FIXED_DIV(oy, SR_FIXED_DIV(camera.half_height, camera.eye[2]));

    z_buffer_clear(z_buffer, z_buffer_count);
    camera.eye[0] -= SR_FIXED_1 * 3;
    render_buckyball(backbuffer, z_buffer, &camera, &light, sina, cosa);
    camera.eye[0] += SR_FIXED_1 * 6;
    render_cube(backbuffer, z_buffer, &camera, &light, sina, cosa);
    camera.eye[0] = 0;
    camera.eye[1] += SR_FIXED_1;
    camera.eye[2] -= SR_FIXED_1;
    render_crash(backbuffer, z_buffer, &camera, &light, sina, cosa);
    camera.eye[2] += SR_FIXED_1;
    camera.eye[1] -= SR_FIXED_1;
}

#define MESH_3D_IMPLEMENTATION
#include "mesh_3d.h"
