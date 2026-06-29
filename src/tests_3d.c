#include "mesh_3d.h"

extern void render_cube(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, uint16_t submesh_material_count, const material_t** submesh_materials, sr_fixed_t sina, sr_fixed_t cosa);
extern void render_buckyball(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, uint16_t submesh_material_count, const material_t** submesh_materials, sr_fixed_t sina, sr_fixed_t cosa);

#define checkerboard_pixmap_width 4
#define checkerboard_pixmap_height 4
static const sr_pixel_t checkerboard_pixmap[] PROGMEM = {
    SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK,
    SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE,
    SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK,
    SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE,
};

static const sr_backbuffer_t checkerboard_backbuffer PROGMEM = {
    (uint8_t *)checkerboard_pixmap,
    checkerboard_pixmap_width,
    checkerboard_pixmap_height,
    checkerboard_pixmap_width * sizeof(checkerboard_pixmap[0]),
    0,
    0,
    checkerboard_pixmap_width - 1,
    checkerboard_pixmap_height - 1,
    (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
    { 0, NULL, NULL },
    { 0, NULL, NULL },
    SR_PIXEL_MAGENTA
};

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static camera_t camera = { 0 };
    static light_t light = {
        { SR_FIXED_1 / 2, -SR_FIXED_1, SR_FIXED_1 },
        { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    };
    static material_t checker = {
        { SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2) },
        { SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8) },
        { SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0) },
        SR_FLOAT_TO_FIXED(80),
        SR_FIXED_1,
        &checkerboard_backbuffer
    };
    static material_t gold = {
        { SR_FLOAT_TO_FIXED(0.329412), SR_FLOAT_TO_FIXED(0.223529), SR_FLOAT_TO_FIXED(0.027451) },
        { SR_FLOAT_TO_FIXED(0.780392), SR_FLOAT_TO_FIXED(0.568627), SR_FLOAT_TO_FIXED(0.113725) },
        { SR_FLOAT_TO_FIXED(0.992157), SR_FLOAT_TO_FIXED(0.941176), SR_FLOAT_TO_FIXED(0.807843) },
        SR_FLOAT_TO_FIXED(80),
        SR_FIXED_1,
        NULL
    };
    static const material_t* submesh_materials[] = {
        &checker,
        &gold,
    };
    static const uint16_t submesh_material_count = sizeof(submesh_materials) / sizeof(submesh_materials[0]);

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

    render_cube(backbuffer, &camera, &light, submesh_material_count, submesh_materials, sina, cosa);
    // render_buckyball(backbuffer, &camera, &light, submesh_material_count, submesh_materials, sina, cosa);
    // camera.viewport.eye[0] -= SR_FIXED_1 * 3;
    // render_buckyball(backbuffer, &camera, &light, submesh_material_count, submesh_materials, sina, cosa);
    // camera.viewport.eye[0] += SR_FIXED_1 * 6;
    // render_buckyball(backbuffer, &camera, &light, submesh_material_count, submesh_materials, sina, cosa);
    // camera.viewport.eye[0] = 0;
}

#define MESH_3D_IMPLEMENTATION
#include "mesh_3d.h"
