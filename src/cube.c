#include "mesh_3d.h"

void render_cube(sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, uint16_t submesh_material_count, const material_t** submesh_materials, sr_fixed_t sina, sr_fixed_t cosa)
{
    static const sr_fixed_t positions[] PROGMEM = {
        -SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
    };
    static const sr_fixed_t normals[] PROGMEM = {
                  0,           0, -SR_FIXED_1,
                  0,           0,  SR_FIXED_1,
                  0, -SR_FIXED_1,           0,
                  0,  SR_FIXED_1,           0,
        -SR_FIXED_1,           0,           0,
         SR_FIXED_1,           0,           0,
    };
    static const uint16_t texcoords0[] PROGMEM = {
         SR_NORMALIZED_FLOAT_TO_UINT16(0), SR_NORMALIZED_FLOAT_TO_UINT16(0),
         SR_NORMALIZED_FLOAT_TO_UINT16(1), SR_NORMALIZED_FLOAT_TO_UINT16(0),
         SR_NORMALIZED_FLOAT_TO_UINT16(0), SR_NORMALIZED_FLOAT_TO_UINT16(1),
         SR_NORMALIZED_FLOAT_TO_UINT16(1), SR_NORMALIZED_FLOAT_TO_UINT16(1),
    };
    static const uint8_t colors[] PROGMEM = {
         255,   0,   0, 255,
           0, 255,   0, 255,
           0,   0, 255, 255,
         255, 255, 255, 255,
    };
    static const vertex_t strips[] PROGMEM = {
        { 1, 0, 3, 3 }, { 2, 0, 2, 2 }, { 0, 0, 1, 1 }, { 3, 0, 0, 0 },
        { 6, 1, 3, 3 }, { 5, 1, 2, 2 }, { 7, 1, 1, 1 }, { 4, 1, 0, 0 },
        { 3, 2, 3, 3 }, { 7, 2, 2, 2 }, { 0, 2, 1, 1 }, { 4, 2, 0, 0 },
        { 1, 3, 3, 3 }, { 5, 3, 2, 2 }, { 2, 3, 1, 1 }, { 6, 3, 0, 0 },
        { 5, 4, 3, 3 }, { 1, 4, 2, 2 }, { 4, 4, 1, 1 }, { 0, 4, 0, 0 },
        { 2, 5, 3, 3 }, { 6, 5, 2, 2 }, { 3, 5, 1, 1 }, { 7, 5, 0, 0 },
    };
    static const uint16_t strip_lengths[] PROGMEM = {
        4,
        4,
        4,
        4,
        4,
        4,
    };
    static const submesh_t submeshes[] PROGMEM = {
        { strips, sizeof(strips) / sizeof(strips[0]), strip_lengths, sizeof(strip_lengths) / sizeof(strip_lengths[0]) },
    };
    static const mesh_t cube PROGMEM = {
        positions, sizeof(positions) / sizeof(positions[0]),
        normals, sizeof(normals) / sizeof(normals[0]),
        texcoords0, sizeof(texcoords0) / sizeof(texcoords0[0]),
        colors, sizeof(colors) / sizeof(colors[0]),
        submeshes, sizeof(submeshes) / sizeof(submeshes[0]),
    };
    render_mesh(backbuffer, camera, light, &cube, submesh_material_count, submesh_materials, sina, cosa);
}
