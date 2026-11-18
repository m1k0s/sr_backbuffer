#ifndef MESH_3D_H_
#define MESH_3D_H_

#include "sr_backbuffer.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file mesh_3d.h
 *  A small fixed-point 3D mesh renderer built on sr_backbuffer.
 *
 *  Meshes are rotated about their Y axis, translated into view space by the camera's eye
 *  position, perspective projected, back-face culled and rasterised with
 *  sr_interpolate_triangle(). Shading is Lambertian (ambient + diffuse) from a single
 *  directional light, with optional per-pixel modulation by a diffuse texture, perspective-
 *  correct colour and texture interpolation, and a caller-supplied z-buffer (which holds
 *  1/z, so that depth testing needs no per-pixel division).
 *
 *  View space is right-handed: +x right, +y down the screen, and the camera looks down -z,
 *  so everything drawn must lie in front of the eye (z below the eye's z). There is no near
 *  plane clipping.
 *
 *  Single-header: define MESH_3D_IMPLEMENTATION before including this file in exactly one
 *  translation unit.
 */

/**
 *  Dot product of two fixed-point 3-vectors.
 *  @param a    the first vector (array of 3 sr_fixed_t).
 *  @param b    the second vector (array of 3 sr_fixed_t).
 *  @return the dot product.
 */
#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

/**
 *  Converts a normalised [0, 1] float to the uint16_t texture coordinate format used by
 *  mesh_t::texcoords0 (0 = 0.0, 65535 = 1.0).
 *  @param n    the normalised value.
 *  @return the texture coordinate.
 */
#define SR_NORMALIZED_FLOAT_TO_UINT16(n) ((uint16_t)(((float)(n) * 65535.0f)))

/**
 *  An RGB colour with fixed-point components, nominally in [0, 1].
 */
typedef struct
{
    sr_fixed_t r;                   ///< Red.
    sr_fixed_t g;                   ///< Green.
    sr_fixed_t b;                   ///< Blue.
} color_t;

/**
 *  Surface material.
 *
 *  Untextured: colour = ambient + N.L * diffuse * vertex colour, lit per vertex.
 *  Textured (diffuse_map set): colour = ambient + N.L * vertex colour * texel, with N.L
 *  computed per vertex and the texel applied per pixel; diffuse is not used.
 */
typedef struct
{
    color_t ambient;                ///< Ambient colour, added regardless of the light.
    color_t diffuse;                ///< Diffuse colour (untextured materials only).
    color_t specular;               ///< Specular colour; reserved, not used yet.
    sr_fixed_t shininess;           ///< Specular exponent; reserved, not used yet.
    sr_fixed_t alpha;               ///< Opacity; reserved, not used yet.
    const sr_backbuffer_t* diffuse_map; ///< Diffuse texture (a pixmap), or NULL for an untextured material. Sampled with nearest filtering, coordinates clamped to the edges.
} material_t;

/**
 *  A mesh vertex: indices into the mesh's attribute arrays. Each index counts whole
 *  elements (a position, normal, texture coordinate or colour), not array entries.
 */
typedef struct
{
    uint16_t position;              ///< Index into mesh_t::positions (3 entries each).
    uint16_t normal;                ///< Index into mesh_t::normals (3 entries each).
    uint16_t texcoord0;             ///< Index into mesh_t::texcoords0 (2 entries each).
    uint16_t color;                 ///< Index into mesh_t::colors (4 entries each).
} vertex_t;

/**
 *  A run of triangle strips sharing one material.
 *
 *  strips holds the vertices of every strip back to back, and strip_lengths the number of
 *  vertices in each (at least 3). Each strip is an ordinary triangle strip: every vertex after
 *  the second forms a triangle with the two before it, and every other triangle has its first
 *  two vertices swapped so the whole strip keeps the winding of the first one
 *  (s0 s1 s2, s2 s1 s3, s2 s3 s4, s4 s3 s5, ...). A strip of 3 is a single triangle.
 *
 *  Triangles whose (v1 - v0) x (v2 - v0), taken in that order, faces away from the camera are culled.
 */
typedef struct
{
    const vertex_t* strips;         ///< Vertices of all strips, back to back.
    uint16_t strips_count;          ///< Total number of vertices in strips.
    const uint16_t* strip_lengths;  ///< Number of vertices in each strip.
    uint16_t strip_lengths_count;   ///< Number of strips.
    const material_t* material;     ///< Material for every triangle in the submesh; a submesh with NULL is skipped.
} submesh_t;

/**
 *  A mesh: shared attribute arrays plus one or more submeshes that index them.
 *  All arrays may live in PROGMEM. The counts are numbers of array entries (scalars), not
 *  numbers of elements.
 */
typedef struct
{
    const sr_fixed_t* positions;    ///< Model-space positions, x y z per vertex.
    uint16_t position_count;        ///< Number of entries in positions (3 per position).
    const sr_fixed_t* normals;      ///< Unit-length normals, x y z per vertex.
    uint16_t normal_count;          ///< Number of entries in normals (3 per normal).
    const uint16_t* texcoords0;     ///< Texture coordinates, u v per vertex, 0..65535 for 0..1 (see SR_NORMALIZED_FLOAT_TO_UINT16).
    uint16_t texcoords0_count;      ///< Number of entries in texcoords0 (2 per coordinate).
    const uint8_t* colors;          ///< Vertex colours, r g b a per vertex, 0..255; alpha is not used.
    uint16_t colors_count;          ///< Number of entries in colors (4 per colour).
    const submesh_t* submeshes;     ///< The submeshes.
    uint16_t submeshes_count;       ///< Number of submeshes.
} mesh_t;

/**
 *  A perspective projection matrix, storing only the elements that are not constant.
 *  The commented-out elements are implicitly 0, except m23 which is -1.
 *  Only m00 and m11 are used by render_mesh(); depth comes from the interpolated 1/z.
 */
typedef struct
{
    sr_fixed_t m00;                 ///< X scale.
//    sr_fixed_t m01; //< 0
//    sr_fixed_t m02; //< 0
//    sr_fixed_t m03; //< 0
//    sr_fixed_t m10; //< 0
    sr_fixed_t m11;                 ///< Y scale.
//    sr_fixed_t m12; //< 0
//    sr_fixed_t m13; //< 0
//    sr_fixed_t m20; //< 0
//    sr_fixed_t m21; //< 0
    sr_fixed_t m22;                 ///< Depth scale (not used).
//    sr_fixed_t m23; //< -1
//    sr_fixed_t m30; //< 0
//    sr_fixed_t m31; //< 0
    sr_fixed_t m32;                 ///< Depth offset (not used).
//    sr_fixed_t m33; //< 0
} perspective_projection_matrix_t;

/**
 *  A camera: a projection, a position, and the viewport it maps onto.
 *  The view is a translation only (no rotation): the camera looks down -z.
 */
typedef struct
{
    perspective_projection_matrix_t projection; ///< The projection; see perspective_projection_matrix_init().
    sr_fixed_t eye[3];              ///< Camera position in world space.
    sr_fixed_t half_width;          ///< Half the viewport width in pixels, as sr_fixed_t.
    sr_fixed_t half_height;         ///< Half the viewport height in pixels, as sr_fixed_t.
} camera_t;

/**
 *  A directional light.
 */
typedef struct
{
    sr_fixed_t direction[3];        ///< Unit vector pointing towards the light, in view space.
    color_t color;                  ///< Light colour; reserved, not used yet (the light is white).
} light_t;

/**
 *  Initialises a perspective projection matrix.
 *  @param m        the matrix to initialise.
 *  @param fovy     the vertical field of view, in degrees.
 *  @param aspect   the viewport aspect ratio (width / height).
 *  @param near     the distance to the near plane (positive).
 *  @param far      the distance to the far plane (positive, greater than near).
 *  @note The X/Y scale is 2 * near * cot(fovy / 2), so the visible extent depends on near as
 *  well as on fovy.
 */
void perspective_projection_matrix_init(perspective_projection_matrix_t* m, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far);

/**
 *  Resets a z-buffer to the far value. Call once per frame, before the frame's render_mesh() calls.
 *  @note The z-buffer holds 1/z in an internal scale (larger is nearer), and render_mesh()
 *  relies on every entry being at least the far value, so always clear it with this
 *  function rather than by hand.
 *  @param z_buffer the z-buffer.
 *  @param count    the number of entries (normally backbuffer width * height).
 */
void z_buffer_clear(sr_fixed_t* z_buffer, size_t count);

/**
 *  Renders a mesh, rotated about its Y axis, with perspective, back-face culling, lighting
 *  and depth testing.
 *
 *  Every vertex must be in front of the camera (no near plane clipping); triangles are
 *  clipped to the backbuffer's scissor. Meshes rendered into the same z-buffer between
 *  clears depth-test against each other.
 *
 *  Scratch memory for transformed positions and normals is static, allocated through the
 *  backbuffer's allocator and grown to the largest mesh seen (it is released through the
 *  allocator it came from when it has to grow, and otherwise never freed). The function is
 *  not re-entrant, and it draws nothing if that allocation fails.
 *
 *  @param backbuffer   the target pixmap.
 *  @param z_buffer     the z-buffer: backbuffer->width * backbuffer->height entries, rows
 *                      backbuffer->width apart; see z_buffer_clear().
 *  @param camera       the camera.
 *  @param light        the light.
 *  @param mesh         the mesh.
 *  @param sina         sine of the mesh's rotation about its Y axis.
 *  @param cosa         cosine of the mesh's rotation about its Y axis.
 */
void render_mesh(sr_backbuffer_t* backbuffer, sr_fixed_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, sr_fixed_t sina, sr_fixed_t cosa);

#ifdef  __cplusplus
}
#endif

