#ifndef CUBE_H_
#define CUBE_H_

#include "sr_3d.h"

#ifdef  __cplusplus
extern "C" {
#endif

// The mesh, as exported by mesh_3d_unity_exporter/MeshExporter.cs: a constant to point at
// from constant data, such as a prefab's, and a function that returns it.
extern const sr_3d_mesh_t cube_mesh_data;
const sr_3d_mesh_t* cube_mesh(void);

#ifdef  __cplusplus
}
#endif

#endif // CUBE_H_

// Compiled once in the file that defines CUBE_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined(CUBE_IMPLEMENTATION) && !defined(CUBE_IMPLEMENTED_)
#define CUBE_IMPLEMENTED_

#define cube_checkerboard_pixmap_width 4
#define cube_checkerboard_pixmap_height 4
static const sr_pixel_t cube_checkerboard_pixmap[] PROGMEM = {
    SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE,
    SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK,
    SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE,
    SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_WHITE, SR_PIXEL_BLACK,
};
static const sr_backbuffer_t cube_checkerboard_backbuffer PROGMEM = {
    .buffer = (uint8_t *)cube_checkerboard_pixmap,
    .width = cube_checkerboard_pixmap_width,
    .height = cube_checkerboard_pixmap_height,
    .pitch = cube_checkerboard_pixmap_width * sizeof(cube_checkerboard_pixmap[0]),
    .scissor_x0 = 0,
    .scissor_y0 = 0,
    .scissor_x1 = cube_checkerboard_pixmap_width - 1,
    .scissor_y1 = cube_checkerboard_pixmap_height - 1,
    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external),
};
static sr_3d_material_t cube_checkerboard_texture = {
    .ambient = { SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.2) },
    .diffuse = { SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8), SR_FLOAT_TO_FIXED(0.8) },
    .specular = { SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0) },
    .shininess = SR_FLOAT_TO_FIXED(80),
    .diffuse_map = &cube_checkerboard_backbuffer,
    .compositing = 0,
    .texture_blend = SR_3D_TEXTURE_MODULATE,
    .texture_wrap = 0,
    .shading = SR_3D_SHADE_SMOOTH,
    .culling = SR_3D_CULL_BACK,
    .perspective = SR_3D_PERSPECTIVE_CORRECT,
};
static const int16_t cube_positions[] PROGMEM = {
    -16384, -16384, -16384,
    -16384,  16384, -16384,
     16384, -16384, -16384,
     16384,  16384, -16384,
     16384, -16384,  16384,
     16384,  16384,  16384,
    -16384, -16384,  16384,
    -16384,  16384,  16384,
     16384,  16384, -16384,
    -16384,  16384, -16384,
     16384,  16384,  16384,
    -16384,  16384,  16384,
    -16384, -16384, -16384,
     16384, -16384, -16384,
    -16384, -16384,  16384,
     16384, -16384,  16384,
    -16384, -16384,  16384,
    -16384,  16384,  16384,
    -16384, -16384, -16384,
    -16384,  16384, -16384,
     16384, -16384, -16384,
     16384,  16384, -16384,
     16384, -16384,  16384,
     16384,  16384,  16384,
};
static const int8_t cube_normals[] PROGMEM = {
       0,    0, -127,
       0,    0, -127,
       0,    0, -127,
       0,    0, -127,
       0,    0,  127,
       0,    0,  127,
       0,    0,  127,
       0,    0,  127,
       0,  127,    0,
       0,  127,    0,
       0,  127,    0,
       0,  127,    0,
       0, -127,    0,
       0, -127,    0,
       0, -127,    0,
       0, -127,    0,
    -127,    0,    0,
    -127,    0,    0,
    -127,    0,    0,
    -127,    0,    0,
     127,    0,    0,
     127,    0,    0,
     127,    0,    0,
     127,    0,    0,
};
static const uint16_t cube_texcoords0[] PROGMEM = {
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(1), SR_3D_FLOAT_TO_TEXCOORD(1),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(1),
};
static const uint8_t cube_colors[] PROGMEM = {
    255,   0,   0, 255,
      0, 255,   0, 255,
      0,   0, 255, 255,
    255, 255, 255, 255,
};
static const uint8_t cube_vertex_colors[] PROGMEM = {
      3,   1,   2,   0,   3,   1,   2,   0,   3,   1,   2,   0,   3,   1,   2,   0,
      3,   1,   2,   0,   3,   1,   2,   0,
};
static const uint16_t cube_strips[] PROGMEM = {
       0,    1,    2,    3,    4,    5,    6,    7,    8,    9,   10,   11,   12,   13,   14,   15,
      16,   17,   18,   19,   20,   21,   22,   23,
};
static const uint16_t cube_strip_lengths[] PROGMEM = {
    4,
    4,
    4,
    4,
    4,
    4,
};
static const sr_3d_submesh_t cube_submeshes[] PROGMEM = {
    {
        .strips = cube_strips, .strips_count = sizeof(cube_strips) / sizeof(cube_strips[0]),
        .strip_lengths = cube_strip_lengths, .strip_lengths_count = sizeof(cube_strip_lengths) / sizeof(cube_strip_lengths[0]),
        .material = &cube_checkerboard_texture,
    },
};
const sr_3d_mesh_t cube_mesh_data PROGMEM = {
    .positions = cube_positions, .vertices_count = sizeof(cube_positions) / sizeof(*cube_positions) / 3,
    .positions_range_log2 = 1, .positions_center = { 0, 0, 0 },
    .positions_extents = { SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(1.0) },
    .normals = cube_normals,
    .texcoords0 = cube_texcoords0,
    .texcoords0_scale = SR_FIXED_1,
    .colors = cube_colors, .colors_count = sizeof(cube_colors) / sizeof(*cube_colors) / 4,
    .vertex_colors = cube_vertex_colors,
    .submeshes = cube_submeshes, .submeshes_count = sizeof(cube_submeshes) / sizeof(cube_submeshes[0]),
};

const sr_3d_mesh_t* cube_mesh(void)
{
    return &cube_mesh_data;
}

#endif // CUBE_IMPLEMENTATION
