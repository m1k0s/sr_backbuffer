#include "mesh_3d.h"

// The mesh, as exported by mesh_3d_unity_exporter/MeshExporter.cs.
const mesh_t* cube_mesh(void)
{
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
        { { 0 }, NULL, NULL },
        { { 0 }, NULL, NULL },
        SR_PIXEL_MAGENTA,
        0,
        0,
        NULL,
    };
    static material_t checkerboard_texture = {
        { SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2) },
        { SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8) },
        { SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0) },
        SR_FLOAT_TO_FIXED(80),
        SR_FIXED_1,
        &checkerboard_backbuffer,
        0,
        0,
        0,
        MESH_3D_SHADE_SMOOTH,
        MESH_3D_CULL_BACK,
        MESH_3D_PERSPECTIVE_CORRECT
    };
    static const sr_fixed_t positions[] PROGMEM = {
        -SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
        -SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
    };
    static const sr_fixed_t normals[] PROGMEM = {
                  0,           0, -SR_FIXED_1,
                  0,           0,  SR_FIXED_1,
                  0,  SR_FIXED_1,           0,
                  0, -SR_FIXED_1,           0,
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
        { 1, 0, 3, 3 }, { 0, 0, 1, 1 }, { 2, 0, 2, 2 }, { 3, 0, 0, 0 },
        { 6, 1, 3, 3 }, { 7, 1, 1, 1 }, { 5, 1, 2, 2 }, { 4, 1, 0, 0 },
        { 3, 2, 3, 3 }, { 0, 2, 1, 1 }, { 7, 2, 2, 2 }, { 4, 2, 0, 0 },
        { 1, 3, 3, 3 }, { 2, 3, 1, 1 }, { 5, 3, 2, 2 }, { 6, 3, 0, 0 },
        { 5, 4, 3, 3 }, { 4, 4, 1, 1 }, { 1, 4, 2, 2 }, { 0, 4, 0, 0 },
        { 2, 5, 3, 3 }, { 3, 5, 1, 1 }, { 6, 5, 2, 2 }, { 7, 5, 0, 0 },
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
        { strips, sizeof(strips) / sizeof(strips[0]), strip_lengths, sizeof(strip_lengths) / sizeof(strip_lengths[0]), &checkerboard_texture },
    };
    static const mesh_t cube PROGMEM = {
        positions, sizeof(positions) / sizeof(positions[0]),
        normals, sizeof(normals) / sizeof(normals[0]),
        texcoords0, sizeof(texcoords0) / sizeof(texcoords0[0]),
        SR_FIXED_1,
        colors, sizeof(colors) / sizeof(colors[0]),
        submeshes, sizeof(submeshes) / sizeof(submeshes[0]),
        { SR_FLOAT_TO_FIXED(0), SR_FLOAT_TO_FIXED(0), SR_FLOAT_TO_FIXED(0) },
        { SR_FLOAT_TO_FIXED(1), SR_FLOAT_TO_FIXED(1), SR_FLOAT_TO_FIXED(1) },
    };
    return &cube;
}
