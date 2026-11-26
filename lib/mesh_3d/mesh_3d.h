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
 *  Meshes are placed in the world by a model transform (transform_t: translation, rotation
 *  and scale), seen from a camera placed in the world the same way, perspective projected, culled
 *  (back faces, front faces or neither: material_t::culling) and rasterised with sr_interpolate_triangle(). Shading is Blinn-Phong (ambient,
 *  diffuse and specular) from a single coloured directional light, worked out per vertex
 *  (Gouraud) or once per triangle (flat, material_t::shading), with optional per-pixel
 *  modulation by a diffuse texture, perspective-correct (or affine, material_t::perspective)
 *  colour and texture interpolation, and a caller-supplied z-buffer (which holds 1/z, so that depth testing needs no
 *  per-pixel division).
 *
 *  View space is right-handed, as in OpenGL: +x right, +y up the screen, and the camera
 *  sits at the origin looking down -z, so everything drawn must end up at negative z.
 *  Front faces are counter-clockwise as seen from the camera (clockwise under a mirrored
 *  model transform, which is drawn the right way out). Triangles are clipped in
 *  view space against the camera's near plane and a guard band far around the viewport
 *  (see render_mesh()) and to the scissor as they are rasterised.
 *
 *  Single-header: define MESH_3D_IMPLEMENTATION before including this file in exactly one
 *  translation unit.
 */

// ---------------------------------------------------------------------------------------
// Configuration. Each of these can be defined before this file is included (or in the
// build flags) to change it. Define them the same way in every translation unit: the
// profiling switches change the declarations; the rest change what the implementation
// does. The fixed-point format is sr_backbuffer.h's.

/**
 *  1 (the default) to support perspective-correct interpolation of colour and texture
 *  coordinates, which each material turns on or off (material_t::perspective); 0 draws every
 *  material affine (MESH_3D_PERSPECTIVE_AFFINE), with less code.
 */
#ifndef MESH_3D_PERSPECTIVE_CORRECTION
#define MESH_3D_PERSPECTIVE_CORRECTION 1
#endif

/**
 *  How many pixels apart along a span perspective correction divides, 32 by default: colour
 *  and the texture coordinate are corrected at the ends of runs of this many pixels (from the
 *  span's start) and stepped linearly in between, as Quake did. Within a run a texture is
 *  affine, so a texel edge can land a pixel away from where correcting every pixel puts it;
 *  at 32 that doesn't show. A power of two; 1 corrects every pixel. Depth (1/z) is exact
 *  either way.
 */
#ifndef MESH_3D_PERSPECTIVE_STEP
#define MESH_3D_PERSPECTIVE_STEP 32
#endif

/**
 *  Fraction bits of the 1/z a z-buffer entry holds (see depth_t). Every depth nearer than
 *  2^(MESH_3D_DEPTH_BITS - 16) units (0.25 at 14) is stored as the nearest, and depths
 *  around z units away are told apart down to about z^2 / 2^MESH_3D_DEPTH_BITS units.
 *  Raise it for a scene whose near plane is further out. At most 22.
 */
#ifndef MESH_3D_DEPTH_BITS
#define MESH_3D_DEPTH_BITS 14
#endif

/**
 *  1 to build render_mesh() with staged profiling: it can be stopped after any stage, so that
 *  each stage's cost can be timed by difference (as the perf suite does). Define it the same
 *  way for every translation unit (in the build flags); it costs nothing when 0.
 */
#ifndef MESH_3D_PROFILE
#define MESH_3D_PROFILE 0
#endif

/**
 *  1 to build render_mesh() with counters: what it does, counted as it renders, at the cost
 *  of an addition per mesh, vertex or span and a few compares per triangle (never anything
 *  per pixel). Reset them each frame with mesh_3d_profile_counters_reset(). Define it the
 *  same way for every translation unit (in the build flags); it costs nothing when 0.
 */
#ifndef MESH_3D_PROFILE_COUNTERS
#define MESH_3D_PROFILE_COUNTERS 0
#endif

/**
 *  The most pixels each way of a triangle that mesh_3d_profile_counters_t::small_triangles
 *  counts: its setup outweighs its few pixels.
 */
#ifndef MESH_3D_PROFILE_SMALL_TRIANGLE
#define MESH_3D_PROFILE_SMALL_TRIANGLE 4
#endif

/**
 *  The fewest pixels each way of a triangle that mesh_3d_profile_counters_t::big_triangles
 *  counts: its spans outweigh its setup.
 */
#ifndef MESH_3D_PROFILE_BIG_TRIANGLE
#define MESH_3D_PROFILE_BIG_TRIANGLE 50
#endif

/**
 *  Where the scanline functions of the default depth mode go: see SR_HOT, the default. The
 *  others, and render_mesh() (per mesh and per triangle, and large), stay where code
 *  normally goes: on the ESP32 every byte in IRAM comes out of the internal RAM the frame
 *  buffer needs.
 */
#ifndef MESH_3D_HOT
#define MESH_3D_HOT SR_HOT
#endif

/**
 *  1 to draw, over what render_mesh() draws, each front-facing triangle's centre and the
 *  normal of its first vertex, labelled with its strip and vertex. Not when preparing.
 */
#ifndef MESH_3D_DEBUG_STRIPS
#define MESH_3D_DEBUG_STRIPS 0
#endif

/**
 *  1 to draw, over what render_mesh() draws, each projected position, labelled with its
 *  index. Not when preparing.
 */
#ifndef MESH_3D_DEBUG_VERTICES
#define MESH_3D_DEBUG_VERTICES 0
#endif

/**
 *  1 to draw, over what render_mesh() draws, the mesh's bounds on screen (what its clip
 *  mask is worked out from). Not when preparing.
 */
#ifndef MESH_3D_DEBUG_CLIP
#define MESH_3D_DEBUG_CLIP 0
#endif

/**
 *  How much of a mesh prepare_meshes() gives each thread: a mesh that costs at least twice
 *  this (its positions plus its strips' vertices) is split into parts of about this cost, up
 *  to MESH_3D_SPLIT_PARTS of them, which the job runner's threads prepare at the same time,
 *  so that equal meshes share the threads evenly too. 0 never splits a mesh. Default: 256.
 */
#ifndef MESH_3D_SPLIT_COST
#define MESH_3D_SPLIT_COST 256
#endif

/**
 *  The most parts prepare_meshes() splits a mesh into (see MESH_3D_SPLIT_COST), at least 2.
 *  Default: 4.
 */
#ifndef MESH_3D_SPLIT_PARTS
#define MESH_3D_SPLIT_PARTS 4
#endif

// ---------------------------------------------------------------------------------------

/**
 *  Dot product of two fixed-point 3-vectors.
 *  @param a    the first vector (array of 3 sr_fixed_t).
 *  @param b    the second vector (array of 3 sr_fixed_t).
 *  @return the dot product.
 */
#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

/**
 *  Converts a normalised [0, 1] float to the uint16_t texture coordinate format used by
 *  mesh_t::texcoords0 (0 = 0.0, 65535 = 1.0, before mesh_t::texcoords0_scale).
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
 *  A z-buffer entry: 1/z with MESH_3D_DEPTH_BITS fraction bits, saturated (larger is
 *  nearer). 1/z is linear in screen space, so it is interpolated and tested directly, and
 *  0 is the far value.
 */
typedef uint16_t depth_t;

/**
 *  material_t::depth_mode flag: draw the material's pixels without depth testing them, as
 *  M3G's CompositingMode.setDepthTestEnable(false). With depth writes still on, each pixel
 *  drawn sets the z-buffer whatever it held before.
 */
#define MESH_3D_DEPTH_TEST_OFF  0x1

/**
 *  material_t::depth_mode flag: leave the z-buffer as it is, as M3G's
 *  CompositingMode.setDepthWriteEnable(false). With both flags set the material's pixels
 *  don't touch the z-buffer at all. With only this one, the pixels are tested, but where
 *  nothing has written depth since the z-buffer was cleared they all pass without reading
 *  it (see z_buffer_t): draw what writes depth first, and a background such as a floor or
 *  walls with this flag after it, and the background only pays for depth where something
 *  is in front of it.
 */
#define MESH_3D_DEPTH_WRITE_OFF 0x2

/**
 *  material_t::texture_blend: the lit colour times the texel, the default (M3G's
 *  Texture2D.FUNC_MODULATE). A smooth triangle lit white is drawn as MESH_3D_TEXTURE_REPLACE
 *  (see MESH_3D_SHADE_SMOOTH).
 */
#define MESH_3D_TEXTURE_MODULATE 0

/**
 *  material_t::texture_blend: the texel as it is (M3G's Texture2D.FUNC_REPLACE). There is no
 *  lighting and no vertex colour, per vertex or per pixel, and only 1/z and the texture
 *  coordinate are interpolated: the cheapest textured material. Bake any lighting into the
 *  texture.
 */
#define MESH_3D_TEXTURE_REPLACE 1

/**
 *  material_t::texture_wrap: repeat the texture along u (M3G's Texture2D.WRAP_REPEAT), so
 *  that u and u + 1 sample the same texel. The texture's width must be a power of two.
 *  Without it, u is clamped to the texture's edges (WRAP_CLAMP).
 */
#define MESH_3D_TEXTURE_REPEAT_U 0x1

/**
 *  material_t::texture_wrap: repeat the texture along v, as MESH_3D_TEXTURE_REPEAT_U does
 *  along u. The texture's height must be a power of two.
 */
#define MESH_3D_TEXTURE_REPEAT_V 0x2

/**
 *  material_t::shading: light each vertex and interpolate the colours across the triangle
 *  (Gouraud shading), the default (M3G's PolygonMode.SHADE_SMOOTH). A triangle lit the same
 *  colour at all three vertices is drawn as a flat one, for less; one of a MESH_3D_TEXTURE_MODULATE material without specular lit
 *  white at all three is drawn as MESH_3D_TEXTURE_REPLACE. So unlit and vertex-coloured
 *  meshes with faces of one colour cost what flat ones do.
 */
#define MESH_3D_SHADE_SMOOTH 0

/**
 *  material_t::shading: light each triangle once, with its face normal and the colour of its
 *  last vertex (the one a strip adds), and draw it in that colour (M3G's
 *  PolygonMode.SHADE_FLAT). The mesh's normals aren't used: M3G and OpenGL light the last
 *  vertex with its own normal instead, which is the same for a mesh whose normals are per
 *  face, and lights each facet of a smooth mesh as its last vertex is rather than as the
 *  facet faces. Vertex colours aren't interpolated; for flat lighting with interpolated
 *  colours, give the mesh a normal per face and shade it smooth. Its pixels interpolate only
 *  1/z (and the texture coordinate, for a textured material), so they cost less than smooth
 *  ones; lighting a triangle costs about as much as lighting a vertex.
 */
#define MESH_3D_SHADE_FLAT 1

/**
 *  material_t::culling: draw front faces only, the default (M3G's PolygonMode.CULL_BACK).
 *  A front face is counter-clockwise as seen from the camera (see submesh_t), or clockwise
 *  under a mirrored model transform.
 */
#define MESH_3D_CULL_BACK 0

/**
 *  material_t::culling: draw back faces only (M3G's PolygonMode.CULL_FRONT), such as the
 *  inside of a closed mesh: a room from a box. A back face is lit from its own side, as if
 *  its normals were reversed.
 */
#define MESH_3D_CULL_FRONT 1

/**
 *  material_t::culling: draw both sides (M3G's PolygonMode.CULL_NONE), for surfaces with
 *  no inside, such as leaves. Each side is lit from its own side (M3G's two-sided lighting,
 *  always): a back face as if its normals were reversed. Where a strip turns from one side
 *  to the other, the vertices it shares are lit again for the other side.
 */
#define MESH_3D_CULL_NONE 2

/**
 *  material_t::perspective: interpolate colour and the texture coordinate correctly for
 *  perspective, the default (M3G's PolygonMode.setPerspectiveCorrectionEnable(true)). It
 *  costs a division every MESH_3D_PERSPECTIVE_STEP pixels along a span. Built with MESH_3D_PERSPECTIVE_CORRECTION 0, every material is
 *  drawn as MESH_3D_PERSPECTIVE_AFFINE.
 */
#define MESH_3D_PERSPECTIVE_CORRECT 0

/**
 *  material_t::perspective: interpolate colour and the texture coordinate linearly on the
 *  screen (affine), with no division per pixel: the cheapest. A texture then bends where a
 *  triangle's depth varies a lot, as on big triangles near the camera, so keep it for
 *  materials whose triangles are small or far away.
 */
#define MESH_3D_PERSPECTIVE_AFFINE 1

/**
 *  A z-buffer, cleared lazily. Each row is split into segments of 1 << segment_shift pixels,
 *  and a bit per segment says whether it has been cleared since z_buffer_clear(), which only
 *  resets those bits. A span that writes depth clears the segments it touches first; one
 *  that only tests treats a segment nobody has touched as far, without reading it. So
 *  clearing costs in proportion to the area that depth is written to, rather than the
 *  whole buffer every frame. Create it with z_buffer_create().
 */
typedef struct
{
    depth_t* depth;                 ///< width * height entries, row by row; only valid in cleared segments.
    uint32_t* cleared;              ///< One mask per row: bit s is set once segment s of the row has been cleared.
    uint16_t width;                 ///< Width in pixels (that of the backbuffer it is used with).
    uint16_t height;                ///< Height in pixels.
    uint8_t segment_shift;          ///< Segments are 1 << segment_shift pixels wide: 32 (64 bytes), or wider for rows over 1024 pixels, so that a row has at most 32.
    sr_allocator_t allocator;       ///< The allocator it came from.
} z_buffer_t;

/**
 *  Surface material.
 *
 *  Untextured: colour = (ambient + N.L * diffuse * light) * vertex colour + specular term.
 *  Textured (diffuse_map set): colour = (ambient + N.L * light) * vertex colour * texel +
 *  specular term, with the texel applied per pixel; diffuse is not used. The specular term
 *  is added after the texel (as OpenGL's GL_SEPARATE_SPECULAR_COLOR does), so that a dark
 *  texel doesn't darken the highlight: its strength is interpolated across the triangle,
 *  one more value per pixel, and multiplied by the specular colour per pixel, so a textured
 *  material with specular costs more per pixel than one without. Its specular colour times
 *  the light's is capped at 4.
 *  The specular term is Blinn-Phong's, (N.H)^shininess * specular * light, where H is
 *  halfway between the direction to the light and the direction to a viewer far away along
 *  view space's +z (as OpenGL's default, GL_LIGHT_MODEL_LOCAL_VIEWER false), and there is
 *  none where N.L <= 0. It isn't modulated by the vertex colour. light is light_t::color.
 *  The lighting is worked out per vertex (MESH_3D_SHADE_SMOOTH) or per triangle
 *  (MESH_3D_SHADE_FLAT); a MESH_3D_TEXTURE_REPLACE material isn't lit at all.
 */
typedef struct
{
    color_t ambient;                ///< Ambient colour, lit regardless of the light and modulated by the vertex colour (and texel) like diffuse.
    color_t diffuse;                ///< Diffuse colour (untextured materials only).
    color_t specular;               ///< Specular colour. { 0, 0, 0 } for none, which costs nothing (and, for a textured material, takes the cheaper pixels of one without).
    sr_fixed_t shininess;           ///< Specular exponent, rounded to a whole number from 0 to 128 (M3G's range): the larger, the smaller and sharper the highlight.
    sr_fixed_t alpha;               ///< Opacity; reserved, not used yet.
    const sr_backbuffer_t* diffuse_map; ///< Diffuse texture (a pixmap), or NULL for an untextured material. Sampled with nearest filtering, coordinates clamped to the edges or repeated (texture_wrap).
    uint8_t depth_mode;             ///< Depth buffering: MESH_3D_DEPTH_TEST_OFF and/or MESH_3D_DEPTH_WRITE_OFF, or 0 to test and write (M3G's defaults).
    uint8_t texture_blend;          ///< How the diffuse texture combines with the lit colour: MESH_3D_TEXTURE_MODULATE (0) or MESH_3D_TEXTURE_REPLACE.
    uint8_t texture_wrap;           ///< MESH_3D_TEXTURE_REPEAT_U and/or MESH_3D_TEXTURE_REPEAT_V to repeat the texture along that axis, or 0 to clamp both (M3G repeats by default).
    uint8_t shading;                ///< MESH_3D_SHADE_SMOOTH (0) or MESH_3D_SHADE_FLAT.
    uint8_t culling;                ///< Which faces are drawn: MESH_3D_CULL_BACK (0, front faces only), MESH_3D_CULL_FRONT or MESH_3D_CULL_NONE.
    uint8_t perspective;            ///< MESH_3D_PERSPECTIVE_CORRECT (0) or MESH_3D_PERSPECTIVE_AFFINE.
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
 *  A triangle whose (v1 - v0) x (v2 - v0), taken in that order, faces the camera is a front
 *  face: front faces are counter-clockwise as seen from the camera. A mirrored model
 *  transform (a negative determinant, such as one negative scale) turns them clockwise on
 *  the screen, and they are still the front faces. The material's culling picks which are
 *  drawn.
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
 *
 *  Its bounding box lets render_mesh() and prepare_mesh() reject a mesh that can't reach the
 *  scissor from the box alone, before transforming any position: one wholly behind the
 *  camera's near plane or wholly beyond one of the scissor's sides. Exported meshes have
 *  theirs; mesh_compute_bounds() works one out for a mesh built at run time.
 */
typedef struct
{
    const sr_fixed_t* positions;    ///< Model-space positions, x y z per vertex.
    uint16_t position_count;        ///< Number of entries in positions (3 per position).
    const sr_fixed_t* normals;      ///< Unit-length normals, x y z per vertex.
    uint16_t normal_count;          ///< Number of entries in normals (3 per normal).
    const uint16_t* texcoords0;     ///< Texture coordinates, u v per vertex, 0..65535 for 0..1 (see SR_NORMALIZED_FLOAT_TO_UINT16). May be NULL if no submesh has a textured material.
    uint16_t texcoords0_count;      ///< Number of entries in texcoords0 (2 per coordinate).
    sr_fixed_t texcoords0_scale;    ///< What texcoords0's range stands for, as M3G's VertexBuffer scales texture coordinates: a coordinate is texcoord * texcoords0_scale / 65536, so 0 to 65535 is 0 to (almost) the scale. 0 for SR_FIXED_1. Above 1, use texture_wrap to repeat the texture; with perspective correction, keep each coordinate times 1/z under 512.
    const uint8_t* colors;          ///< Vertex colours, r g b a per vertex, 0..255; alpha is not used.
    uint16_t colors_count;          ///< Number of entries in colors (4 per colour).
    const submesh_t* submeshes;     ///< The submeshes.
    uint16_t submeshes_count;       ///< Number of submeshes.
    sr_fixed_t bounds_centre[3];    ///< The centre of a box aligned with model space's axes that holds every position (see mesh_compute_bounds()).
    sr_fixed_t bounds_extents[3];   ///< The box's half-sizes along x, y and z; all 0 for no box, so that the mesh is never rejected before it is transformed.
} mesh_t;

/**
 *  A perspective projection, as gluPerspective() sets one up: how x and y scale with
 *  distance from the camera, plus the near and far planes. A view-space point (x, y, z),
 *  in front of the camera at negative z, lands at x_scale x / -z and y_scale y / -z across
 *  the viewport, from -1 at one edge to 1 at the other. render_mesh() clips triangles
 *  against the near plane; it keeps the far plane but doesn't use it (depth is the
 *  interpolated 1/z).
 */
typedef struct
{
    sr_fixed_t x_scale;             ///< cot(fovy / 2) / aspect: what x / -z is multiplied by.
    sr_fixed_t y_scale;             ///< cot(fovy / 2): what y / -z is multiplied by.
    sr_fixed_t near;                ///< The distance to the near plane, which render_mesh() clips triangles against.
    sr_fixed_t far;                 ///< The distance to the far plane.
} perspective_projection_t;

/**
 *  An affine transform: the top three rows of a 4x4 matrix, which takes a point p to
 *  m * p + t. As with OpenGL's matrix stack, each of transform_translate(),
 *  transform_rotate_x() (and _y, _z) and transform_scale() multiplies the transform on the
 *  right, so the last one called is the first applied to a vertex. A mesh's model transform
 *  places it in the world, and so do a camera's and a light's.
 */
typedef struct
{
    sr_fixed_t m[3][3];             ///< The linear part (rotation and scale), row-major: m[row][column].
    sr_fixed_t t[3];                ///< The translation.
} transform_t;

/**
 *  A camera: where it is in the world (its transform), a projection and the viewport it
 *  maps onto. It looks down its own -z axis, with its +y up the screen: view space is the
 *  camera's own space, so the camera's transform takes view space to world space, and its
 *  inverse (the view, which render_mesh() works out on each call) takes the world into
 *  view space.
 */
typedef struct
{
    transform_t transform;          ///< The camera's placement: its space (view space) to world space. A rotation and translation only, with no scale, so that its inverse is its transpose.
    perspective_projection_t projection; ///< The projection; see perspective_projection_init().
    sr_fixed_t half_width;          ///< Half the viewport width in pixels, as sr_fixed_t.
    sr_fixed_t half_height;         ///< Half the viewport height in pixels, as sr_fixed_t.
} camera_t;

/**
 *  A directional light, which shines down its own -z axis (as M3G's does), so that its
 *  transform's +z axis points towards it. Only the direction matters: where the light is
 *  doesn't. Its transform's identity lights the world from +z.
 */
typedef struct
{
    transform_t transform;          ///< The light's placement: only its +z axis (the third column of its linear part, normalised for each mesh) is used, as the direction towards the light.
    color_t color;                  ///< Light colour, which the diffuse and specular terms are multiplied by (not the ambient). Components over 1 (and under 128) make a brighter light.
} light_t;

/**
 *  Sets a transform to the identity.
 *  @param transform    the transform.
 */
void transform_identity(transform_t* transform);

/**
 *  Multiplies two transforms: the result applies b, then a.
 *  @param result   the product a * b; it may be a or b.
 *  @param a        the left-hand transform.
 *  @param b        the right-hand transform.
 */
void transform_multiply(transform_t* result, const transform_t* a, const transform_t* b);

/**
 *  Multiplies a transform on the right by a translation.
 *  @param transform    the transform.
 *  @param x            the translation along x.
 *  @param y            the translation along y.
 *  @param z            the translation along z.
 */
void transform_translate(transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z);

/**
 *  Multiplies a transform on the right by a rotation about the x axis, counter-clockwise
 *  when looking from +x towards the origin (y towards z), as glRotate does.
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (see sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void transform_rotate_x(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a rotation about the y axis, counter-clockwise
 *  when looking from +y towards the origin (z towards x).
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (see sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void transform_rotate_y(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a rotation about the z axis, counter-clockwise
 *  when looking from +z towards the origin (x towards y).
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (see sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void transform_rotate_z(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a scale along each axis. No factor may be 0. A
 *  negative factor mirrors the mesh, which is still drawn the right way out: its front faces
 *  are found and lit as they would be without the mirror.
 *  @param transform    the transform.
 *  @param x            the scale along x.
 *  @param y            the scale along y.
 *  @param z            the scale along z.
 */
void transform_scale(transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z);

/**
 *  Transforms a point.
 *  @param result       the transformed point (3 entries); it may be point.
 *  @param transform    the transform.
 *  @param point        the point (3 entries).
 */
void transform_point(sr_fixed_t* result, const transform_t* transform, const sr_fixed_t* point);

/**
 *  Transforms a direction: the linear part only, without the translation.
 *  @param result       the transformed direction (3 entries); it may be direction.
 *  @param transform    the transform.
 *  @param direction    the direction (3 entries).
 */
void transform_direction(sr_fixed_t* result, const transform_t* transform, const sr_fixed_t* direction);

/**
 *  Initialises a perspective projection.
 *  @param projection   the projection to initialise.
 *  @param fovy     the vertical field of view, in degrees: the angle between the top and
 *                  bottom edges of the viewport, in (0, 180).
 *  @param aspect   the viewport aspect ratio (width / height).
 *  @param near     the distance to the near plane (positive, at least 1/128): render_mesh()
 *                  clips triangles against it.
 *  @param far      the distance to the far plane (greater than near).
 *  @note render_mesh() doesn't clip against the far plane. The visible extent depends on
 *  fovy and aspect alone.
 */
void perspective_projection_init(perspective_projection_t* projection, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far);

/**
 *  Creates a z-buffer.
 *  @param width        the width in pixels: the backbuffer's.
 *  @param height       the height in pixels: the backbuffer's.
 *  @param allocator    the allocator for it: a small block for the z-buffer and its masks
 *                      (4 bytes per row), and one for the depths (2 bytes per pixel).
 *  @return the z-buffer, cleared, or NULL if it could not be allocated.
 */
z_buffer_t* z_buffer_create(uint16_t width, uint16_t height, sr_allocator_t allocator);

/**
 *  Destroys a z-buffer.
 *  @param z_buffer the z-buffer (or NULL).
 */
void z_buffer_destroy(z_buffer_t* z_buffer);

/**
 *  Resets a z-buffer to the far value: only its segment masks, as clearing is lazy (see
 *  z_buffer_t). Call once per frame, before the frame's render_mesh() calls; a frame whose
 *  meshes neither depth test nor depend on anything else doing so can skip it (see
 *  material_t::depth_mode).
 *  @param z_buffer the z-buffer.
 */
void z_buffer_clear(z_buffer_t* z_buffer);

/**
 *  Computes a mesh's bounding box (mesh_t::bounds_centre, mesh_t::bounds_extents) from its
 *  positions: the smallest box aligned with model space's axes that holds them all. For a
 *  mesh built at run time; exported meshes have theirs. Call it again if the positions
 *  change.
 *  @param mesh the mesh.
 */
void mesh_compute_bounds(mesh_t* mesh);

/**
 *  Renders a mesh placed in the world by a model transform, as seen by a camera, with
 *  perspective, culling, lighting and depth testing.
 *
 *  The mesh goes to view space by the camera's view (the inverse of its transform, a
 *  transpose) times the model transform (the modelview), worked out on each call: a few
 *  dozen multiplies, next to nine for each of the mesh's positions and normals, so there is
 *  nothing to gain from caching it. The light's direction is turned into view space with
 *  the view. Normals are transformed by the inverse transpose of the
 *  modelview's linear part, so they stay perpendicular to the surface under a non-uniform
 *  scale (and are then renormalised one by one). Under a rotation and a uniform scale the
 *  light (and the specular half vector) is turned into model space instead, once, and the
 *  mesh's own normals are lit as they are. A mesh whose materials are all
 *  MESH_3D_TEXTURE_REPLACE or MESH_3D_SHADE_FLAT needs no normals: a flat triangle is lit
 *  in view space, from the face normal culling works out.
 *
 *  A mesh whose bounding box (mesh_t::bounds_extents) lies wholly behind the near plane or
 *  wholly beyond one of the scissor's sides is rejected before anything else, from the box's
 *  centre and the modelview alone, without transforming any position.
 *
 *  Triangles are clipped in view space, before they are projected, against the camera's
 *  near plane and against a guard band 2^16 pixels from the viewport's origin, beyond
 *  which projected coordinates would no longer fit (as libximage clips against the view
 *  frustum's planes). A new vertex is interpolated along the edge from the vertex inside
 *  to the one outside, whichever triangle the edge is in, so triangles that share an edge
 *  still share the clipped edge exactly. Inside the guard band, triangles are clipped to
 *  the backbuffer's scissor as they are rasterised, a scanline at a time, which moves no
 *  vertex. Nothing is clipped against the far plane. A triangle that is clipped costs
 *  far more than one that isn't (on the ESP32 about 50 us, against a few for the rest).
 *  Meshes rendered into the same z-buffer between clears depth-test against each other,
 *  except where a material turns depth testing or writing off (material_t::depth_mode).
 *
 *  Scratch memory for transformed positions and normals is static, allocated through the
 *  backbuffer's allocator and grown to the largest mesh seen (it is released through the
 *  allocator it came from when it has to grow, and otherwise never freed). The function is
 *  not re-entrant, and it draws nothing if that allocation fails. (prepare_mesh() and
 *  prepare_meshes() use scratch memory of the triangle list's, a block per mesh.)
 *
 *  Into a banded display's backbuffer (sr_display_create()), which records, the
 *  rendering is recorded (as one sr_draw_callback(), with copies of the camera, light and
 *  model transform) and happens when the frame is presented, the whole mesh again in each
 *  band its bounding box can reach (every band, for a mesh with no box): prepare it and draw
 *  a triangle list instead to do its geometry once. Until then the mesh and the z-buffer
 *  must stay as they are.
 *
 *  @param backbuffer   the target pixmap.
 *  @param z_buffer     the z-buffer, the backbuffer's size; see z_buffer_clear().
 *  @param camera       the camera, placed in the world by its transform.
 *  @param light        the light, placed in the world by its transform.
 *  @param mesh         the mesh.
 *  @param model        the mesh's model transform: model space to world space.
 */
void render_mesh(sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model);

/**
 *  Triangles ready to rasterise: render_mesh()'s work split in two, as a GPU splits its
 *  pipeline. prepare_mesh() does the geometry stage, transforming, culling and lighting a
 *  mesh (per vertex, or per triangle for a flat material) and assembling each front-facing triangle's vertices in
 *  screen space with the attributes they interpolate, then setting it up for rasterising
 *  (sr_set_up_triangle(): its vertices sorted and its attributes' gradients worked out,
 *  in as much room as the three vertices take). draw_triangle_list() does the rest,
 *  rasterising the triangles with their materials' texturing and depth, as
 *  sr_interpolate_triangle() does with SR_TRIANGLE_RASTERIZER 1. The geometry stage can
 *  then run while the backbuffer can't be drawn into (while an asynchronous
 *  sr_display_present() is still sending it, say). A list is a sequence of segments, one per prepared mesh, each with blocks of its
 *  own grown through the list's allocator as needed (a few tens of KB in all for a scene of
 *  a few thousand vertices) and kept from frame to frame, so that meshes can be prepared at
 *  the same time (prepare_meshes()).
 *
 *  A list can also be drawn in horizontal bands of rows, on several threads at once: bands
 *  write disjoint rows of the backbuffer and the z-buffer, each drawing its triangles in
 *  the order they were prepared, so the pixels are the same however many bands or threads
 *  there are. prepare_mesh() sorts each triangle into the bands its rows can fall in (as a
 *  tiling GPU bins them), so a band only looks at its own triangles; one that crosses bands
 *  has its edges set up in each (its gradients only once). More bands than threads even
 *  out the load (the rows aren't equally costly), at the cost of setting up more edges more
 *  than once. The bands split each region of rows drawn at once: the whole scissor, or for a
 *  backbuffer drawn in bands (a banded display's) each of its bands within the scissor, so
 *  that every display band is shared between the threads and no list band crosses two.
 */
typedef struct triangle_list_t triangle_list_t;

/**
 *  Creates an empty triangle list.
 *  @param allocator    the allocator for the list and the blocks its triangles and bands are kept in.
 *  @param bands        how many bands of rows to draw each region in (at least 1): the rows
 *                      of the backbuffer's scissor when the first mesh is prepared, split
 *                      evenly; for a backbuffer drawn in bands (sr_backbuffer_band_rows(): a
 *                      banded display's), each band's rows within the scissor, split evenly. The number of
 *                      threads, or twice it to even out the load, suits either.
 *  @return the list, or NULL if it could not be allocated.
 */
triangle_list_t* triangle_list_create(sr_allocator_t allocator, uint16_t bands);

/**
 *  Destroys a triangle list.
 *  @param list the list (or NULL).
 */
void triangle_list_destroy(triangle_list_t* list);

/**
 *  Empties a triangle list without drawing it.
 *  @param list the list.
 */
void triangle_list_clear(triangle_list_t* list);

/**
 *  Prepares a mesh as render_mesh() would render it, adding its triangles to a triangle list
 *  instead of drawing them: nothing is written to the backbuffer (or the z-buffer), which
 *  only gives the scissor. Draw the list with draw_triangle_list(), into the same backbuffer
 *  and with the same scissor; until then the z-buffer, the materials and their textures
 *  must stay as they are. Triangles that don't fit when the list's block can't grow are
 *  left out. A list drawn into a banded display's backbuffer can't be prepared into again
 *  until the frame has been presented (see draw_triangle_list()).
 *  @param list         the list to add to.
 *  @param backbuffer   the target pixmap (only its scissor and allocator are used here).
 *  @param z_buffer     the z-buffer the triangles will be depth tested against.
 *  @param camera       the camera, placed in the world by its transform.
 *  @param light        the light, placed in the world by its transform.
 *  @param mesh         the mesh.
 *  @param model        the mesh's model transform: model space to world space.
 */
void prepare_mesh(triangle_list_t* list, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model);

/**
 *  A mesh and the model transform to place it with, for prepare_meshes().
 */
typedef struct
{
    const mesh_t* mesh;             ///< The mesh.
    transform_t model;              ///< Its model transform: model space to world space.
} mesh_instance_t;

/**
 *  Prepares meshes as prepare_mesh() would, one after another, but at the same time where run
 *  has the threads: each into a segment of the list of its own, with scratch memory of its
 *  own, so they are drawn in the order given, as they would be one at a time. A big mesh
 *  (see MESH_3D_SPLIT_COST) is split, so that one mesh doesn't prepare on one thread while
 *  the others wait: its positions are transformed a range at a time, then its strips are
 *  prepared a range at a time, each into a segment of its own, in order, with the same
 *  triangles in the same order as when it is prepared whole. Profiling builds
 *  (MESH_3D_PROFILE, MESH_3D_PROFILE_COUNTERS) always prepare on the calling thread.
 *  @param list         the list to add to.
 *  @param backbuffer   the target pixmap (only its scissor and allocator are used here).
 *  @param z_buffer     the z-buffer the triangles will be depth tested against.
 *  @param camera       the camera, placed in the world by its transform.
 *  @param light        the light, placed in the world by its transform.
 *  @param instances    the meshes and their model transforms, in the order to draw them.
 *  @param count        how many instances there are.
 *  @param run          runs the instances' jobs, on several threads if it has them; or NULL.
 */
void prepare_meshes(triangle_list_t* list, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run);

/**
 *  Draws a triangle list's triangles, in the order they were prepared, with the pixels
 *  render_mesh() would have drawn, then empties the list. A list with more than one band is
 *  drawn a band at a time, through run if it is given (bands then run at the same time), or
 *  in turn on the calling thread. Profiling builds (MESH_3D_PROFILE, MESH_3D_PROFILE_COUNTERS)
 *  always draw on the calling thread, as their counts aren't safe to update from several.
 *
 *  Into a banded display's backbuffer (sr_display_create()), which records, the
 *  drawing is recorded instead (as one sr_draw_callback()) and happens when the frame is
 *  presented: into each band, only the list's bands that split its rows are drawn, through
 *  run, and the list is emptied once its last row has been drawn. Until then the list must
 *  not be prepared into or drawn again, and the z-buffer, the materials and their textures
 *  must stay as they are.
 *  @param list         the list.
 *  @param backbuffer   the target pixmap the list was prepared for, with the same scissor.
 *  @param run          runs the bands' jobs, on several threads if it has them; or NULL.
 */
void draw_triangle_list(triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_run_parallel_t run);

#if MESH_3D_PROFILE
/**
 *  How far render_mesh() goes (MESH_3D_PROFILE builds only). Each stage includes the ones
 *  before it.
 */
typedef enum
{
    mesh_3d_profile_transform = 0,  ///< Transform and project the vertices and rotate the normals.
    mesh_3d_profile_assemble,       ///< Also cull the triangles and assemble (light) their vertices.
    mesh_3d_profile_rasterize,      ///< Also rasterize them, with a scanline function that does nothing.
    mesh_3d_profile_depth,          ///< Also depth test and/or write the z-buffer (as each material does), without writing pixels.
    mesh_3d_profile_full,           ///< Everything, writing the pixels too (the default).
} mesh_3d_profile_stage_t;

extern mesh_3d_profile_stage_t mesh_3d_profile_stage;   ///< The stage render_mesh() stops after.

/**
 *  The pixels the depth stage passed: those that pass the depth test or have none, which
 *  is what writing the pixels would write (MESH_3D_PROFILE builds only). It needs a count per
 *  pixel, so it is only kept in that stage. It only ever adds up; reset it between
 *  measurements.
 */
extern uint32_t mesh_3d_profile_written;
#endif

/**
 *  How many kinds of scanline function there are: what mesh_3d_profile_counters_t's
 *  scanline_pixels counts by.
 */
#define MESH_3D_SCANLINE_KINDS 7

#if MESH_3D_PROFILE_COUNTERS
/**
 *  What render_mesh() did since the counters were last reset (MESH_3D_PROFILE_COUNTERS builds
 *  only).
 */
typedef struct
{
    uint32_t meshes;            ///< render_mesh() calls.
    uint32_t meshes_culled;     ///< Of those, the meshes rejected by their bounding box, before their positions were transformed (see mesh_t::bounds_extents).
    uint32_t meshes_in_view;    ///< Of those, the meshes that weren't rejected whole (off the scissor).
    uint32_t triangles;         ///< Triangles in the strips of the meshes in view.
    uint32_t facing;            ///< Of those, the triangles that face the way their material draws (passed culling), and were drawn.
    uint32_t clipped;           ///< Of those, the triangles clipped against the near plane or the guard band (see render_mesh()).
    uint32_t small_triangles;   ///< Triangles drawn (after clipping, which can make several of one) whose bounding box on screen is at most MESH_3D_PROFILE_SMALL_TRIANGLE pixels each way.
    uint32_t big_triangles;     ///< Triangles drawn whose bounding box on screen is at least MESH_3D_PROFILE_BIG_TRIANGLE pixels each way.
    uint32_t vertices;          ///< Vertices assembled: once per strip that uses them.
    uint32_t lit_vertices;      ///< Of those, the vertices lit (those of smooth materials other than MESH_3D_TEXTURE_REPLACE).
    uint32_t specular_vertices; ///< Of those, the vertices lit with a specular term.
    uint32_t flat_triangles;    ///< Front-facing triangles lit once each (those of MESH_3D_SHADE_FLAT materials other than MESH_3D_TEXTURE_REPLACE).
    uint32_t spans;             ///< Spans drawn.
    uint32_t pixels;            ///< Pixels drawn (before any depth test).
    uint32_t textured;          ///< Of those, the pixels of textured materials.
    uint32_t untested;          ///< Of those, the pixels of materials with depth testing off.
    uint32_t untouched;         ///< Of those, the pixels a depth-testing material drew where nothing had written depth: they passed without reading the z-buffer.
    uint32_t segments_cleared;  ///< z-buffer segments cleared (see z_buffer_t).
    uint32_t scanline_pixels[MESH_3D_SCANLINE_KINDS][4]; ///< The pixels drawn by each scanline function, by [untextured, MESH_3D_TEXTURE_MODULATE, MESH_3D_TEXTURE_REPLACE, untextured flat, MESH_3D_TEXTURE_MODULATE flat, MESH_3D_TEXTURE_MODULATE with specular, MESH_3D_TEXTURE_MODULATE flat with specular][depth_mode]: a smooth triangle drawn flat or as replace (see MESH_3D_SHADE_SMOOTH) counts as one.
} mesh_3d_profile_counters_t;

extern mesh_3d_profile_counters_t mesh_3d_profile_counters; ///< The counters.

/**
 *  Resets the counters (MESH_3D_PROFILE_COUNTERS builds only); call it at the start of a frame.
 */
void mesh_3d_profile_counters_reset(void);
#endif

#ifdef  __cplusplus
}
#endif