#endif // MESH_3D_H_

#ifdef MESH_3D_IMPLEMENTATION

#define MESH_3D_DEBUG_STRIPS 0
#define MESH_3D_DEBUG_VERTICES 0
#define MESH_3D_DEBUG_CLIP 0

// Perspective-correct texture interpolation. It adds per-pixel work, so a platform can
// turn it off by defining it as 0 in its build flags (the ESP32 build does).
#ifndef MESH_3D_PERSPECTIVE_CORRECTION
#define MESH_3D_PERSPECTIVE_CORRECTION 1
#endif

// 1/z, u/z and v/z are small (1/z <= 1/near, u, v <= 1), so in 18.14 their per-pixel
// gradients are only tens of units. Each triangle rounds its gradients differently, and
// the error builds up across a span until the two triangles of a quad disagree along
// their shared edge: a visible texture seam on the diagonal. They are interpolated
// scaled up by this many bits instead and the scale is removed per pixel.
// The screen-space error falls with the total precision SR_FIXED_SHIFT + shift, so keep
// that at 22 bits whatever SR_FIXED_SHIFT is (8 at 18.14, 10 at 20.12): under half a
// pixel worst case for faces a few hundred pixels across. The scaled values then peak
// at 2^22 / near (~2^23.7 for a 0.3 near plane), about where colour/z already peaks,
// so slivers have the same headroom as before. Must stay below 2^31: F + shift <= ~29.
// Colour/z is already large (0..255) and is not scaled.
#define MESH_3D_ONE_OVER_Z_SHIFT (22 - SR_FIXED_SHIFT)

