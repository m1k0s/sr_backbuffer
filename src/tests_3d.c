#include "mesh_3d.h"

extern void render_cube(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const material_t* material, sr_fixed_t sina, sr_fixed_t cosa);
extern void render_buckyball(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const material_t* material, sr_fixed_t sina, sr_fixed_t cosa);
extern void render_crash(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const material_t* material, sr_fixed_t sina, sr_fixed_t cosa);

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static camera_t camera = { 0 };
    static light_t light = {
        { SR_FIXED_1 / 2, -SR_FIXED_1, SR_FIXED_1 },
        { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    };
    static material_t gold = {
        { SR_FLOAT_TO_FIXED(0.329412), SR_FLOAT_TO_FIXED(0.223529), SR_FLOAT_TO_FIXED(0.027451) },
        { SR_FLOAT_TO_FIXED(0.780392), SR_FLOAT_TO_FIXED(0.568627), SR_FLOAT_TO_FIXED(0.113725) },
        { SR_FLOAT_TO_FIXED(0.992157), SR_FLOAT_TO_FIXED(0.941176), SR_FLOAT_TO_FIXED(0.807843) },
        SR_FLOAT_TO_FIXED(80),
        SR_FIXED_1,
    };

    // One-off prep
    if (camera.viewport.half_width == 0)
    {
        // Prepare the camera details
        camera.viewport.eye[0] = 0;
        camera.viewport.eye[1] = 0;
        camera.viewport.eye[2] = SR_FIXED_1 * 3;
        camera.viewport.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
        camera.viewport.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
        perspective_projection_matrix_init(
            &camera.projection,
            SR_INT32_TO_FIXED(60),
            SR_FIXED_DIV(camera.viewport.half_width, camera.viewport.half_height),
            SR_FLOAT_TO_FIXED(0.3f),
            SR_FLOAT_TO_FIXED(3.0f)
        );

        // Prepare the light
        sr_fixed_t* L = light.direction;
        sr_fixed_t l = sr_maths_reciprocal_sqrt(SR_FIXED_DOT3(L, L));
        L[0] = SR_FIXED_MUL(L[0], l);
        L[1] = SR_FIXED_MUL(L[1], l);
        L[2] = SR_FIXED_MUL(L[2], l);
    }

    camera.viewport.eye[0] = SR_FIXED_DIV(-ox, SR_FIXED_DIV(camera.viewport.half_width, camera.viewport.eye[2]));
    camera.viewport.eye[1] = SR_FIXED_DIV(-oy, SR_FIXED_DIV(camera.viewport.half_height, camera.viewport.eye[2]));

    render_cube(backbuffer, &camera, &light, &gold, sina, cosa);
    // render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    // camera.viewport.eye[0] -= SR_FIXED_1 * 3;
    // render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    // camera.viewport.eye[0] += SR_FIXED_1 * 6;
    // render_buckyball(backbuffer, &camera, &light, &gold, sina, cosa);
    // camera.viewport.eye[0] = 0;
}

#define MESH_3D_IMPLEMENTATION
#include "mesh_3d.h"