#endif // MESH_3D_H_

#ifdef MESH_3D_IMPLEMENTATION

#include <string.h>

// 1/z, u/z and v/z are small (1/z <= 1/near, u, v <= 1), so at SR_FIXED_SHIFT precision
// their per-pixel gradients are only tens of units. Each triangle rounds its gradients
// differently, and the error builds up across a span until the two triangles of a quad
// disagree along their shared edge: a visible texture seam on the diagonal. They are
// computed and interpolated with this many extra bits instead (camera_project_point
// divides at the full precision; it doesn't scale up a rounded 1/z), and the scale is
// removed per pixel.
// The screen-space error falls with the total precision SR_FIXED_SHIFT + shift, so keep
// that at 22 bits whatever SR_FIXED_SHIFT is (8 at 18.14, 10 at 20.12): under half a
// pixel worst case for faces a few hundred pixels across. The scaled values then peak
// at 2^22 / near (~2^23.7 for a 0.3 near plane), about where colour/z already peaks,
// so slivers have the same headroom as before. Must stay below 2^31: F + shift <= ~29.
// Colour/z is already large (0..255) and is not scaled.
#define MESH_3D_ONE_OVER_Z_SHIFT (22 - SR_FIXED_SHIFT)

// Projected coordinates are limited to this (2^17 pixels either side of the origin), and
// the scaled 1/z to the same value (reached 1/128 of a unit from the eye plane with 22
// bits of precision), so that the difference of any two, and of the attribute/z values
// made from them, fits in sr_fixed_t. Triangles are clipped against the near plane (at
// least 1/128 of a unit out) and the guard band, so neither limit is reached.
#define MESH_3D_PROJECTED_MAX ((int64_t)1 << 29)

// The guard band: triangles are clipped where they project more than this from the
// viewport's origin (2^16 pixels), half the limit, so that a vertex made on its edge,
// rounded, still projects inside the limit.
#define MESH_3D_GUARD_BAND ((sr_fixed_t)(MESH_3D_PROJECTED_MAX / 2))

// The scaled 1/z of a vertex at z = 1: attributes assembled with it are not divided by z.
#define MESH_3D_ONE_OVER_Z_UNIT ((sr_fixed_t)1 << (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT))

// The z-buffer holds the interpolated 1/z (scaled by MESH_3D_ONE_OVER_Z_SHIFT) shifted
// down to MESH_3D_DEPTH_BITS fraction bits. The interpolation keeps its full precision.
#define MESH_3D_DEPTH_SHIFT (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT - MESH_3D_DEPTH_BITS)
#if MESH_3D_DEPTH_SHIFT < 0
#error "MESH_3D_DEPTH_BITS is too large"
#endif
#define MESH_3D_DEPTH_MAX 0xffffu

// Sizes of the elements of the mesh arrays, in array entries.
#define MESH_3D_POSITION_SIZE 3
#define MESH_3D_NORMAL_SIZE 3
#define MESH_3D_TEXCOORD_SIZE 2
#define MESH_3D_COLOR_SIZE 4

// The vertices handed to sr_interpolate_triangle are { x, y, 1/z, r, g, b, u, v }; an
// untextured material stops at b, so u and v are neither set up nor interpolated.
#define MESH_3D_VERTEX_Z 2
#define MESH_3D_VERTEX_COLOR 3
#define MESH_3D_VERTEX_TEXCOORD 6
#define MESH_3D_VERTEX_SIZE_ZRGB 6
#define MESH_3D_VERTEX_SIZE_ZRGBUV 8
// A MESH_3D_TEXTURE_REPLACE material's vertex: x, y, 1/z, u, v.
#define MESH_3D_VERTEX_TEXCOORD_REPLACE 3
#define MESH_3D_VERTEX_SIZE_ZUV 5
// A textured material's with specular: x, y, 1/z, r, g, b, s, u, v, where s is the specular
// term's strength, added after the texel (see shade). s follows b, so that a flat triangle's
// values that are the same at every vertex (r, g, b and s) are together.
#define MESH_3D_VERTEX_SPECULAR 6
#define MESH_3D_VERTEX_TEXCOORD_SPECULAR 7
#define MESH_3D_VERTEX_SIZE_ZRGBSUV 9
// The largest of them.
#define MESH_3D_VERTEX_SIZE_MAX MESH_3D_VERTEX_SIZE_ZRGBSUV
// A smooth vertex assembled on the stack (see assemble_vertex) of a material that corrects
// perspective has its colour (r, g, b) not divided by z after the largest of them, where
// the rasteriser doesn't read it, for emit_submesh to compare: the vertices assembled on
// the stack have room for it.
#define MESH_3D_VERTEX_UNDIVIDED MESH_3D_VERTEX_SIZE_MAX
#define MESH_3D_VERTEX_ASSEMBLED_SIZE (MESH_3D_VERTEX_SIZE_MAX + 3)

// The specular colour a scanline adds s times (interpolation_context_t::specular) has 8
// fraction bits, so that s times it has as many as a texel times the lit colour.
#if SR_FIXED_SHIFT < 8
#error "mesh_3d.h needs SR_FIXED_SHIFT of at least 8"
#endif
#define MESH_3D_SPECULAR_SHIFT 8
// Under 4: s (at most 255, with SR_FIXED_SHIFT fraction bits) times it, plus the texel's
// product, stays under 2^31.
#define MESH_3D_SPECULAR_MAX ((4 << MESH_3D_SPECULAR_SHIFT) - 1)

#if MESH_3D_DEBUG_STRIPS || MESH_3D_DEBUG_VERTICES || MESH_3D_DEBUG_CLIP
#include <stdio.h>
#include <string.h>
#endif

typedef struct
{
    z_buffer_t* z_buffer;
    const material_t* material;
    int32_t specular[3];            // For a textured material with specular: its specular colour times the light's, with MESH_3D_SPECULAR_SHIFT fraction bits, at most MESH_3D_SPECULAR_MAX.
#if MESH_3D_PROFILE_COUNTERS
    uint32_t* scanline_pixels;      // The material's mesh_3d_profile_counters_t::scanline_pixels entry.
#endif
} interpolation_context_t;

// The z-buffer entry for an interpolated (scaled) 1/z. A negative 1/z (from a vertex
// behind the eye, against the rules) saturates to the nearest depth.
static inline depth_t depth_from_one_over_z(sr_fixed_t one_over_z)
{
    uint32_t depth = (uint32_t)one_over_z >> MESH_3D_DEPTH_SHIFT;
    return (depth_t)(depth < MESH_3D_DEPTH_MAX ? depth : MESH_3D_DEPTH_MAX);
}

// Depth tests and/or writes a pixel: false if it is hidden. A pixel in front of, or level
// with, what the z-buffer holds passes. test and write are constants in each scanline
// function, so a material that turns both off doesn't touch the z-buffer.
static SR_ALWAYS_INLINE bool depth_pass(depth_t* z_buffer, sr_fixed_t one_over_z, bool test, bool write)
{
    if (!test && !write)
    {
        return true;
    }
    depth_t depth = depth_from_one_over_z(one_over_z);
    if (test && depth < *z_buffer)
    {
        return false;
    }
    if (write)
    {
        *z_buffer = depth;
    }
    return true;
}

// The bits of the z-buffer segments that the pixels [x0, x1) of a row are in.
static inline uint32_t z_buffer_segments(const z_buffer_t* z_buffer, int32_t x0, int32_t x1)
{
    const int32_t shift = z_buffer->segment_shift;
    const uint32_t first = (uint32_t)x0 >> shift;
    const uint32_t last = (uint32_t)(x1 - 1) >> shift;
    const uint32_t up_to_last = last >= 31 ? UINT32_MAX : ((uint32_t)2 << last) - 1u;
    return up_to_last & ~(((uint32_t)1 << first) - 1u);
}

// Clears the given segments of row y to the far value, each run of them with one memset,
// and marks them cleared.
static void z_buffer_clear_segments(z_buffer_t* z_buffer, int32_t y, uint32_t segments)
{
    assert(segments != 0);
    const int32_t shift = z_buffer->segment_shift;
    depth_t* row = z_buffer->depth + (size_t)z_buffer->width * (size_t)y;
    z_buffer->cleared[y] |= segments;
#if MESH_3D_PROFILE_COUNTERS
    mesh_3d_profile_counters.segments_cleared += (uint32_t)SR_POPCOUNT32(segments);
#endif
    while (segments != 0)
    {
        const int32_t first = SR_CTZ32(segments);
        const uint32_t rest = segments >> first;
        const int32_t run = ~rest == 0 ? 32 : SR_CTZ32(~rest);
        const int32_t x = (int32_t)first << shift;
        int32_t end = (int32_t)(first + run) << shift;
        if (end > z_buffer->width) { end = z_buffer->width; }
        memset(row + x, 0, sizeof(depth_t) * (size_t)(end - x));
        segments &= ~((run == 32 ? UINT32_MAX : ((uint32_t)1 << run) - 1u) << first);
    }
}

// A diffuse map's fields, read once per span into locals. Read through the material for
// every pixel, they would have to be reloaded after each pixel store: the stores are
// uint16_t, like the map's sizes, so as far as the compiler knows they could change them.
typedef struct
{
    const uint8_t* buffer;
    int32_t pitch;
    int32_t width;
    int32_t height;
    uint32_t wrap_x;                // For a repeated axis, its size in texels (a power of two) with SR_FIXED_SHIFT fraction bits, less 1: a mask that takes texels into the first tile. 0 for a clamped axis.
    uint32_t wrap_y;
} mesh_3d_texture_t;

static SR_ALWAYS_INLINE mesh_3d_texture_t texture_of(const material_t* material)
{
    const sr_backbuffer_t* diffuse_map = material->diffuse_map;
    const bool repeat_x = (material->texture_wrap & MESH_3D_TEXTURE_REPEAT_U) != 0;
    const bool repeat_y = (material->texture_wrap & MESH_3D_TEXTURE_REPEAT_V) != 0;
    assert(!repeat_x || (diffuse_map->width & (diffuse_map->width - 1)) == 0);
    assert(!repeat_y || (diffuse_map->height & (diffuse_map->height - 1)) == 0);
    const mesh_3d_texture_t map = {
        .buffer = diffuse_map->buffer,
        .pitch = diffuse_map->pitch,
        .width = diffuse_map->width,
        .height = diffuse_map->height,
        .wrap_x = repeat_x ? ((uint32_t)diffuse_map->width << SR_FIXED_SHIFT) - 1 : 0,
        .wrap_y = repeat_y ? ((uint32_t)diffuse_map->height << SR_FIXED_SHIFT) - 1 : 0
    };
    return map;
}

// The texel at x, y: the texture coordinate times the map's width and height (texels, with
// SR_FIXED_SHIFT fraction bits), clamped to the map or repeated. A repeated coordinate can
// have wrapped around 32 bits: the size is a power of two, so the mask still gives the
// right texel.
static SR_ALWAYS_INLINE sr_pixel_t sample_texels(const mesh_3d_texture_t* map, sr_fixed_t x_texels, sr_fixed_t y_texels)
{
    int32_t x;
    int32_t y;
    if (map->wrap_x != 0)
    {
        x = (int32_t)(((uint32_t)x_texels & map->wrap_x) >> SR_FIXED_SHIFT);
    }
    else
    {
        x = SR_FIXED_TO_INT32(x_texels);
        if (x < 0) { x = 0; } else if (x > map->width - 1) { x = map->width - 1; }
    }
    if (map->wrap_y != 0)
    {
        y = (int32_t)(((uint32_t)y_texels & map->wrap_y) >> SR_FIXED_SHIFT);
    }
    else
    {
        y = SR_FIXED_TO_INT32(y_texels);
        if (y < 0) { y = 0; } else if (y > map->height - 1) { y = map->height - 1; }
    }
    return *(const sr_pixel_t*)(map->buffer + map->pitch * y + sizeof(sr_pixel_t) * x);
}

// The texel at x, y in texels, as sample_texels takes them, when they are inside the map.
static SR_ALWAYS_INLINE sr_pixel_t texel_at(const mesh_3d_texture_t* map, uint32_t x_texels, uint32_t y_texels)
{
    return *(const sr_pixel_t*)(map->buffer + map->pitch * (int32_t)(y_texels >> SR_FIXED_SHIFT) + sizeof(sr_pixel_t) * (x_texels >> SR_FIXED_SHIFT));
}

// Whether an attribute that starts at start and steps by step stays within 0 to max over
// count pixels. Being linear, it does if it is at both ends, so that the pixels in between
// need no clamping. Spans are short, so this has to be cheap: with a step under 2^20 and
// fewer than 2^11 pixels the end fits in 32 bits (anything else just takes the clamped
// path), and an unsigned compare tests both bounds at once.
static SR_ALWAYS_INLINE bool span_within(sr_fixed_t start, sr_fixed_t step, int32_t count, uint32_t max)
{
    if ((uint32_t)step + (1u << 20) >= (2u << 20) || count > (1 << 11))
    {
        return false;
    }
    const uint32_t end = (uint32_t)start + (uint32_t)(count - 1) * (uint32_t)step;
    return (uint32_t)start <= max && end <= max;
}

// Whether an attribute that starts at start and steps by step (wrapping, as the scanlines
// step it) stays at 0 or more over count pixels. It does if both ends are within 0 to
// INT32_MAX, worked out without wrapping: then nothing in between wraps either.
static SR_ALWAYS_INLINE bool span_nonnegative(sr_fixed_t start, sr_fixed_t step, int32_t count)
{
    const int64_t end = (int64_t)start + (int64_t)(count - 1) * step;
    return start >= 0 && end >= 0 && end <= INT32_MAX;
}

// The most a lit colour channel can be for its value, dithered, to need no clamping: 256 less
// a step of that channel. Clamping a channel to it loses nothing: from there up, any offset
// takes it to the top value.
#define MESH_3D_COLOR_MAX(size) (SR_DITHERING ? SR_INT32_TO_FIXED(256 - (1 << (8 - (size)))) : SR_FIXED_255)
#define MESH_3D_COLOR_MAX_R MESH_3D_COLOR_MAX(sr_pixel_size_r)
#define MESH_3D_COLOR_MAX_G MESH_3D_COLOR_MAX(sr_pixel_size_g)
#define MESH_3D_COLOR_MAX_B MESH_3D_COLOR_MAX(sr_pixel_size_b)

// sr_pack_pixel_fixed, clamping each channel to at most 255 (clamp_high) and at least 0
// (clamp_low) only where asked to: channels known to be within those bounds need no
// clamping. A clamped span takes the upper bound alone where it can (see span_nonnegative):
// with the lower one too, the loop has a register too few for its counter, and GCC no
// longer turns it into a zero-overhead loop.
static SR_ALWAYS_INLINE sr_pixel_t pack_pixel(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b, bool clamp_high, bool clamp_low)
{
    // Clamped after the shift, to the channel's own range: the same as clamping to 0 to 255
    // first (as sr_pack_pixel_fixed does), with limits small enough to be immediates.
    int32_t R = r >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_r);
    int32_t G = g >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_g);
    int32_t B = b >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_b);
    if (clamp_high)
    {
        const int32_t max_r = (1 << sr_pixel_size_r) - 1;
        const int32_t max_g = (1 << sr_pixel_size_g) - 1;
        const int32_t max_b = (1 << sr_pixel_size_b) - 1;
        R = R > max_r ? max_r : R;
        G = G > max_g ? max_g : G;
        B = B > max_b ? max_b : B;
    }
    if (clamp_low)
    {
        R = R < 0 ? 0 : R;
        G = G < 0 ? 0 : G;
        B = B < 0 ? 0 : B;
    }
    const uint32_t color = ((uint32_t)R << sr_pixel_shift_r) | ((uint32_t)G << sr_pixel_shift_g) | ((uint32_t)B << sr_pixel_shift_b);
    return SR_PIXEL_FIX_BYTE_ORDER((sr_pixel_t)color);
}

// A channel of the lit colour (sr_fixed_t, 0 to 255, more where the lighting saturates)
// times a texel's channel (0 to 255), plus add, as a pixel channel of the given size. The
// texel is taken to 0 to 256 first (d + d / 128, so that 255 is 1 exactly; within half a
// unit of d * 256 / 255 everywhere), so that the product, with SR_FIXED_SHIFT + 8 fraction
// bits, only needs clamping and shifting down: no division by 255. add has as many fraction
// bits: the specular term (added after the texel) and the dither offset. With the lit
// colour within 0 to MESH_3D_COLOR_MAX of the channel's size and no specular term the sum
// is within range already, and clamp false leaves the clamping out.
static SR_ALWAYS_INLINE uint32_t modulate_channel(sr_fixed_t lit, uint32_t texel, int32_t add, int32_t size, bool clamp)
{
    const int32_t sum = lit * (int32_t)(texel + (texel >> 7)) + add;
    const int32_t top = (int32_t)255 << (SR_FIXED_SHIFT + 8);
    const int32_t clamped = !clamp ? sum : sum < 0 ? 0 : sum > top ? top : sum;
    return (uint32_t)clamped >> (SR_FIXED_SHIFT + 16 - size);
}

static SR_ALWAYS_INLINE sr_pixel_t modulate_pixel(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b, sr_pixel_t texel, int32_t add_r, int32_t add_g, int32_t add_b, bool clamp)
{
    uint8_t texel_r;
    uint8_t texel_g;
    uint8_t texel_b;
    sr_unpack_pixel(texel, &texel_r, &texel_g, &texel_b);
    const uint32_t color =
        (modulate_channel(r, texel_r, add_r, sr_pixel_size_r, clamp) << sr_pixel_shift_r) |
        (modulate_channel(g, texel_g, add_g, sr_pixel_size_g, clamp) << sr_pixel_shift_g) |
        (modulate_channel(b, texel_b, add_b, sr_pixel_size_b, clamp) << sr_pixel_shift_b);
    return SR_PIXEL_FIX_BYTE_ORDER(color);
}