// The z-buffer holds the interpolated, scaled 1/z, which is linear in screen space, so
// the depth test needs no division; nearer is larger. The far value is 1 rather than 0,
// so that a pixel which passes the test always has a positive 1/z to divide by.
#define MESH_3D_Z_BUFFER_FAR 1

// Sizes of the elements of the mesh arrays, in array entries.
#define MESH_3D_POSITION_SIZE 3
#define MESH_3D_NORMAL_SIZE 3
#define MESH_3D_TEXCOORD_SIZE 2
#define MESH_3D_COLOR_SIZE 4
#if MESH_3D_DEBUG_STRIPS || MESH_3D_DEBUG_VERTICES || MESH_3D_DEBUG_CLIP
#include <stdio.h>
#include <string.h>
#include "fonts/proggy_clean_8pt_7b.h"
#endif

typedef struct
{
    sr_fixed_t* z_buffer;
    const material_t* material;
} interpolation_context_t;

// True if a pixel with this (scaled) 1/z is in front of, or level with, what the z-buffer holds.
static inline bool depth_test(sr_fixed_t z_buffer, sr_fixed_t one_over_z)
{
    return one_over_z >= z_buffer;
}

static inline sr_pixel_t sample(const sr_backbuffer_t* map, sr_fixed_t u, sr_fixed_t v)
{
    int32_t x = SR_FIXED_TO_INT32(u * map->width);
    int32_t y = SR_FIXED_TO_INT32(v * map->height);
    if (x < 0) { x = 0; } else if (x > map->width - 1) { x = map->width - 1; }
    if (y < 0) { y = 0; } else if (y > map->height - 1) { y = map->height - 1; }
    return *(sr_pixel_t*)(map->buffer + map->pitch * y + sizeof(sr_pixel_t) * x);
}

static inline void color_zrgb(sr_pixel_t* color_buffer, sr_fixed_t* z_buffer, const sr_fixed_t* a)
{
    // a[0] is the interpolated 1/z, scaled by MESH_3D_ONE_OVER_Z_SHIFT.
    sr_fixed_t one_over_z = *a++;
    if (!depth_test(*z_buffer, one_over_z))
    {
        return;
    }
    *z_buffer = one_over_z;

    sr_fixed_t r = *a++;
    sr_fixed_t g = *a++;
    sr_fixed_t b = *a;

#if MESH_3D_PERSPECTIVE_CORRECTION
    // a[1..3] are interpolated colour/z; the perspective-correct colour is (colour/z) * z.
    // This is the only per-pixel division, and only pixels that pass the depth test pay it.
    sr_fixed_t z = SR_FIXED_DIV(SR_INT32_TO_FIXED(1 << MESH_3D_ONE_OVER_Z_SHIFT), one_over_z);
    r = SR_FIXED_MUL(r, z);
    g = SR_FIXED_MUL(g, z);
    b = SR_FIXED_MUL(b, z);
#endif

    *color_buffer = sr_pack_pixel_fixed(r, g, b);
}

static inline void color_zrgbuv(sr_pixel_t* color_buffer, sr_fixed_t* z_buffer, const material_t* material, const sr_fixed_t* a)
{
    // a[0] is the interpolated 1/z, scaled by MESH_3D_ONE_OVER_Z_SHIFT.
    sr_fixed_t one_over_z = *a++;
    if (!depth_test(*z_buffer, one_over_z))
    {
        return;
    }
    *z_buffer = one_over_z;

    sr_fixed_t r = *a++;
    sr_fixed_t g = *a++;
    sr_fixed_t b = *a++;
    sr_fixed_t u = *a++;
    sr_fixed_t v = *a;

#if MESH_3D_PERSPECTIVE_CORRECTION
    // a[1..5] are interpolated attribute/z; the perspective-correct attribute is
    // (attribute/z) * z. This is the only per-pixel division, and only pixels that pass
    // the depth test pay it.
    // u/z and v/z are scaled like 1/z, so remove the scale after the multiply.
    sr_fixed_t z = SR_FIXED_DIV(SR_INT32_TO_FIXED(1 << MESH_3D_ONE_OVER_Z_SHIFT), one_over_z);
    r = SR_FIXED_MUL(r, z);
    g = SR_FIXED_MUL(g, z);
    b = SR_FIXED_MUL(b, z);
    u = SR_FIXED_MUL(u, z) >> MESH_3D_ONE_OVER_Z_SHIFT;
    v = SR_FIXED_MUL(v, z) >> MESH_3D_ONE_OVER_Z_SHIFT;
#endif

    sr_pixel_t diffuse = sample(material->diffuse_map, u, v);

    uint8_t diffuse_r;
    uint8_t diffuse_g;
    uint8_t diffuse_b;
    sr_unpack_pixel(diffuse, &diffuse_r, &diffuse_g, &diffuse_b);

    r *= diffuse_r;
    g *= diffuse_g;
    b *= diffuse_b;
    r /= 255;
    g /= 255;
    b /= 255;

    color_t ambient = material->ambient;
    r += ambient.r * 255;
    g += ambient.g * 255;
    b += ambient.b * 255;

    *color_buffer = sr_pack_pixel_fixed(r, g, b);
}

