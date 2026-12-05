#ifndef BUCKYBALL_H_
#define BUCKYBALL_H_

#include "sr_3d.h"

#ifdef  __cplusplus
extern "C" {
#endif

// The mesh, as exported by mesh_3d_unity_exporter/MeshExporter.cs.
const sr_3d_mesh_t* buckyball_mesh(void);

#ifdef  __cplusplus
}
#endif

#endif // BUCKYBALL_H_

// Compiled once in the file that defines BUCKYBALL_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined(BUCKYBALL_IMPLEMENTATION) && !defined(BUCKYBALL_IMPLEMENTED_)
#define BUCKYBALL_IMPLEMENTED_

const sr_3d_mesh_t* buckyball_mesh(void)
{
    static sr_3d_material_t gold = {
        .ambient = { SR_FLOAT_TO_FIXED(0.329412), SR_FLOAT_TO_FIXED(0.223529), SR_FLOAT_TO_FIXED(0.027451) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.780392), SR_FLOAT_TO_FIXED(0.568627), SR_FLOAT_TO_FIXED(0.113725) },
        .specular = { SR_FLOAT_TO_FIXED(0.992157), SR_FLOAT_TO_FIXED(0.941176), SR_FLOAT_TO_FIXED(0.807843) },
        .shininess = SR_FLOAT_TO_FIXED(80),
        .alpha = SR_FIXED_1,
        .diffuse_map = NULL,
        .compositing = 0,
        .texture_blend = SR_3D_TEXTURE_MODULATE,
        .texture_wrap = 0,
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
    };
    static const int16_t positions[] PROGMEM = {
          5801,      0,  15676,
          1792,  -5516,  15676,
         -4692,  -3409,  15676,
         -4692,   3409,  15676,
          1792,   5516,  15676,
         16120,  -3409,   2813,
         13219,  -5516,   8614,
         11427,      0,  12198,
         13219,   5516,   8614,
         16120,   3409,   2813,
          1739, -16384,   2813,
         -1162, -14277,   8614,
          3531, -10868,  12198,
          9332, -10868,   8614,
          8224, -14277,   2813,
        -15045,  -6717,   2813,
        -13937,  -3307,   8614,
         -9245,  -6717,  12198,
         -7452, -12233,   8614,
        -11037, -12233,   2813,
        -11037,  12233,   2813,
         -7452,  12233,   8614,
         -9245,   6717,  12198,
        -13937,   3307,   8614,
        -15045,   6717,   2813,
          8224,  14277,   2813,
          9332,  10868,   8614,
          3531,  10868,  12198,
         -1162,  14277,   8614,
          1739,  16384,   2813,
          4692,  -3409, -15676,
         -1792,  -5516, -15676,
         -5801,      0, -15676,
         -1792,   5516, -15676,
          4692,   3409, -15676,
         11037, -12233,  -2813,
          7452, -12233,  -8614,
          9245,  -6717, -12198,
         13937,  -3307,  -8614,
         15045,  -6717,  -2813,
         -8224, -14277,  -2813,
         -9332, -10868,  -8614,
         -3531, -10868, -12198,
          1162, -14277,  -8614,
         -1739, -16384,  -2813,
        -16120,   3409,  -2813,
        -13219,   5516,  -8614,
        -11427,      0, -12198,
        -13219,  -5516,  -8614,
        -16120,  -3409,  -2813,
         -1739,  16384,  -2813,
          1162,  14277,  -8614,
         -3531,  10868, -12198,
         -9332,  10868,  -8614,
         -8224,  14277,  -2813,
         15045,   6717,  -2813,
         13937,   3307,  -8614,
          9245,   6717, -12198,
          7452,  12233,  -8614,
         11037,  12233,  -2813,
    };
    static const int8_t normals[] PROGMEM = {
           0,    0,  127,
         114,    0,   57,
          35, -108,   57,
         -92,  -67,   57,
         -92,   67,   57,
          35,  108,   57,
           0,    0, -127,
          92,  -67,  -57,
         -35, -108,  -57,
        -114,    0,  -57,
         -35,  108,  -57,
          92,   67,  -57,
          62,   45,  101,
         -24,   73,  101,
         -77,    0,  101,
         -24,  -73,  101,
          62,  -45,  101,
         101,  -73,   24,
          39, -119,  -24,
         -39, -119,   24,
        -125,    0,   24,
        -101,  -73,  -24,
         -39,  119,   24,
          39,  119,  -24,
         101,   73,   24,
         125,    0,  -24,
        -101,   73,  -24,
          24,  -73, -101,
         -62,  -45, -101,
          77,    0, -101,
          24,   73, -101,
         -62,   45, -101,
    };
    static const uint16_t texcoords0[] PROGMEM = {
        SR_3D_FLOAT_TO_TEXCOORD(0), SR_3D_FLOAT_TO_TEXCOORD(0),
    };
    static const uint8_t colors[] PROGMEM = {
        255, 255, 255, 255,
    };
    static const sr_3d_vertex_t strips[] PROGMEM = {
        {  3,  0 }, {  2,  0 }, {  4,  0 }, {  1,  0 }, {  0,  0 },
        {  8,  1 }, {  7,  1 }, {  9,  1 }, {  6,  1 }, {  5,  1 },
        { 13,  2 }, { 12,  2 }, { 14,  2 }, { 11,  2 }, { 10,  2 },
        { 18,  3 }, { 17,  3 }, { 19,  3 }, { 16,  3 }, { 15,  3 },
        { 23,  4 }, { 22,  4 }, { 24,  4 }, { 21,  4 }, { 20,  4 },
        { 28,  5 }, { 27,  5 }, { 29,  5 }, { 26,  5 }, { 25,  5 },
        { 31,  6 }, { 32,  6 }, { 30,  6 }, { 33,  6 }, { 34,  6 },
        { 36,  7 }, { 37,  7 }, { 35,  7 }, { 38,  7 }, { 39,  7 },
        { 41,  8 }, { 42,  8 }, { 40,  8 }, { 43,  8 }, { 44,  8 },
        { 46,  9 }, { 47,  9 }, { 45,  9 }, { 48,  9 }, { 49,  9 },
        { 51, 10 }, { 52, 10 }, { 50, 10 }, { 53, 10 }, { 54, 10 },
        { 56, 11 }, { 57, 11 }, { 55, 11 }, { 58, 11 }, { 59, 11 },
        {  0, 12 }, {  7, 12 }, {  4, 12 }, {  8, 12 }, { 27, 12 }, { 26, 12 },
        {  4, 13 }, { 27, 13 }, {  3, 13 }, { 28, 13 }, { 22, 13 }, { 21, 13 },
        {  3, 14 }, { 22, 14 }, {  2, 14 }, { 23, 14 }, { 17, 14 }, { 16, 14 },
        {  2, 15 }, { 17, 15 }, {  1, 15 }, { 18, 15 }, { 12, 15 }, { 11, 15 },
        {  1, 16 }, { 12, 16 }, {  0, 16 }, { 13, 16 }, {  7, 16 }, {  6, 16 },
        {  6, 17 }, { 13, 17 }, {  5, 17 }, { 14, 17 }, { 39, 17 }, { 35, 17 },
        { 35, 18 }, { 14, 18 }, { 36, 18 }, { 10, 18 }, { 43, 18 }, { 44, 18 },
        { 44, 19 }, { 10, 19 }, { 40, 19 }, { 11, 19 }, { 19, 19 }, { 18, 19 },
        { 16, 20 }, { 23, 20 }, { 15, 20 }, { 24, 20 }, { 49, 20 }, { 45, 20 },
        { 15, 21 }, { 49, 21 }, { 19, 21 }, { 48, 21 }, { 40, 21 }, { 41, 21 },
        { 21, 22 }, { 28, 22 }, { 20, 22 }, { 29, 22 }, { 54, 22 }, { 50, 22 },
        { 50, 23 }, { 29, 23 }, { 51, 23 }, { 25, 23 }, { 58, 23 }, { 59, 23 },
        { 26, 24 }, {  8, 24 }, { 25, 24 }, {  9, 24 }, { 59, 24 }, { 55, 24 },
        {  5, 25 }, { 39, 25 }, {  9, 25 }, { 38, 25 }, { 55, 25 }, { 56, 25 },
        { 20, 26 }, { 54, 26 }, { 24, 26 }, { 53, 26 }, { 45, 26 }, { 46, 26 },
        { 30, 27 }, { 37, 27 }, { 31, 27 }, { 36, 27 }, { 42, 27 }, { 43, 27 },
        { 31, 28 }, { 42, 28 }, { 32, 28 }, { 41, 28 }, { 47, 28 }, { 48, 28 },
        { 34, 29 }, { 57, 29 }, { 30, 29 }, { 56, 29 }, { 37, 29 }, { 38, 29 },
        { 33, 30 }, { 52, 30 }, { 34, 30 }, { 51, 30 }, { 57, 30 }, { 58, 30 },
        { 32, 31 }, { 47, 31 }, { 33, 31 }, { 46, 31 }, { 52, 31 }, { 53, 31 },
    };
    static const uint16_t strip_lengths[] PROGMEM = {
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        5,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
        6,
    };
    static const sr_3d_submesh_t submeshes[] PROGMEM = {
        {
            .strips = strips, .strips_count = sizeof(strips) / sizeof(strips[0]),
            .strip_lengths = strip_lengths, .strip_lengths_count = sizeof(strip_lengths) / sizeof(strip_lengths[0]),
            .material = &gold,
        },
    };
    static const sr_3d_mesh_t buckyball PROGMEM = {
        .positions = positions, .positions_count = sizeof(positions) / sizeof(positions[0]),
        .positions_range_log2 = 1, .positions_center = { 0, 0, 0 },
        .positions_extents = { SR_FLOAT_TO_FIXED(0.98388671875), SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(0.956787109375) },
        .normals = normals, .normals_count = sizeof(normals) / sizeof(normals[0]),
        .texcoords0 = texcoords0, .texcoords0_count = sizeof(texcoords0) / sizeof(texcoords0[0]),
        .texcoords0_scale = SR_FIXED_1,
        .colors = colors, .colors_count = sizeof(colors) / sizeof(colors[0]),
        .submeshes = submeshes, .submeshes_count = sizeof(submeshes) / sizeof(submeshes[0]),
    };
    return &buckyball;
}

#endif // BUCKYBALL_IMPLEMENTATION