// The count pixels of a span from color_buffer, which starts skip pixels before them (the
// attributes in a are the span's start's), with every attribute stepped linearly (affine). A
// pixel loop for each combination of textured, flat, specular (a textured material's, added
// after the texel, specular_color times s), depth test and depth write, all constants where
// it is inlined. A flat triangle's colour is the same at every pixel (its vertices all have
// it, not divided by z, so its gradients are 0): it is read once per span and not stepped.
// With shade false (the depth stage of MESH_3D_PROFILE) only the depth is tested and/or
// written, and the pixels that pass are counted. With SR_DITHERING, pixel i of the span
// takes the dither offset dither[i & 3] (see sr_dither_offsets); dither is unused without.
static SR_ALWAYS_INLINE void interpolate_pixels_affine(sr_pixel_t* color_buffer, depth_t* z_buffer, int32_t count, int32_t skip, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, const sr_fixed_t* dither, const material_t* material, const int32_t* specular_color, bool textured, bool replace, bool flat, bool specular, bool test, bool write, bool shade)
{
    assert(count > 0);
    assert(skip >= 0);
    // An attribute at the first pixel. skip is a constant 0 except in a split span.
    #define MESH_3D_START(i) (sr_fixed_t)((uint32_t)a[i] + (uint32_t)skip * (uint32_t)a_step[i])
    // Whether the texel coordinates x and y, stepping by x_step and y_step, stay inside the
    // map over the span; and the lit colour r, g, b within 0 to MESH_3D_COLOR_MAX_R, _G and
    // _B, so that neither it nor its dithered value needs clamping.
    #define MESH_3D_TEXELS_WITHIN() \
        (span_within((sr_fixed_t)x, (sr_fixed_t)x_step, count, ((uint32_t)map.width << SR_FIXED_SHIFT) - 1) && \
         span_within((sr_fixed_t)y, (sr_fixed_t)y_step, count, ((uint32_t)map.height << SR_FIXED_SHIFT) - 1))
    #define MESH_3D_COLOR_WITHIN() \
        (span_within(r, (sr_fixed_t)r_step, count, MESH_3D_COLOR_MAX_R) && \
         span_within(g, (sr_fixed_t)g_step, count, MESH_3D_COLOR_MAX_G) && \
         span_within(b, (sr_fixed_t)b_step, count, MESH_3D_COLOR_MAX_B))
    // Pixel i's dither offset for red and blue (0 without dithering), and for green; and the
    // same, with the SR_FIXED_SHIFT + 8 fraction bits of a modulated texel. (Taken from the
    // table: a word of four offsets rotated a byte each pixel needs none, but cost these
    // loops their zero-overhead loops on the ESP32, which made smooth spans slower.)
    #define MESH_3D_DITHER_RB(i) (SR_DITHERING ? dither[(i) & 3] : 0)
    #define MESH_3D_DITHER_G(i) (MESH_3D_DITHER_RB(i) >> SR_DITHER_GREEN_SHIFT)
    #define MESH_3D_DITHER_RB_MODULATED(i) (MESH_3D_DITHER_RB(i) * 256)
    #define MESH_3D_DITHER_G_MODULATED(i) (MESH_3D_DITHER_G(i) * 256)

    // A plain counted loop rather than an unrolled one: the Xtensa runs it with no loop
    // overhead, and with one copy of the pixel code the compiler still inlines the
    // per-pixel helpers (sampling, packing) into it.
    if (!shade)
    {
        sr_fixed_t one_over_z = MESH_3D_START(0);
        uint32_t passed = 0;
        for (int32_t i = 0; i < count; ++i, ++z_buffer, one_over_z = (sr_fixed_t)((uint32_t)one_over_z + (uint32_t)a_step[0]))
        {
            if (depth_pass(z_buffer, one_over_z, test, write)) { ++passed; }
        }
#if MESH_3D_PROFILE
        mesh_3d_profile_written += passed;
#else
        SR_UNUSED(passed);
#endif
    }
    else if (textured && replace)
    {
        // 1/z, u, v
        assert(n >= 3);
        assert(material->diffuse_map != NULL);
        const mesh_3d_texture_t map = texture_of(material);

        // The cheapest pixels: u and v step linearly, so take them to texels once per
        // span instead of at every pixel, which gives the same texels ((u + i du) w is
        // u w + i du w), and step them in locals. 1/z is stepped only for the depth
        // test or write; with neither, the compiler drops it.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = MESH_3D_START(0);
        uint32_t x = (uint32_t)MESH_3D_START(1) * (uint32_t)map.width;
        uint32_t y = (uint32_t)MESH_3D_START(2) * (uint32_t)map.height;
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        const uint32_t x_step = (uint32_t)a_step[1] * (uint32_t)map.width;
        const uint32_t y_step = (uint32_t)a_step[2] * (uint32_t)map.height;
        // A repeated axis starts in its first tile (the same texels, its size being a power
        // of two), so that a span inside one tile needs no wrapping either.
        if (map.wrap_x != 0) { x &= map.wrap_x; }
        if (map.wrap_y != 0) { y &= map.wrap_y; }

        // When x and y are inside the map at both ends of the span, no pixel needs clamping or
        // wrapping.
        if (MESH_3D_TEXELS_WITHIN())
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = texel_at(&map, x, y);
                }
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
            }
        }
        else if (map.wrap_x != 0 && span_within((sr_fixed_t)y, (sr_fixed_t)y_step, count, ((uint32_t)map.height << SR_FIXED_SHIFT) - 1))
        {
            // Only u leaves the tile it starts in (as along a run of repeated tiles), and it
            // repeats: a mask instead of clamping.
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = texel_at(&map, x & map.wrap_x, y);
                }
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
            }
        }
        else
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = sample_texels(&map, (sr_fixed_t)x, (sr_fixed_t)y);
                }
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
            }
        }
    }
    else if (textured && specular)
    {
        // 1/z, r, g, b, s, u, v: the lit colour modulated by the texel, then s times the
        // specular colour added (as OpenGL's GL_SEPARATE_SPECULAR_COLOR does), so that the
        // texel doesn't darken the highlight. A flat triangle's colour and s are the same at
        // every pixel: read once per span, and not stepped.
        assert(n >= 7);
        assert(material->diffuse_map != NULL);
        const mesh_3d_texture_t map = texture_of(material);
        const int32_t specular_r = specular_color[0];
        const int32_t specular_g = specular_color[1];
        const int32_t specular_b = specular_color[2];
        // As the textured spans below, with s stepped too.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = MESH_3D_START(0);
        sr_fixed_t r = flat ? a[1] : MESH_3D_START(1);
        sr_fixed_t g = flat ? a[2] : MESH_3D_START(2);
        sr_fixed_t b = flat ? a[3] : MESH_3D_START(3);
        sr_fixed_t s = flat ? a[4] : MESH_3D_START(4);
        uint32_t x = (uint32_t)MESH_3D_START(5) * (uint32_t)map.width;
        uint32_t y = (uint32_t)MESH_3D_START(6) * (uint32_t)map.height;
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        const uint32_t r_step = flat ? 0 : (uint32_t)a_step[1];
        const uint32_t g_step = flat ? 0 : (uint32_t)a_step[2];
        const uint32_t b_step = flat ? 0 : (uint32_t)a_step[3];
        const uint32_t s_step = flat ? 0 : (uint32_t)a_step[4];
        const uint32_t x_step = (uint32_t)a_step[5] * (uint32_t)map.width;
        const uint32_t y_step = (uint32_t)a_step[6] * (uint32_t)map.height;
        if (map.wrap_x != 0) { x &= map.wrap_x; }
        if (map.wrap_y != 0) { y &= map.wrap_y; }
        #define MESH_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step); \
            s = (sr_fixed_t)((uint32_t)s + s_step); \
            x += x_step; \
            y += y_step
        if (MESH_3D_TEXELS_WITHIN())
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = modulate_pixel(r, g, b, texel_at(&map, x, y), s * specular_r + MESH_3D_DITHER_RB_MODULATED(i), s * specular_g + MESH_3D_DITHER_G_MODULATED(i), s * specular_b + MESH_3D_DITHER_RB_MODULATED(i), true);
                }
                MESH_3D_STEP();
            }
        }
        else
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = modulate_pixel(r, g, b, sample_texels(&map, (sr_fixed_t)x, (sr_fixed_t)y), s * specular_r + MESH_3D_DITHER_RB_MODULATED(i), s * specular_g + MESH_3D_DITHER_G_MODULATED(i), s * specular_b + MESH_3D_DITHER_RB_MODULATED(i), true);
                }
                MESH_3D_STEP();
            }
        }
        #undef MESH_3D_STEP
    }
    else if (textured)
    {
        // 1/z, r, g, b, u, v
        assert(n >= 6);
        assert(material->diffuse_map != NULL);
        const mesh_3d_texture_t map = texture_of(material);

        // As for the unlit spans, with the colour stepped in locals too. The colour is linear
        // along the span as well, so when it is within 0 to 255 at both ends it is at every
        // pixel, and modulating needs no clamping either. A flat triangle's colour isn't
        // stepped at all.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = MESH_3D_START(0);
        sr_fixed_t r = flat ? a[1] : MESH_3D_START(1);
        sr_fixed_t g = flat ? a[2] : MESH_3D_START(2);
        sr_fixed_t b = flat ? a[3] : MESH_3D_START(3);
        uint32_t x = (uint32_t)MESH_3D_START(4) * (uint32_t)map.width;
        uint32_t y = (uint32_t)MESH_3D_START(5) * (uint32_t)map.height;
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        const uint32_t r_step = flat ? 0 : (uint32_t)a_step[1];
        const uint32_t g_step = flat ? 0 : (uint32_t)a_step[2];
        const uint32_t b_step = flat ? 0 : (uint32_t)a_step[3];
        const uint32_t x_step = (uint32_t)a_step[4] * (uint32_t)map.width;
        const uint32_t y_step = (uint32_t)a_step[5] * (uint32_t)map.height;
        // As for the unlit spans.
        if (map.wrap_x != 0) { x &= map.wrap_x; }
        if (map.wrap_y != 0) { y &= map.wrap_y; }
        #define MESH_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step); \
            x += x_step; \
            y += y_step
        if (MESH_3D_COLOR_WITHIN() && MESH_3D_TEXELS_WITHIN())
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = modulate_pixel(r, g, b, texel_at(&map, x, y), MESH_3D_DITHER_RB_MODULATED(i), MESH_3D_DITHER_G_MODULATED(i), MESH_3D_DITHER_RB_MODULATED(i), false);
                }
                MESH_3D_STEP();
            }
        }
        else
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = modulate_pixel(r, g, b, sample_texels(&map, (sr_fixed_t)x, (sr_fixed_t)y), MESH_3D_DITHER_RB_MODULATED(i), MESH_3D_DITHER_G_MODULATED(i), MESH_3D_DITHER_RB_MODULATED(i), true);
                }
                MESH_3D_STEP();
            }
        }
        #undef MESH_3D_STEP
    }
    else if (flat)
    {
        // 1/z, r, g, b: one colour, packed once; dithered, four, one for each offset.
        assert(n >= 4);
        SR_UNUSED(n);
        sr_fixed_t one_over_z = MESH_3D_START(0);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        if (SR_DITHERING)
        {
            // Clamped once, to 0 to MESH_3D_COLOR_MAX_R, _G and _B, so that the four need no
            // clamping.
            const sr_fixed_t r = a[1] < 0 ? 0 : a[1] > MESH_3D_COLOR_MAX_R ? MESH_3D_COLOR_MAX_R : a[1];
            const sr_fixed_t g = a[2] < 0 ? 0 : a[2] > MESH_3D_COLOR_MAX_G ? MESH_3D_COLOR_MAX_G : a[2];
            const sr_fixed_t b = a[3] < 0 ? 0 : a[3] > MESH_3D_COLOR_MAX_B ? MESH_3D_COLOR_MAX_B : a[3];
            sr_pixel_t pixels[4];
            for (int32_t i = 0; i < 4; ++i)
            {
                pixels[i] = pack_pixel(r + MESH_3D_DITHER_RB(i), g + MESH_3D_DITHER_G(i), b + MESH_3D_DITHER_RB(i), false, false);
            }
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = pixels[i & 3];
                }
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
            }
        }
        else
        {
            const sr_pixel_t pixel = pack_pixel(a[1], a[2], a[3], true, true);
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = pixel;
                }
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
            }
        }
    }
    else
    {
        // 1/z, r, g, b
        assert(n >= 4);
        // The colour stepped in locals, and packed with no clamping when it is within 0 to
        // 255 at both ends of the span.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = MESH_3D_START(0);
        sr_fixed_t r = MESH_3D_START(1);
        sr_fixed_t g = MESH_3D_START(2);
        sr_fixed_t b = MESH_3D_START(3);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        const uint32_t r_step = (uint32_t)a_step[1];
        const uint32_t g_step = (uint32_t)a_step[2];
        const uint32_t b_step = (uint32_t)a_step[3];
        #define MESH_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step)
        if (MESH_3D_COLOR_WITHIN())
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = pack_pixel(r + MESH_3D_DITHER_RB(i), g + MESH_3D_DITHER_G(i), b + MESH_3D_DITHER_RB(i), false, false);
                }
                MESH_3D_STEP();
            }
        }
        else if (span_nonnegative(r, (sr_fixed_t)r_step, count) && span_nonnegative(g, (sr_fixed_t)g_step, count) && span_nonnegative(b, (sr_fixed_t)b_step, count))
        {
            // Over 255 somewhere (where the lighting saturates), but never below 0.
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = pack_pixel(r + MESH_3D_DITHER_RB(i), g + MESH_3D_DITHER_G(i), b + MESH_3D_DITHER_RB(i), true, false);
                }
                MESH_3D_STEP();
            }
        }
        else
        {
            for (int32_t i = 0; i < count; ++i, ++color_buffer, ++z_buffer)
            {
                if (depth_pass(z_buffer, one_over_z, test, write))
                {
                    *color_buffer = pack_pixel(r + MESH_3D_DITHER_RB(i), g + MESH_3D_DITHER_G(i), b + MESH_3D_DITHER_RB(i), true, true);
                }
                MESH_3D_STEP();
            }
        }
        #undef MESH_3D_STEP
    }
    #undef MESH_3D_START
    #undef MESH_3D_TEXELS_WITHIN
    #undef MESH_3D_COLOR_WITHIN
    #undef MESH_3D_DITHER_RB
    #undef MESH_3D_DITHER_G
    #undef MESH_3D_DITHER_RB_MODULATED
    #undef MESH_3D_DITHER_G_MODULATED
}

#if (MESH_3D_PERSPECTIVE_STEP & (MESH_3D_PERSPECTIVE_STEP - 1)) != 0 || MESH_3D_PERSPECTIVE_STEP < 1
#error "MESH_3D_PERSPECTIVE_STEP must be a power of two"
#endif

// The perspective-correct values from values interpolated divided by z (values[0] is 1/z,
// scaled by MESH_3D_ONE_OVER_Z_SHIFT): from first, each times z; from first_texcoord, u/z and
// v/z, scaled like 1/z, have the scale removed too.
static SR_ALWAYS_INLINE void correct_perspective(sr_fixed_t* corrected, const sr_fixed_t* values, uint32_t first, uint32_t first_texcoord, uint32_t count)
{
    // z = 2^(SR_FIXED_SHIFT * 2 + MESH_3D_ONE_OVER_Z_SHIFT) / (1/z), with a 32-bit division
    // (the ESP32's is an instruction; a 64-bit one is a library call several times as long):
    // 2^31 over 1/z's top 16 bits, which keeps z to about 1 part in 2^14, then shifted into
    // place. 1/z is positive for anything in front of the eye; keep a stray 0 from dividing.
    const uint32_t one_over_z = values[0] < 1 ? 1u : (uint32_t)values[0];
    const int32_t bits = 32 - (int32_t)SR_CLZ32(one_over_z);
    const int32_t cut = bits > 16 ? bits - 16 : 0;
    const uint32_t quotient = ((uint32_t)1 << 31) / (one_over_z >> cut);
    const int32_t shift = SR_FIXED_SHIFT * 2 + MESH_3D_ONE_OVER_Z_SHIFT - 31 - cut;
    // Saturated where z wouldn't fit (1/z under 2^(shift + 1), far beyond any far plane).
    const sr_fixed_t z = shift < 0 ? (sr_fixed_t)(quotient >> -shift) :
        quotient >= ((uint32_t)1 << (31 - shift)) ? SR_FIXED_MAX : (sr_fixed_t)(quotient << shift);
    for (uint32_t i = first; i < count; ++i)
    {
        const sr_fixed_t value = SR_FIXED_MUL(values[i], z);
        corrected[i] = i < first_texcoord ? value : value >> MESH_3D_ONE_OVER_Z_SHIFT;
    }
}

// The count pixels of a span from color_buffer, which starts skip pixels before them (the
// attributes in a are the span's start's). With perspective, a's colour and texture coordinate
// are divided by z: they are corrected at the ends of runs of MESH_3D_PERSPECTIVE_STEP pixels
// from the span's start (so a span split by the z-buffer has the same runs as a whole one), and
// each run drawn by the affine loops, stepping linearly between its ends. 1/z steps as it does
// across the span, so depth is exact. A flat untextured triangle has nothing to correct.
// With SR_DITHERING, dither_row is the scanline's row of sr_dither_offsets, and x the first
// pixel's column.
static SR_ALWAYS_INLINE void interpolate_pixels(sr_pixel_t* color_buffer, depth_t* z_buffer, int32_t x, int32_t count, int32_t skip, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, const sr_fixed_t* dither_row, const material_t* material, const int32_t* specular_color, bool textured, bool replace, bool flat, bool specular, bool perspective, bool test, bool write, bool shade)
{
    #define MESH_3D_DITHER_FROM(column) (SR_DITHERING ? dither_row + ((column) & 3) : NULL)
    if (!perspective || !shade || (flat && !textured))
    {
        interpolate_pixels_affine(color_buffer, z_buffer, count, skip, n, a, a_step, MESH_3D_DITHER_FROM(x), material, specular_color, textured, replace, flat, specular, test, write, shade);
        return;
    }

    // 1/z; the colour (r, g, b, and s with specular) unless replace; u, v if textured. A flat
    // triangle's colour isn't divided by z, and isn't stepped.
    const uint32_t values = replace ? 3u : specular ? 7u : textured ? 6u : 4u;
    const uint32_t first_divided = flat ? (specular ? 5u : 4u) : 1u;
    const uint32_t first_texcoord = textured ? values - 2u : values;
    assert(n >= values);
    sr_fixed_t start[MESH_3D_VERTEX_SIZE_MAX - 2];      // At the run's first pixel, divided by z.
    sr_fixed_t corrected[MESH_3D_VERTEX_SIZE_MAX - 2];  // The same, corrected.
    sr_fixed_t end[MESH_3D_VERTEX_SIZE_MAX - 2];        // At the pixel after the run, divided by z,
    sr_fixed_t end_corrected[MESH_3D_VERTEX_SIZE_MAX - 2]; // and corrected.
    sr_fixed_t run[MESH_3D_VERTEX_SIZE_MAX - 2];        // The run's attributes for the affine loops,
    sr_fixed_t run_step[MESH_3D_VERTEX_SIZE_MAX - 2];   // and their steps.
    for (uint32_t i = 0; i < values; ++i)
    {
        start[i] = (sr_fixed_t)((uint32_t)a[i] + (uint32_t)skip * (uint32_t)a_step[i]);
        run[i] = a[i];
        run_step[i] = 0;
    }
    run_step[0] = a_step[0];
    correct_perspective(corrected, start, first_divided, first_texcoord, values);

    int32_t done = 0;
    while (done < count)
    {
        int32_t length = MESH_3D_PERSPECTIVE_STEP - ((skip + done) & (MESH_3D_PERSPECTIVE_STEP - 1));
        if (length > count - done) { length = count - done; }
        for (uint32_t i = 0; i < values; ++i)
        {
            end[i] = (sr_fixed_t)((uint32_t)start[i] + (uint32_t)length * (uint32_t)a_step[i]);
        }
        correct_perspective(end_corrected, end, first_divided, first_texcoord, values);
        run[0] = start[0];
        for (uint32_t i = first_divided; i < values; ++i)
        {
            const sr_fixed_t difference = end_corrected[i] - corrected[i];
            run[i] = corrected[i];
            // A whole run's divides by a constant power of two, rounded to nearest: rounded
            // towards 0, the end of a run fell up to MESH_3D_PERSPECTIVE_STEP / 4096 of a texel
            // short, which moves a texel edge a pixel where texels are wide.
            run_step[i] = length == MESH_3D_PERSPECTIVE_STEP ? (difference + MESH_3D_PERSPECTIVE_STEP / 2) >> SR_CTZ32(MESH_3D_PERSPECTIVE_STEP) : difference / length;
        }
        interpolate_pixels_affine(color_buffer + done, z_buffer + done, length, 0, n, run, run_step, MESH_3D_DITHER_FROM(x + done), material, specular_color, textured, replace, flat, specular, test, write, true);
        for (uint32_t i = 0; i < values; ++i)
        {
            start[i] = end[i];
            corrected[i] = end_corrected[i];
        }
        done += length;
    }
    #undef MESH_3D_DITHER_FROM
}

// A scanline of a material, textured or not, depth tested and/or written or not (all
// constants in each of the functions below, which it is inlined into), with the z-buffer's
// lazy clearing. A material that writes depth first clears the segments of the row its
// span touches that haven't been cleared since z_buffer_clear(). One that only tests treats
// those as far: every pixel in them passes, and they are neither read nor cleared. It draws
// the pixels x0 up to, but not including, x1 of row y. x0 and x1 are int16_t on purpose,
// though the scanline's coordinates are 32-bit: knowing that a span is shorter than 2^16
// pixels, GCC makes the pixel loops zero-overhead loops (with 32-bit bounds it counted most
// of them down with a branch, which made test_3d_scene 1-2% slower on the ESP32), for two
// sign extensions a row. __builtin_unreachable() assumptions didn't get it there.
static SR_ALWAYS_INLINE void interpolate_scanline_material(sr_backbuffer_t* backbuffer, int16_t x0, int32_t y, int16_t x1, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, bool textured, bool replace, bool flat, bool specular, bool perspective, bool test, bool write, bool shade)
{
    assert(backbuffer != NULL);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    const interpolation_context_t* context = (const interpolation_context_t*)data.ptr;
    assert(context != NULL);
    const material_t* material = context->material;
    assert(material != NULL);
    z_buffer_t* z_buffer = context->z_buffer;
    assert(z_buffer != NULL);

    const int32_t dx = x1 - x0;
    assert(dx > 0);
    assert(a != NULL);
    assert(a_step != NULL);
#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.spans;
    mesh_3d_profile_counters.pixels += (uint32_t)dx;
    if (textured) { mesh_3d_profile_counters.textured += (uint32_t)dx; }
    if (!test) { mesh_3d_profile_counters.untested += (uint32_t)dx; }
    *context->scanline_pixels += (uint32_t)dx;
#endif

    sr_pixel_t* color_buffer = (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * x0);
    depth_t* depth = z_buffer->depth + (size_t)z_buffer->width * (size_t)y + (size_t)x0;
    const sr_fixed_t* dither_row = SR_DITHERING ? sr_dither_offsets[y & 3] : NULL;

    if (!test && !write)
    {
        interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade);
        return;
    }

    const uint32_t cleared = z_buffer->cleared[y];
    const uint32_t touched = z_buffer_segments(z_buffer, x0, x1);
    const uint32_t untouched = touched & ~cleared;
    if (write)
    {
        if (untouched != 0)
        {
            z_buffer_clear_segments(z_buffer, y, untouched);
        }
        interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, test, true, shade);
    }
    else if (untouched == 0)
    {
        interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, true, false, shade);
    }
    else if (untouched == touched)
    {
        // Nothing in front: every pixel passes.
#if MESH_3D_PROFILE_COUNTERS
        mesh_3d_profile_counters.untouched += (uint32_t)dx;
#endif
        interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade);
    }
    else
    {
        // Partly in front of something: in runs of segments that have, or haven't, been
        // cleared, tested or not.
        const int32_t shift = z_buffer->segment_shift;
        int32_t x = x0;
        while (x < x1)
        {
            const bool in_cleared = ((cleared >> (x >> shift)) & 1u) != 0;
            int32_t end = x;
            do
            {
                end = ((end >> shift) + 1) << shift;
            } while (end < x1 && (((cleared >> (end >> shift)) & 1u) != 0) == in_cleared);
            if (end > x1) { end = x1; }
            const int32_t skip = x - x0;
            if (in_cleared)
            {
                interpolate_pixels(color_buffer + skip, depth + skip, x, end - x, skip, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, true, false, shade);
            }
            else
            {
#if MESH_3D_PROFILE_COUNTERS
                mesh_3d_profile_counters.untouched += (uint32_t)(end - x);
#endif
                interpolate_pixels(color_buffer + skip, depth + skip, x, end - x, skip, n, a, a_step, dither_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade);
            }
            x = end;
        }
    }
}

#define MESH_3D_SCANLINE_PARAMETERS sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data
#define MESH_3D_SCANLINE_ARGUMENTS backbuffer, (int16_t)x, y, (int16_t)(x + width), n, a, a_step, data
static MESH_3D_HOT void interpolate_scanline_zrgb(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, true, true); }
static void interpolate_scanline_zrgb_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, true, true); }
static void interpolate_scanline_zrgb_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, false, true); }
static void interpolate_scanline_zrgb_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, false, true); }
static MESH_3D_HOT void interpolate_scanline_zrgbuv(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, true, true, true); }
static void interpolate_scanline_zrgbuv_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, false, true, true); }
static void interpolate_scanline_zrgbuv_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, true, false, true); }
static void interpolate_scanline_zrgbuv_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, false, false, true); }
static void interpolate_scanline_zuv(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, true, true, true); }
static void interpolate_scanline_zuv_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, false, true, true); }
static void interpolate_scanline_zuv_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, true, false, true); }
static void interpolate_scanline_zuv_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, false, false, true); }
static void interpolate_scanline_zrgb_flat(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, true, true); }
static void interpolate_scanline_zrgb_flat_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, true, true); }
static void interpolate_scanline_zrgb_flat_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, false, true); }
static void interpolate_scanline_zrgb_flat_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, false, true); }
static void interpolate_scanline_zrgbuv_flat(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, true, true, true); }
static void interpolate_scanline_zrgbuv_flat_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, false, true, true); }
static void interpolate_scanline_zrgbuv_flat_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, true, false, true); }
static void interpolate_scanline_zrgbuv_flat_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, false, false, true); }
static void interpolate_scanline_zrgbsuv(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, true, true, true); }
static void interpolate_scanline_zrgbsuv_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, false, true, true); }
static void interpolate_scanline_zrgbsuv_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, true, false, true); }
static void interpolate_scanline_zrgbsuv_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, false, false, true); }
static void interpolate_scanline_zrgbsuv_flat(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, true, true, true); }
static void interpolate_scanline_zrgbsuv_flat_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, false, true, true); }
static void interpolate_scanline_zrgbsuv_flat_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, true, false, true); }
static void interpolate_scanline_zrgbsuv_flat_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, false, false, true); }

// The same, perspective-correct, for the kinds where that changes anything (a flat untextured
// span has only 1/z, which is interpolated as it is either way).
#if MESH_3D_PERSPECTIVE_CORRECTION
static void interpolate_scanline_zrgb_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, true, true, true); }
static void interpolate_scanline_zrgb_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, false, true, true); }
static void interpolate_scanline_zrgb_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, true, false, true); }
static void interpolate_scanline_zrgb_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, false, false, true); }
static void interpolate_scanline_zrgbuv_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, true, true, true); }
static void interpolate_scanline_zrgbuv_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, false, true, true); }
static void interpolate_scanline_zrgbuv_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, true, false, true); }
static void interpolate_scanline_zrgbuv_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, false, false, true); }
static void interpolate_scanline_zuv_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, true, true, true); }
static void interpolate_scanline_zuv_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, false, true, true); }
static void interpolate_scanline_zuv_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, true, false, true); }
static void interpolate_scanline_zuv_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, false, false, true); }
static void interpolate_scanline_zrgbuv_flat_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, true, true, true); }
static void interpolate_scanline_zrgbuv_flat_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, false, true, true); }
static void interpolate_scanline_zrgbuv_flat_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, true, false, true); }
static void interpolate_scanline_zrgbuv_flat_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, false, false, true); }
static void interpolate_scanline_zrgbsuv_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, true, true, true); }
static void interpolate_scanline_zrgbsuv_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, false, true, true); }
static void interpolate_scanline_zrgbsuv_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, true, false, true); }
static void interpolate_scanline_zrgbsuv_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, false, false, true); }
static void interpolate_scanline_zrgbsuv_flat_perspective(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, true, true, true); }
static void interpolate_scanline_zrgbsuv_flat_perspective_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, false, true, true); }
static void interpolate_scanline_zrgbsuv_flat_perspective_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, true, false, true); }
static void interpolate_scanline_zrgbsuv_flat_perspective_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, false, false, true); }
#endif
#undef MESH_3D_SCANLINE_PARAMETERS
#undef MESH_3D_SCANLINE_ARGUMENTS

// The kinds of scanline function, as interpolate_scanlines and
// mesh_3d_profile_counters_t::scanline_pixels index them.
#define MESH_3D_SCANLINE_ZRGB 0
#define MESH_3D_SCANLINE_ZRGBUV 1
#define MESH_3D_SCANLINE_ZUV 2
#define MESH_3D_SCANLINE_ZRGB_FLAT 3
#define MESH_3D_SCANLINE_ZRGBUV_FLAT 4
#define MESH_3D_SCANLINE_ZRGBSUV 5
#define MESH_3D_SCANLINE_ZRGBSUV_FLAT 6

// The scanline functions by [perspective-correct][kind][depth_mode]: affine, and with
// MESH_3D_PERSPECTIVE_CORRECTION perspective-correct.
static const sr_interpolate_scanline_t interpolate_scanlines[1 + MESH_3D_PERSPECTIVE_CORRECTION][MESH_3D_SCANLINE_KINDS][4] = {
    {
        { &interpolate_scanline_zrgb, &interpolate_scanline_zrgb_no_test, &interpolate_scanline_zrgb_no_write, &interpolate_scanline_zrgb_no_depth },
        { &interpolate_scanline_zrgbuv, &interpolate_scanline_zrgbuv_no_test, &interpolate_scanline_zrgbuv_no_write, &interpolate_scanline_zrgbuv_no_depth },
        { &interpolate_scanline_zuv, &interpolate_scanline_zuv_no_test, &interpolate_scanline_zuv_no_write, &interpolate_scanline_zuv_no_depth },
        { &interpolate_scanline_zrgb_flat, &interpolate_scanline_zrgb_flat_no_test, &interpolate_scanline_zrgb_flat_no_write, &interpolate_scanline_zrgb_flat_no_depth },
        { &interpolate_scanline_zrgbuv_flat, &interpolate_scanline_zrgbuv_flat_no_test, &interpolate_scanline_zrgbuv_flat_no_write, &interpolate_scanline_zrgbuv_flat_no_depth },
        { &interpolate_scanline_zrgbsuv, &interpolate_scanline_zrgbsuv_no_test, &interpolate_scanline_zrgbsuv_no_write, &interpolate_scanline_zrgbsuv_no_depth },
        { &interpolate_scanline_zrgbsuv_flat, &interpolate_scanline_zrgbsuv_flat_no_test, &interpolate_scanline_zrgbsuv_flat_no_write, &interpolate_scanline_zrgbsuv_flat_no_depth },
    },
#if MESH_3D_PERSPECTIVE_CORRECTION
    {
        { &interpolate_scanline_zrgb_perspective, &interpolate_scanline_zrgb_perspective_no_test, &interpolate_scanline_zrgb_perspective_no_write, &interpolate_scanline_zrgb_perspective_no_depth },
        { &interpolate_scanline_zrgbuv_perspective, &interpolate_scanline_zrgbuv_perspective_no_test, &interpolate_scanline_zrgbuv_perspective_no_write, &interpolate_scanline_zrgbuv_perspective_no_depth },
        { &interpolate_scanline_zuv_perspective, &interpolate_scanline_zuv_perspective_no_test, &interpolate_scanline_zuv_perspective_no_write, &interpolate_scanline_zuv_perspective_no_depth },
        { &interpolate_scanline_zrgb_flat, &interpolate_scanline_zrgb_flat_no_test, &interpolate_scanline_zrgb_flat_no_write, &interpolate_scanline_zrgb_flat_no_depth },
        { &interpolate_scanline_zrgbuv_flat_perspective, &interpolate_scanline_zrgbuv_flat_perspective_no_test, &interpolate_scanline_zrgbuv_flat_perspective_no_write, &interpolate_scanline_zrgbuv_flat_perspective_no_depth },
        { &interpolate_scanline_zrgbsuv_perspective, &interpolate_scanline_zrgbsuv_perspective_no_test, &interpolate_scanline_zrgbsuv_perspective_no_write, &interpolate_scanline_zrgbsuv_perspective_no_depth },
        { &interpolate_scanline_zrgbsuv_flat_perspective, &interpolate_scanline_zrgbsuv_flat_perspective_no_test, &interpolate_scanline_zrgbsuv_flat_perspective_no_write, &interpolate_scanline_zrgbsuv_flat_perspective_no_depth },
    },
#endif
};

#if MESH_3D_PROFILE_COUNTERS
mesh_3d_profile_counters_t mesh_3d_profile_counters;

void mesh_3d_profile_counters_reset(void)
{
    memset(&mesh_3d_profile_counters, 0, sizeof(mesh_3d_profile_counters));
}
#endif

#if MESH_3D_PROFILE
mesh_3d_profile_stage_t mesh_3d_profile_stage = mesh_3d_profile_full;
uint32_t mesh_3d_profile_written;

// The rasterize stage's scanline function: nothing, so that the stage times the rasterizer.
static void interpolate_scanline_none(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(backbuffer); SR_UNUSED(x); SR_UNUSED(y); SR_UNUSED(width); SR_UNUSED(n); SR_UNUSED(a); SR_UNUSED(a_step); SR_UNUSED(data);
}

// The depth stage: as each depth mode does, without shading.
#define MESH_3D_SCANLINE_PARAMETERS sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data
#define MESH_3D_SCANLINE_ARGUMENTS backbuffer, (int16_t)x, y, (int16_t)(x + width), n, a, a_step, data
static void interpolate_scanline_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, true, false); }
static void interpolate_scanline_depth_no_test(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, true, false); }
static void interpolate_scanline_depth_no_write(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, false, false); }
static void interpolate_scanline_depth_no_depth(MESH_3D_SCANLINE_PARAMETERS) { interpolate_scanline_material(MESH_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, false, false); }
#undef MESH_3D_SCANLINE_PARAMETERS
#undef MESH_3D_SCANLINE_ARGUMENTS
static const sr_interpolate_scanline_t interpolate_scanlines_depth[4] = {
    &interpolate_scanline_depth, &interpolate_scanline_depth_no_test, &interpolate_scanline_depth_no_write, &interpolate_scanline_depth_no_depth,
};
#endif

void perspective_projection_init(perspective_projection_t* projection, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far)
{
    assert(projection != NULL);
    assert(near >= SR_FIXED_1 / 128);
    assert(far > near);

    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(fovy / 2, &sina, &cosa);
    assert(sina != 0);
    assert(cosa != 0);

    // A point on the top edge of the view has y / -z = tan(fovy / 2).
    projection->y_scale = SR_FIXED_DIV(cosa, sina);
    assert(aspect != 0);
    projection->x_scale = SR_FIXED_DIV(projection->y_scale, aspect);
    projection->near = near;
    projection->far = far;
}