static void interpolate_scanline_zrgb(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, uint16_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    const interpolation_context_t* context = (const interpolation_context_t*)data.ptr;
    assert(context != NULL);

    int16_t dx = x1 - x0;
    assert(dx > 0);

    sr_pixel_t* color_buffer = (sr_pixel_t*)(backbuffer->buffer + backbuffer->pitch * y0 + sizeof(sr_pixel_t) * x0);
    sr_fixed_t* z_buffer = context->z_buffer + backbuffer->width * y0 + x0;

    assert(n >= 4);
    assert(a != NULL);
    assert(a_step != NULL);
    sr_fixed_t a_[] = { a[0], a[1], a[2], a[3] };

    int16_t count = (dx + 7) >> 3;

    switch (dx & 7)
    {
        case 0: do { color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 7:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 6:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 5:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 4:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 3:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 2:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step);
        case 1:      color_zrgb(color_buffer, z_buffer, a_); ++color_buffer; ++z_buffer; sr_attributes_step4(n, a_, a_step); } while (--count > 0);
    }
}

static void interpolate_scanline_zrgbuv(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, uint16_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    const interpolation_context_t* context = (const interpolation_context_t*)data.ptr;
    assert(context != NULL);
    const material_t* material = context->material;
    assert(material != NULL);

    int16_t dx = x1 - x0;
    assert(dx > 0);

    sr_pixel_t* color_buffer = (sr_pixel_t*)(backbuffer->buffer + backbuffer->pitch * y0 + sizeof(sr_pixel_t) * x0);
    sr_fixed_t* z_buffer = context->z_buffer + backbuffer->width * y0 + x0;

    assert(n >= 6);
    assert(a != NULL);
    assert(a_step != NULL);
    sr_fixed_t a_[] = { a[0], a[1], a[2], a[3], a[4], a[5] };

    int16_t count = (dx + 7) >> 3;

    switch (dx & 7)
    {
        case 0: do { color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 7:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 6:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 5:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 4:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 3:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 2:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step);
        case 1:      color_zrgbuv(color_buffer, z_buffer, material, a_); ++color_buffer; ++z_buffer; sr_attributes_step6(n, a_, a_step); } while (--count > 0);
    }
}

void perspective_projection_matrix_init(perspective_projection_matrix_t* m, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(fovy >> 1, &sina, &cosa);
    assert(sina != 0);
    assert(cosa != 0);

    sr_fixed_t near2 = near << 1;
    sr_fixed_t d = far - near;

    // Perspective projection 4x4 matrices are special; we only need 4 elements
    m->m11 = SR_FIXED_DIV(SR_FIXED_MUL(near2, cosa), sina);
    assert(aspect != 0);
    m->m00 = SR_FIXED_DIV(m->m11, aspect);
    assert(d != 0);
    m->m22 = SR_FIXED_DIV(-(far + near), d);
    sr_fixed_t far_near = SR_FIXED_MUL(far, near);
    m->m32 = SR_FIXED_DIV(-(far_near << 1), d);
}

static inline void camera_project_point(sr_fixed_t* result, const camera_t* camera, const sr_fixed_t* point)
{
    sr_fixed_t point_x = *point++;
    sr_fixed_t point_y = *point++;
    sr_fixed_t point_z = *point;

    sr_fixed_t result_x = SR_FIXED_MUL(camera->projection.m00, point_x);
    sr_fixed_t result_y = SR_FIXED_MUL(camera->projection.m11, point_y);
    // sr_fixed_t result_z = SR_FIXED_MUL(camera->projection.m22, point_z) + camera->projection.m32;
    sr_fixed_t result_w = -point_z; // m23 is -1

    // Division by w (perspective divide)
    assert(result_w != 0);
    result_w = SR_FIXED_DIV(SR_FIXED_1, result_w);
    result_x = SR_FIXED_MUL(result_x, result_w);
    result_y = SR_FIXED_MUL(result_y, result_w);

    // Convert to viewport coordinates
    *result++ = SR_FIXED_MUL(result_x, camera->half_width) + camera->half_width;
    *result++ = SR_FIXED_MUL(result_y, camera->half_height) + camera->half_height;
    *result   = result_w;
}

static inline void rotate_x(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = x;
    *d++ = SR_FIXED_MUL(y, cosa) - SR_FIXED_MUL(z, sina);
    *d   = SR_FIXED_MUL(y, sina) + SR_FIXED_MUL(z, cosa);
}

static inline void rotate_y(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = SR_FIXED_MUL(x, cosa) - SR_FIXED_MUL(z, sina);
    *d++ = y;
    *d   = SR_FIXED_MUL(x, sina) + SR_FIXED_MUL(z, cosa);
}