static inline sr_fixed_t projected_clamp(int64_t n)
{
    if (n > MESH_3D_PROJECTED_MAX) { n = MESH_3D_PROJECTED_MAX; }
    if (n < -MESH_3D_PROJECTED_MAX) { n = -MESH_3D_PROJECTED_MAX; }
    return (sr_fixed_t)n;
}

// scale * coordinate / w, plus the viewport centre, as a multiply by the scaled 1/z
// (2^(SR_FIXED_SHIFT * 2 + MESH_3D_ONE_OVER_Z_SHIFT) / w) rather than a second division.
// A product that doesn't fit the 32-bit multiply is far off-screen, and takes the division.
static inline sr_fixed_t project_coordinate(sr_fixed_t scale, sr_fixed_t coordinate, int64_t w, sr_fixed_t one_over_z, sr_fixed_t centre)
{
    const int64_t product = (int64_t)scale * coordinate;
    const int64_t n = product >> SR_FIXED_SHIFT;
    if (n < INT32_MIN || n > INT32_MAX)
    {
        return projected_clamp(product / w + centre);
    }
    const int32_t shift = SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT;
    return projected_clamp((((int64_t)(int32_t)n * one_over_z + ((int64_t)1 << (shift - 1))) >> shift) + centre);
}

// Projects a view-space point to { viewport x, viewport y, 1/z scaled by MESH_3D_ONE_OVER_Z_SHIFT }.
// 1/z comes from a single division by w at the full precision, and x and y are multiplied
// by it. A reciprocal of w with only SR_FIXED_SHIFT bits is cheaper, but its rounding
// moves a vertex by up to a pixel at z = 5 (several pixels further out), differently at
// each depth, so that vertices wobble as a mesh turns, and it leaves the 1/z used for
// depth just as coarse. Multiplying by the scaled 1/z keeps x and y within a hundredth
// of a pixel of a full division out to z = 100, with one 64-bit division per vertex
// rather than one each for x, y and 1/z.
// result may be the same array as point. scale_x and scale_y are the viewport pixels per
// unit of x / w and y / w (camera_scale_x, camera_scale_y), worked out once by the caller.
static SR_ALWAYS_INLINE sr_fixed_t camera_scale_x(const camera_t* camera) { return SR_FIXED_MUL(camera->projection.x_scale, camera->half_width); }
static SR_ALWAYS_INLINE sr_fixed_t camera_scale_y(const camera_t* camera) { return SR_FIXED_MUL(camera->projection.y_scale, camera->half_height); }

static SR_ALWAYS_INLINE void camera_project_point(sr_fixed_t* result, const camera_t* camera, sr_fixed_t scale_x, sr_fixed_t scale_y, const sr_fixed_t* point)
{
    sr_fixed_t point_x = point[0];
    sr_fixed_t point_y = point[1];
    int64_t w = -(int64_t)point[2];
    assert(w != 0);
    if (w == 0) { w = 1; }

    sr_fixed_t one_over_z = projected_clamp(((int64_t)1 << (SR_FIXED_SHIFT * 2 + MESH_3D_ONE_OVER_Z_SHIFT)) / w);
    result[0] = project_coordinate(scale_x, point_x, w, one_over_z, camera->half_width);
    // View-space +y is up, and screen y grows downwards
    result[1] = project_coordinate(-scale_y, point_y, w, one_over_z, camera->half_height);
    result[2] = one_over_z;
}

// The transform functions are written out in full rather than as loops over rows and
// columns, so that they come out straight-line whatever the compiler unrolls.

// A row of a transform's linear part times a vector, rounded to nearest, from 64-bit
// products (each term would otherwise be truncated on its own).
static inline sr_fixed_t transform_row(const sr_fixed_t* row, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    int64_t sum = (int64_t)row[0] * x + (int64_t)row[1] * y + (int64_t)row[2] * z;
    return (sr_fixed_t)((sum + ((int64_t)1 << (SR_FIXED_SHIFT - 1))) >> SR_FIXED_SHIFT);
}

void transform_identity(transform_t* transform)
{
    assert(transform != NULL);

    sr_fixed_t (*m)[3] = transform->m;
    m[0][0] = SR_FIXED_1; m[0][1] = 0;          m[0][2] = 0;
    m[1][0] = 0;          m[1][1] = SR_FIXED_1; m[1][2] = 0;
    m[2][0] = 0;          m[2][1] = 0;          m[2][2] = SR_FIXED_1;
    transform->t[0] = 0;
    transform->t[1] = 0;
    transform->t[2] = 0;
}

void transform_multiply(transform_t* result, const transform_t* a, const transform_t* b)
{
    assert(result != NULL);
    assert(a != NULL);
    assert(b != NULL);

    // Into a copy: result may be a or b.
    const sr_fixed_t (*am)[3] = a->m;
    const sr_fixed_t (*bm)[3] = b->m;
    transform_t r = { { { 0 } }, { 0 } };
    r.m[0][0] = transform_row(am[0], bm[0][0], bm[1][0], bm[2][0]);
    r.m[0][1] = transform_row(am[0], bm[0][1], bm[1][1], bm[2][1]);
    r.m[0][2] = transform_row(am[0], bm[0][2], bm[1][2], bm[2][2]);
    r.m[1][0] = transform_row(am[1], bm[0][0], bm[1][0], bm[2][0]);
    r.m[1][1] = transform_row(am[1], bm[0][1], bm[1][1], bm[2][1]);
    r.m[1][2] = transform_row(am[1], bm[0][2], bm[1][2], bm[2][2]);
    r.m[2][0] = transform_row(am[2], bm[0][0], bm[1][0], bm[2][0]);
    r.m[2][1] = transform_row(am[2], bm[0][1], bm[1][1], bm[2][1]);
    r.m[2][2] = transform_row(am[2], bm[0][2], bm[1][2], bm[2][2]);
    r.t[0] = transform_row(am[0], b->t[0], b->t[1], b->t[2]) + a->t[0];
    r.t[1] = transform_row(am[1], b->t[0], b->t[1], b->t[2]) + a->t[1];
    r.t[2] = transform_row(am[2], b->t[0], b->t[1], b->t[2]) + a->t[2];
    *result = r;
}

void transform_translate(transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    assert(transform != NULL);

    transform->t[0] += transform_row(transform->m[0], x, y, z);
    transform->t[1] += transform_row(transform->m[1], x, y, z);
    transform->t[2] += transform_row(transform->m[2], x, y, z);
}

// a0 * b0 + a1 * b1, rounded to nearest as transform_row is.
static inline sr_fixed_t fixed_dot2(sr_fixed_t a0, sr_fixed_t a1, sr_fixed_t b0, sr_fixed_t b1)
{
    int64_t sum = (int64_t)a0 * b0 + (int64_t)a1 * b1;
    return (sr_fixed_t)((sum + ((int64_t)1 << (SR_FIXED_SHIFT - 1))) >> SR_FIXED_SHIFT);
}

// Multiplies the linear part on the right by a rotation in the plane of axes a and b,
// turning a towards b: column a becomes cos * a + sin * b, column b -sin * a + cos * b.
static inline void transform_rotate_row(sr_fixed_t* row, int32_t a, int32_t b, sr_fixed_t sina, sr_fixed_t cosa)
{
    const sr_fixed_t ma = row[a];
    const sr_fixed_t mb = row[b];
    row[a] = fixed_dot2(ma, mb, cosa, sina);
    row[b] = fixed_dot2(ma, mb, -sina, cosa);
}

static inline void transform_rotate(transform_t* transform, int32_t a, int32_t b, sr_fixed_t sina, sr_fixed_t cosa)
{
    assert(transform != NULL);

    transform_rotate_row(transform->m[0], a, b, sina, cosa);
    transform_rotate_row(transform->m[1], a, b, sina, cosa);
    transform_rotate_row(transform->m[2], a, b, sina, cosa);
}