static inline void rotate_z(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = SR_FIXED_MUL(x, cosa) + SR_FIXED_MUL(y, sina);
    *d++ = SR_FIXED_MUL(x, -sina) + SR_FIXED_MUL(y, cosa);
    *d   = z;
}

static inline void shade(sr_fixed_t *color, const light_t* light, const material_t* material, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z)
{
    const sr_fixed_t* L = light->direction;
    sr_fixed_t NdotL = SR_FIXED_DOT3(N, L);
    if (NdotL < 0) NdotL = 0;

    sr_fixed_t r;
    sr_fixed_t g;
    sr_fixed_t b;
    if (material->diffuse_map != NULL)
    {
        // Diffuse is coming from a texture; just shade vertex colors and defer full lighting to the per-pixel calculations
        r = NdotL * (sr_fixed_t)rgba[0];
        g = NdotL * (sr_fixed_t)rgba[1];
        b = NdotL * (sr_fixed_t)rgba[2];
    }
    else
    {
        // Diffuse is constant; do the full lighting per vertex
        color_t ambient = material->ambient;
        ambient.r *= 255;
        ambient.g *= 255;
        ambient.b *= 255;

        color_t diffuse = material->diffuse;
        diffuse.r *= rgba[0];
        diffuse.g *= rgba[1];
        diffuse.b *= rgba[2];

        r = ambient.r + SR_FIXED_MUL(NdotL, diffuse.r);
        g = ambient.g + SR_FIXED_MUL(NdotL, diffuse.g);
        b = ambient.b + SR_FIXED_MUL(NdotL, diffuse.b);
    }

#if MESH_3D_PERSPECTIVE_CORRECTION
    r = SR_FIXED_MUL(r, one_over_z);
    g = SR_FIXED_MUL(g, one_over_z);
    b = SR_FIXED_MUL(b, one_over_z);
#endif
    *color++ = r;
    *color++ = g;
    *color   = b;
}

// one_over_z is scaled by MESH_3D_ONE_OVER_Z_SHIFT, so u/z and v/z come out scaled too.
static inline void uv(sr_fixed_t *uv, const uint16_t* texcoord, sr_fixed_t one_over_z)
{
    sr_fixed_t u = (sr_fixed_t)(*texcoord++) >> (16 - SR_FIXED_SHIFT);
    sr_fixed_t v = (sr_fixed_t)(*texcoord) >> (16 - SR_FIXED_SHIFT);
#if MESH_3D_PERSPECTIVE_CORRECTION
    u = SR_FIXED_MUL(u, one_over_z);
    v = SR_FIXED_MUL(v, one_over_z);
#endif
    *uv++ = u;
    *uv   = v;
}

// True if the triangle's (V1 - V0) x (V2 - V0) faces the camera (the eye is at the origin
// of view space). The products are kept whole: rounding each one to sr_fixed_t first
// leaves nothing but noise of the normal of a small triangle, which then gets culled or
// kept at random. Edge vectors are assumed to fit in sr_fixed_t, so every product is a
// 32x32 -> 64-bit multiply, which is much cheaper than a 64x64 one on the ESP32-S3.
static inline bool front_facing(const sr_fixed_t* V0, const sr_fixed_t* V1, const sr_fixed_t* V2)
{
    const sr_fixed_t V10[3] = { V1[0] - V0[0], V1[1] - V0[1], V1[2] - V0[2] };
    const sr_fixed_t V20[3] = { V2[0] - V0[0], V2[1] - V0[1], V2[2] - V0[2] };
    // Each product is under 2^62 in magnitude, so each difference fits in int64_t
    int64_t N[3] = {
        (int64_t)V10[1] * V20[2] - (int64_t)V10[2] * V20[1],
        (int64_t)V10[2] * V20[0] - (int64_t)V10[0] * V20[2],
        (int64_t)V10[0] * V20[1] - (int64_t)V10[1] * V20[0]
    };

    // Only the sign of N.V0 matters, so N can be scaled down until each term is at most
    // 2^30: the dot product (three such terms times a 32-bit coordinate) then fits in
    // int64_t. OR-ing the magnitudes gives the same highest bit as the largest of them.
    uint64_t bits = 0;
    bits |= (uint64_t)(N[0] < 0 ? -N[0] : N[0]);
    bits |= (uint64_t)(N[1] < 0 ? -N[1] : N[1]);
    bits |= (uint64_t)(N[2] < 0 ? -N[2] : N[2]);
    if (bits >= ((uint64_t)1 << 30))
    {
        // Round to nearest (shifting by one less first, so nothing can overflow): it
        // gets the sign of a nearly edge-on triangle right more often than truncating.
        const int shift = 34 - __builtin_clzll(bits);
        N[0] = ((N[0] >> (shift - 1)) + 1) >> 1;
        N[1] = ((N[1] >> (shift - 1)) + 1) >> 1;
        N[2] = ((N[2] >> (shift - 1)) + 1) >> 1;
    }

    return (int64_t)(int32_t)N[0] * V0[0] + (int64_t)(int32_t)N[1] * V0[1] + (int64_t)(int32_t)N[2] * V0[2] < 0;
}

void z_buffer_clear(sr_fixed_t* z_buffer, size_t count)
{
    assert(z_buffer != NULL);

    while (count--)
    {
        *z_buffer++ = MESH_3D_Z_BUFFER_FAR;
    }
}