void transform_rotate_x(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { transform_rotate(transform, 1, 2, sina, cosa); }
void transform_rotate_y(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { transform_rotate(transform, 2, 0, sina, cosa); }
void transform_rotate_z(transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { transform_rotate(transform, 0, 1, sina, cosa); }

void transform_scale(transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    assert(transform != NULL);
    assert(x != 0 && y != 0 && z != 0);

    sr_fixed_t (*m)[3] = transform->m;
    m[0][0] = SR_FIXED_MUL(m[0][0], x); m[0][1] = SR_FIXED_MUL(m[0][1], y); m[0][2] = SR_FIXED_MUL(m[0][2], z);
    m[1][0] = SR_FIXED_MUL(m[1][0], x); m[1][1] = SR_FIXED_MUL(m[1][1], y); m[1][2] = SR_FIXED_MUL(m[1][2], z);
    m[2][0] = SR_FIXED_MUL(m[2][0], x); m[2][1] = SR_FIXED_MUL(m[2][1], y); m[2][2] = SR_FIXED_MUL(m[2][2], z);
}

void transform_point(sr_fixed_t* result, const transform_t* transform, const sr_fixed_t* point)
{
    assert(result != NULL);
    assert(transform != NULL);
    assert(point != NULL);

    const sr_fixed_t x = point[0];
    const sr_fixed_t y = point[1];
    const sr_fixed_t z = point[2];
    result[0] = transform_row(transform->m[0], x, y, z) + transform->t[0];
    result[1] = transform_row(transform->m[1], x, y, z) + transform->t[1];
    result[2] = transform_row(transform->m[2], x, y, z) + transform->t[2];
}

void transform_direction(sr_fixed_t* result, const transform_t* transform, const sr_fixed_t* direction)
{
    assert(result != NULL);
    assert(transform != NULL);
    assert(direction != NULL);

    const sr_fixed_t x = direction[0];
    const sr_fixed_t y = direction[1];
    const sr_fixed_t z = direction[2];
    result[0] = transform_row(transform->m[0], x, y, z);
    result[1] = transform_row(transform->m[1], x, y, z);
    result[2] = transform_row(transform->m[2], x, y, z);
}

// A bounding box's centre and extent along one axis from the positions' minimum and maximum
// along it: the centre rounded down, so that the extent reaching the maximum also reaches the
// minimum. The difference as unsigned, which can't overflow, halved.
static inline void bounds_axis(sr_fixed_t min, sr_fixed_t max, sr_fixed_t* centre, sr_fixed_t* extent)
{
    *centre = min + (sr_fixed_t)(((uint32_t)max - (uint32_t)min) >> 1);
    *extent = max - *centre;
}

void mesh_compute_bounds(mesh_t* mesh)
{
    assert(mesh != NULL);
    const uint32_t entries = (uint32_t)(mesh->position_count / MESH_3D_POSITION_SIZE) * MESH_3D_POSITION_SIZE;
    // One pass over the positions, x y z together as they are stored, from the first (none:
    // an empty box). Written out per axis, as GCC keeps a loop over the axes, with the minima
    // and maxima in memory.
    const sr_fixed_t* positions = mesh->positions;
    sr_fixed_t min_x = 0, min_y = 0, min_z = 0;
    sr_fixed_t max_x = 0, max_y = 0, max_z = 0;
    if (entries > 0)
    {
        min_x = max_x = positions[0];
        min_y = max_y = positions[1];
        min_z = max_z = positions[2];
    }
    for (uint32_t i = MESH_3D_POSITION_SIZE; i < entries; i += MESH_3D_POSITION_SIZE)
    {
        const sr_fixed_t x = positions[i];
        const sr_fixed_t y = positions[i + 1];
        const sr_fixed_t z = positions[i + 2];
        if (x < min_x) { min_x = x; }
        if (x > max_x) { max_x = x; }
        if (y < min_y) { min_y = y; }
        if (y > max_y) { max_y = y; }
        if (z < min_z) { min_z = z; }
        if (z > max_z) { max_z = z; }
    }
    bounds_axis(min_x, max_x, &mesh->bounds_centre[0], &mesh->bounds_extents[0]);
    bounds_axis(min_y, max_y, &mesh->bounds_centre[1], &mesh->bounds_extents[1]);
    bounds_axis(min_z, max_z, &mesh->bounds_centre[2], &mesh->bounds_extents[2]);
}

// The reciprocal square root of a 64-bit integer n > 0, as r and a shift such that an
// integer x divided by sqrt(n), as sr_fixed_t, is scale_by_reciprocal(x, r, shift).
// sr_maths_reciprocal_sqrt takes sr_fixed_t, so n is brought into [1, 4) (as a number
// with 2 * SR_FIXED_SHIFT fraction bits) by an even shift first: then the result keeps its
// full precision however long or short the vector is, and the shift is undone after.
static sr_fixed_t reciprocal_sqrt64(int64_t n, int32_t* shift)
{
    assert(n > 0);
    const int64_t one = (int64_t)1 << (2 * SR_FIXED_SHIFT);
    // n * 4^k in [1, 4) means 1 / sqrt(n) = 2^k / sqrt(n * 4^k): k less to shift down by.
    int32_t s = SR_FIXED_SHIFT;
    while (n < one) { n *= 4; --s; }
    while (n >= one * 4) { n >>= 2; ++s; }
    *shift = s;
    return sr_maths_reciprocal_sqrt((sr_fixed_t)(n >> SR_FIXED_SHIFT));
}

static inline sr_fixed_t scale_by_reciprocal(int64_t x, sr_fixed_t r, int32_t shift)
{
    const int64_t product = x * r;
    return (sr_fixed_t)(shift >= 0 ? product >> shift : product * ((int64_t)1 << -shift));
}

// Scales a vector to unit length; a short one (from a squashing scale) keeps its
// precision, as its squared length is kept in 64 bits (see reciprocal_sqrt64).
static void normalize3(sr_fixed_t* v)
{
    const int64_t n = (int64_t)v[0] * v[0] + (int64_t)v[1] * v[1] + (int64_t)v[2] * v[2];
    if (n == 0) { return; }
    int32_t shift;
    const sr_fixed_t r = reciprocal_sqrt64(n, &shift);
    v[0] = scale_by_reciprocal(v[0], r, shift);
    v[1] = scale_by_reciprocal(v[1], r, shift);
    v[2] = scale_by_reciprocal(v[2], r, shift);
}

static inline int64_t cofactor(const sr_fixed_t (*m)[3], int32_t i1, int32_t i2, int32_t j1, int32_t j2)
{
    return (int64_t)m[i1][j1] * m[i2][j2] - (int64_t)m[i1][j2] * m[i2][j1];
}

static inline uint64_t magnitude64(int64_t x)
{
    return x < 0 ? (uint64_t)0 - (uint64_t)x : (uint64_t)x;
}

static inline int64_t dot64(const int64_t* a, const int64_t* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// A row of cofactors divided by the square root of length2.
static inline void normal_matrix_row(sr_fixed_t* n, const int64_t* c, int64_t length2)
{
    if (length2 == 0)
    {
        n[0] = n[1] = n[2] = 0;
        return;
    }
    int32_t shift;
    const sr_fixed_t r = reciprocal_sqrt64(length2, &shift);
    n[0] = scale_by_reciprocal(c[0], r, shift);
    n[1] = scale_by_reciprocal(c[1], r, shift);
    n[2] = scale_by_reciprocal(c[2], r, shift);
}

// The matrix that takes model-space normals to view space: the inverse transpose of the
// linear part. That is the matrix of its cofactors divided by its determinant; the
// determinant only scales the normals, so the cofactors are used as they are, exact in 64
// bits, and then normalised. Under a mirrored transform (a negative determinant) they point
// inwards, which the lighting allows for (see emit_submesh).
// When the linear part is a rotation times a uniform scale s, the cofactor matrix is the
// rotation times s^2: its rows are scaled to unit length here, once. Otherwise the
// transformed normals come out of different lengths and each has to be renormalised (the
// return value).
static bool normal_matrix(sr_fixed_t n[3][3], const transform_t* transform)
{
    const sr_fixed_t (*m)[3] = transform->m;
    int64_t c[3][3] = {
        { cofactor(m, 1, 2, 1, 2), cofactor(m, 1, 2, 2, 0), cofactor(m, 1, 2, 0, 1) },
        { cofactor(m, 2, 0, 1, 2), cofactor(m, 2, 0, 2, 0), cofactor(m, 2, 0, 0, 1) },
        { cofactor(m, 0, 1, 1, 2), cofactor(m, 0, 1, 2, 0), cofactor(m, 0, 1, 0, 1) },
    };

    // Bring the largest entry under 2^30, so that the squared row lengths fit in 64 bits.
    uint64_t bits = 0;
    bits |= magnitude64(c[0][0]) | magnitude64(c[0][1]) | magnitude64(c[0][2]);
    bits |= magnitude64(c[1][0]) | magnitude64(c[1][1]) | magnitude64(c[1][2]);
    bits |= magnitude64(c[2][0]) | magnitude64(c[2][1]) | magnitude64(c[2][2]);
    if (bits == 0)
    {
        // A degenerate transform: the normals don't matter.
        transform_t identity;
        transform_identity(&identity);
        memcpy(n, identity.m, sizeof(identity.m));
        return false;
    }
    int32_t shift = 0;
    while ((bits >> shift) >= ((uint64_t)1 << 30)) { ++shift; }
    c[0][0] >>= shift; c[0][1] >>= shift; c[0][2] >>= shift;
    c[1][0] >>= shift; c[1][1] >>= shift; c[1][2] >>= shift;
    c[2][0] >>= shift; c[2][1] >>= shift; c[2][2] >>= shift;
    const int64_t length2[3] = { dot64(c[0], c[0]), dot64(c[1], c[1]), dot64(c[2], c[2]) };

    // A rotation times a uniform scale: rows of the same length, at right angles, to
    // within the rounding of the transform's entries.
    const uint64_t tolerance = (uint64_t)length2[0] >> 7;
    const bool uniform =
        magnitude64(length2[1] - length2[0]) <= tolerance &&
        magnitude64(length2[2] - length2[0]) <= tolerance &&
        magnitude64(dot64(c[0], c[1])) <= tolerance &&
        magnitude64(dot64(c[1], c[2])) <= tolerance &&
        magnitude64(dot64(c[2], c[0])) <= tolerance;

    // Uniform: each row to unit length. Otherwise all rows by the longest, which keeps
    // the normals' directions and their entries in range until they are renormalised.
    int64_t longest = length2[0];
    if (length2[1] > longest) { longest = length2[1]; }
    if (length2[2] > longest) { longest = length2[2]; }
    normal_matrix_row(n[0], c[0], uniform ? length2[0] : longest);
    normal_matrix_row(n[1], c[1], uniform ? length2[1] : longest);
    normal_matrix_row(n[2], c[2], uniform ? length2[2] : longest);
    return !uniform;
}

// A submesh's lighting: the light as its normals are lit (in view space for a flat
// material, whose face normals are in view space; otherwise in the mesh's lit space, see
// mesh_3d_begin) with the material's colours multiplied by the light's, worked out once per
// submesh rather than per vertex.
typedef struct
{
    sr_fixed_t direction[3];        // Towards the light: L.
    sr_fixed_t half[3];             // Halfway between L and the viewer (view space's +z): H.
    color_t ambient;                // The material's ambient.
    color_t diffuse;                // The material's diffuse (white for a textured material) times the light's colour.
    color_t specular;               // The material's specular times the light's colour, times 255 (the vertex colour's range); an untextured material's only (a textured one's is the scanline's: interpolation_context_t::specular).
    uint32_t shininess;             // The material's, as a whole number.
    uint32_t texcoord;              // Where a vertex's texture coordinate goes: MESH_3D_VERTEX_TEXCOORD, or after s (MESH_3D_VERTEX_TEXCOORD_SPECULAR).
    bool textured;                  // Whether the material has a diffuse map, which diffuse is then the light's colour for.
    bool specular_on;               // Whether specular isn't { 0, 0, 0 }.
} mesh_3d_lighting_t;

// The submesh's lighting for a material, from the light's direction and half vector (as the
// material's normals are lit) and colour.
static void lighting_of(mesh_3d_lighting_t* lighting, const material_t* material, const sr_fixed_t* direction, const sr_fixed_t* half, const color_t* color)
{
    for (int32_t i = 0; i < 3; ++i)
    {
        lighting->direction[i] = direction[i];
        lighting->half[i] = half[i];
    }
    lighting->ambient = material->ambient;
    lighting->textured = material->diffuse_map != NULL;
    // shade multiplies a textured material's in 32 bits.
    assert(!lighting->textured || (color->r < SR_INT32_TO_FIXED(128) && color->g < SR_INT32_TO_FIXED(128) && color->b < SR_INT32_TO_FIXED(128)));
    const color_t diffuse = material->diffuse_map != NULL ? (color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } : material->diffuse;
    lighting->diffuse.r = SR_FIXED_MUL(diffuse.r, color->r);
    lighting->diffuse.g = SR_FIXED_MUL(diffuse.g, color->g);
    lighting->diffuse.b = SR_FIXED_MUL(diffuse.b, color->b);
    lighting->specular.r = SR_FIXED_MUL(material->specular.r, color->r) * 255;
    lighting->specular.g = SR_FIXED_MUL(material->specular.g, color->g) * 255;
    lighting->specular.b = SR_FIXED_MUL(material->specular.b, color->b) * 255;
    lighting->specular_on = material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0;
    lighting->texcoord = lighting->textured && lighting->specular_on ? MESH_3D_VERTEX_TEXCOORD_SPECULAR : MESH_3D_VERTEX_TEXCOORD;
    sr_fixed_t shininess = (material->shininess + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT;
    lighting->shininess = shininess < 0 ? 0u : shininess > 128 ? 128u : (uint32_t)shininess;
}

// The specular colour a textured material's scanlines add s times
// (interpolation_context_t::specular): the material's times the light's. Not inlined: it is
// only for textured materials with specular, once per submesh.
static SR_NOINLINE void specular_color_of(int32_t* specular, const material_t* material, const color_t* light)
{
    const sr_fixed_t products[3] = {
        SR_FIXED_MUL(material->specular.r, light->r),
        SR_FIXED_MUL(material->specular.g, light->g),
        SR_FIXED_MUL(material->specular.b, light->b),
    };
    for (int32_t i = 0; i < 3; ++i)
    {
        const int32_t value = products[i] >> (SR_FIXED_SHIFT - MESH_3D_SPECULAR_SHIFT);
        specular[i] = value < 0 ? 0 : value > MESH_3D_SPECULAR_MAX ? MESH_3D_SPECULAR_MAX : value;
    }
}

// x^n, for x from 0 to 1, by squaring: at most 15 multiplies for n up to 128.
static inline sr_fixed_t power_of_unit(sr_fixed_t x, uint32_t n)
{
    if (x > SR_FIXED_1) { x = SR_FIXED_1; }
    sr_fixed_t result = SR_FIXED_1;
    while (n != 0)
    {
        if ((n & 1u) != 0) { result = SR_FIXED_MUL(result, x); }
        n >>= 1;
        if (n != 0) { x = SR_FIXED_MUL(x, x); }
    }
    return result;
}

// A vertex's (or a flat triangle's) lit colour, 0 to 255 (more where the lighting
// saturates), divided by z as one_over_z has it if perspective (see corrects_perspective):
// one_over_z is scaled by MESH_3D_ONE_OVER_Z_SHIFT; colour/z is not, so the scale is
// removed here. specular is a
// constant where it is inlined: the lighting's specular_on (see shade_vertex). A textured
// material's specular term is added after the texel, per pixel, so it isn't added here: the
// highlight's strength s ((N.H)^shininess, 0 to 255) goes into color[3] instead, divided by
// z likewise, and the scanline adds s times the specular colour. With undivided and
// perspective, the colour not divided by z goes where a vertex's MESH_3D_VERTEX_UNDIVIDED
// is, as color is that vertex's colour.
static SR_ALWAYS_INLINE void shade(sr_fixed_t *color, const mesh_3d_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, bool specular, bool undivided)
{
    sr_fixed_t NdotL = SR_FIXED_DOT3(N, lighting->direction);
    if (NdotL < 0) NdotL = 0;

    // Ambient and diffuse are modulated by the vertex colour (as with OpenGL's
    // GL_COLOR_MATERIAL in its default GL_AMBIENT_AND_DIFFUSE mode, and the PS1's GTE).
    sr_fixed_t r = lighting->ambient.r * rgba[0];
    sr_fixed_t g = lighting->ambient.g * rgba[1];
    sr_fixed_t b = lighting->ambient.b * rgba[2];
    if (lighting->textured)
    {
        // Diffuse is coming from a texture: light the vertex colour here, and the whole of it
        // (ambient included) is modulated by the texel per pixel. The light's colour is under
        // 128 (lighting_of), so N.L times it fits in 32 bits.
        r += ((NdotL * lighting->diffuse.r) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[0];
        g += ((NdotL * lighting->diffuse.g) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[1];
        b += ((NdotL * lighting->diffuse.b) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[2];
    }
    else
    {
        r += SR_FIXED_MUL(NdotL, lighting->diffuse.r * rgba[0]);
        g += SR_FIXED_MUL(NdotL, lighting->diffuse.g * rgba[1]);
        b += SR_FIXED_MUL(NdotL, lighting->diffuse.b * rgba[2]);
    }

    // Blinn-Phong's specular term, only on the side facing the light, and not modulated by
    // the vertex colour.
    sr_fixed_t s = 0;
    if (specular && NdotL > 0)
    {
        const sr_fixed_t NdotH = SR_FIXED_DOT3(N, lighting->half);
        if (NdotH > 0)
        {
            const sr_fixed_t factor = power_of_unit(NdotH, lighting->shininess);
            if (lighting->textured)
            {
                s = factor * 255;
            }
            else
            {
                r += SR_FIXED_MUL(factor, lighting->specular.r);
                g += SR_FIXED_MUL(factor, lighting->specular.g);
                b += SR_FIXED_MUL(factor, lighting->specular.b);
            }
        }
    }

    if (perspective)
    {
        if (undivided)
        {
            color[MESH_3D_VERTEX_UNDIVIDED - MESH_3D_VERTEX_COLOR] = r;
            color[MESH_3D_VERTEX_UNDIVIDED + 1 - MESH_3D_VERTEX_COLOR] = g;
            color[MESH_3D_VERTEX_UNDIVIDED + 2 - MESH_3D_VERTEX_COLOR] = b;
        }
        r = (sr_fixed_t)(((int64_t)r * one_over_z) >> (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT));
        g = (sr_fixed_t)(((int64_t)g * one_over_z) >> (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT));
        b = (sr_fixed_t)(((int64_t)b * one_over_z) >> (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT));
        s = (sr_fixed_t)(((int64_t)s * one_over_z) >> (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT));
    }
    color[0] = r;
    color[1] = g;
    color[2] = b;
    if (specular && lighting->textured)
    {
        color[3] = s;
    }
}

// shade with a specular term. Not inlined: few materials have one, and with it in the
// vertex assembly every vertex was slower (its colour no longer fitted in registers).
static SR_NOINLINE void shade_specular(sr_fixed_t *color, const mesh_3d_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, bool undivided)
{
    shade(color, lighting, N, rgba, one_over_z, perspective, true, undivided);
}

// shade, with a specular term if the lighting has one.
static SR_ALWAYS_INLINE void shade_vertex(sr_fixed_t *color, const mesh_3d_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, bool undivided)
{
    if (lighting->specular_on)
    {
        shade_specular(color, lighting, N, rgba, one_over_z, perspective, undivided);
    }
    else
    {
        shade(color, lighting, N, rgba, one_over_z, perspective, false, undivided);
    }
}

// A texture coordinate, divided by z if perspective: one_over_z is scaled by
// MESH_3D_ONE_OVER_Z_SHIFT, so u/z and v/z come out scaled too. scale is
// mesh_t::texcoords0_scale's (SR_FIXED_1 for 0).
static inline void uv(sr_fixed_t *uv, const uint16_t* texcoord, sr_fixed_t scale, sr_fixed_t one_over_z, bool perspective)
{
    sr_fixed_t u;
    sr_fixed_t v;
    if (scale == SR_FIXED_1)
    {
        u = (sr_fixed_t)(*texcoord++) >> (16 - SR_FIXED_SHIFT);
        v = (sr_fixed_t)(*texcoord) >> (16 - SR_FIXED_SHIFT);
    }
    else
    {
        u = (sr_fixed_t)(((int64_t)*texcoord++ * scale) >> 16);
        v = (sr_fixed_t)(((int64_t)*texcoord * scale) >> 16);
    }
    if (perspective)
    {
        u = SR_FIXED_MUL(u, one_over_z);
        v = SR_FIXED_MUL(v, one_over_z);
    }
    *uv++ = u;
    *uv   = v;
}

// Which way the triangle's (V1 - V0) x (V2 - V0) faces: negative towards the camera (the eye
// is at the origin of view space), counter-clockwise on the screen; positive away from it,
// clockwise; 0 for a degenerate triangle (a strip's turn) or one seen edge-on, which neither
// side draws. The products are kept whole: rounding each one to sr_fixed_t first
// leaves nothing but noise of the normal of a small triangle, which then gets culled or
// kept at random. Edge vectors are assumed to fit in sr_fixed_t, so every product is a
// 32x32 -> 64-bit multiply, which is much cheaper than a 64x64 one on the ESP32-S3.
// normal gets that cross product, scaled down to fit in sr_fixed_t (not to unit length):
// the face normal, which faces the camera for a counter-clockwise triangle.
static inline int64_t facing_normal(const sr_fixed_t* V0, const sr_fixed_t* V1, const sr_fixed_t* V2, sr_fixed_t* normal)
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
        const int32_t shift = 34 - SR_CLZ64(bits);
        N[0] = ((N[0] >> (shift - 1)) + 1) >> 1;
        N[1] = ((N[1] >> (shift - 1)) + 1) >> 1;
        N[2] = ((N[2] >> (shift - 1)) + 1) >> 1;
    }

    normal[0] = (sr_fixed_t)N[0];
    normal[1] = (sr_fixed_t)N[1];
    normal[2] = (sr_fixed_t)N[2];
    return (int64_t)(int32_t)N[0] * V0[0] + (int64_t)(int32_t)N[1] * V0[1] + (int64_t)(int32_t)N[2] * V0[2];
}

// facing_normal's sides, as bits: MESH_3D_SIDE_CCW for a triangle counter-clockwise on the
// screen, MESH_3D_SIDE_CW for a clockwise one, 0 for neither.
#define MESH_3D_SIDE_CCW 1u
#define MESH_3D_SIDE_CW 2u

static inline uint32_t facing_side(int64_t facing)
{
    return facing < 0 ? MESH_3D_SIDE_CCW : facing > 0 ? MESH_3D_SIDE_CW : 0u;
}

// The sides of the screen a material's triangles are drawn on (MESH_3D_SIDE_CCW and/or
// MESH_3D_SIDE_CW): its front faces' (counter-clockwise, or clockwise under a mirrored
// transform), its back faces' or both, by its culling.
static inline uint32_t culling_sides(const material_t* material, bool mirrored)
{
    const uint32_t front = mirrored ? MESH_3D_SIDE_CW : MESH_3D_SIDE_CCW;
    return material->culling == MESH_3D_CULL_NONE ? (MESH_3D_SIDE_CCW | MESH_3D_SIDE_CW) :
        material->culling == MESH_3D_CULL_FRONT ? (front ^ (MESH_3D_SIDE_CCW | MESH_3D_SIDE_CW)) : front;
}

// Whether a material's colour and texture coordinate are corrected for perspective: divided
// by z per vertex and multiplied by it per pixel. Never without MESH_3D_PERSPECTIVE_CORRECTION.
static inline bool corrects_perspective(const material_t* material)
{
    return MESH_3D_PERSPECTIVE_CORRECTION && material->perspective == MESH_3D_PERSPECTIVE_CORRECT;
}

// Fills in a vertex for sr_interpolate_triangle: the projected position, the lit colour
// (except for a flat material, whose triangles are lit one at a time: see flat_color) and,
// for a textured material, the texture coordinate; a smooth material's colour not divided
// by z after them if it corrects perspective (MESH_3D_VERTEX_UNDIVIDED: vertex has room
// for MESH_3D_VERTEX_ASSEMBLED_SIZE). The normals are in the light's space:
// view space, or model space (see render_mesh).
static SR_ALWAYS_INLINE void assemble_attributes(sr_fixed_t* vertex, const vertex_t* v, const mesh_t* mesh, const sr_fixed_t* normals, const mesh_3d_lighting_t* lighting, const material_t* material, sr_fixed_t one_over_z);

static SR_NOINLINE void assemble_vertex(sr_fixed_t* vertex, const vertex_t* v, const mesh_t* mesh, const sr_fixed_t* projected_positions, const sr_fixed_t* normals, const mesh_3d_lighting_t* lighting, const material_t* material)
{
#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.vertices;
    if (!(material->diffuse_map != NULL && material->texture_blend == MESH_3D_TEXTURE_REPLACE) && material->shading != MESH_3D_SHADE_FLAT)
    {
        ++mesh_3d_profile_counters.lit_vertices;
        if (lighting->specular_on) { ++mesh_3d_profile_counters.specular_vertices; }
    }
#endif
    assert(v->position * MESH_3D_POSITION_SIZE < mesh->position_count);
    const sr_fixed_t* V = &projected_positions[v->position * MESH_3D_POSITION_SIZE];
    sr_fixed_t one_over_z = V[MESH_3D_VERTEX_Z];
    vertex[0] = V[0];
    vertex[1] = V[1];
    vertex[MESH_3D_VERTEX_Z] = one_over_z;
    assemble_attributes(vertex, v, mesh, normals, lighting, material, one_over_z);
}

// A vertex's attributes (vertex[MESH_3D_VERTEX_Z + 1] on), divided by z as one_over_z (scaled
// by MESH_3D_ONE_OVER_Z_SHIFT) has it if the material corrects perspective: with
// MESH_3D_ONE_OVER_Z_UNIT, not divided at all.
static SR_ALWAYS_INLINE void assemble_attributes(sr_fixed_t* vertex, const vertex_t* v, const mesh_t* mesh, const sr_fixed_t* normals, const mesh_3d_lighting_t* lighting, const material_t* material, sr_fixed_t one_over_z)
{
    const bool perspective = corrects_perspective(material);
    if (material->diffuse_map != NULL && material->texture_blend == MESH_3D_TEXTURE_REPLACE)
    {
        // The texel as it is: no lighting, so no normal or colour either.
        assert(mesh->texcoords0 != NULL);
        assert(v->texcoord0 * MESH_3D_TEXCOORD_SIZE < mesh->texcoords0_count);
        uv(&vertex[MESH_3D_VERTEX_TEXCOORD_REPLACE], &mesh->texcoords0[v->texcoord0 * MESH_3D_TEXCOORD_SIZE], mesh->texcoords0_scale != 0 ? mesh->texcoords0_scale : SR_FIXED_1, one_over_z, perspective);
        return;
    }

    if (material->shading != MESH_3D_SHADE_FLAT)
    {
        assert(v->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
        const sr_fixed_t* N = &normals[v->normal * MESH_3D_NORMAL_SIZE];
        assert(mesh->colors != NULL);
        assert(v->color * MESH_3D_COLOR_SIZE < mesh->colors_count);
        const uint8_t* C = &mesh->colors[v->color * MESH_3D_COLOR_SIZE];

        shade_vertex(&vertex[MESH_3D_VERTEX_COLOR], lighting, N, C, one_over_z, perspective, true);
    }

    if (material->diffuse_map != NULL)
    {
        assert(mesh->texcoords0 != NULL);
        assert(v->texcoord0 * MESH_3D_TEXCOORD_SIZE < mesh->texcoords0_count);
        uv(&vertex[lighting->texcoord], &mesh->texcoords0[v->texcoord0 * MESH_3D_TEXCOORD_SIZE], mesh->texcoords0_scale != 0 ? mesh->texcoords0_scale : SR_FIXED_1, one_over_z, perspective);
    }
}

// A flat triangle's lit colour, from its face normal (facing_normal's, in view space,
// where the lighting is for a flat material) and its last vertex's colour, not divided by z:
// the same at every pixel. A textured material with specular has s too (see shade): color
// has room for 4.
static SR_NOINLINE void flat_color(sr_fixed_t* color, sr_fixed_t* normal, const vertex_t* v, const mesh_t* mesh, const mesh_3d_lighting_t* lighting)
{
#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.flat_triangles;
#endif
    normalize3(normal);
    assert(mesh->colors != NULL);
    assert(v->color * MESH_3D_COLOR_SIZE < mesh->colors_count);
    shade_vertex(color, lighting, normal, &mesh->colors[v->color * MESH_3D_COLOR_SIZE], 0, false, false);
}

z_buffer_t* z_buffer_create(uint16_t width, uint16_t height, sr_allocator_t allocator)
{
    assert(width > 0 && height > 0);
    assert(allocator.allocate != NULL && allocator.free != NULL);

    // The z-buffer and its masks in one small block (internal RAM, on the ESP32), the depths
    // in a large one.
    z_buffer_t* z_buffer = (z_buffer_t*)allocator.allocate(allocator.data, sizeof(z_buffer_t) + sizeof(uint32_t) * height);
    if (z_buffer == NULL) { return NULL; }
    z_buffer->depth = (depth_t*)allocator.allocate(allocator.data, sizeof(depth_t) * width * height);
    if (z_buffer->depth == NULL)
    {
        allocator.free(allocator.data, z_buffer);
        return NULL;
    }
    z_buffer->cleared = (uint32_t*)(z_buffer + 1);
    z_buffer->width = width;
    z_buffer->height = height;
    uint32_t shift = 5;
    while (((uint32_t)32 << shift) < width) { ++shift; }
    z_buffer->segment_shift = shift;
    z_buffer->allocator = allocator;
    z_buffer_clear(z_buffer);
    return z_buffer;
}

void z_buffer_destroy(z_buffer_t* z_buffer)
{
    if (z_buffer == NULL) { return; }
    sr_allocator_t allocator = z_buffer->allocator;
    allocator.free(allocator.data, z_buffer->depth);
    allocator.free(allocator.data, z_buffer);
}

void z_buffer_clear(z_buffer_t* z_buffer)
{
    assert(z_buffer != NULL);

    // Only the masks: segments are cleared to the far value (0) when depth is first written
    // to them.
    memset(z_buffer->cleared, 0, sizeof(uint32_t) * z_buffer->height);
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

// A triangle's place in the bands (lists with more than one): its offset in its segment's
// data, its batch's offset and the first and last bands its rows can fall in.
typedef struct
{
    uint32_t triangle;
    uint32_t batch;
    uint16_t first;
    uint16_t last;
} triangle_list_entry_t;

// One prepared mesh's triangles, with everything preparing it needs of its own (so that meshes
// can be prepared at the same time, each into its own segment). Segments keep their blocks
// from frame to frame.
typedef struct
{
    uint8_t* data;                      // Batches, back to back: a triangle_list_batch_t, then its triangles.
    size_t size;                        // Bytes used.
    size_t capacity;                    // Bytes allocated.
    triangle_list_entry_t* entries;     // With bands > 1, each triangle's bands, in order.
    size_t entry_count;
    size_t entry_capacity;              // In bytes.
    uint32_t* band_start;               // band_count + 1 of them: where each band's triangles start in band_index.
    uint32_t* band_cursor;              // band_count of them, for filling band_index.
    uint32_t band_start_bands;          // How many bands band_start and band_cursor have room for.
    uint32_t* band_index;               // The triangles' entries, band by band, in order within each.
    size_t band_index_capacity;         // In bytes.
    sr_fixed_t* scratch;                // Transformed positions and normals, as render_mesh's.
    size_t scratch_capacity;            // In bytes.
} triangle_list_segment_t;

struct triangle_list_t
{
    triangle_list_segment_t* segments;  // The prepared meshes, in order.
    uint32_t segment_count;
    uint32_t segment_capacity;          // In segments.
    uint8_t* jobs;                      // prepare_meshes' jobs: their order, and the meshes it splits.
    size_t jobs_capacity;               // In bytes.
    uint16_t bands;                     // How many bands each region's rows are split into (triangle_list_create's bands).
    uint16_t band_count;                // How many bands there are in all: bands for each region.
    int16_t band_y0;                    // The first row banded: the scissor's top at the first prepare_mesh.
    int16_t band_rows;                  // How many rows are banded: the scissor's height then.
    int16_t region_rows;                // How many rows each region has, from row 0 (before the scissor cuts the first and last down).
    int16_t* band_tops;                 // band_count + 1 of them: each band's first row, then the row after the last band.
    uint32_t band_tops_capacity;        // How many band_tops there's room for.
    uint8_t sorted;                     // Whether the segments' bands are sorted (TRIANGLE_LIST_SORTED_*).
    bool recorded;                      // Drawn into a backbuffer that records, and not yet drawn to its last row.
    sr_allocator_t allocator;
};

// triangle_list_t::sorted: not yet, sorted into bands, or drawn without them (a single band,
// or no room to sort).
#define TRIANGLE_LIST_SORTED_NOT 0
#define TRIANGLE_LIST_SORTED_BANDS 1
#define TRIANGLE_LIST_SORTED_NONE 2

// A submesh's front-facing triangles in a triangle list: what sr_interpolate_triangle is given
// for each, then the triangles' vertices (3 * vertex_size sr_fixed_t each).
typedef struct
{
    interpolation_context_t context;
    sr_interpolate_scanline_t interpolate_scanline;
    uint32_t triangles;
    uint16_t checked;
    uint16_t vertex_size;
} triangle_list_batch_t;

// Batches start on an 8-byte boundary, which suits their pointers on any target.
#define TRIANGLE_LIST_ALIGN(n) (((size_t)(n) + 7) & ~(size_t)7)

// The bytes a set-up triangle (sr_set_up_triangle()) takes in a batch of the given vertex
// size: as many as its three vertices.
#define TRIANGLE_LIST_TRIANGLE_BYTES(vertex_size) (sizeof(sr_fixed_t) * 3 * (size_t)(vertex_size))

// block grown to hold needed bytes, keeping the used ones (or NULL, leaving block as it is,
// if it can't be): doubling, from at least minimum bytes.
static void* triangle_list_grow(sr_allocator_t allocator, void* block, size_t used, size_t* capacity, size_t needed, size_t minimum)
{
    if (needed <= *capacity) { return block; }
    size_t grown = *capacity * 2;
    if (grown < needed) { grown = needed; }
    if (grown < minimum) { grown = minimum; }
    void* bigger = allocator.allocate(allocator.data, grown);
    if (bigger == NULL) { return NULL; }
    if (block != NULL)
    {
        memcpy(bigger, block, used);
        allocator.free(allocator.data, block);
    }
    *capacity = grown;
    return bigger;
}

triangle_list_t* triangle_list_create(sr_allocator_t allocator, uint16_t bands)
{
    assert(allocator.allocate != NULL);
    assert(bands >= 1);
    triangle_list_t* list = (triangle_list_t*)allocator.allocate(allocator.data, sizeof(triangle_list_t));
    if (list == NULL) { return NULL; }
    memset(list, 0, sizeof(*list));
    list->allocator = allocator;
    list->bands = bands;
    list->band_count = bands;
    return list;
}

void triangle_list_destroy(triangle_list_t* list)
{
    if (list == NULL) { return; }
    sr_allocator_t allocator = list->allocator;
    assert(allocator.free != NULL);
    for (uint32_t i = 0; i < list->segment_capacity; ++i)
    {
        triangle_list_segment_t* segment = &list->segments[i];
        void* blocks[] = { segment->data, segment->entries, segment->band_start, segment->band_index, segment->scratch };
        for (size_t k = 0; k < sizeof(blocks) / sizeof(blocks[0]); ++k)
        {
            if (blocks[k] != NULL) { allocator.free(allocator.data, blocks[k]); }
        }
    }
    if (list->segments != NULL) { allocator.free(allocator.data, list->segments); }
    if (list->jobs != NULL) { allocator.free(allocator.data, list->jobs); }
    if (list->band_tops != NULL) { allocator.free(allocator.data, list->band_tops); }
    allocator.free(allocator.data, list);
}

void triangle_list_clear(triangle_list_t* list)
{
    assert(list != NULL);
    list->segment_count = 0;
    list->sorted = TRIANGLE_LIST_SORTED_NOT;
    list->recorded = false;
}

// The rows of the region a band is in: its first row and how many rows it has.
static void triangle_list_region(const triangle_list_t* list, uint32_t region, int32_t* top, int32_t* rows)
{
    const int32_t first = list->band_y0 / list->region_rows;
    int32_t y0 = (first + (int32_t)region) * list->region_rows;
    int32_t y1 = y0 + list->region_rows - 1;
    const int32_t last_row = list->band_y0 + list->band_rows - 1;
    if (y0 < list->band_y0) { y0 = list->band_y0; }
    if (y1 > last_row) { y1 = last_row; }
    *top = y0;
    *rows = y1 - y0 + 1;
}

// Adds count empty segments to the list (reusing ones from earlier frames, with their
// blocks) and returns the first, or NULL if there's no room for them. A list being started
// is banded over the backbuffer's scissor.
static triangle_list_segment_t* triangle_list_add_segments(triangle_list_t* list, const sr_backbuffer_t* backbuffer, uint32_t count)
{
    // A list drawn into a backbuffer that records is still to be drawn, as it is.
    assert(!list->recorded);
    if (list->segment_count == 0)
    {
        // The rows of the scissor, in regions: the bands the backbuffer is drawn in (a banded
        // display's, each drawn on its own), or the whole scissor; and each region in the
        // list's bands.
        list->band_y0 = backbuffer->scissor_y0;
        list->band_rows = (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1);
        list->region_rows = (int16_t)sr_backbuffer_band_rows(backbuffer);
        const int32_t last_row = list->band_y0 + list->band_rows - 1;
        const uint32_t regions = (uint32_t)(last_row / list->region_rows - list->band_y0 / list->region_rows + 1);
        uint32_t band_count = regions * list->bands;
        assert(band_count < UINT16_MAX);
        if (band_count >= UINT16_MAX) { band_count = 1; }
        if (band_count + 1 > list->band_tops_capacity)
        {
            if (list->band_tops != NULL) { list->allocator.free(list->allocator.data, list->band_tops); }
            list->band_tops = (int16_t*)list->allocator.allocate(list->allocator.data, sizeof(int16_t) * (band_count + 1));
            list->band_tops_capacity = list->band_tops != NULL ? band_count + 1 : 0;
        }
        // Without room for the bands' rows, a single band.
        list->band_count = list->band_tops != NULL ? (uint16_t)band_count : 1;
        if (list->band_tops != NULL)
        {
            for (uint32_t band = 0; band < list->band_count; ++band)
            {
                int32_t top;
                int32_t rows;
                triangle_list_region(list, band / list->bands, &top, &rows);
                list->band_tops[band] = (int16_t)(top + (int32_t)((uint32_t)rows * (band % list->bands) / list->bands));
            }
            list->band_tops[list->band_count] = (int16_t)(last_row + 1);
        }
    }
    list->sorted = TRIANGLE_LIST_SORTED_NOT;
    const uint32_t needed = list->segment_count + count;
    if (needed > list->segment_capacity)
    {
        uint32_t capacity = list->segment_capacity * 2;
        if (capacity < needed) { capacity = needed; }
        if (capacity < 16) { capacity = 16; }
        triangle_list_segment_t* segments = (triangle_list_segment_t*)list->allocator.allocate(list->allocator.data, sizeof(triangle_list_segment_t) * capacity);
        if (segments == NULL) { return NULL; }
        memset(segments, 0, sizeof(triangle_list_segment_t) * capacity);
        if (list->segments != NULL)
        {
            memcpy(segments, list->segments, sizeof(triangle_list_segment_t) * list->segment_capacity);
            list->allocator.free(list->allocator.data, list->segments);
        }
        list->segments = segments;
        list->segment_capacity = capacity;
    }
    triangle_list_segment_t* first = &list->segments[list->segment_count];
    for (uint32_t i = 0; i < count; ++i)
    {
        first[i].size = 0;
        first[i].entry_count = 0;
    }
    list->segment_count = needed;
    return first;
}

// Room for bytes more at the end of a segment (not yet counted in its size), or NULL if its
// block can't grow to hold them. Growing moves the block, so batches are kept by offset.
static uint8_t* triangle_list_reserve(const triangle_list_t* list, triangle_list_segment_t* segment, size_t bytes)
{
    uint8_t* data = (uint8_t*)triangle_list_grow(list->allocator, segment->data, segment->size, &segment->capacity, segment->size + bytes, 4096);
    if (data == NULL) { return NULL; }
    segment->data = data;
    return segment->data + segment->size;
}

// A segment's scratch for mesh_3d_begin, of at least size sr_fixed_t, or NULL.
static sr_fixed_t* triangle_list_scratch(const triangle_list_t* list, triangle_list_segment_t* segment, size_t size)
{
    sr_fixed_t* scratch = (sr_fixed_t*)triangle_list_grow(list->allocator, segment->scratch, 0, &segment->scratch_capacity, sizeof(sr_fixed_t) * size, 0);
    if (scratch != NULL) { segment->scratch = scratch; }
    return scratch;
}

// The first row of a band (band == band_count gives the row after the last band). A region
// with fewer rows than bands has empty bands, which start where the next band does.
static inline int32_t triangle_list_band_top(const triangle_list_t* list, uint32_t band)
{
    if (list->band_count == 1) { return band == 0 ? list->band_y0 : list->band_y0 + list->band_rows; }
    return list->band_tops[band];
}

// The band a row (within the banded rows) falls in: the last that starts at or above it.
static uint16_t triangle_list_band_of(const triangle_list_t* list, int32_t row)
{
    uint32_t band = (uint32_t)(row - list->band_y0) * list->band_count / (uint32_t)list->band_rows;
    if (band >= list->band_count) { band = list->band_count - 1u; }
    while (band + 1 < list->band_count && triangle_list_band_top(list, band + 1) <= row) { ++band; }
    while (band > 0 && triangle_list_band_top(list, band) > row) { --band; }
    return (uint16_t)band;
}

// Adds the bands of the triangle at offset in a segment, in the batch at batch (its vertices
// v0, v1, v2), or returns false if there's no room. A triangle wholly above or below the
// banded rows has none.
static bool triangle_list_add_bands(const triangle_list_t* list, triangle_list_segment_t* segment, uint32_t offset, uint32_t batch, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2)
{
    // The rows it can touch: it covers the scanlines from ceil(top) up to, but not including,
    // ceil(bottom), which are among floor(top) to floor(bottom).
    sr_fixed_t y_min = v0[1];
    sr_fixed_t y_max = v0[1];
    if (v1[1] < y_min) { y_min = v1[1]; } else if (v1[1] > y_max) { y_max = v1[1]; }
    if (v2[1] < y_min) { y_min = v2[1]; } else if (v2[1] > y_max) { y_max = v2[1]; }
    int32_t top = SR_FIXED_TO_INT32(y_min);
    int32_t bottom = SR_FIXED_TO_INT32(y_max);
    const int32_t last_row = list->band_y0 + list->band_rows - 1;
    if (bottom < list->band_y0 || top > last_row) { return true; }
    if (top < list->band_y0) { top = list->band_y0; }
    if (bottom > last_row) { bottom = last_row; }

    triangle_list_entry_t* entries = (triangle_list_entry_t*)triangle_list_grow(list->allocator, segment->entries,
        sizeof(triangle_list_entry_t) * segment->entry_count, &segment->entry_capacity, sizeof(triangle_list_entry_t) * (segment->entry_count + 1),
        sizeof(triangle_list_entry_t) * 256);
    if (entries == NULL) { return false; }
    segment->entries = entries;
    triangle_list_entry_t* entry = &segment->entries[segment->entry_count++];
    entry->triangle = offset;
    entry->batch = batch;
    entry->first = triangle_list_band_of(list, top);
    entry->last = triangle_list_band_of(list, bottom);
    return true;
}

// Sorts a segment's triangles into their bands (a counting sort, so each band keeps them in
// order), or returns false if there's no room for that. O(bands + entries x the bands each
// spans): two passes over the entries, with no comparisons, so it costs about as much as
// writing the band index; a triangle is only in more than one band where it crosses a
// boundary.
static bool triangle_list_sort_bands(const triangle_list_t* list, triangle_list_segment_t* segment)
{
    const uint32_t bands = list->band_count;
    if (segment->band_start == NULL || segment->band_start_bands < bands)
    {
        if (segment->band_start != NULL) { list->allocator.free(list->allocator.data, segment->band_start); }
        segment->band_start = (uint32_t*)list->allocator.allocate(list->allocator.data, sizeof(uint32_t) * ((size_t)bands * 2 + 1));
        segment->band_start_bands = segment->band_start != NULL ? bands : 0;
        if (segment->band_start == NULL) { return false; }
    }
    segment->band_cursor = segment->band_start + bands + 1;
    uint32_t* start = segment->band_start;
    for (uint32_t band = 0; band <= bands; ++band) { start[band] = 0; }
    for (size_t i = 0; i < segment->entry_count; ++i)
    {
        const triangle_list_entry_t* entry = &segment->entries[i];
        for (uint32_t band = entry->first; band <= entry->last; ++band) { ++start[band + 1]; }
    }
    for (uint32_t band = 0; band < bands; ++band) { start[band + 1] += start[band]; }

    const size_t total = start[bands];
    uint32_t* index = (uint32_t*)triangle_list_grow(list->allocator, segment->band_index, 0, &segment->band_index_capacity, total * sizeof(uint32_t), 256 * sizeof(uint32_t));
    if (index == NULL) { return false; }
    segment->band_index = index;

    uint32_t* cursor = segment->band_cursor;
    for (uint32_t band = 0; band < bands; ++band) { cursor[band] = start[band]; }
    for (size_t i = 0; i < segment->entry_count; ++i)
    {
        const triangle_list_entry_t* entry = &segment->entries[i];
        for (uint32_t band = entry->first; band <= entry->last; ++band) { index[cursor[band]++] = (uint32_t)i; }
    }
    return true;
}

// Draws the triangle at offset in a segment, in the batch at batch_offset, with the batch's
// clip mask anded with mask.
static void triangle_list_draw_triangle(const triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, uint32_t offset, uint32_t batch_offset, uint16_t mask)
{
    const triangle_list_batch_t* batch = (const triangle_list_batch_t*)(segment->data + batch_offset);
    const sr_fixed_t* triangle = (const sr_fixed_t*)(segment->data + offset);
    sr_interpolate_set_up_triangle(backbuffer, (uint16_t)(batch->checked & mask), batch->vertex_size, triangle, batch->interpolate_scanline, (sr_handle_t){ .ptr = (void*)&batch->context });
}

typedef struct
{
    const triangle_list_t* list;
    sr_backbuffer_t* backbuffer;
    uint32_t first_band;                // The band job 0 draws.
} triangle_list_draw_t;

// Draws one band of a list (an sr_job_t: band first_band + index): its triangles, segment by
// segment, with the scissor cut down to its rows. Bands write disjoint rows of the
// backbuffer and the z-buffer, so they can be drawn at the same time.
static void triangle_list_draw_band(void* data, uint32_t index)
{
    const triangle_list_draw_t* draw = (const triangle_list_draw_t*)data;
    const triangle_list_t* list = draw->list;
    const uint32_t band = draw->first_band + index;
    sr_backbuffer_t backbuffer = *draw->backbuffer;
    const int32_t top = triangle_list_band_top(list, band);
    const int32_t bottom = triangle_list_band_top(list, band + 1) - 1;
    if (top > backbuffer.scissor_y0) { backbuffer.scissor_y0 = (int16_t)top; }
    if (bottom < backbuffer.scissor_y1) { backbuffer.scissor_y1 = (int16_t)bottom; }
    if (sr_scissor_is_empty(&backbuffer)) { return; }
    // The batches' clip masks were worked out against the whole scissor, so a triangle is
    // no longer known to be within the band's top and bottom.
    const uint32_t mask = (uint16_t)~(SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_BOTTOM);
    for (uint32_t s = 0; s < list->segment_count; ++s)
    {
        const triangle_list_segment_t* segment = &list->segments[s];
        if (segment->entry_count == 0) { continue; }
        for (uint32_t i = segment->band_start[band]; i < segment->band_start[band + 1]; ++i)
        {
            const triangle_list_entry_t* entry = &segment->entries[segment->band_index[i]];
            triangle_list_draw_triangle(segment, &backbuffer, entry->triangle, entry->batch, mask);
        }
    }
}

// Draws a segment's triangles in one go, in order, with their batches' clip masks anded with
// mask.
static void triangle_list_draw_segment(const triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, uint16_t mask)
{
    size_t offset = 0;
    while (offset < segment->size)
    {
        const triangle_list_batch_t* batch = (const triangle_list_batch_t*)(segment->data + offset);
        const size_t triangle_bytes = TRIANGLE_LIST_TRIANGLE_BYTES(batch->vertex_size);
        size_t triangle = offset + TRIANGLE_LIST_ALIGN(sizeof(triangle_list_batch_t));
        for (uint32_t i = 0; i < batch->triangles; ++i, triangle += triangle_bytes)
        {
            triangle_list_draw_triangle(segment, backbuffer, (uint32_t)triangle, (uint32_t)offset, mask);
        }
        offset = TRIANGLE_LIST_ALIGN(triangle);
    }
}

// Sorts the list's segments into their bands, once for the triangles prepared, and returns
// whether it is drawn in them.
static bool triangle_list_sort(triangle_list_t* list)
{
    if (list->sorted == TRIANGLE_LIST_SORTED_NOT)
    {
        bool banded = list->band_count > 1;
        for (uint32_t s = 0; s < list->segment_count && banded; ++s)
        {
            banded = list->segments[s].entry_count == 0 || triangle_list_sort_bands(list, &list->segments[s]);
        }
        list->sorted = banded ? TRIANGLE_LIST_SORTED_BANDS : TRIANGLE_LIST_SORTED_NONE;
    }
    return list->sorted == TRIANGLE_LIST_SORTED_BANDS;
}

// Draws the list's bands from first to last (or, unbanded, all of it) into the backbuffer,
// within its scissor.
static void triangle_list_draw_bands(triangle_list_t* list, sr_backbuffer_t* backbuffer, uint32_t first, uint32_t last, sr_run_parallel_t run)
{
#if MESH_3D_PROFILE || MESH_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif

    if (triangle_list_sort(list))
    {
        triangle_list_draw_t draw = { list, backbuffer, first };
        const uint32_t count = last - first + 1;
        if (run != NULL)
        {
            run(&triangle_list_draw_band, &draw, count);
        }
        else
        {
            for (uint32_t index = 0; index < count; ++index) { triangle_list_draw_band(&draw, index); }
        }
    }
    else
    {
        // The batches' clip masks were worked out against the scissor when the list was
        // prepared, which a band backbuffer's can be shorter than.
        const bool same = backbuffer->scissor_y0 == list->band_y0 && backbuffer->scissor_y1 == list->band_y0 + list->band_rows - 1;
        const uint32_t mask = same ? 0xffffu : (uint16_t)~(SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_BOTTOM);
        for (uint32_t s = 0; s < list->segment_count; ++s) { triangle_list_draw_segment(&list->segments[s], backbuffer, mask); }
    }
}

// Draws the part of a list in the rows of the backbuffer's scissor (a band's), keeping the
// list.
static void triangle_list_draw_rows(triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    if (list->segment_count == 0 || sr_scissor_is_empty(backbuffer)) { return; }
    int32_t top = backbuffer->scissor_y0;
    int32_t bottom = backbuffer->scissor_y1;
    const int32_t last_row = list->band_y0 + list->band_rows - 1;
    if (top < list->band_y0) { top = list->band_y0; }
    if (bottom > last_row) { bottom = last_row; }
    if (top > bottom) { return; }
    triangle_list_draw_bands(list, backbuffer, triangle_list_band_of(list, top), triangle_list_band_of(list, bottom), run);
}

// draw_triangle_list into a backbuffer that records: what it records.
typedef struct
{
    triangle_list_t* list;
    sr_run_parallel_t run;
    int16_t last_row;                   // The last row it draws in.
} triangle_list_recorded_t;

// Draws a recorded list in a band (an sr_draw_callback_t), emptying it after its last row:
// the band's scissor is the one it was drawn with, clipped to the band, so it reaches that
// row in the last band only.
static void triangle_list_draw_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const triangle_list_recorded_t* recorded = (const triangle_list_recorded_t*)data;
    triangle_list_draw_rows(recorded->list, backbuffer, recorded->run);
    if (backbuffer->scissor_y1 >= recorded->last_row)
    {
        triangle_list_clear(recorded->list);
    }
}

void draw_triangle_list(triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    assert(list != NULL);
    assert(backbuffer != NULL);
    assert(!list->recorded);

    if (sr_backbuffer_is_recording(backbuffer))
    {
        // The rows the list was banded over, within the scissor.
        int32_t top = list->band_y0;
        int32_t bottom = list->band_y0 + list->band_rows - 1;
        if (top < backbuffer->scissor_y0) { top = backbuffer->scissor_y0; }
        if (bottom > backbuffer->scissor_y1) { bottom = backbuffer->scissor_y1; }
        if (list->segment_count > 0 && top <= bottom)
        {
            const triangle_list_recorded_t recorded = { list, run, (int16_t)bottom };
            list->recorded = sr_draw_callback(backbuffer, (int16_t)top, (int16_t)bottom, &triangle_list_draw_recorded, &recorded, sizeof(recorded));
        }
        if (!list->recorded) { triangle_list_clear(list); }
        return;
    }

    if (list->segment_count > 0)
    {
        triangle_list_draw_bands(list, backbuffer, 0, list->band_count - 1u, run);
    }
    triangle_list_clear(list);
}

// The geometry stage (mesh_3d_geometry, then mesh_3d_emit) is render_mesh's, or with a list
// prepare_mesh's: the same work, except that the triangles go into the list instead of being
// drawn. Inlined into both, so that each is compiled for its own case.
// How a submesh's triangle is drawn (indexing mesh_3d_emit_t's arrays): as its material
// says; or, smooth with the same colour at all three vertices, with the flat pixel loop;
// or, a MESH_3D_TEXTURE_MODULATE one without specular lit white, as
// MESH_3D_TEXTURE_REPLACE (see emit_triangle_uniform).
#define MESH_3D_DRAW_MATERIAL 0
#define MESH_3D_DRAW_FLAT 1
#define MESH_3D_DRAW_REPLACE 2
#define MESH_3D_DRAWS 3

// With a list, the batch a submesh's triangles are going into: a triangle drawn another way
// than the one before it starts a new batch, so that the list keeps the triangles' order.
typedef struct
{
    size_t offset;                  // The batch's offset in the segment.
    uint32_t draw;                  // How its triangles are drawn (MESH_3D_DRAW_*), or MESH_3D_DRAWS before the submesh's first.
} mesh_3d_batch_t;

// Where a submesh's triangles go: drawn straight away (list NULL) or into a list's batches.
typedef struct
{
    const triangle_list_t* list;
    triangle_list_segment_t* segment;
    mesh_3d_batch_t* batch;
    sr_backbuffer_t* backbuffer;
    const interpolation_context_t* context; // By MESH_3D_DRAW_*, as are the next two.
    sr_interpolate_scanline_t interpolate_scanline[MESH_3D_DRAWS];
    uint16_t vertex_size[MESH_3D_DRAWS];
    uint16_t checked;
    uint8_t draws;                  // How many of the MESH_3D_DRAW_* ways the submesh's triangles can be drawn, in order: 1 for a flat or MESH_3D_TEXTURE_REPLACE material, or a textured one with specular; 2 for another untextured one; 3 for another textured one.
    bool flat;                      // Whether the material is flat: its triangles' colours are the same at every vertex, and not divided by z.
    uint8_t flat_values;            // For a flat material, how many values after 1/z are its triangles' own (r, g, b, and s for a textured one with specular); 0 for a smooth one.
    bool perspective;               // Whether the material corrects perspective: the other values are divided by z.
} mesh_3d_emit_t;

// Ends the batch a submesh's triangles are going into, if there is one: dropped if it has
// none, otherwise the segment's size taken to where the next one can start.
static void mesh_3d_end_batch(const mesh_3d_emit_t* emit)
{
    mesh_3d_batch_t* batch = emit->batch;
    if (batch->draw == MESH_3D_DRAWS) { return; }
    triangle_list_segment_t* segment = emit->segment;
    const triangle_list_batch_t* ended = (const triangle_list_batch_t*)(segment->data + batch->offset);
    segment->size = ended->triangles == 0 ? batch->offset : TRIANGLE_LIST_ALIGN(segment->size);
    batch->draw = MESH_3D_DRAWS;
}

// Starts a batch for the triangles drawn one way (MESH_3D_DRAW_*), after ending the one
// before it. Returns false if there's no room for it.
static SR_NOINLINE bool mesh_3d_start_batch(const mesh_3d_emit_t* emit, uint32_t draw)
{
    mesh_3d_end_batch(emit);
    triangle_list_segment_t* segment = emit->segment;
    uint8_t* room = triangle_list_reserve(emit->list, segment, TRIANGLE_LIST_ALIGN(sizeof(triangle_list_batch_t)));
    if (room == NULL) { return false; }
    triangle_list_batch_t* batch = (triangle_list_batch_t*)room;
    batch->context = emit->context[draw];
    batch->interpolate_scanline = emit->interpolate_scanline[draw];
    batch->triangles = 0;
    batch->checked = emit->checked;
    batch->vertex_size = emit->vertex_size[draw];
    emit->batch->offset = segment->size;
    emit->batch->draw = draw;
    segment->size += TRIANGLE_LIST_ALIGN(sizeof(triangle_list_batch_t));
    return true;
}

// Draws a triangle one way (MESH_3D_DRAW_*), or puts it in the list.
static SR_ALWAYS_INLINE void emit_triangle(const mesh_3d_emit_t* emit, uint32_t draw, const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2)
{
#if MESH_3D_PROFILE_COUNTERS
    {
        // Small and big, by the triangle's bounding box on screen.
        const sr_fixed_t min_x = s0[0] < s1[0] ? (s0[0] < s2[0] ? s0[0] : s2[0]) : (s1[0] < s2[0] ? s1[0] : s2[0]);
        const sr_fixed_t max_x = s0[0] > s1[0] ? (s0[0] > s2[0] ? s0[0] : s2[0]) : (s1[0] > s2[0] ? s1[0] : s2[0]);
        const sr_fixed_t min_y = s0[1] < s1[1] ? (s0[1] < s2[1] ? s0[1] : s2[1]) : (s1[1] < s2[1] ? s1[1] : s2[1]);
        const sr_fixed_t max_y = s0[1] > s1[1] ? (s0[1] > s2[1] ? s0[1] : s2[1]) : (s1[1] > s2[1] ? s1[1] : s2[1]);
        const sr_fixed_t width = max_x - min_x;
        const sr_fixed_t height = max_y - min_y;
        if (width <= SR_INT32_TO_FIXED(MESH_3D_PROFILE_SMALL_TRIANGLE) && height <= SR_INT32_TO_FIXED(MESH_3D_PROFILE_SMALL_TRIANGLE)) { ++mesh_3d_profile_counters.small_triangles; }
        if (width >= SR_INT32_TO_FIXED(MESH_3D_PROFILE_BIG_TRIANGLE) && height >= SR_INT32_TO_FIXED(MESH_3D_PROFILE_BIG_TRIANGLE)) { ++mesh_3d_profile_counters.big_triangles; }
    }
#endif
    if (emit->list == NULL)
    {
        sr_interpolate_triangle(emit->backbuffer, emit->checked, emit->vertex_size[draw], s0, s1, s2, emit->interpolate_scanline[draw], (sr_handle_t){ .ptr = (void*)&emit->context[draw] });
        return;
    }
    if (emit->batch->draw != draw && !mesh_3d_start_batch(emit, draw)) { return; }
    const triangle_list_t* list = emit->list;
    triangle_list_segment_t* segment = emit->segment;
    const size_t batch_offset = emit->batch->offset;
    const size_t triangle_bytes = TRIANGLE_LIST_TRIANGLE_BYTES(emit->vertex_size[draw]);
    uint8_t* room = triangle_list_reserve(list, segment, triangle_bytes);
    const uint32_t offset = (uint32_t)segment->size;
    // Set up once here (dropping a triangle that would draw nothing) rather than in each
    // band it is drawn in.
    if (room != NULL && sr_set_up_triangle((sr_fixed_t*)room, emit->vertex_size[draw], s0, s1, s2) &&
        (list->band_count == 1 || triangle_list_add_bands(list, segment, offset, (uint32_t)batch_offset, s0, s1, s2)))
    {
        segment->size += triangle_bytes;
        ++((triangle_list_batch_t*)(segment->data + batch_offset))->triangles;
    }
}

// A smooth triangle whose vertices all have the same colour (not divided by z): drawn
// flat, or if the colour is white (255, so that modulating a texel draws the texel) and
// the submesh can draw it so, as MESH_3D_TEXTURE_REPLACE. The same pixels but by a step
// where the smooth loops rounded (modulating by 255 can come out a step under the texel;
// a perspective-correct colour is rounded where it is multiplied by z again), for less:
// the flat loops read the colour once per span, and replace doesn't modulate. An affine
// triangle's vertices go as they are; a perspective-correct one's have their colour
// replaced by the one not divided by z, as a flat triangle's isn't. Not inlined, so that
// the triangle loop stays small.
static SR_NOINLINE void emit_triangle_uniform(const mesh_3d_emit_t* emit, const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2)
{
    const sr_fixed_t* const color = &s0[emit->perspective ? MESH_3D_VERTEX_UNDIVIDED : MESH_3D_VERTEX_COLOR];
    const sr_fixed_t* const s[3] = { s0, s1, s2 };
    sr_fixed_t vertices[3][MESH_3D_VERTEX_SIZE_MAX];
    if (emit->draws > MESH_3D_DRAW_REPLACE && color[0] == SR_FIXED_255 && color[1] == SR_FIXED_255 && color[2] == SR_FIXED_255)
    {
        // x, y, 1/z, u, v: the texture coordinate is divided by z as the material has it.
        for (int32_t k = 0; k < 3; ++k)
        {
            for (int32_t c = 0; c < MESH_3D_VERTEX_TEXCOORD_REPLACE; ++c) { vertices[k][c] = s[k][c]; }
            vertices[k][MESH_3D_VERTEX_TEXCOORD_REPLACE] = s[k][MESH_3D_VERTEX_TEXCOORD];
            vertices[k][MESH_3D_VERTEX_TEXCOORD_REPLACE + 1] = s[k][MESH_3D_VERTEX_TEXCOORD + 1];
        }
        emit_triangle(emit, MESH_3D_DRAW_REPLACE, vertices[0], vertices[1], vertices[2]);
        return;
    }
    if (!emit->perspective)
    {
        emit_triangle(emit, MESH_3D_DRAW_FLAT, s0, s1, s2);
        return;
    }
    for (int32_t k = 0; k < 3; ++k)
    {
        for (int32_t c = 0; c < emit->vertex_size[MESH_3D_DRAW_FLAT]; ++c) { vertices[k][c] = s[k][c]; }
        for (int32_t c = 0; c < 3; ++c) { vertices[k][MESH_3D_VERTEX_COLOR + c] = color[c]; }
    }
    emit_triangle(emit, MESH_3D_DRAW_FLAT, vertices[0], vertices[1], vertices[2]);
}

// The planes triangles are clipped against, in view space (see render_mesh()), as bits of a
// vertex's outcode: the near plane, then the guard band's sides.
#define MESH_3D_CLIP_NEAR 0x01
#define MESH_3D_CLIP_LEFT 0x02
#define MESH_3D_CLIP_RIGHT 0x04
#define MESH_3D_CLIP_TOP 0x08
#define MESH_3D_CLIP_BOTTOM 0x10
#define MESH_3D_CLIP_PLANES 5
// A triangle clipped against every plane has at most this many vertices.
#define MESH_3D_CLIP_VERTICES (3 + MESH_3D_CLIP_PLANES)
// The attributes a clipped vertex carries: those after x, y and 1/z.
#define MESH_3D_CLIP_ATTRIBUTES (MESH_3D_VERTEX_SIZE_MAX - MESH_3D_VERTEX_Z - 1)

// The planes, as the clipping needs them.
typedef struct
{
    const camera_t* camera;
    sr_fixed_t near_z;              // The near plane's z (-near): a vertex above it is behind the plane.
    sr_fixed_t scale_x;             // Viewport pixels per unit of x / w (camera_scale_x).
    sr_fixed_t scale_y;
} mesh_3d_clip_t;

// The planes a vertex is outside of: the near plane alone if it is behind that (its
// projection, V, is then meaningless), otherwise the guard band's sides it is beyond.
static SR_ALWAYS_INLINE uint8_t clip_outcode(const sr_fixed_t* T, const sr_fixed_t* V, sr_fixed_t near_z)
{
    if (T[2] > near_z) { return MESH_3D_CLIP_NEAR; }
    uint32_t outcode = 0;
    if (V[0] < -MESH_3D_GUARD_BAND) { outcode |= MESH_3D_CLIP_LEFT; } else if (V[0] > MESH_3D_GUARD_BAND) { outcode |= MESH_3D_CLIP_RIGHT; }
    if (V[1] < -MESH_3D_GUARD_BAND) { outcode |= MESH_3D_CLIP_TOP; } else if (V[1] > MESH_3D_GUARD_BAND) { outcode |= MESH_3D_CLIP_BOTTOM; }
    return outcode;
}

// The outcodes of a triangle's vertices (positions T, projected V), 5 bits each, in a
// mesh with a position outside one of the planes. Not inlined: few meshes need it.
static SR_NOINLINE uint32_t clip_outcodes(const sr_fixed_t* T0, const sr_fixed_t* T1, const sr_fixed_t* T2, const sr_fixed_t* V0, const sr_fixed_t* V1, const sr_fixed_t* V2, sr_fixed_t near_z)
{
    return (uint32_t)clip_outcode(T0, V0, near_z) | ((uint32_t)clip_outcode(T1, V1, near_z) << 5) | ((uint32_t)clip_outcode(T2, V2, near_z) << 10);
}

// A vertex being clipped: its view-space position and its attributes not divided by z
// (assembled with MESH_3D_ONE_OVER_Z_UNIT), which are linear in view space. One of the
// triangle's own vertices also has its assembled form, which is used as it is.
typedef struct
{
    sr_fixed_t position[3];
    sr_fixed_t attributes[MESH_3D_CLIP_ATTRIBUTES];
    const sr_fixed_t* assembled;
} mesh_3d_clip_vertex_t;

// How far inside a plane a view-space point is (negative outside), in units that only mean
// something against the same plane's. The guard band's sides are only measured once the
// near plane has been clipped against, so w = -z is positive: x_screen = scale_x x / w +
// half_width, so x_screen <= G is (G - half_width) w - scale_x x >= 0 (the others likewise).
static int64_t clip_distance(const mesh_3d_clip_t* clip, int32_t plane, const sr_fixed_t* P)
{
    const camera_t* camera = clip->camera;
    const int64_t w = -(int64_t)P[2];
    switch (plane)
    {
    case 0: return (int64_t)clip->near_z - P[2];
    case 1: return (int64_t)clip->scale_x * P[0] + (int64_t)(MESH_3D_GUARD_BAND + camera->half_width) * w;
    case 2: return (int64_t)(MESH_3D_GUARD_BAND - camera->half_width) * w - (int64_t)clip->scale_x * P[0];
    case 3: return (int64_t)(MESH_3D_GUARD_BAND + camera->half_height) * w - (int64_t)clip->scale_y * P[1];
    default: return (int64_t)(MESH_3D_GUARD_BAND - camera->half_height) * w + (int64_t)clip->scale_y * P[1];
    }
}

// a + (b - a) t, with t in [0, 1] with 30 fraction bits.
static inline sr_fixed_t clip_lerp(sr_fixed_t a, sr_fixed_t b, int64_t t)
{
    return (sr_fixed_t)(a + ((((int64_t)b - a) * t) >> 30));
}

// Clips a triangle (its three vertices, in order) against the planes, one after the other
// (Sutherland-Hodgman, as libximage's clip_bound_3d), then emits what is left as a fan of
// triangles. Not inlined: few triangles are clipped and its vertices take most of a
// kilobyte of stack.
static SR_NOINLINE void clip_triangle(const mesh_3d_emit_t* emit, const mesh_3d_clip_t* clip, const mesh_3d_clip_vertex_t* triangle)
{
    const uint32_t attributes = (uint32_t)(emit->vertex_size[MESH_3D_DRAW_MATERIAL] - MESH_3D_VERTEX_Z - 1);
    mesh_3d_clip_vertex_t buffers[2][MESH_3D_CLIP_VERTICES];
    mesh_3d_clip_vertex_t* in = buffers[0];
    mesh_3d_clip_vertex_t* out = buffers[1];
    for (int32_t i = 0; i < 3; ++i) { in[i] = triangle[i]; }
    int32_t count = 3;

    for (int32_t plane = 0; plane < MESH_3D_CLIP_PLANES; ++plane)
    {
        int64_t distance[MESH_3D_CLIP_VERTICES];
        int32_t inside = 0;
        for (int32_t i = 0; i < count; ++i)
        {
            distance[i] = clip_distance(clip, plane, in[i].position);
            if (distance[i] >= 0) { ++inside; }
        }
        if (inside == 0) { return; }
        if (inside == count) { continue; }

        int32_t clipped = 0;
        for (int32_t i = 0; i < count; ++i)
        {
            const int32_t j = i + 1 == count ? 0 : i + 1;
            if (distance[i] >= 0) { out[clipped++] = in[i]; }
            if ((distance[i] >= 0) != (distance[j] >= 0))
            {
                // Along the edge from the vertex inside to the one outside, whichever way
                // round this triangle has it, so that the triangle on its other side makes
                // the same vertex. t = d_a / (d_a - d_b), with 30 fraction bits, from the
                // distances brought under 2^31 first.
                const mesh_3d_clip_vertex_t* a = distance[i] >= 0 ? &in[i] : &in[j];
                const mesh_3d_clip_vertex_t* b = distance[i] >= 0 ? &in[j] : &in[i];
                int64_t d_a = distance[i] >= 0 ? distance[i] : distance[j];
                int64_t span = d_a - (distance[i] >= 0 ? distance[j] : distance[i]);
                while (span >= ((int64_t)1 << 31)) { d_a >>= 1; span >>= 1; }
                const int64_t t = (d_a * ((int64_t)1 << 30)) / span;
                mesh_3d_clip_vertex_t* v = &out[clipped++];
                for (int32_t k = 0; k < 3; ++k) { v->position[k] = clip_lerp(a->position[k], b->position[k], t); }
                if (plane == 0) { v->position[2] = clip->near_z; }
                for (uint32_t k = 0; k < attributes; ++k) { v->attributes[k] = clip_lerp(a->attributes[k], b->attributes[k], t); }
                v->assembled = NULL;
            }
        }
        mesh_3d_clip_vertex_t* swap = in;
        in = out;
        out = swap;
        count = clipped;
    }
    if (count < 3) { return; }

    // The new vertices projected, their attributes divided by z as assemble_vertex's are.
    sr_fixed_t made[MESH_3D_CLIP_VERTICES][MESH_3D_VERTEX_SIZE_MAX];
    const sr_fixed_t* vertices[MESH_3D_CLIP_VERTICES];
    for (int32_t i = 0; i < count; ++i)
    {
        if (in[i].assembled != NULL)
        {
            vertices[i] = in[i].assembled;
            continue;
        }
        sr_fixed_t* vertex = made[i];
        camera_project_point(vertex, clip->camera, clip->scale_x, clip->scale_y, in[i].position);
        // A flat triangle's colour (the same at all its vertices, so at the new ones too)
        // isn't divided by z.
        const uint32_t first_divided = emit->flat_values;
        for (uint32_t k = 0; k < first_divided; ++k) { vertex[MESH_3D_VERTEX_Z + 1 + k] = in[i].attributes[k]; }
        for (uint32_t k = first_divided; k < attributes; ++k)
        {
            vertex[MESH_3D_VERTEX_Z + 1 + k] = MESH_3D_PERSPECTIVE_CORRECTION && emit->perspective ?
                (sr_fixed_t)(((int64_t)in[i].attributes[k] * vertex[MESH_3D_VERTEX_Z]) >> (SR_FIXED_SHIFT + MESH_3D_ONE_OVER_Z_SHIFT)) :
                in[i].attributes[k];
        }
        vertices[i] = vertex;
    }
    for (int32_t i = 1; i + 1 < count; ++i)
    {
        emit_triangle(emit, MESH_3D_DRAW_MATERIAL, vertices[0], vertices[i], vertices[i + 1]);
    }
}

// Everything clipping a mesh's triangles takes besides the triangle: the mesh's, filled in
// before its submeshes, then the submesh's, before its triangles.
typedef struct
{
    mesh_3d_emit_t emit;            // The submesh's.
    mesh_3d_clip_t clip;
    const mesh_t* mesh;
    const sr_fixed_t* projected_positions;
    const sr_fixed_t* normals;      // As lit (see mesh_3d_begin).
    const mesh_3d_lighting_t* lighting; // The submesh's: for the side it is drawn on, or, drawn on both, for its triangles counter-clockwise on the screen,
    const mesh_3d_lighting_t* lighting_cw; // and for its clockwise ones: the light and half vector reversed, so that N.L is (-N).L, as if the normals were.
    const material_t* material;     // The submesh's.
    uint8_t sides;                  // The sides of the screen the submesh's triangles are drawn on (culling_sides).
    uint8_t outcodes;               // The planes some position of the mesh is outside of.
} mesh_3d_clip_context_t;

// A mesh's triangle that is outside one of the planes (outcode, a vertex's): its vertices
// inside every plane assembled into their slots as emit_submesh assembles them, so that
// the triangle's edges still meet its neighbours' (one outside a plane never survives the
// clipping; one behind the near plane can't be projected), then clipped, lit by lighting
// (the triangle's side's). assembled has a bit for each slot that holds its vertex, as lit
// for that side, already; the function returns it updated. A flat triangle's colour (and s)
// is flat (NULL for a smooth one), which its vertices are given. Not inlined, so that the
// triangle loop stays small.
static SR_NOINLINE uint8_t clip_mesh_triangle(const mesh_3d_clip_context_t* context, const mesh_3d_lighting_t* lighting, const vertex_t* const v[3], const sr_fixed_t* const T[3], sr_fixed_t* const slot[3], uint8_t assembled, const uint8_t outcode[3], const sr_fixed_t* flat)
{
#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.clipped;
#endif
    const mesh_3d_emit_t* emit = &context->emit;
    const mesh_t* mesh = context->mesh;
    const sr_fixed_t* normals = context->normals;
    const material_t* material = context->material;
    mesh_3d_clip_vertex_t triangle[3];
    for (int32_t k = 0; k < 3; ++k)
    {
        if (outcode[k] == 0 && (assembled & (1u << k)) == 0)
        {
            assemble_vertex(slot[k], v[k], mesh, context->projected_positions, normals, lighting, material);
            assembled |= (uint8_t)(1u << k);
        }
        sr_fixed_t raw[MESH_3D_VERTEX_ASSEMBLED_SIZE];
        assemble_attributes(raw, v[k], mesh, normals, lighting, material, MESH_3D_ONE_OVER_Z_UNIT);
        if (flat != NULL)
        {
            for (uint32_t c = 0; c < emit->flat_values; ++c)
            {
                raw[MESH_3D_VERTEX_COLOR + c] = flat[c];
                if (outcode[k] == 0) { slot[k][MESH_3D_VERTEX_COLOR + c] = flat[c]; }
            }
        }
        for (int32_t c = 0; c < 3; ++c) { triangle[k].position[c] = T[k][c]; }
        for (int32_t c = 0; c < emit->vertex_size[MESH_3D_DRAW_MATERIAL] - MESH_3D_VERTEX_Z - 1; ++c) { triangle[k].attributes[c] = raw[MESH_3D_VERTEX_Z + 1 + c]; }
        triangle[k].assembled = outcode[k] == 0 ? slot[k] : NULL;
    }
    clip_triangle(emit, &context->clip, triangle);
    return assembled;
}

// A submesh's triangles, strip by strip: culled, their vertices assembled and emitted. With
// clipping (a mesh with a position outside one of the planes), a triangle with a vertex
// outside one is clipped first. Inlined twice: as it is into mesh_3d_emit for the meshes
// that need no clipping, which are most of them; with clipping, into
// emit_submesh_clipped, so that the checks and the calls clipping takes don't slow down
// the others (on the ESP32 the triangle loop with them in it was 7% slower, even for
// triangles that never reached them). Likewise for flat materials (flat, which must be
// emit->flat), whose face normals and lighting per triangle made the loop 3% slower for
// smooth ones: emit_submesh_flat and emit_submesh_clipped_flat.
// A triangle is drawn if it is on a side of the screen the material's culling draws
// (context->sides), and lit for that side: a clockwise one with the light reversed, as if its
// normals were (a back face is lit from its own side, and a mirrored transform's
// cofactor normals point inwards, so either way the lit normal faces the camera). A
// submesh drawn on one side only has that side's lighting in context->lighting, and its
// slots are good for every triangle; one drawn on both (both, which must match
// context->sides) picks the lighting per triangle, and its slots remember which side they
// were lit for. That has a loop of its own, emit_submesh_both and _both_flat, with
// clipping's checks in (an unclipped mesh goes through them unclipped; loops without them
// made no difference to test_3d_scene's bushes): with it in the one-sided loop, the
// geometry of every mesh was 1-1.5% slower on the ESP32, and that of a mesh facing away
// 2.6%.
static SR_ALWAYS_INLINE void emit_submesh(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw, bool clipping, bool flat, bool both)
{
    const mesh_3d_emit_t* emit = &context->emit;
    const mesh_t* mesh = context->mesh;
    const sr_fixed_t* projected_positions = context->projected_positions;
    const sr_fixed_t* normals = context->normals;
    const material_t* material = context->material;
    // A one-sided submesh's side: clockwise or not.
    const bool clockwise = context->sides == MESH_3D_SIDE_CW;
    assert(both == (context->sides == (MESH_3D_SIDE_CCW | MESH_3D_SIDE_CW)));
    // A flat material that is lit (not MESH_3D_TEXTURE_REPLACE) has its triangles lit one at
    // a time, from their face normals.
    assert(flat == emit->flat);
    SR_UNUSED(mesh);

    for (uint32_t i = 0, j = 0; i < submesh->strip_lengths_count; ++i)
    {
        int32_t strip_length = submesh->strip_lengths[i];
        assert(strip_length >= 3);

        assert(j < submesh->strips_count); const vertex_t* v0 = &submesh->strips[j++];
        assert(j < submesh->strips_count); const vertex_t* v1 = &submesh->strips[j++];
        assert(j < submesh->strips_count); const vertex_t* v2 = &submesh->strips[j];
        bool odd = false;

        // A triangle shares two vertices with the one before it in the strip. Each
        // vertex keeps its assembled (lit) form in one of three slots for as long as
        // it is part of the current triangle, so it is assembled once, and only if a
        // triangle it belongs to gets drawn. Each slot's assembled is the side it was lit
        // for (MESH_3D_SIDE_CCW or _CW), or 0: where a strip drawn on both sides turns
        // from one to the other, the vertices it shares are lit again. A flat material's
        // slots hold nothing lit, so they are good for either side.
        sr_fixed_t slots[3][MESH_3D_VERTEX_ASSEMBLED_SIZE];
        sr_fixed_t* s0 = slots[0];
        sr_fixed_t* s1 = slots[1];
        sr_fixed_t* s2 = slots[2];
        uint32_t assembled0 = 0;
        uint32_t assembled1 = 0;
        uint32_t assembled2 = 0;

        for (strip_length -= 3; strip_length >= 0; --strip_length)
        {
            assert(v0->position * MESH_3D_POSITION_SIZE < mesh->position_count);
            const sr_fixed_t* V0 = &transformed_positions[v0->position * MESH_3D_POSITION_SIZE];
            assert(v1->position * MESH_3D_POSITION_SIZE < mesh->position_count);
            const sr_fixed_t* V1 = &transformed_positions[v1->position * MESH_3D_POSITION_SIZE];
            assert(v2->position * MESH_3D_POSITION_SIZE < mesh->position_count);
            const sr_fixed_t* V2 = &transformed_positions[v2->position * MESH_3D_POSITION_SIZE];

#if MESH_3D_PROFILE_COUNTERS
            ++mesh_3d_profile_counters.triangles;
#endif
            // Culling
            sr_fixed_t N[3];
            const int64_t facing = facing_normal(V0, V1, V2, N);
            const uint32_t side = both ? facing_side(facing) : MESH_3D_SIDE_CCW;
            if (both ? side != 0 : clockwise ? facing > 0 : facing < 0)
            {
#if MESH_3D_PROFILE_COUNTERS
                ++mesh_3d_profile_counters.facing;
#endif
                const mesh_3d_lighting_t* lighting = side == MESH_3D_SIDE_CCW ? context->lighting : context->lighting_cw;
                // The side the slots' vertices are lit for: always the same, but for a smooth
                // submesh drawn on both sides.
                const uint32_t lit = flat ? MESH_3D_SIDE_CCW : side;
                sr_fixed_t color[4];
                if (flat) { flat_color(color, N, v2, mesh, lighting); }

                // The planes the triangle's vertices are outside of, if the mesh has any
                // outside one: inside all of them, the triangle is drawn as it is.
                uint32_t outcodes = 0;
                if (clipping)
                {
                    outcodes = clip_outcodes(V0, V1, V2, &projected_positions[v0->position * MESH_3D_POSITION_SIZE], &projected_positions[v1->position * MESH_3D_POSITION_SIZE],
                        &projected_positions[v2->position * MESH_3D_POSITION_SIZE], context->clip.near_z);
                }
                if (outcodes == 0)
                {
                    if (assembled0 != lit) { assemble_vertex(s0, v0, mesh, projected_positions, normals, lighting, material); assembled0 = lit; }
                    if (assembled1 != lit) { assemble_vertex(s1, v1, mesh, projected_positions, normals, lighting, material); assembled1 = lit; }
                    if (assembled2 != lit) { assemble_vertex(s2, v2, mesh, projected_positions, normals, lighting, material); assembled2 = lit; }
                    if (flat)
                    {
                        // The triangle's colour at each of its vertices, over the last
                        // triangle's: a vertex keeps its slot, but not its colour. Written
                        // out, as GCC kept a loop with the addresses worked out each time.
                        const sr_fixed_t r = color[0];
                        const sr_fixed_t g = color[1];
                        const sr_fixed_t b = color[2];
                        s0[MESH_3D_VERTEX_COLOR] = r; s0[MESH_3D_VERTEX_COLOR + 1] = g; s0[MESH_3D_VERTEX_COLOR + 2] = b;
                        s1[MESH_3D_VERTEX_COLOR] = r; s1[MESH_3D_VERTEX_COLOR + 1] = g; s1[MESH_3D_VERTEX_COLOR + 2] = b;
                        s2[MESH_3D_VERTEX_COLOR] = r; s2[MESH_3D_VERTEX_COLOR + 1] = g; s2[MESH_3D_VERTEX_COLOR + 2] = b;
                        if (emit->flat_values > 3)
                        {
                            s0[MESH_3D_VERTEX_SPECULAR] = color[3];
                            s1[MESH_3D_VERTEX_SPECULAR] = color[3];
                            s2[MESH_3D_VERTEX_SPECULAR] = color[3];
                        }
                    }
                    if (draw)
                    {
                        // A smooth triangle with one colour at all three vertices is drawn as
                        // a flat one (see emit_triangle_uniform).
                        const uint32_t c = emit->perspective ? MESH_3D_VERTEX_UNDIVIDED : MESH_3D_VERTEX_COLOR;
                        if (!flat && emit->draws > MESH_3D_DRAW_FLAT &&
                            s0[c] == s1[c] && s0[c] == s2[c] && s0[c + 1] == s1[c + 1] && s0[c + 1] == s2[c + 1] && s0[c + 2] == s1[c + 2] && s0[c + 2] == s2[c + 2])
                        {
                            emit_triangle_uniform(emit, s0, s1, s2);
                        }
                        else
                        {
                            emit_triangle(emit, MESH_3D_DRAW_MATERIAL, s0, s1, s2);
                        }
                    }
                }
                else if ((outcodes & (outcodes >> 5) & (outcodes >> 10) & 0x1fu) == 0 && draw)
                {
                    const vertex_t* const v[3] = { v0, v1, v2 };
                    const sr_fixed_t* const T[3] = { V0, V1, V2 };
                    sr_fixed_t* const slot[3] = { s0, s1, s2 };
                    const uint8_t outcode[3] = { (uint8_t)(outcodes & 0x1fu), (uint8_t)((outcodes >> 5) & 0x1fu), (uint8_t)(outcodes >> 10) };
                    const uint32_t assembled = clip_mesh_triangle(context, lighting, v, T, slot,
                        (uint8_t)((assembled0 == lit ? 1u : 0u) | (assembled1 == lit ? 2u : 0u) | (assembled2 == lit ? 4u : 0u)), outcode, flat ? color : NULL);
                    // A slot clipping didn't assemble keeps what it held.
                    if ((assembled & 1u) != 0) { assembled0 = lit; }
                    if ((assembled & 2u) != 0) { assembled1 = lit; }
                    if ((assembled & 4u) != 0) { assembled2 = lit; }
                }
            }

            if (++j == submesh->strips_count) { break; }
            // Tri-strip: each triangle is the previous two vertices plus the next one, with
            // every other triangle's first two swapped to keep the winding consistent:
            // s0 s1 s2, s2 s1 s3, s2 s3 s4, s4 s3 s5, ...
            // The vertex that drops out hands its slot to the new one.
            if (odd)
            {
                sr_fixed_t* free_slot = s1;
                v1 = v2; s1 = s2; assembled1 = assembled2;
                s2 = free_slot;
            }
            else
            {
                sr_fixed_t* free_slot = s0;
                v0 = v2; s0 = s2; assembled0 = assembled2;
                s2 = free_slot;
            }
            assembled2 = 0;
            odd = !odd;
            v2 = &submesh->strips[j];
        }
    }
}

static SR_NOINLINE void emit_submesh_clipped(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    emit_submesh(context, submesh, transformed_positions, draw, true, false, false);
}

static SR_NOINLINE void emit_submesh_flat(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    emit_submesh(context, submesh, transformed_positions, draw, false, true, false);
}

static SR_NOINLINE void emit_submesh_clipped_flat(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    emit_submesh(context, submesh, transformed_positions, draw, true, true, false);
}

static SR_NOINLINE void emit_submesh_both(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    emit_submesh(context, submesh, transformed_positions, draw, true, false, true);
}

static SR_NOINLINE void emit_submesh_both_flat(const mesh_3d_clip_context_t* context, const submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    emit_submesh(context, submesh, transformed_positions, draw, true, true, true);
}

// A mesh's geometry stage, in steps that prepare_meshes can also run a part at a time: the
// mesh's transforms and light (mesh_3d_begin), then its positions
// (mesh_3d_transform_positions), the bounds they give (mesh_3d_bound) and its normals
// (mesh_3d_transform_normals), which its strips' triangles then use (mesh_3d_emit).
typedef struct
{
    const mesh_t* mesh;
    transform_t modelview;              // Model space to view space.
    sr_fixed_t light_direction[3];      // Towards the light, as the normals are lit: in view space, or in model space if lit_normals are the mesh's own.
    sr_fixed_t light_half[3];           // Blinn-Phong's half vector, likewise.
    sr_fixed_t view_light_direction[3]; // The same two in view space, as flat materials' face normals are lit.
    sr_fixed_t view_light_half[3];
    color_t light_color;
    sr_fixed_t normal_matrix[3][3];     // If transform_normals: what transforms them into view space.
    const sr_fixed_t* lit_normals;      // The normals as lit: transformed_normals, or the mesh's own.
    sr_fixed_t* transformed_positions;  // View-space positions,
    sr_fixed_t* projected_positions;    // projected positions ({ x, y, 1/z }, so the same size)
    sr_fixed_t* transformed_normals;    // and view-space normals, back to back in the scratch.
    uint32_t position_entries;          // Whole elements only. The counts are in 32 bits: a mesh can
    uint32_t normal_entries;            // have enough vertices for the scratch sizes and offsets not to fit in 16.
    sr_fixed_t near_z;                  // The near plane and the projection's scales, worked out once for the mesh.
    sr_fixed_t scale_x;
    sr_fixed_t scale_y;
    int32_t left;                       // The pixels the mesh can touch, [left, right) x [top, bottom),
    int32_t top;                        // brought in to just outside the scissor (mesh_3d_bound).
    int32_t right;
    int32_t bottom;
    bool transform_normals;             // Whether the normals are transformed into transformed_normals,
    bool renormalize;                   // and renormalised there.
    bool mirrored;                      // Whether the modelview's determinant is negative: its front faces are clockwise on the screen.
    uint8_t outcodes;                   // The planes some position is outside of (see clip_outcode).
    uint16_t checked;                   // The scissor's sides the mesh's bounds cross.
} mesh_3d_geometry_t;

// Some of a mesh's projected positions' bounds, and how many of them are behind the near
// plane (and so not projected).
typedef struct
{
    sr_fixed_t min_x;
    sr_fixed_t min_y;
    sr_fixed_t max_x;
    sr_fixed_t max_y;
    uint32_t behind;
} mesh_3d_bounds_t;

// A place in a mesh's strips: a submesh, a strip in it and that strip's first vertex in it.
// { submeshes_count, 0, 0 } is the end.
typedef struct
{
    uint16_t submesh;
    uint16_t strip;
    uint16_t vertex;
} mesh_3d_strip_cursor_t;

// The view: the inverse of the camera's transform, a rotation and translation, so its linear
// part's inverse is its transpose, and the translation is minus that times the camera's.
static void camera_view(transform_t* view, const camera_t* camera)
{
    const sr_fixed_t (*placement)[3] = camera->transform.m;
    const sr_fixed_t* position = camera->transform.t;
    for (int32_t row = 0; row < 3; ++row)
    {
        view->m[row][0] = placement[0][row];
        view->m[row][1] = placement[1][row];
        view->m[row][2] = placement[2][row];
        view->t[row] = -transform_row(view->m[row], position[0], position[1], position[2]);
    }
}

// How far a mesh's bounding box reaches along a view-space direction n from its centre:
// sum_j |n . M_j| e_j, where M_j are the modelview's columns and e_j the box's extents, plus
// MESH_3D_BOX_SLACK units of the transforms' rounding per component of n (in SR_FIXED_SHIFT * 2
// fraction bits, as n . p is).
#define MESH_3D_BOX_SLACK 2
static int64_t mesh_3d_box_reach(const transform_t* modelview, const sr_fixed_t* extents, sr_fixed_t nx, sr_fixed_t ny, sr_fixed_t nz)
{
    const sr_fixed_t (*m)[3] = modelview->m;
    int64_t reach = (int64_t)MESH_3D_BOX_SLACK * ((nx < 0 ? -(int64_t)nx : nx) + (ny < 0 ? -(int64_t)ny : ny) + (nz < 0 ? -(int64_t)nz : nz));
    for (int32_t j = 0; j < 3; ++j)
    {
        const int64_t along = (int64_t)nx * m[0][j] + (int64_t)ny * m[1][j] + (int64_t)nz * m[2][j];
        // |n . M_j| rounded up to SR_FIXED_SHIFT fraction bits, then times the extent.
        const int64_t magnitude = ((along < 0 ? -along : along) + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
        reach += magnitude * extents[j];
    }
    return reach;
}

// Whether a mesh's bounding box, its centre c already in view space, lies wholly where
// n . p + offset < 0.
static SR_ALWAYS_INLINE bool mesh_3d_box_outside(const transform_t* modelview, const sr_fixed_t* extents, const sr_fixed_t* c, sr_fixed_t nx, sr_fixed_t ny, sr_fixed_t nz, sr_fixed_t offset)
{
    const int64_t at_centre = (int64_t)nx * c[0] + (int64_t)ny * c[1] + (int64_t)nz * c[2] + (int64_t)offset * SR_FIXED_1;
    return at_centre + mesh_3d_box_reach(modelview, extents, nx, ny, nz) < 0;
}

// Whether a mesh's bounding box shows it can draw nothing into the scissor: the box wholly
// behind the near plane, as mesh_3d_bound would find every position, or wholly beyond a plane
// through the eye and a pixel outside one of the scissor's sides, so that each of its
// triangles, clipped or not, projects outside that side, where mesh_3d_bound would find them
// all or the scissor would clip them away. False for a mesh with no box. scale_x and scale_y
// are camera_scale_x and camera_scale_y.
static bool mesh_3d_culled(const mesh_t* mesh, const transform_t* modelview, const camera_t* camera, const sr_backbuffer_t* backbuffer, sr_fixed_t scale_x, sr_fixed_t scale_y)
{
    const sr_fixed_t* e = mesh->bounds_extents;
    if (e[0] == 0 && e[1] == 0 && e[2] == 0) { return false; }
    sr_fixed_t c[3];
    transform_point(c, modelview, mesh->bounds_centre);

    // In front of the near plane where -z + near_z >= 0.
    const sr_fixed_t near_z = -camera->projection.near;
    bool culled = mesh_3d_box_outside(modelview, e, c, 0, 0, -SR_FIXED_1, near_z);
    // Right of a vertical line at viewport x = left, where x = half_width + scale_x x / -z,
    // where scale_x x + (left - half_width) z >= 0, and likewise for the others (view-space
    // +y is up, and screen y grows downwards).
    const sr_fixed_t half_width = camera->half_width;
    const sr_fixed_t half_height = camera->half_height;
    const sr_fixed_t left = SR_INT32_TO_FIXED(backbuffer->scissor_x0 - 1);
    const sr_fixed_t right = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 2);
    const sr_fixed_t top = SR_INT32_TO_FIXED(backbuffer->scissor_y0 - 1);
    const sr_fixed_t bottom = SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 2);
    culled = culled || mesh_3d_box_outside(modelview, e, c, scale_x, 0, left - half_width, 0);
    culled = culled || mesh_3d_box_outside(modelview, e, c, -scale_x, 0, half_width - right, 0);
    culled = culled || mesh_3d_box_outside(modelview, e, c, 0, -scale_y, top - half_height, 0);
    culled = culled || mesh_3d_box_outside(modelview, e, c, 0, scale_y, half_height - bottom, 0);
#if MESH_3D_PROFILE_COUNTERS
    if (culled) { ++mesh_3d_profile_counters.meshes_culled; }
#endif
    return culled;
}

// The rows of the scissor a mesh can draw in, from its bounding box: false if it can draw in
// none (mesh_3d_culled), otherwise the scissor's rows, narrowed to those the box projects onto
// where the box is wholly in front of the near plane. The box's reach along view space's y
// and z bounds it by a box there, whose every point has a depth of at least d - reach_z and
// a y within reach_y of the centre's, so that its slopes y / depth are within the extremes of
// (y +- reach_y) / (d -+ reach_z): looser than projecting the box's corners, with no divisions
// by a corner's own depth.
static bool mesh_3d_rows(const mesh_t* mesh, const camera_t* camera, const sr_backbuffer_t* backbuffer, const transform_t* model, int32_t* first_row, int32_t* last_row)
{
    *first_row = backbuffer->scissor_y0;
    *last_row = backbuffer->scissor_y1;
    const sr_fixed_t* e = mesh->bounds_extents;
    if (e[0] == 0 && e[1] == 0 && e[2] == 0) { return true; }

    transform_t view;
    transform_t modelview;
    camera_view(&view, camera);
    transform_multiply(&modelview, &view, model);
    const sr_fixed_t scale_y = camera_scale_y(camera);
    if (mesh_3d_culled(mesh, &modelview, camera, backbuffer, camera_scale_x(camera), scale_y)) { return false; }

    sr_fixed_t c[3];
    transform_point(c, &modelview, mesh->bounds_centre);
    // The reaches, at SR_FIXED_SHIFT fraction bits, rounded up.
    const int64_t reach_y = (mesh_3d_box_reach(&modelview, e, 0, SR_FIXED_1, 0) + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    const int64_t reach_z = (mesh_3d_box_reach(&modelview, e, 0, 0, SR_FIXED_1) + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    const int64_t nearest = -(int64_t)c[2] - reach_z;
    if (nearest < camera->projection.near) { return true; }
    const int64_t furthest = -(int64_t)c[2] + reach_z;
    const int64_t low = (int64_t)c[1] - reach_y;
    const int64_t high = (int64_t)c[1] + reach_y;
    // The extreme slopes, times scale_y (at SR_FIXED_SHIFT fraction bits).
    const int64_t lowest = (int64_t)scale_y * low / (low >= 0 ? furthest : nearest);
    const int64_t highest = (int64_t)scale_y * high / (high >= 0 ? nearest : furthest);
    // Screen y is half_height minus those, a row's margin either side.
    const int64_t first = ((int64_t)camera->half_height - highest) >> SR_FIXED_SHIFT;
    const int64_t last = ((int64_t)camera->half_height - lowest + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    if (first - 1 > *first_row) { *first_row = first - 1 > *last_row ? *last_row : (int32_t)(first - 1); }
    if (last + 1 < *last_row) { *last_row = last + 1 < *first_row ? *first_row : (int32_t)(last + 1); }
    return true;
}

// Starts a mesh's geometry: its modelview transform, the light as its normals will be lit and
// its scratch (a segment's, or render_mesh's), or false if its bounding box shows it can't
// reach the scissor, or it has no positions or no scratch.
static SR_ALWAYS_INLINE bool mesh_3d_begin(mesh_3d_geometry_t* geometry, const triangle_list_t* list, triangle_list_segment_t* segment, const sr_backbuffer_t* backbuffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    geometry->mesh = mesh;

    // Model space to view space, first, to reject a mesh from its bounding box before anything
    // else.
    transform_t view;
    camera_view(&view, camera);
    transform_multiply(&geometry->modelview, &view, model);
    geometry->scale_x = camera_scale_x(camera);
    geometry->scale_y = camera_scale_y(camera);
    if (mesh_3d_culled(mesh, &geometry->modelview, camera, backbuffer, geometry->scale_x, geometry->scale_y)) { return false; }

    // The light in view space, where the normals are lit, with the half vector between it and
    // the viewer, who is far away along +z. The light shines down its own -z axis: towards it
    // is its transform's +z axis.
    // A mirrored modelview (the view is a rotation, so a mirrored model transform) turns its
    // front faces clockwise. The determinant's sign, from cofactors brought down to
    // SR_FIXED_SHIFT fraction bits, so that the products fit in 64 bits.
    const sr_fixed_t (*modelview)[3] = geometry->modelview.m;
    const int64_t determinant =
        (int64_t)modelview[0][0] * (cofactor(modelview, 1, 2, 1, 2) >> SR_FIXED_SHIFT) +
        (int64_t)modelview[0][1] * (cofactor(modelview, 1, 2, 2, 0) >> SR_FIXED_SHIFT) +
        (int64_t)modelview[0][2] * (cofactor(modelview, 1, 2, 0, 1) >> SR_FIXED_SHIFT);
    geometry->mirrored = determinant < 0;
    geometry->light_color = light->color;
    sr_fixed_t* L = geometry->view_light_direction;
    sr_fixed_t* H = geometry->view_light_half;
    const sr_fixed_t (*light_m)[3] = light->transform.m;
    const sr_fixed_t towards_light[3] = { light_m[0][2], light_m[1][2], light_m[2][2] };
    transform_direction(L, &view, towards_light);
    normalize3(L);
    // The half vector only for a mesh that has a specular material (a normalisation each,
    // which a scene of many small meshes notices).
    bool specular = false;
    for (uint32_t i = 0; i < mesh->submeshes_count && !specular; ++i)
    {
        const material_t* material = mesh->submeshes[i].material;
        specular = material != NULL && (material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0);
    }
    H[0] = L[0];
    H[1] = L[1];
    H[2] = L[2] + SR_FIXED_1;
    if (specular) { normalize3(H); }
    for (int32_t i = 0; i < 3; ++i)
    {
        geometry->light_direction[i] = L[i];
        geometry->light_half[i] = H[i];
    }

    geometry->position_entries = (uint32_t)(mesh->position_count / MESH_3D_POSITION_SIZE) * MESH_3D_POSITION_SIZE;
    geometry->normal_entries = (uint32_t)(mesh->normal_count / MESH_3D_NORMAL_SIZE) * MESH_3D_NORMAL_SIZE;
    if (geometry->position_entries == 0) { return false; }

    // Trading off memory for speed: every triangle that shares a position or a normal reuses
    // them. A segment has scratch of its own, so that meshes can be prepared at the same time.
    const size_t scratch_size = (size_t)geometry->position_entries * 2 + geometry->normal_entries;
    sr_fixed_t* scratch = segment != NULL ? triangle_list_scratch(list, segment, scratch_size) : mesh_scratch_reserve(scratch_size, backbuffer->allocator);
    if (scratch == NULL) { return false; }
    geometry->transformed_positions = scratch;
    geometry->projected_positions = scratch + geometry->position_entries;
    geometry->transformed_normals = geometry->projected_positions + geometry->position_entries;

    // A position behind the near plane is counted instead of projected.
    assert(camera->projection.near > 0);
    geometry->near_z = -camera->projection.near;

    // The normals, as lighting needs them. A mesh whose materials are all unlit
    // (MESH_3D_TEXTURE_REPLACE) or flat needs none. Under a rotation and a uniform scale, the
    // normal matrix is a rotation R, and (R n).L = n.(R^T L): the light (and the half vector)
    // goes into model space once, and the mesh's own normals are lit as they are, rather than
    // each of them being transformed into view space. Otherwise each normal is transformed
    // (and renormalised).
    geometry->lit_normals = geometry->transformed_normals;
    geometry->transform_normals = false;
    geometry->renormalize = false;
    bool lit = false;
    for (uint32_t i = 0; i < mesh->submeshes_count && !lit; ++i)
    {
        const material_t* material = mesh->submeshes[i].material;
        lit = material != NULL && !(material->diffuse_map != NULL && material->texture_blend == MESH_3D_TEXTURE_REPLACE) && material->shading != MESH_3D_SHADE_FLAT;
    }
    if (lit)
    {
        const bool renormalize = normal_matrix(geometry->normal_matrix, &geometry->modelview);
        // MESH_3D_DEBUG_STRIPS draws the view-space normals.
        if (!renormalize && !MESH_3D_DEBUG_STRIPS)
        {
            // The columns of R are the rows of R^T.
            sr_fixed_t (*normals)[3] = geometry->normal_matrix;
            const sr_fixed_t column0[3] = { normals[0][0], normals[1][0], normals[2][0] };
            const sr_fixed_t column1[3] = { normals[0][1], normals[1][1], normals[2][1] };
            const sr_fixed_t column2[3] = { normals[0][2], normals[1][2], normals[2][2] };
            sr_fixed_t* M = geometry->light_direction;
            M[0] = transform_row(column0, L[0], L[1], L[2]);
            M[1] = transform_row(column1, L[0], L[1], L[2]);
            M[2] = transform_row(column2, L[0], L[1], L[2]);
            normalize3(M);
            if (specular)
            {
                M = geometry->light_half;
                M[0] = transform_row(column0, H[0], H[1], H[2]);
                M[1] = transform_row(column1, H[0], H[1], H[2]);
                M[2] = transform_row(column2, H[0], H[1], H[2]);
                normalize3(M);
            }
            geometry->lit_normals = mesh->normals;
        }
        else
        {
            geometry->transform_normals = true;
            geometry->renormalize = renormalize;
        }
    }
    return true;
}

// Transforms and projects the positions from entry first up to end, and gives their bounds.
static SR_ALWAYS_INLINE void mesh_3d_transform_positions(const mesh_3d_geometry_t* geometry, const camera_t* camera, uint32_t first, uint32_t end, mesh_3d_bounds_t* bounds)
{
    const sr_fixed_t* positions = geometry->mesh->positions;
    sr_fixed_t* transformed_positions = geometry->transformed_positions;
    sr_fixed_t* projected_positions = geometry->projected_positions;
    const sr_fixed_t near_z = geometry->near_z;
    const sr_fixed_t scale_x = geometry->scale_x;
    const sr_fixed_t scale_y = geometry->scale_y;
    sr_fixed_t min_x = SR_FIXED_MAX;
    sr_fixed_t min_y = SR_FIXED_MAX;
    sr_fixed_t max_x = -SR_FIXED_MAX;
    sr_fixed_t max_y = -SR_FIXED_MAX;
    uint32_t behind = 0;

    for (uint32_t i = first; i < end; i += MESH_3D_POSITION_SIZE)
    {
        sr_fixed_t* T = &transformed_positions[i];
        transform_point(T, &geometry->modelview, &positions[i]);
        sr_fixed_t* V = &projected_positions[i];
        if (T[2] > near_z)
        {
            // Behind the near plane, where it can't be projected: only ever clipped.
            V[0] = V[1] = V[2] = 0;
            ++behind;
            continue;
        }
        camera_project_point(V, camera, scale_x, scale_y, T);
        // Update bounds (each test on its own: a vertex can lower the minimum and still be the maximum)
        if (V[0] < min_x) { min_x = V[0]; }
        if (V[0] > max_x) { max_x = V[0]; }
        if (V[1] < min_y) { min_y = V[1]; }
        if (V[1] > max_y) { max_y = V[1]; }
    }
    bounds->min_x = min_x;
    bounds->min_y = min_y;
    bounds->max_x = max_x;
    bounds->max_y = max_y;
    bounds->behind = behind;
}

// Transforms the normals from entry first up to end into view space, if the mesh's lighting
// needs them there.
static SR_ALWAYS_INLINE void mesh_3d_transform_normals(const mesh_3d_geometry_t* geometry, uint32_t first, uint32_t end)
{
    if (!geometry->transform_normals) { return; }
    const sr_fixed_t (*normals)[3] = geometry->normal_matrix;
    const bool renormalize = geometry->renormalize;
    for (uint32_t i = first; i < end; i += MESH_3D_NORMAL_SIZE)
    {
        sr_fixed_t* N = &geometry->transformed_normals[i];
        const sr_fixed_t* n = &geometry->mesh->normals[i];
        N[0] = transform_row(normals[0], n[0], n[1], n[2]);
        N[1] = transform_row(normals[1], n[0], n[1], n[2]);
        N[2] = transform_row(normals[2], n[0], n[1], n[2]);
        if (renormalize) { normalize3(N); }
    }
}

// Works out from all of a mesh's positions' bounds which planes its triangles may need
// clipping against and which sides of the scissor they cross, or returns false if they
// can't reach the scissor.
static SR_ALWAYS_INLINE bool mesh_3d_bound(mesh_3d_geometry_t* geometry, sr_backbuffer_t* backbuffer, const mesh_3d_bounds_t* bounds)
{
    sr_fixed_t min_x = bounds->min_x;
    sr_fixed_t min_y = bounds->min_y;
    sr_fixed_t max_x = bounds->max_x;
    sr_fixed_t max_y = bounds->max_y;
    const uint32_t behind = bounds->behind;

    // Every position behind the near plane: nothing to draw.
    if (behind * MESH_3D_POSITION_SIZE == geometry->position_entries) { return false; }
    // The planes some position is outside of (see clip_outcode): the near plane if one is
    // behind it, then the guard band's sides, from the bounds.
    uint32_t outcodes_any = behind != 0 ? MESH_3D_CLIP_NEAR : 0;
    if (min_x < -MESH_3D_GUARD_BAND) { outcodes_any |= MESH_3D_CLIP_LEFT; }
    if (max_x > MESH_3D_GUARD_BAND) { outcodes_any |= MESH_3D_CLIP_RIGHT; }
    if (min_y < -MESH_3D_GUARD_BAND) { outcodes_any |= MESH_3D_CLIP_TOP; }
    if (max_y > MESH_3D_GUARD_BAND) { outcodes_any |= MESH_3D_CLIP_BOTTOM; }
    geometry->outcodes = outcodes_any;

    // With a position behind the near plane, the projected bounds say nothing about where
    // the clipped triangles go: take the whole scissor, clipped.
    if (behind != 0)
    {
        min_x = SR_INT32_TO_FIXED(backbuffer->scissor_x0 - 1);
        min_y = SR_INT32_TO_FIXED(backbuffer->scissor_y0 - 1);
        max_x = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 2);
        max_y = SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 2);
    }

    // The pixels the mesh can touch: [left, right) x [top, bottom)
    int32_t left = SR_FIXED_TO_INT32(min_x);
    int32_t top = SR_FIXED_TO_INT32(min_y);
    int32_t right = SR_FIXED_TO_INT32(SR_FIXED_CEILING(max_x));
    int32_t bottom = SR_FIXED_TO_INT32(SR_FIXED_CEILING(max_y));
    if (left >= right || top >= bottom) { return false; }
    // Nothing to draw if they are all outside the scissor
    if (right <= backbuffer->scissor_x0 || left > backbuffer->scissor_x1 || bottom <= backbuffer->scissor_y0 || top > backbuffer->scissor_y1) { return false; }
#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.meshes_in_view;
#endif
    // The bounds can be far outside the int16_t range sr_scissor_check_rect takes. A side
    // that is outside the scissor is unchecked however far out it is, so bring each one
    // in to just outside.
    if (left < backbuffer->scissor_x0 - 1) { left = backbuffer->scissor_x0 - 1; }
    if (top < backbuffer->scissor_y0 - 1) { top = backbuffer->scissor_y0 - 1; }
    if (right > backbuffer->scissor_x1 + 2) { right = backbuffer->scissor_x1 + 2; }
    if (bottom > backbuffer->scissor_y1 + 2) { bottom = backbuffer->scissor_y1 + 2; }
    geometry->left = left;
    geometry->top = top;
    geometry->right = right;
    geometry->bottom = bottom;
    // Update bounds check mask
    geometry->checked = sr_scissor_check_rect(backbuffer, (int16_t)left, (int16_t)top, (int16_t)(right - left), (int16_t)(bottom - top));
    return true;
}

// The whole geometry stage up to the triangles, as render_mesh and prepare_mesh do it: false
// if there is nothing to draw.
static SR_ALWAYS_INLINE bool mesh_3d_geometry(mesh_3d_geometry_t* geometry, const triangle_list_t* list, triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, const z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    assert(backbuffer != NULL);
    assert(z_buffer != NULL);
    assert(z_buffer->width == backbuffer->width && z_buffer->height == backbuffer->height);
    assert(camera != NULL);
    assert(light != NULL);
    assert(mesh != NULL);
    assert(model != NULL);
    SR_UNUSED(z_buffer);

#if MESH_3D_PROFILE_COUNTERS
    ++mesh_3d_profile_counters.meshes;
#endif

    if (sr_scissor_is_empty(backbuffer)) { return false; }
    if (!mesh_3d_begin(geometry, list, segment, backbuffer, camera, light, mesh, model)) { return false; }
    mesh_3d_bounds_t bounds;
    mesh_3d_transform_positions(geometry, camera, 0, geometry->position_entries, &bounds);
    if (!mesh_3d_bound(geometry, backbuffer, &bounds)) { return false; }
    mesh_3d_transform_normals(geometry, 0, geometry->normal_entries);

#if MESH_3D_PROFILE
    if (mesh_3d_profile_stage == mesh_3d_profile_transform) { return false; }
#endif
    return true;
}

// Emits a mesh's triangles from strip cursor from up to cursor to: drawn, or with a list into
// a segment's batches, at least one for each submesh they cover (see mesh_3d_batch_t). A
// triangle the segment's block can't grow to hold is dropped.
static SR_ALWAYS_INLINE void mesh_3d_emit(const mesh_3d_geometry_t* geometry, const triangle_list_t* list, triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, mesh_3d_strip_cursor_t from, mesh_3d_strip_cursor_t to)
{
    const mesh_t* mesh = geometry->mesh;
    interpolation_context_t context = { 0 };
    context.z_buffer = z_buffer;
    interpolation_context_t contexts[MESH_3D_DRAWS];
    mesh_3d_batch_t batch;

    mesh_3d_clip_context_t clip_context;
    clip_context.clip.camera = camera;
    clip_context.clip.near_z = geometry->near_z;
    clip_context.clip.scale_x = geometry->scale_x;
    clip_context.clip.scale_y = geometry->scale_y;
    clip_context.mesh = mesh;
    clip_context.projected_positions = geometry->projected_positions;
    clip_context.normals = geometry->lit_normals;
    mesh_3d_lighting_t lighting;
    mesh_3d_lighting_t lighting_cw;
    clip_context.lighting = &lighting;
    clip_context.lighting_cw = &lighting_cw;
    clip_context.outcodes = geometry->outcodes;
    const uint32_t checked = geometry->checked;

    for (uint32_t submesh_index = from.submesh; submesh_index < mesh->submeshes_count && (submesh_index < to.submesh || (submesh_index == to.submesh && to.strip != 0)); ++submesh_index)
    {
        const submesh_t* whole = &mesh->submeshes[submesh_index];
        const material_t* material = whole->material;
        if (material == NULL) { continue; }

        // The submesh's strips from the cursors. A copy of the submesh field by field: copying
        // the struct can call memcpy (ESP-IDF builds with -fno-builtin-memcpy).
        const uint32_t first_strip = submesh_index == from.submesh ? from.strip : 0;
        const uint32_t first_vertex = submesh_index == from.submesh ? from.vertex : 0;
        const uint32_t end_strip = submesh_index == to.submesh ? to.strip : whole->strip_lengths_count;
        const uint32_t end_vertex = submesh_index == to.submesh ? to.vertex : whole->strips_count;
        if (first_strip >= end_strip) { continue; }
        submesh_t part;
        part.strips = whole->strips + first_vertex;
        part.strips_count = (uint16_t)(end_vertex - first_vertex);
        part.strip_lengths = whole->strip_lengths + first_strip;
        part.strip_lengths_count = (uint16_t)(end_strip - first_strip);
        part.material = material;
        const submesh_t* submesh = &part;
        context.material = material;

        // The vertex size has to make sense for the scanline interpolator:
        // interpolate_scanline_zrgb expects 1 sr_fixed_t for 1/z and 3 for color after x and y,
        // interpolate_scanline_zrgbuv 2 more for the texcoord, interpolate_scanline_zrgbsuv s
        // between the colour and the texcoord, interpolate_scanline_zuv only 1/z and the
        // texcoord. A flat one's vertices have the same layout, the colour (and s) the same at
        // all three, as do those of a smooth triangle drawn flat (MESH_3D_DRAW_FLAT); one
        // drawn as replace (MESH_3D_DRAW_REPLACE) has interpolate_scanline_zuv's.
        const bool textured = material->diffuse_map != NULL;
        const bool replace = textured && material->texture_blend == MESH_3D_TEXTURE_REPLACE;
        const bool flat = !replace && material->shading == MESH_3D_SHADE_FLAT;
        const bool specular = textured && !replace && (material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0);
        const uint32_t kind = replace ? MESH_3D_SCANLINE_ZUV :
            specular ? (flat ? MESH_3D_SCANLINE_ZRGBSUV_FLAT : MESH_3D_SCANLINE_ZRGBSUV) :
            textured ? (flat ? MESH_3D_SCANLINE_ZRGBUV_FLAT : MESH_3D_SCANLINE_ZRGBUV) :
            (flat ? MESH_3D_SCANLINE_ZRGB_FLAT : MESH_3D_SCANLINE_ZRGB);
        const bool perspective = corrects_perspective(material);
        const uint32_t depth_mode = material->depth_mode & (MESH_3D_DEPTH_TEST_OFF | MESH_3D_DEPTH_WRITE_OFF);
        const uint32_t vertex_size = replace ? MESH_3D_VERTEX_SIZE_ZUV : specular ? MESH_3D_VERTEX_SIZE_ZRGBSUV : textured ? MESH_3D_VERTEX_SIZE_ZRGBUV : MESH_3D_VERTEX_SIZE_ZRGB;
        if (specular) { specular_color_of(context.specular, material, &geometry->light_color); }
        // The ways its triangles can be drawn (MESH_3D_DRAW_*): its kind, and a smooth one's
        // triangles of one colour flat, or (textured, without specular) white as replace.
        const uint32_t draws = replace || flat || specular ? 1u : textured ? 3u : 2u;
        const uint32_t kinds[MESH_3D_DRAWS] = { kind, textured ? MESH_3D_SCANLINE_ZRGBUV_FLAT : MESH_3D_SCANLINE_ZRGB_FLAT, MESH_3D_SCANLINE_ZUV };
        const uint32_t vertex_sizes[MESH_3D_DRAWS] = { vertex_size, vertex_size, MESH_3D_VERTEX_SIZE_ZUV };
        sr_interpolate_scanline_t interpolate_scanline[MESH_3D_DRAWS];
        for (uint32_t d = 0; d < draws; ++d)
        {
            interpolate_scanline[d] = interpolate_scanlines[perspective ? 1 : 0][kinds[d]][depth_mode];
            contexts[d] = context;
#if MESH_3D_PROFILE_COUNTERS
            contexts[d].scanline_pixels = &mesh_3d_profile_counters.scanline_pixels[kinds[d]][depth_mode];
#endif
        }
        for (uint32_t d = draws; d < MESH_3D_DRAWS; ++d) { interpolate_scanline[d] = NULL; }

        // The light as the submesh's normals are lit, and its colours; reversed for the
        // triangles drawn clockwise, if there are any (see emit_submesh).
        const uint32_t sides = culling_sides(material, geometry->mirrored);
        if (!replace)
        {
            const sr_fixed_t* direction = flat ? geometry->view_light_direction : geometry->light_direction;
            const sr_fixed_t* half = flat ? geometry->view_light_half : geometry->light_half;
            lighting_of(&lighting, material, direction, half, &geometry->light_color);
            if ((sides & MESH_3D_SIDE_CW) != 0)
            {
                const sr_fixed_t reversed_direction[3] = { -direction[0], -direction[1], -direction[2] };
                const sr_fixed_t reversed_half[3] = { -half[0], -half[1], -half[2] };
                lighting_of(&lighting_cw, material, reversed_direction, reversed_half, &geometry->light_color);
            }
        }
        bool draw = true;
#if MESH_3D_PROFILE
        draw = mesh_3d_profile_stage != mesh_3d_profile_assemble;
        for (uint32_t d = 0; d < draws; ++d)
        {
            if (mesh_3d_profile_stage == mesh_3d_profile_rasterize) { interpolate_scanline[d] = &interpolate_scanline_none; }
            if (mesh_3d_profile_stage == mesh_3d_profile_depth) { interpolate_scanline[d] = interpolate_scanlines_depth[depth_mode]; }
        }
#endif

        // With a list, the submesh's triangles go into batches of their own, which record
        // what drawing them takes, started as its triangles need them (mesh_3d_start_batch).
        // A batch is kept by its offset, as the list's block can move.
        batch.offset = 0;
        batch.draw = MESH_3D_DRAWS;
        const mesh_3d_emit_t emit = {
            list, segment, &batch, backbuffer, contexts,
            { interpolate_scanline[0], interpolate_scanline[1], interpolate_scanline[2] },
            { (uint16_t)vertex_sizes[0], (uint16_t)vertex_sizes[1], (uint16_t)vertex_sizes[2] },
            (uint16_t)checked, (uint8_t)draws, flat, (uint8_t)(flat ? (specular ? 4 : 3) : 0), perspective };
        clip_context.emit = emit;
        clip_context.material = material;
        clip_context.sides = (uint8_t)sides;
        clip_context.lighting = sides == MESH_3D_SIDE_CW ? &lighting_cw : &lighting;

        if (sides == (MESH_3D_SIDE_CCW | MESH_3D_SIDE_CW))
        {
            if (flat) { emit_submesh_both_flat(&clip_context, submesh, geometry->transformed_positions, draw); }
            else { emit_submesh_both(&clip_context, submesh, geometry->transformed_positions, draw); }
        }
        else if (clip_context.outcodes != 0)
        {
            if (flat) { emit_submesh_clipped_flat(&clip_context, submesh, geometry->transformed_positions, draw); }
            else { emit_submesh_clipped(&clip_context, submesh, geometry->transformed_positions, draw); }
        }
        else if (flat)
        {
            emit_submesh_flat(&clip_context, submesh, geometry->transformed_positions, draw);
        }
        else
        {
            // A copy whose address isn't taken, so that it can live in registers.
            const mesh_3d_clip_context_t context_copy = clip_context;
            emit_submesh(&context_copy, submesh, geometry->transformed_positions, draw, false, false, false);
        }

        if (list != NULL) { mesh_3d_end_batch(&emit); }
    }
}

// The cursors at the start and the end of a mesh's strips.
static const mesh_3d_strip_cursor_t mesh_3d_strips_start = { 0, 0, 0 };
static SR_ALWAYS_INLINE mesh_3d_strip_cursor_t mesh_3d_strips_end(const mesh_t* mesh)
{
    const mesh_3d_strip_cursor_t end = { mesh->submeshes_count, 0, 0 };
    return end;
}

#if MESH_3D_DEBUG_STRIPS || MESH_3D_DEBUG_VERTICES || MESH_3D_DEBUG_CLIP
// render_mesh_debug's font: proggy_clean_8pt_7b's glyphs from ' ' (which every font needs) to
// '9', the characters the overlays draw, so that mesh_3d.h needs no font from outside.
static const uint8_t mesh_3d_debug_font_bitmaps[] PROGMEM = {
    0x00, 0xFD, 0xB6, 0x80, 0x14, 0x29, 0xF9, 0x42, 0x9F, 0x94, 0x28, 0x23,
    0xE9, 0x47, 0x14, 0xBE, 0x20, 0x45, 0x52, 0xA2, 0x81, 0x45, 0x4A, 0xA2,
    0x62, 0x49, 0x19, 0x96, 0x28, 0x9D, 0xE0, 0x29, 0x49, 0x24, 0x48, 0x80,
    0x89, 0x12, 0x49, 0x4A, 0x00, 0x25, 0x5D, 0x52, 0x00, 0x21, 0x3E, 0x42,
    0x00, 0x56, 0xF8, 0xC0, 0x08, 0x44, 0x22, 0x11, 0x08, 0x84, 0x00, 0x74,
    0x63, 0x5A, 0xC6, 0x2E, 0x23, 0x28, 0x42, 0x10, 0x9F, 0x74, 0x42, 0x22,
    0x22, 0x1F, 0x74, 0x42, 0x60, 0x86, 0x2E, 0x08, 0x62, 0x92, 0x8B, 0xF0,
    0x82, 0xFC, 0x21, 0xE0, 0x86, 0x2E, 0x32, 0x21, 0xE8, 0xC6, 0x2E, 0xF8,
    0x44, 0x22, 0x11, 0x08, 0x74, 0x62, 0xE8, 0xC6, 0x2E, 0x74, 0x63, 0x17,
    0x84, 0x4C,
};
static const sr_glyph_t mesh_3d_debug_font_glyphs[] PROGMEM = {
    {     0,    0,   1,   1,   7,    0,    0 },   // 0x20 ' '
    {     1,    0,   1,   8,   7,    3,   -7 },   // 0x21 '!'
    {     2,    0,   3,   3,   7,    2,   -8 },   // 0x22 '"'
    {     4,    0,   7,   8,   7,    0,   -7 },   // 0x23 '#'
    {    11,    0,   5,   9,   7,    1,   -7 },   // 0x24 '$'
    {    17,    0,   7,   8,   7,    0,   -7 },   // 0x25 '%'
    {    24,    0,   6,   8,   7,    1,   -7 },   // 0x26 '&'
    {    30,    0,   1,   3,   7,    3,   -8 },   // 0x27 '''
    {    31,    0,   3,  11,   7,    2,   -8 },   // 0x28 '('
    {    36,    0,   3,  11,   7,    2,   -8 },   // 0x29 ')'
    {    41,    0,   5,   5,   7,    1,   -5 },   // 0x2A '*'
    {    45,    0,   5,   5,   7,    1,   -5 },   // 0x2B '+'
    {    49,    0,   2,   4,   7,    1,   -1 },   // 0x2C ','
    {    50,    0,   5,   1,   7,    1,   -3 },   // 0x2D '-'
    {    51,    0,   1,   2,   7,    2,   -1 },   // 0x2E '.'
    {    52,    0,   5,  10,   7,    1,   -8 },   // 0x2F '/'
    {    59,    0,   5,   8,   7,    1,   -7 },   // 0x30 '0'
    {    64,    0,   5,   8,   7,    1,   -7 },   // 0x31 '1'
    {    69,    0,   5,   8,   7,    1,   -7 },   // 0x32 '2'
    {    74,    0,   5,   8,   7,    1,   -7 },   // 0x33 '3'
    {    79,    0,   6,   8,   7,    1,   -7 },   // 0x34 '4'
    {    85,    0,   5,   8,   7,    1,   -7 },   // 0x35 '5'
    {    90,    0,   5,   8,   7,    1,   -7 },   // 0x36 '6'
    {    95,    0,   5,   8,   7,    1,   -7 },   // 0x37 '7'
    {   100,    0,   5,   8,   7,    1,   -7 },   // 0x38 '8'
    {   105,    0,   5,   8,   7,    1,   -7 },   // 0x39 '9'
};
static const sr_font_t mesh_3d_debug_font = { (uint8_t*)mesh_3d_debug_font_bitmaps, (sr_glyph_t*)mesh_3d_debug_font_glyphs, 0x20, 0x39, 13, 9, sr_font_concat_bitmaps };

// Draws render_mesh's debugging overlays for a mesh whose triangles it has drawn.
static void render_mesh_debug(const mesh_3d_geometry_t* geometry, sr_backbuffer_t* backbuffer, const camera_t* camera)
{
    const mesh_t* mesh = geometry->mesh;
    const sr_fixed_t* transformed_positions = geometry->transformed_positions;
    const sr_fixed_t* projected_positions = geometry->projected_positions;
    const sr_fixed_t* transformed_normals = geometry->transformed_normals;
    const uint32_t position_entries = geometry->position_entries;
    const sr_font_t* debug_font = &mesh_3d_debug_font;
    SR_UNUSED(debug_font);
    SR_UNUSED(mesh);
    SR_UNUSED(transformed_positions);
    SR_UNUSED(projected_positions);
    SR_UNUSED(transformed_normals);
    SR_UNUSED(position_entries);
    SR_UNUSED(camera);

    #if MESH_3D_DEBUG_STRIPS
    for (uint32_t submesh_index = 0; submesh_index < mesh->submeshes_count; ++submesh_index)
    {
        const submesh_t* submesh = &mesh->submeshes[submesh_index];
        if (submesh->material == NULL) { continue; }
        for (uint32_t i = 0, j = 0; i < submesh->strip_lengths_count; ++i)
        {
            int32_t strip_length = submesh->strip_lengths[i];
            assert(strip_length >= 3);

            assert(j < submesh->strips_count); const vertex_t* v0 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v1 = &submesh->strips[j++];
            assert(j < submesh->strips_count); const vertex_t* v2 = &submesh->strips[j];
            bool odd = false;

            for (strip_length -= 3; strip_length >= 0; --strip_length)
            {
                assert(v0->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V0 = &transformed_positions[v0->position * MESH_3D_POSITION_SIZE];
                assert(v1->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V1 = &transformed_positions[v1->position * MESH_3D_POSITION_SIZE];
                assert(v2->position * MESH_3D_POSITION_SIZE < mesh->position_count);
                const sr_fixed_t* V2 = &transformed_positions[v2->position * MESH_3D_POSITION_SIZE];

                // Culling
                sr_fixed_t N[3];
                if ((facing_side(facing_normal(V0, V1, V2, N)) & culling_sides(submesh->material, geometry->mirrored)) != 0)
                {
                    assert(v0->normal * MESH_3D_NORMAL_SIZE < mesh->normal_count);
                    const sr_fixed_t* N0 = &transformed_normals[v0->normal * MESH_3D_NORMAL_SIZE];

                    sr_fixed_t V[3] = {
                        (V0[0] + V1[0] + V2[0]) / 3,
                        (V0[1] + V1[1] + V2[1]) / 3,
                        (V0[2] + V1[2] + V2[2]) / 3
                    };
                    sr_fixed_t VN[3] = { V[0] + N0[0], V[1] + N0[1], V[2] + N0[2] };
                    camera_project_point(V, camera, geometry->scale_x, geometry->scale_y, V);
                    camera_project_point(VN, camera, geometry->scale_x, geometry->scale_y, VN);

                    int32_t x0 = SR_FIXED_TO_INT32(V[0]);
                    int32_t y0 = SR_FIXED_TO_INT32(V[1]);
                    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x0 - 1, y0 - 1, 3, 3, SR_PIXEL_RED);
                    char s[16]; snprintf(s, sizeof(s), "%d/%d", i, j);
                    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(s), s, x0 + 2, y0 + 2 + debug_font->baseline, 0, 0, debug_font, SR_PIXEL_RED);

                    int32_t x1 = SR_FIXED_TO_INT32(VN[0]);
                    int32_t y1 = SR_FIXED_TO_INT32(VN[1]);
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
    for (uint32_t i = 0, j = 0; j < position_entries; ++i, j += MESH_3D_POSITION_SIZE)
    {
        const sr_fixed_t* v = &projected_positions[j];
        int32_t x = SR_FIXED_TO_INT32(v[0]);
        int32_t y = SR_FIXED_TO_INT32(v[1]);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x - 1, y - 1, 3, 3, SR_PIXEL_WHITE);
        char s[16]; snprintf(s, sizeof(s), "%d", (int)i);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(s), s, x + 2, y + 2 + debug_font->baseline, 0, 0, debug_font, SR_PIXEL_WHITE);
    }
    #endif

    #if MESH_3D_DEBUG_CLIP
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)geometry->left, (int16_t)geometry->top, (int16_t)(geometry->right - geometry->left), (int16_t)(geometry->bottom - geometry->top), SR_PIXEL_CYAN);
    #endif
}
#endif

// Renders a mesh straight into a backbuffer that doesn't record (or into a band of one that
// does, as it is replayed).
static void render_mesh_to(sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    mesh_3d_geometry_t geometry;
    if (!mesh_3d_geometry(&geometry, NULL, NULL, backbuffer, z_buffer, camera, light, mesh, model)) { return; }
    mesh_3d_emit(&geometry, NULL, NULL, backbuffer, z_buffer, camera, mesh_3d_strips_start, mesh_3d_strips_end(mesh));
#if MESH_3D_DEBUG_STRIPS || MESH_3D_DEBUG_VERTICES || MESH_3D_DEBUG_CLIP
    // Drawn straight away, so not when preparing.
    render_mesh_debug(&geometry, backbuffer, camera);
#endif
}

// render_mesh into a backbuffer that records: what it records.
typedef struct
{
    z_buffer_t* z_buffer;
    camera_t camera;
    light_t light;
    const mesh_t* mesh;
    transform_t model;
} render_mesh_recorded_t;

// Renders a recorded mesh in a band (an sr_draw_callback_t).
static void render_mesh_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const render_mesh_recorded_t* recorded = (const render_mesh_recorded_t*)data;
    render_mesh_to(backbuffer, recorded->z_buffer, &recorded->camera, &recorded->light, recorded->mesh, &recorded->model);
}

void render_mesh(sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    assert(backbuffer != NULL);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        render_mesh_recorded_t recorded;
        recorded.z_buffer = z_buffer;
        recorded.camera = *camera;
        recorded.light = *light;
        recorded.mesh = mesh;
        recorded.model = *model;
        // Only into the bands of the rows its bounding box can reach, if any.
        int32_t first_row;
        int32_t last_row;
        if (sr_scissor_is_empty(backbuffer) || !mesh_3d_rows(mesh, camera, backbuffer, model, &first_row, &last_row)) { return; }
        sr_draw_callback(backbuffer, (int16_t)first_row, (int16_t)last_row, &render_mesh_recorded, &recorded, sizeof(recorded));
        return;
    }
    render_mesh_to(backbuffer, z_buffer, camera, light, mesh, model);
}


// Emits a mesh's triangles from one strip cursor to another into a segment: one copy of the
// triangle loop for every way of preparing a mesh, whole or a part at a time, so that a
// scene that does both doesn't run two of them through the instruction cache.
static SR_NOINLINE void prepare_mesh_emit(const mesh_3d_geometry_t* geometry, const triangle_list_t* list, triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, mesh_3d_strip_cursor_t from, mesh_3d_strip_cursor_t to)
{
    mesh_3d_emit(geometry, list, segment, backbuffer, z_buffer, camera, from, to);
}

// Prepares a whole mesh into a segment, as render_mesh would draw it.
static void prepare_mesh_to(const triangle_list_t* list, triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    mesh_3d_geometry_t geometry;
    if (!mesh_3d_geometry(&geometry, list, segment, backbuffer, z_buffer, camera, light, mesh, model)) { return; }
    prepare_mesh_emit(&geometry, list, segment, backbuffer, z_buffer, camera, mesh_3d_strips_start, mesh_3d_strips_end(mesh));
}

void prepare_mesh(triangle_list_t* list, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_t* mesh, const transform_t* model)
{
    assert(list != NULL);
    if (sr_scissor_is_empty(backbuffer)) { return; }
    triangle_list_segment_t* segment = triangle_list_add_segments(list, backbuffer, 1);
    if (segment == NULL) { return; }
    prepare_mesh_to(list, segment, backbuffer, z_buffer, camera, light, mesh, model);
}

#if MESH_3D_SPLIT_PARTS < 2
#error MESH_3D_SPLIT_PARTS must be at least 2 (set MESH_3D_SPLIT_COST to 0 not to split meshes)
#endif

// A mesh prepare_meshes splits into parts, so that the threads share it: its geometry, which
// the parts share, worked out in two runs of jobs. The first transforms its positions (and
// normals) a range at a time, giving each range's bounds; the second emits its strips a
// range at a time, each into a segment of its own, in order, so that the triangles are drawn
// in the order they would be if it were prepared whole.
typedef struct
{
    mesh_3d_geometry_t geometry;
    uint32_t segment;                   // Its first part's segment, from the first prepare_meshes added.
    uint32_t parts;
    bool visible;                       // Whether its triangles can reach the scissor (after the first run).
    mesh_3d_strip_cursor_t cuts[MESH_3D_SPLIT_PARTS + 1]; // Where each part's strips start, then the end.
    mesh_3d_bounds_t bounds[MESH_3D_SPLIT_PARTS];         // Each part's positions' bounds.
} prepare_meshes_split_t;

typedef struct
{
    const triangle_list_t* list;
    triangle_list_segment_t* segments;
    sr_backbuffer_t* backbuffer;
    z_buffer_t* z_buffer;
    const camera_t* camera;
    const light_t* light;
    const mesh_instance_t* instances;
    uint32_t count;                     // How many instances there are.
    const uint32_t* order;              // What each job prepares (see prepare_meshes_job), or NULL for job i, instance i.
    const uint32_t* segment_of;         // Each instance's (first) segment, or NULL for instance i, segment i.
    const uint32_t* transforms;         // What each transforming job transforms: split * MESH_3D_SPLIT_PARTS + part.
    prepare_meshes_split_t* splits;
} prepare_meshes_t;

// Roughly how long a mesh takes to prepare: its positions and its strips' vertices.
static uint32_t prepare_meshes_cost(const mesh_t* mesh)
{
    uint32_t cost = mesh->position_count / MESH_3D_POSITION_SIZE;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { cost += mesh->submeshes[i].strips_count; }
    return cost;
}

// How many parts prepare_meshes splits a mesh of the given cost into: one for every
// MESH_3D_SPLIT_COST, up to MESH_3D_SPLIT_PARTS, or 1 (not split) below twice that cost. A
// mesh that costs no more than the others prepared with it together was once left whole, as
// on two threads one could prepare it while the other prepared them; but then three equal
// meshes went to two threads whole, one taking two of them. On the ESP32, splitting each of
// test_3d_shading's three teapots made its prepare 11% faster on both cores (21.4 to 18.9 ms),
// while splitting test_3d_scene's Crash, about half that scene's cost, made its prepare 4%
// slower (5.9 to 6.1 ms), hidden behind the send.
static uint32_t prepare_meshes_parts(uint32_t cost)
{
    uint32_t parts = MESH_3D_SPLIT_COST > 0 ? cost / MESH_3D_SPLIT_COST : 1;
    if (parts > MESH_3D_SPLIT_PARTS) { parts = MESH_3D_SPLIT_PARTS; }
    return parts >= 2 ? parts : 1;
}

// Cuts a mesh's strips into parts of about the same number of vertices, at strips' starts.
static void prepare_meshes_cut(const mesh_t* mesh, uint32_t parts, mesh_3d_strip_cursor_t* cuts)
{
    uint32_t total = 0;
    for (uint32_t s = 0; s < mesh->submeshes_count; ++s) { total += mesh->submeshes[s].strips_count; }
    cuts[0] = mesh_3d_strips_start;
    uint32_t part = 1;
    uint32_t before = 0;                // Vertices in the submeshes before this one.
    for (uint32_t s = 0; s < mesh->submeshes_count && part < parts; ++s)
    {
        const submesh_t* submesh = &mesh->submeshes[s];
        uint32_t vertex = 0;
        for (uint32_t strip = 0; strip < submesh->strip_lengths_count && part < parts; ++strip)
        {
            // A part ends before the first strip that starts at or past its share.
            while (part < parts && before + vertex >= total * part / parts)
            {
                cuts[part].submesh = s;
                cuts[part].strip = strip;
                cuts[part].vertex = (uint16_t)vertex;
                ++part;
            }
            vertex += submesh->strip_lengths[strip];
        }
        before += submesh->strips_count;
    }
    // Any parts left over are empty.
    for (; part <= parts; ++part) { cuts[part] = mesh_3d_strips_end(mesh); }
}

// Transforms one range of a split mesh's positions and normals (an sr_job_t, the first run).
static void prepare_meshes_transform_job(void* data, uint32_t job)
{
    const prepare_meshes_t* prepare = (const prepare_meshes_t*)data;
    const uint32_t code = prepare->transforms[job];
    prepare_meshes_split_t* split = &prepare->splits[code / MESH_3D_SPLIT_PARTS];
    const uint32_t part = code % MESH_3D_SPLIT_PARTS;
    const mesh_3d_geometry_t* geometry = &split->geometry;
    const uint32_t positions = geometry->position_entries / MESH_3D_POSITION_SIZE;
    const uint32_t normals = geometry->normal_entries / MESH_3D_NORMAL_SIZE;
    mesh_3d_transform_positions(geometry, prepare->camera, positions * part / split->parts * MESH_3D_POSITION_SIZE,
        positions * (part + 1) / split->parts * MESH_3D_POSITION_SIZE, &split->bounds[part]);
    mesh_3d_transform_normals(geometry, normals * part / split->parts * MESH_3D_NORMAL_SIZE, normals * (part + 1) / split->parts * MESH_3D_NORMAL_SIZE);
}

// Prepares an instance whole into its own segment, or one part of a split one into its part's
// (an sr_job_t, the second run): the job's code is the instance's index, or count +
// split * MESH_3D_SPLIT_PARTS + part.
static void prepare_meshes_job(void* data, uint32_t job)
{
    const prepare_meshes_t* prepare = (const prepare_meshes_t*)data;
    const uint32_t code = prepare->order != NULL ? prepare->order[job] : job;
    if (code < prepare->count)
    {
        const mesh_instance_t* instance = &prepare->instances[code];
        triangle_list_segment_t* segment = &prepare->segments[prepare->segment_of != NULL ? prepare->segment_of[code] : code];
        prepare_mesh_to(prepare->list, segment, prepare->backbuffer, prepare->z_buffer, prepare->camera, prepare->light, instance->mesh, &instance->model);
    }
    else
    {
        const prepare_meshes_split_t* split = &prepare->splits[(code - prepare->count) / MESH_3D_SPLIT_PARTS];
        const uint32_t part = (code - prepare->count) % MESH_3D_SPLIT_PARTS;
        if (!split->visible) { return; }
        prepare_mesh_emit(&split->geometry, prepare->list, &prepare->segments[split->segment + part], prepare->backbuffer, prepare->z_buffer, prepare->camera,
            split->cuts[part], split->cuts[part + 1]);
    }
}

void prepare_meshes(triangle_list_t* list, sr_backbuffer_t* backbuffer, z_buffer_t* z_buffer, const camera_t* camera, const light_t* light, const mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run)
{
    assert(list != NULL);
    assert(instances != NULL || count == 0);
    if (count == 0 || sr_scissor_is_empty(backbuffer)) { return; }

#if MESH_3D_PROFILE || MESH_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif

    if (run == NULL)
    {
        // One after another, each into its own segment, added before any of them is prepared
        // (so that adding them can't move the others), in the instances' order.
        triangle_list_segment_t* segments = triangle_list_add_segments(list, backbuffer, count);
        if (segments == NULL) { return; }
        for (uint32_t i = 0; i < count; ++i) { prepare_mesh_to(list, &segments[i], backbuffer, z_buffer, camera, light, instances[i].mesh, &instances[i].model); }
        return;
    }

    // Which meshes are split (the big ones, so that none keeps one thread busy while the others
    // run out of work) and into how many parts, each of which takes a segment and a job.
    uint32_t split_count = 0;
    uint32_t split_parts = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t mesh_cost = prepare_meshes_cost(instances[i].mesh);
        const uint32_t parts = prepare_meshes_parts(mesh_cost);
        if (parts > 1)
        {
            ++split_count;
            split_parts += parts;
        }
    }
    const uint32_t jobs = count - split_count + split_parts;

    // The jobs' memory: their order and costs, each instance's segment, the transforming jobs
    // and the split meshes.
    const size_t order_bytes = TRIANGLE_LIST_ALIGN(sizeof(uint32_t) * ((size_t)jobs * 2 + count + split_parts));
    const size_t bytes = order_bytes + sizeof(prepare_meshes_split_t) * split_count;
    uint8_t* memory = (uint8_t*)triangle_list_grow(list->allocator, list->jobs, 0, &list->jobs_capacity, bytes, 512);
    // Kept now: growing it freed the old block, and the list frees it even if nothing below
    // gets to use it.
    if (memory != NULL) { list->jobs = memory; }

    // A segment for each job, added before any of them is prepared (so that adding them can't
    // move the others), in the instances' order and each split instance's parts in order. With
    // no room to order or split them, the instances whole, in the order given.
    triangle_list_segment_t* segments = triangle_list_add_segments(list, backbuffer, memory != NULL ? jobs : count);
    if (segments == NULL) { return; }
    prepare_meshes_t prepare = { list, segments, backbuffer, z_buffer, camera, light, instances, count, NULL, NULL, NULL, NULL };
    if (memory == NULL)
    {
        run(&prepare_meshes_job, &prepare, count);
        return;
    }
    uint32_t* order = (uint32_t*)memory;
    uint32_t* cost = order + jobs;
    uint32_t* segment_of = cost + jobs;
    uint32_t* transforms = segment_of + count;
    prepare_meshes_split_t* splits = (prepare_meshes_split_t*)(memory + order_bytes);
    prepare.order = order;
    prepare.segment_of = segment_of;
    prepare.transforms = transforms;
    prepare.splits = splits;

    // Biggest first, so that the threads finish together rather than one of them taking a big
    // job last. The order the jobs run in doesn't matter otherwise, as each has a segment of
    // its own. An insertion sort, which is stable: O(n^2) in the worst case (jobs given
    // smallest first), O(n) when they're nearly in order. For test_3d_scene's 29 instances
    // that is at most 406 comparisons of costs, about 10 us on the ESP32
    // against a prepare of nearly 5 ms; a scene of thousands of instances would want a sort
    // in O(n log n) instead.
    uint32_t job = 0;
    uint32_t segment = 0;
    uint32_t split_index = 0;
    uint32_t transform = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const mesh_t* mesh = instances[i].mesh;
        const uint32_t mesh_cost = prepare_meshes_cost(mesh);
        const uint32_t parts = prepare_meshes_parts(mesh_cost);
        segment_of[i] = segment;
        uint32_t codes[MESH_3D_SPLIT_PARTS];
        uint32_t costs[MESH_3D_SPLIT_PARTS];
        if (parts == 1)
        {
            codes[0] = i;
            costs[0] = mesh_cost;
        }
        else
        {
            // Started here, on this thread: its transforms, light and scratch (in its first
            // part's segment), then where its parts' strips start.
            prepare_meshes_split_t* split = &splits[split_index];
            split->segment = segment;
            split->parts = parts;
            split->visible = mesh_3d_begin(&split->geometry, list, &segments[segment], backbuffer, camera, light, mesh, &instances[i].model);
            prepare_meshes_cut(mesh, parts, split->cuts);
            for (uint32_t k = 0; k < parts; ++k)
            {
                codes[k] = count + split_index * MESH_3D_SPLIT_PARTS + k;
                // A part's cost: its strips' vertices, as its positions are transformed first.
                uint32_t part_cost = 0;
                for (uint32_t s = split->cuts[k].submesh; s <= split->cuts[k + 1].submesh && s < mesh->submeshes_count; ++s)
                {
                    const uint32_t first = s == split->cuts[k].submesh ? split->cuts[k].vertex : 0;
                    const uint32_t end = s == split->cuts[k + 1].submesh ? split->cuts[k + 1].vertex : mesh->submeshes[s].strips_count;
                    part_cost += end > first ? end - first : 0;
                }
                costs[k] = part_cost;
                if (split->visible) { transforms[transform++] = split_index * MESH_3D_SPLIT_PARTS + k; }
            }
            ++split_index;
        }
        segment += parts;
        for (uint32_t k = 0; k < parts; ++k, ++job)
        {
            cost[job] = costs[k];
            uint32_t j = job;
            for (; j > 0 && cost[j - 1] < costs[k]; --j)
            {
                order[j] = order[j - 1];
                cost[j] = cost[j - 1];
            }
            order[j] = codes[k];
            cost[j] = costs[k];
        }
    }

    // The split meshes' positions and normals, then from their bounds whether each can reach
    // the scissor, and how.
    if (transform > 0)
    {
        run(&prepare_meshes_transform_job, &prepare, transform);
        for (uint32_t s = 0; s < split_count; ++s)
        {
            prepare_meshes_split_t* split = &splits[s];
            if (!split->visible) { continue; }
            mesh_3d_bounds_t bounds = split->bounds[0];
            for (uint32_t k = 1; k < split->parts; ++k)
            {
                const mesh_3d_bounds_t* part = &split->bounds[k];
                if (part->min_x < bounds.min_x) { bounds.min_x = part->min_x; }
                if (part->min_y < bounds.min_y) { bounds.min_y = part->min_y; }
                if (part->max_x > bounds.max_x) { bounds.max_x = part->max_x; }
                if (part->max_y > bounds.max_y) { bounds.max_y = part->max_y; }
                bounds.behind += part->behind;
            }
            split->visible = mesh_3d_bound(&split->geometry, backbuffer, &bounds);
        }
    }

    run(&prepare_meshes_job, &prepare, jobs);
}

#endif // MESH_3D_IMPLEMENTATION