// The scratch memory shared by every render_mesh() call. It is freed through the allocator
// it was allocated with, whichever backbuffer is being rendered to by then.
// Returns NULL if the allocation fails.
static sr_fixed_t* mesh_scratch_reserve(size_t size, sr_allocator_t allocator)
{
    static sr_fixed_t* buffer;
    static size_t buffer_size;
    static sr_allocator_t buffer_allocator;

    if (buffer_size < size)
    {
        if (buffer != NULL)
        {
            assert(buffer_allocator.free != NULL);
            buffer_allocator.free(buffer_allocator.data, buffer);
        }
        assert(allocator.allocate != NULL);
        buffer = (sr_fixed_t*)allocator.allocate(allocator.data, sizeof(sr_fixed_t) * size);
        buffer_size = buffer != NULL ? size : 0;
        buffer_allocator = allocator;
    }

    return buffer;
}

void render_mesh(sr_backbuffer_t* backbuffer, sr_fixed_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, sr_fixed_t sina, sr_fixed_t cosa)
{
    assert(backbuffer != NULL);
    assert(z_buffer != NULL);
    assert(camera != NULL);
    assert(mesh != NULL);

    if (sr_scissor_is_empty(backbuffer)) { return; }

    interpolation_context_t context = { z_buffer, NULL };

    // Whole elements only. The counts are in 32 bits: a mesh can have enough vertices for
    // the scratch sizes and offsets below not to fit in 16.
    const uint32_t position_entries = (uint32_t)(mesh->position_count / MESH_3D_POSITION_SIZE) * MESH_3D_POSITION_SIZE;
    const uint32_t normal_entries = (uint32_t)(mesh->normal_count / MESH_3D_NORMAL_SIZE) * MESH_3D_NORMAL_SIZE;
    if (position_entries == 0) { return; }

    const uint16_t color_size = 4;

    // The vertex size that we need to produce, ultimately needs to make sense for
    // the scanline interpolator that will be used;
    // interpolate_scanline_zrgbuv expects 1 sr_fixed_t for z, 3 for color & 2 for texcoord.
    const uint16_t projected_position_size = 3;
    const uint16_t projected_position_offset = 0;
    const uint16_t shaded_color_size = 3;
    const uint16_t shaded_color_offset = projected_position_offset + projected_position_size;
    const uint16_t texcoord0_size = 2;
    const uint16_t texcoord0_offset = shaded_color_offset + shaded_color_size;
    const uint16_t mesh_vertex_size = projected_position_size + shaded_color_size + texcoord0_size;

    // View-space positions, one assembled vertex per position and rotated normals, back
    // to back. Trading off memory for speed: every triangle that shares a position or a
    // normal reuses them.
    const uint32_t vertex_entries = position_entries / MESH_3D_POSITION_SIZE * mesh_vertex_size;
    sr_fixed_t* transformed_positions = mesh_scratch_reserve((size_t)position_entries + vertex_entries + normal_entries, backbuffer->allocator);
    if (transformed_positions == NULL) { return; }
    sr_fixed_t* vertices = transformed_positions + position_entries;
    sr_fixed_t* transformed_normals = vertices + vertex_entries;

    // Bounds of the projected positions
    sr_fixed_t min_x = SR_FIXED_MAX;
    sr_fixed_t min_y = SR_FIXED_MAX;
    sr_fixed_t max_x = -SR_FIXED_MAX;
    sr_fixed_t max_y = -SR_FIXED_MAX;

    for (uint32_t i = 0, j = 0; i < position_entries; i += MESH_3D_POSITION_SIZE, j += mesh_vertex_size)
    {
        rotate_y(&transformed_positions[i], &mesh->positions[i], sina, cosa);
        // Poor man's view matrix
        transformed_positions[i + 0] -= camera->eye[0];
        transformed_positions[i + 1] -= camera->eye[1];
        transformed_positions[i + 2] -= camera->eye[2];
        sr_fixed_t* V = &vertices[j + projected_position_offset];
        camera_project_point(V, camera, &transformed_positions[i]);
        // Interpolate 1/z scaled up for precision (see MESH_3D_ONE_OVER_Z_SHIFT).
        V[2] *= 1 << MESH_3D_ONE_OVER_Z_SHIFT;
        // Update bounds (each test on its own: a vertex can lower the minimum and still be the maximum)
        if (V[0] < min_x) { min_x = V[0]; }
        if (V[0] > max_x) { max_x = V[0]; }
        if (V[1] < min_y) { min_y = V[1]; }
        if (V[1] > max_y) { max_y = V[1]; }
    }

    // The pixels the mesh can touch: [left, right) x [top, bottom)
    int32_t left = SR_FIXED_TO_INT32(min_x);
    int32_t top = SR_FIXED_TO_INT32(min_y);
    int32_t right = SR_FIXED_TO_INT32(SR_FIXED_CEILING(max_x));
    int32_t bottom = SR_FIXED_TO_INT32(SR_FIXED_CEILING(max_y));
    if (left >= right || top >= bottom) { return; }
    // Nothing to draw if they are all outside the scissor
    if (right <= backbuffer->scissor_x0 || left > backbuffer->scissor_x1 || bottom <= backbuffer->scissor_y0 || top > backbuffer->scissor_y1) { return; }
    // The bounds can be far outside the int16_t range sr_scissor_check_rect takes. A side
    // that is outside the scissor is unchecked however far out it is, so bring each one
    // in to just outside.
    if (left < backbuffer->scissor_x0 - 1) { left = backbuffer->scissor_x0 - 1; }
    if (top < backbuffer->scissor_y0 - 1) { top = backbuffer->scissor_y0 - 1; }
    if (right > backbuffer->scissor_x1 + 2) { right = backbuffer->scissor_x1 + 2; }
    if (bottom > backbuffer->scissor_y1 + 2) { bottom = backbuffer->scissor_y1 + 2; }
    // Update bounds check mask
    uint16_t checked = sr_scissor_check_rect(backbuffer, (int16_t)left, (int16_t)top, (int16_t)(right - left), (int16_t)(bottom - top));

    for (uint32_t i = 0; i < normal_entries; i += MESH_3D_NORMAL_SIZE)
    {
        rotate_y(&transformed_normals[i], &mesh->normals[i], sina, cosa);
    }

    for (uint16_t submesh_index = 0; submesh_index < mesh->submeshes_count; ++submesh_index)
    {
        const submesh_t* submesh = &mesh->submeshes[submesh_index];
        const material_t* material = submesh->material;
        if (material == NULL) { continue; }
        context.material = material;

        sr_interpolate_scanline_t interpolate_scanline = material->diffuse_map != NULL ? &interpolate_scanline_zrgbuv : &interpolate_scanline_zrgb;

        for (uint16_t i = 0, j = 0; i < submesh->strip_lengths_count; ++i)
        {
            int strip_length = submesh->strip_lengths[i];
            assert(strip_length >= 3);

            assert(j < submesh->strips_count); const vertex_t* v0 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v1 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v2 = &submesh->strips[j];
            bool odd = false;

            for (strip_length -= 3; strip_length >= 0; --strip_length)
            {
                assert(v0->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V0_ = &transformed_positions[v0->position * MESH_3D_POSITION_SIZE];
                assert(v1->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V1_ = &transformed_positions[v1->position * MESH_3D_POSITION_SIZE];
                assert(v2->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V2_ = &transformed_positions[v2->position * MESH_3D_POSITION_SIZE];

                // Backface culling
                if (front_facing(V0_, V1_, V2_))
                {
                    assert(v0->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
                    const sr_fixed_t* N0 = &transformed_normals[v0->normal * MESH_3D_NORMAL_SIZE];
                    assert(v1->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
                    const sr_fixed_t* N1 = &transformed_normals[v1->normal * MESH_3D_NORMAL_SIZE];
                    assert(v2->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
                    const sr_fixed_t* N2 = &transformed_normals[v2->normal * MESH_3D_NORMAL_SIZE];

                    assert(v0->color * color_size < mesh->colors_count);
                    const uint8_t* C0 = &mesh->colors[v0->color * color_size];
                    assert(v1->color * color_size < mesh->colors_count);
                    const uint8_t* C1 = &mesh->colors[v1->color * color_size];
                    assert(v2->color * color_size < mesh->colors_count);
                    const uint8_t* C2 = &mesh->colors[v2->color * color_size];

                    assert(v0->texcoord0 * texcoord0_size < mesh->texcoords0_count);
                    const uint16_t* UV0 = &mesh->texcoords0[v0->texcoord0 * texcoord0_size];
                    assert(v1->texcoord0 * texcoord0_size < mesh->texcoords0_count);
                    const uint16_t* UV1 = &mesh->texcoords0[v1->texcoord0 * texcoord0_size];
                    assert(v2->texcoord0 * texcoord0_size < mesh->texcoords0_count);
                    const uint16_t* UV2 = &mesh->texcoords0[v2->texcoord0 * texcoord0_size];

                    uint32_t i0 = (uint32_t)v0->position * mesh_vertex_size;
                    uint32_t i1 = (uint32_t)v1->position * mesh_vertex_size;
                    uint32_t i2 = (uint32_t)v2->position * mesh_vertex_size;

                    // Projected position
                    assert(i0 + projected_position_offset < vertex_entries);
                    const sr_fixed_t* V0 = &vertices[i0 + projected_position_offset];
                    sr_fixed_t one_over_z0 = V0[2];
                    assert(i1 + projected_position_offset < vertex_entries);
                    const sr_fixed_t* V1 = &vertices[i1 + projected_position_offset];
                    sr_fixed_t one_over_z1 = V1[2];
                    assert(i2 + projected_position_offset < vertex_entries);
                    const sr_fixed_t* V2 = &vertices[i2 + projected_position_offset];
                    sr_fixed_t one_over_z2 = V2[2];

                    // Color (colour/z is not scaled, so it uses the unscaled 1/z)
                    assert(i0 + shaded_color_offset < vertex_entries); shade(&vertices[i0 + shaded_color_offset], light, material, N0, C0, one_over_z0 >> MESH_3D_ONE_OVER_Z_SHIFT);
                    assert(i1 + shaded_color_offset < vertex_entries); shade(&vertices[i1 + shaded_color_offset], light, material, N1, C1, one_over_z1 >> MESH_3D_ONE_OVER_Z_SHIFT);
                    assert(i2 + shaded_color_offset < vertex_entries); shade(&vertices[i2 + shaded_color_offset], light, material, N2, C2, one_over_z2 >> MESH_3D_ONE_OVER_Z_SHIFT);

                    // UV
                    assert(i0 + texcoord0_offset < vertex_entries); uv(&vertices[i0 + texcoord0_offset], UV0, one_over_z0);
                    assert(i1 + texcoord0_offset < vertex_entries); uv(&vertices[i1 + texcoord0_offset], UV1, one_over_z1);
                    assert(i2 + texcoord0_offset < vertex_entries); uv(&vertices[i2 + texcoord0_offset], UV2, one_over_z2);

                    sr_interpolate_triangle(backbuffer, checked, mesh_vertex_size, V0, V1, V2, interpolate_scanline, (sr_handle_t){ .ptr = (void*)&context });
                }

                if (++j == submesh->strips_count) { break; }
                // Tri-strip: each triangle is the previous two vertices plus the next one, with
                // every other triangle's first two swapped to keep the winding consistent:
                // s0 s1 s2, s2 s1 s3, s2 s3 s4, s4 s3 s5, ...
                if (odd) { v1 = v2; } else { v0 = v2; }
                odd = !odd;
                v2 = &submesh->strips[j];
            }
        }
    }

    #if MESH_3D_DEBUG_STRIPS || MESH_3D_DEBUG_VERTICES || MESH_3D_DEBUG_CLIP
    const sr_font_t* debug_font = proggy_clean_8pt_7b();
    (void)&debug_font;
    #endif

    #if MESH_3D_DEBUG_STRIPS
    for (uint16_t submesh_index = 0; submesh_index < mesh->submeshes_count; ++submesh_index)
    {
        const submesh_t* submesh = &mesh->submeshes[submesh_index];
        for (uint16_t i = 0, j = 0; i < submesh->strip_lengths_count; ++i)
        {
            int strip_length = submesh->strip_lengths[i];
            assert(strip_length >= 3);

            assert(j < submesh->strips_count); const vertex_t* v0 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v1 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v2 = &submesh->strips[j];
            bool odd = false;

            for (strip_length -= 3; strip_length >= 0; --strip_length)
            {
                assert(v0->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
                const sr_fixed_t* N0 = &transformed_normals[v0->normal * MESH_3D_NORMAL_SIZE];

                assert(v0->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V0 = &transformed_positions[v0->position * MESH_3D_POSITION_SIZE];

                // Backface culling
                sr_fixed_t NdotV = SR_FIXED_DOT3(N0, V0);
                if (NdotV < 0)
                {
                    assert(v1->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                    const sr_fixed_t* V1 = &transformed_positions[v1->position * MESH_3D_POSITION_SIZE];
                    assert(v2->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                    const sr_fixed_t* V2 = &transformed_positions[v2->position * MESH_3D_POSITION_SIZE];

                    sr_fixed_t V[3] = {
                        (V0[0] + V1[0] + V2[0]) / 3,
                        (V0[1] + V1[1] + V2[1]) / 3,
                        (V0[2] + V1[2] + V2[2]) / 3
                    };
                    sr_fixed_t VN[3] = { V[0] + N0[0], V[1] + N0[1], V[2] + N0[2] };
                    camera_project_point(V, camera, V);
                    camera_project_point(VN, camera, VN);

                    int16_t x0 = SR_FIXED_TO_INT32(V[0]);
                    int16_t y0 = SR_FIXED_TO_INT32(V[1]);
                    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x0 - 1, y0 - 1, 3, 3, SR_PIXEL_RED);
                    char s[16]; snprintf(s, sizeof(s), "%d/%d", i, j);
                    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(s), s, x0 + 2, y0 + 2 + debug_font->baseline, 0, 0, debug_font, SR_PIXEL_RED);

                    int16_t x1 = SR_FIXED_TO_INT32(VN[0]);
                    int16_t y1 = SR_FIXED_TO_INT32(VN[1]);
                    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x1 - 1, y1 - 1, 3, 3, SR_PIXEL_YELLOW);
                    sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, x0, y0, x1, y1, SR_PIXEL_YELLOW);
                }

                if (++j == submesh->strips_count) { break; }
                // Tri-strip: each triangle is the previous two vertices plus the next one, with
                // every other triangle's first two swapped to keep the winding consistent:
                // s0 s1 s2, s2 s1 s3, s2 s3 s4, s4 s3 s5, ...
                if (odd) { v1 = v2; } else { v0 = v2; }
                odd = !odd;
                v2 = &submesh->strips[j];
            }
        }
    }
    #endif

    #if MESH_3D_DEBUG_VERTICES
    for (uint32_t i = 0, p = position_entries / MESH_3D_POSITION_SIZE, j = 0; i < p; ++i, j += mesh_vertex_size)
    {
        sr_fixed_t* v = &vertices[j + projected_position_offset];
        int16_t x = SR_FIXED_TO_INT32(v[0]);
        int16_t y = SR_FIXED_TO_INT32(v[1]);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x - 1, y - 1, 3, 3, SR_PIXEL_WHITE);
        char s[16]; snprintf(s, sizeof(s), "%d", (int)i);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(s), s, x + 2, y + 2 + debug_font->baseline, 0, 0, debug_font, SR_PIXEL_WHITE);
    }
    #endif

    #if MESH_3D_DEBUG_CLIP
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)left, (int16_t)top, (int16_t)(right - left), (int16_t)(bottom - top), SR_PIXEL_CYAN);
    #endif
}

#endif // MESH_3D_IMPLEMENTATION
