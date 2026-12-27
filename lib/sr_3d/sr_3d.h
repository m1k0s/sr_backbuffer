// SPDX-License-Identifier: Zlib
// Copyright (c) 2023-2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_3D_H_
#define SR_3D_H_

#include "sr_backbuffer.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

// Released with one version of sr_backbuffer.h, this one's: a copy from another release may not
// match it.
#if SR_BACKBUFFER_VERSION != 0x000900
#error "sr_3d.h needs the sr_backbuffer.h of its own release, 0.9.0"
#endif

#if SR_ATTRIBUTES_MAX_SIZE < 9
#error "sr_3d.h needs SR_ATTRIBUTES_MAX_SIZE of at least 9: a texture with mipmaps, perspective correction and specular use them all"
#endif

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_3d.h
 *  A fixed-point 3D renderer for meshes, drawing into sr_backbuffer.h backbuffers. The
 *  implementation is in this single header.
 *
 *  - **Meshes** (sr_3d_mesh_t): submeshes of triangle strips, each with one material. Their
 *    vertices have positions (16 bits per coordinate), normals (8 bits), texture coordinates
 *    and colours, which can be specified per triangle, per vertex or for the whole mesh. Meshes
 *    can stay in program memory. mesh_3d_unity_exporter exports them from Unity.
 *  - **Animation:** a mesh can have a skin (sr_3d_skin_t), each vertex on one or two bones with
 *    key frames of the bones' transforms, and clips of the key frames (sr_3d_animation_clip_t).
 *    A pose (sr_3d_pose_t, sr_3d_animation_pose()) blends two frames as the mesh is drawn, and
 *    sr_3d_skin_bone_transform() gives a bone's transform in it, to attach something to the
 *    bone. An animator (sr_3d_animator_t) plays clips, pauses, changes speed and blends from one
 *    clip into another. Its clips can animate any values as well, such as a
 *    placement's parts, blended by sr_3d_linear_interpolate() and sr_3d_quaternion_interpolate().
 *  - **Materials** (sr_3d_material_t): Blinn-Phong lighting from an ambient light and several
 *    coloured directional, omni and spot lights (sr_3d_lighting_t),
 *    calculated per vertex or per triangle. Materials can use a diffuse texture, perspective-
 *    correct or affine interpolation, different face-culling and depth-test modes, and a depth
 *    offset for decals. A texture can have mipmaps (sr_pixmap_create()), smaller copies that are
 *    drawn far away so that it does not shimmer. Materials can also write depth without colour, for a
 *    depth pre-pass or occluder. Materials can be translucent (sr_3d_material_t::transparency), additive
 *    (SR_3D_BLEND_ADD) or blended by the alpha of a diffuse alpha pixmap. A draw call can fade a
 *    mesh (sr_3d_draw_mesh_args_t::fade), override the material for every submesh or for single
 *    ones (sr_3d_draw_mesh_args_t::materials), or draw only selected submeshes
 *    (sr_3d_draw_mesh_args_t::submeshes). This lets you draw blended submeshes
 *    (sr_3d_material_blends()) after opaque ones.
 *  - **Placement:** affine transforms (sr_3d_transform_t) put meshes, the camera and the light in
 *    the world. The camera (sr_3d_camera_t) has a perspective or an orthographic projection
 *    (sr_3d_projection_t), the latter for isometric views and a light's shadow map. Quaternions
 *    (sr_3d_quaternion_t) represent rotations that can be combined and blended, as in animation.
 *    A placement (sr_3d_placement_t) combines a position, rotation and scale into a transform.
 *  - **Sprites** (sr_3d_sprite_t): camera-facing billboards, each showing an image or sprite-sheet
 *    frame. They can have a size in world units or use their image's pixel size. They are depth-
 *    tested against meshes, and keyed pixels are cut out (sr_3d_draw_sprites(),
 *    sr_3d_prepare_sprites()). Alpha pixmaps blend by their alpha; additive sprites add their
 *    colour (SR_3D_BLEND_ADD). Each sprite can fade out (sr_3d_sprite_instance_t::fade) and have
 *    a scale of its own (sr_3d_sprite_instance_t::scale).
 *  - **Particles** (sr_3d_particles_t): fire, smoke, sparks and fountains, simulated from an
 *    emitter (sr_3d_particles_emitter_t) and drawn as sprites.
 *  - **Fog** (sr_3d_fog_t): fades objects towards a colour with distance along the view. Pass fog
 *    to a mesh or sprite draw call (sr_3d_draw_mesh_args_t::fog).
 *  - **Depth:** a z-buffer (sr_3d_z_buffer_t) stores 1/z, or evenly spaced depth values under an
 *    orthographic projection. It is cleared lazily. You can omit it to save memory and draw meshes
 *    back to front. You can also draw meshes and sprites into the z-buffer alone (with a NULL
 *    backbuffer) to save their depth.
 *  - **Drawing:** sr_3d_clear() clears the backbuffer and z-buffer to a colour, or to an image and
 *    depth saved from an earlier frame. It can also clear only the z-buffer, allowing another pass
 *    over the existing image. sr_3d_draw_mesh() draws a mesh; sr_3d_draw_sprites() draws sprites.
 *    Calls made on a display's backbuffer are deferred and batched. They can therefore be made
 *    before sr_display_wait(), which prepares the batch while the previous frame is being sent.
 *    Triangle lists split preparation and drawing into two steps: meshes are prepared on several
 *    threads while the backbuffer is busy, then drawn in row bands, also on several threads.
 *  - **Picking:** sr_3d_camera_ray() makes a ray through a screen point. Use sr_3d_pick_mesh() to
 *    find a mesh hit and its triangle, depth, world-space point and normal, plus the interpolated
 *    vertex values (sr_3d_hit_texcoords() gives texture coordinates). sr_3d_pick_sprite() finds
 *    sprites only where their pixels are drawn and reports the texel.
 *  - **Profiling and debugging:** builds that count what is drawn, stop after a stage, or draw
 *    strips, vertices and bounds over the picture (see the configuration below).
 *
 *  @code
 *  mesh -> transform, cull, light, clip, project -> rasterise, texture, depth test -> backbuffer
 *          |-------- sr_3d_prepare_mesh() -------|  |---- sr_3d_draw_triangle_list() ---|
 *          |--------------------------- sr_3d_draw_mesh() ----------------------------------|
 *  @endcode
 *
 *  A mesh's model transform takes its model space to world space and the camera's transform
 *  takes view space to world space. View space is right-handed, as OpenGL's: +x to the right, +y
 *  up the screen and the camera at the origin looking down -z. Front faces are counter-clockwise
 *  as the camera sees them.
 *
 *  Include this header after configuring sr_backbuffer.h, consistently in every translation
 *  unit. Define SR_3D_IMPLEMENTATION before including it in exactly one file. A frame:
 *  @code
 *  // Once:
 *  sr_3d_camera_t camera;
 *  sr_3d_transform_identity(&camera.transform);
 *  sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
 *  camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
 *  camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
 *  sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60),
 *      SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_HALF, SR_INT32_TO_FIXED(100));
 *  sr_3d_lighting_t lighting = { .ambient = { SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 5 } };
 *  lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
 *  sr_3d_transform_identity(&lighting.lights[0].transform);
 *  sr_3d_z_buffer_t* z_buffer =
 *      sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, allocator);
 *
 *  // Each frame:
 *  sr_3d_transform_t model;
 *  sr_3d_transform_identity(&model);
 *  sr_3d_transform_rotate_y(&model, sina, cosa);
 *  sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &cube_mesh, NULL, &model);
 *  sr_display_wait(display);       // prepares the cube while the last frame is sent
 *  // 2D drawn here goes over the cube.
 *  sr_display_present(display);
 *  @endcode
 */

// ---------------------------------------------------------------------------------------
// Configuration. Each of these can be defined before this file is included (or in the
// build flags) to change it. Define them the same way in every translation unit: the
// profiling switches change the declarations; the rest change what the implementation
// does. The fixed-point format is sr_backbuffer.h's.

/**
 *  @defgroup sr_3d_config 3D configuration
 *  The switches that configure a build of sr_3d.h. Define a switch before the header is
 *  included, the same way in every file, or leave it to its default.
 *  @{
 */

/**
 *  1 (the default) to support perspective-correct colours and texture coordinates, which each
 *  material turns on or off (sr_3d_material_t::perspective). 0 draws every material affine
 *  (SR_3D_PERSPECTIVE_AFFINE), with less code.
 */
#ifndef SR_3D_PERSPECTIVE_CORRECTION
#define SR_3D_PERSPECTIVE_CORRECTION 1
#endif

/**
 *  The most pixels between perspective-correction divisions along a span (64 by default).
 *  Colours and texture coordinates are corrected at each division. Between two divisions, colours
 *  are stepped linearly, as in Quake, and so are texture coordinates where that draws no texel more
 *  than an eighth of a pixel from its per-pixel-corrected position. Elsewhere, as on a near surface
 *  that is almost edge-on, texture coordinates follow a quadratic curve, and the divisions are as
 *  close together as keep that within an eighth of a pixel too, but no closer than 8 pixels. The
 *  value must be a power of two. A value of 1 corrects every pixel, and values up to 8 only step
 *  linearly, which leaves the curves' pixel loops out of the build: about 120 KB of flash on the
 *  ESP32. Depth remains exact at every step.
 */
#ifndef SR_3D_PERSPECTIVE_STEP
#define SR_3D_PERSPECTIVE_STEP 64
#endif

/**
 *  Number of fractional bits in the 1/z value stored in a z-buffer entry (sr_3d_depth_t): 14 by
 *  default. Depths closer than 2^(SR_3D_DEPTH_BITS - 16) units (0.25 at 14) saturate to the
 *  nearest value. At distance z, the smallest distinguishable depth difference is about
 *  z^2 / 2^SR_3D_DEPTH_BITS units. Increase this value if the scene's near plane is further away.
 *  The maximum is 22. Orthographic projection spreads depth across all entries, regardless of
 *  this setting (sr_3d_orthographic_init()).
 */
#ifndef SR_3D_DEPTH_BITS
#define SR_3D_DEPTH_BITS 14
#endif

/**
 *  1 to build sr_3d_draw_mesh() with staged profiling: it stops after the stage
 *  sr_3d_profile_stage names, so that each stage can be timed by difference, as the perf suite
 *  does. Costs nothing when 0, the default.
 */
#ifndef SR_3D_PROFILE
#define SR_3D_PROFILE 0
#endif

/**
 *  1 to build with counters of what is drawn (sr_3d_profile_counters), at the cost of an
 *  addition per mesh, vertex or span and a few compares per triangle, never anything per pixel.
 *  Reset them each frame with sr_3d_profile_counters_reset(). Costs nothing when 0, the default.
 */
#ifndef SR_3D_PROFILE_COUNTERS
#define SR_3D_PROFILE_COUNTERS 0
#endif

/**
 *  The most pixels each way of a triangle that sr_3d_profile_counters_t::small_triangles counts:
 *  one whose setup outweighs its pixels. 4 by default.
 */
#ifndef SR_3D_PROFILE_SMALL_TRIANGLE
#define SR_3D_PROFILE_SMALL_TRIANGLE 4
#endif

/**
 *  The fewest pixels each way of a triangle that sr_3d_profile_counters_t::big_triangles counts:
 *  one whose spans outweigh its setup. 50 by default.
 */
#ifndef SR_3D_PROFILE_BIG_TRIANGLE
#define SR_3D_PROFILE_BIG_TRIANGLE 50
#endif

/**
 *  Places the scanline functions of the default depth mode, as SR_HOT places sr_backbuffer.h's.
 *  SR_HOT by default. The rest of the renderer stays where code normally goes: on the
 *  ESP32, each byte in IRAM is a byte less of internal RAM for the frame.
 */
#ifndef SR_3D_HOT
#define SR_3D_HOT SR_HOT
#endif

/**
 *  1 to draw each front-facing triangle's centre and its first vertex's normal over what
 *  sr_3d_draw_mesh() draws, labelled with the strip and vertex. Not for triangle lists.
 */
#ifndef SR_3D_DEBUG_STRIPS
#define SR_3D_DEBUG_STRIPS 0
#endif

/**
 *  1 to draw each projected position over what sr_3d_draw_mesh() draws, labelled with its index.
 *  Not for triangle lists.
 */
#ifndef SR_3D_DEBUG_VERTICES
#define SR_3D_DEBUG_VERTICES 0
#endif

/**
 *  1 to draw the mesh's bounds on the screen over what sr_3d_draw_mesh() draws: what its clip
 *  mask is worked out from. Not for triangle lists.
 */
#ifndef SR_3D_DEBUG_CLIP
#define SR_3D_DEBUG_CLIP 0
#endif

/**
 *  How many bands for each thread sr_3d_draw_mesh() and sr_3d_draw_sprites() split each display
 *  band's rows into to draw on threads, at least 1 and 2 by default. More than one evens out the
 *  load, as rows don't cost the same, but a triangle that crosses bands sets its edges up in each.
 *  The number of threads is the display's (sr_display_t::run_threads), or 2 where it isn't known:
 *  for a pixmap, or a call given other threads than the display's. One thread draws in one band,
 *  and there are never more bands than rows.
 */
#ifndef SR_3D_DRAW_MESH_BANDS_PER_THREAD
#define SR_3D_DRAW_MESH_BANDS_PER_THREAD 2
#endif

/**
 *  How much of a mesh sr_3d_prepare_meshes() gives a thread, 256 by default. A mesh that costs at
 *  least twice this, counting its positions and its strips' vertices, is split into parts of
 *  about this cost, up to SR_3D_SPLIT_PARTS of them, which threads prepare at the same time. 0
 *  never splits a mesh.
 */
#ifndef SR_3D_SPLIT_COST
#define SR_3D_SPLIT_COST 256
#endif

/**
 *  The most parts sr_3d_prepare_meshes() splits a mesh into (see SR_3D_SPLIT_COST), at least 2.
 *  4 by default.
 */
#ifndef SR_3D_SPLIT_PARTS
#define SR_3D_SPLIT_PARTS 4
#endif

/**
 *  The most lights a mesh is lit with at once (sr_3d_lighting_t::lights), besides the ambient light.
 *  4 by default. Each one makes sr_3d_lighting_t 88 bytes larger, whether it is used or not.
 */
#ifndef SR_3D_MAX_LIGHTS
#define SR_3D_MAX_LIGHTS 4
#endif

// ---------------------------------------------------------------------------------------

/** @} */

/**
 *  @defgroup sr_3d_meshes Meshes and materials
 *  Meshes, their submeshes and the materials that light, texture, cull and depth test them,
 *  and converting data into a mesh's formats.
 *  @{
 */

/**
 *  Converts a float from 0 to 1 to a texture coordinate as sr_3d_mesh_t::texcoords0 holds them:
 *  0 to 65535, before sr_3d_mesh_t::texcoords0_scale.
 *  @param n    the float.
 *  @return the texture coordinate.
 */
#define SR_3D_FLOAT_TO_TEXCOORD(n) ((uint16_t)(((float)(n) * 65535.0f)))

/**
 *  Converts a float to a position coordinate as sr_3d_mesh_t::positions holds them, rounded to
 *  nearest: 32768 stands for 2 to the power of range_log2. Subtract sr_3d_mesh_t::positions_center
 *  first. The result must lie from -32768 to 32767, which nothing checks.
 *  @param f            the coordinate, in model space less the centre.
 *  @param range_log2   sr_3d_mesh_t::positions_range_log2, from -16 to 15.
 *  @return the position coordinate.
 */
#define SR_3D_FLOAT_TO_POSITION(f, range_log2) \
    ((int16_t)((float)(f) * (float)(1u << (15 - (range_log2))) + ((float)(f) < 0.0f ? -0.5f : 0.5f)))

/**
 *  Converts a fixed-point value to a position coordinate as sr_3d_mesh_t::positions holds them,
 *  rounded to nearest, as SR_3D_FLOAT_TO_POSITION() does.
 *  @param v            the coordinate (sr_fixed_t), in model space less the centre.
 *  @param range_log2   sr_3d_mesh_t::positions_range_log2, from -16 to 15.
 *  @return the position coordinate.
 */
#define SR_3D_FIXED_TO_POSITION(v, range_log2) \
    ((int16_t)(((int64_t)(v) * (int64_t)(1u << (15 - (range_log2))) + (SR_FIXED_1 >> 1)) >> SR_FIXED_SHIFT))

/**
 *  Converts a float from -1 to 1 to a normal component as sr_3d_mesh_t::normals holds them:
 *  -127 to 127, rounded to nearest.
 *  @param f    the component.
 *  @return the normal component.
 */
#define SR_3D_FLOAT_TO_NORMAL(f) ((int8_t)((float)(f) * 127.0f + ((float)(f) < 0.0f ? -0.5f : 0.5f)))

/**
 *  Converts a fixed-point value from -1 to 1 to a normal component as sr_3d_mesh_t::normals holds
 *  them: -127 to 127, rounded to nearest.
 *  @param v    the component (sr_fixed_t).
 *  @return the normal component.
 */
#define SR_3D_FIXED_TO_NORMAL(v) ((int8_t)(((int32_t)(v) * 127 + (SR_FIXED_1 >> 1)) >> SR_FIXED_SHIFT))

/**
 *  A colour with fixed-point channels, nominally from 0 to 1.
 */
typedef struct
{
    sr_fixed_t r;   ///< Red.
    sr_fixed_t g;   ///< Green.
    sr_fixed_t b;   ///< Blue.
} sr_3d_color_t;

/**
 *  A z-buffer entry: 1/z with SR_3D_DEPTH_BITS fraction bits, saturated. Larger is nearer and 0
 *  is the far value. 1/z changes linearly across the screen, so it is interpolated and tested as
 *  it is.
 *  @ingroup sr_3d_z_buffer
 */
typedef uint16_t sr_3d_depth_t;

/**
 *  sr_3d_material_t::compositing flag: draw the material's pixels without depth testing them, as
 *  M3G's CompositingMode.setDepthTestEnable(false). With depth writes still on, each pixel drawn
 *  sets the z-buffer, whatever it held.
 */
#define SR_3D_DEPTH_TEST_OFF  0x1

/**
 *  sr_3d_material_t::compositing flag: do not write to the z-buffer, as in M3G's
 *  CompositingMode.setDepthWriteEnable(false). With both depth flags set, the material neither
 *  reads nor writes the z-buffer. With only this flag set, depth is tested; pixels pass without
 *  reading the buffer where it has not been written since the last clear. For example, draw
 *  depth-writing objects first, then draw a background such as a floor with this flag. The
 *  background then needs a depth read only where an object is in front of it.
 */
#define SR_3D_DEPTH_WRITE_OFF 0x2

/**
 *  sr_3d_material_t::compositing flag: leave the backbuffer unchanged, as in M3G's
 *  CompositingMode.setColorWriteEnable(false), and only test and write depth. Lighting, texturing,
 *  shading and perspective correction are skipped; the mesh needs no normals, and this is the
 *  cheapest way to draw it. Culling and the depth flags still apply. Draw this material first for
 *  a depth pre-pass, so each pixel shaded afterwards is shaded only once. Draw it alone to make an
 *  invisible occluder that hides objects behind it. If SR_3D_DEPTH_WRITE_OFF is also set, or no
 *  z-buffer is provided, it draws nothing.
 *  @code
 *  static const sr_3d_material_t depth_only = { .compositing = SR_3D_COLOR_WRITE_OFF };
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, city, NULL, &model, .material = &depth_only);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, city, NULL, &model);
 *  @endcode
 */
#define SR_3D_COLOR_WRITE_OFF 0x4

/**
 *  sr_3d_material_t::compositing and sr_3d_sprite_t::compositing flag: add the colour to what is
 *  behind it, as in M3G's CompositingMode.ALPHA_ADD. Use it for glows, sparks and fire. A
 *  material's colour is first scaled by 1 - transparency and by the mesh's fade. Alpha-pixmap
 *  colours are already premultiplied by alpha, so their soft edges blend into the background;
 *  texels with alpha 0 are cut out like keyed pixels. Fog fades additive colour towards black.
 *  This mode is usually combined with SR_3D_DEPTH_WRITE_OFF, so later objects can show through.
 */
#define SR_3D_BLEND_ADD 0x8

/**
 *  sr_3d_material_t::texture_blend: the lit colour times the texel, the default (M3G's
 *  Texture2D.FUNC_MODULATE).
 */
#define SR_3D_TEXTURE_MODULATE 0

/**
 *  sr_3d_material_t::texture_blend: the texel as it is (M3G's Texture2D.FUNC_REPLACE), without
 *  lighting or vertex colours. Only depth and the texture coordinate are interpolated, so it is
 *  the cheapest textured material. Bake any lighting into the texture.
 */
#define SR_3D_TEXTURE_REPLACE 1

/**
 *  sr_3d_material_t::texture_wrap flag: repeat the texture along u (M3G's
 *  Texture2D.WRAP_REPEAT), so that u and u + 1 sample the same texel. The texture's width must be
 *  a power of two. Without it, u is clamped to the texture's edges (WRAP_CLAMP).
 */
#define SR_3D_TEXTURE_REPEAT_U 0x1

/**
 *  sr_3d_material_t::texture_wrap flag: repeat the texture along v, as SR_3D_TEXTURE_REPEAT_U does
 *  along u. The texture's height must be a power of two.
 */
#define SR_3D_TEXTURE_REPEAT_V 0x2

/**
 *  sr_3d_material_t::shading: light each vertex and interpolate the colours across the triangle
 *  (Gouraud shading); this is the default (M3G's PolygonMode.SHADE_SMOOTH). In a triangle list, a
 *  triangle with the same colour at all three vertices can use flat shading, which is cheaper,
 *  when its material is untextured or uses SR_3D_TEXTURE_MODULATE, has no specular term and uses
 *  affine interpolation. This makes unlit meshes with single-colour faces cheaper to draw.
 */
#define SR_3D_SHADE_SMOOTH 0

/**
 *  sr_3d_material_t::shading: light each triangle once and draw it in one colour (M3G's
 *  PolygonMode.SHADE_FLAT). The face normal is used, along with the triangle's colour or, if
 *  there is none, the colour of the strip's last vertex. Mesh vertex normals are ignored. M3G and
 *  OpenGL instead light that last vertex using its normal; the results match when the mesh has one
 *  normal per face. To use flat lighting with interpolated vertex colours, provide one normal per
 *  face and select smooth shading. Flat shading interpolates only depth and, for textured
 *  materials, texture coordinates, so it costs less than smooth shading.
 */
#define SR_3D_SHADE_FLAT 1

/**
 *  sr_3d_material_t::culling: draw front faces only, the default (M3G's PolygonMode.CULL_BACK).
 *  A front face is counter-clockwise as the camera sees it (see sr_3d_submesh_t), or clockwise
 *  under a mirrored model transform.
 */
#define SR_3D_CULL_BACK 0

/**
 *  sr_3d_material_t::culling: draw back faces only (M3G's PolygonMode.CULL_FRONT), for example
 *  the inside faces of a box used as a room. A back face is lit from its own side, as if its
 *  normals were reversed.
 */
#define SR_3D_CULL_FRONT 1

/**
 *  sr_3d_material_t::culling: draw both sides (M3G's PolygonMode.CULL_NONE), for surfaces with no
 *  inside, such as leaves. Each side is lit from its own side, as M3G's two-sided lighting does:
 *  a back face as if its normals were reversed.
 */
#define SR_3D_CULL_NONE 2

/**
 *  sr_3d_material_t::perspective: interpolate texture coordinates and colours with perspective
 *  correction. This is the default (M3G's PolygonMode.setPerspectiveCorrectionEnable(true)) and
 *  costs at least one division per SR_3D_PERSPECTIVE_STEP pixels along a span. Materials without
 *  textures always use SR_3D_PERSPECTIVE_AFFINE, regardless of this setting, because colour
 *  interpolation alone is nearly affine. Orthographic projections also always use affine
 *  interpolation, which is exact for them. If SR_3D_PERSPECTIVE_CORRECTION is 0, all materials use
 *  affine interpolation.
 */
#define SR_3D_PERSPECTIVE_CORRECT 0

/**
 *  sr_3d_material_t::perspective: interpolate colours and texture coordinates linearly across the
 *  screen, without divisions. This is the cheapest option, but textures distort where depth
 *  changes greatly across a triangle, such as on large triangles near the camera. Use it for
 *  materials whose triangles are small or far away.
 */
#define SR_3D_PERSPECTIVE_AFFINE 1

/** @} */

/**
 *  @defgroup sr_3d_z_buffer Z-buffer
 *  The depth of each pixel, for drawing meshes in any order.
 *  @{
 */

typedef struct sr_3d_z_buffer_t sr_3d_z_buffer_t;

/**
 *  A z-buffer stores a depth value for each pixel of the backbuffer it is used with. Create one
 *  with sr_3d_z_buffer_create() and clear it each frame with sr_3d_z_buffer_clear(). Clearing is
 *  lazy, so its cost is proportional to the area where depth is written, rather than the whole
 *  buffer. The fields are internal: sr_3d_z_buffer_read() copies the depths out. It uses 2 bytes
 *  per pixel. Without a z-buffer, later pixels overwrite earlier ones, as if depth testing and
 *  writing were disabled for every material. This suits meshes drawn back to front or a single
 *  convex mesh.
 *
 *  Meshes and sprites can also be drawn into a z-buffer alone, with a NULL backbuffer. This writes
 *  depth without colour, allowing it to be reused in later frames.
 */
struct sr_3d_z_buffer_t
{
    sr_3d_depth_t* depth;               ///< width * height entries, row by row, valid only in cleared segments.
    uint32_t* cleared;                  ///< A mask per row: bit s is set once the row's segment s has been cleared.
    uint16_t width;                     ///< The width in pixels: the backbuffer's.
    uint16_t height;                    ///< The height in pixels.
    uint8_t segment_shift;              ///< Segments are 1 << segment_shift pixels wide: 32, or wider for rows over 1024 pixels, so that a row has at most 32.
    sr_allocator_t allocator;           ///< The allocator it came from.
    sr_backbuffer_t target;             ///< A backbuffer of its size with no pixels, its scissor the whole of it: what a NULL backbuffer draws into.
    const sr_3d_z_buffer_t* source;     ///< What it was cleared to (sr_3d_clear_args_t::depth), or NULL for far: a segment is cleared to the source's depth there.
    uint32_t version;                   ///< Changes when it is cleared and when something is drawn or prepared with it, so that a banded display redraws what starts from it when it has changed.
    uint8_t* far_rows;                  ///< A byte per row: nonzero once the row has been cleared to far since the z-buffer was cleared to its source (sr_3d_clear_args_t::z_buffer_only), so that it no longer starts from it. All 0 without a source.
    bool source_covered;                ///< Whether such a clear has been drawn or recorded, so that what is drawn from now on doesn't start from the source.
    uint32_t serial;                    ///< A number no other z-buffer has, so that one created at a destroyed one's address is told from it whatever their versions.
    uint32_t recording;                 ///< The serial of the banded display whose frame last recorded drawing with it (sr_display_t::serial), or 0.
    uint32_t recording_presents;        ///< That display's sr_display_t::presents then: while it is the same, what was recorded is still to be drawn.
};

/** @} */

/**
 *  @addtogroup sr_3d_meshes
 *  @{
 */

/**
 *  How a surface is lit, textured, culled and depth tested. Zero is the default for every option
 *  except the colours:
 *  @code
 *  untextured:  colour = (emissive + (ambient light + N.L * light) * diffuse) * mesh colour + specular
 *  textured:    colour = (emissive + ambient light + N.L * light) * mesh colour * texel + specular
 *  specular:    (N.H)^shininess * specular colour * light, or 0 where N.L <= 0
 *  @endcode
 *  Here, ambient light is sr_3d_lighting_t::ambient, and light is sr_3d_light_t::color times what an
 *  omni or spot light's distance and cone leave of it. With several lights, their N.L * light terms
 *  are added together, and so are their specular ones. The mesh colour is per triangle or per vertex
 *  (see sr_3d_mesh_t). N is the normal, L points towards the light, and H is halfway between L and
 *  +z, as for a distant viewer (OpenGL's default). Specular is added after the texel, as with OpenGL's
 *  GL_SEPARATE_SPECULAR_COLOR; a dark texel therefore does not dim the highlight. Textured
 *  materials with specular cost more per pixel than those without it. The product of the
 *  specular and light colours is capped at 4. Several lights' highlights on a textured material all
 *  take the colour of the first light that is on, each as bright as its own light is.
 *  SR_3D_TEXTURE_REPLACE materials are not lit.
 *
 *  A keyed diffuse map (sr_backbuffer_type_keyed) omits pixels whose texels match its key. These
 *  pixels write neither colour nor depth, so the background shows through. The key is tested
 *  before lighting or blending, including specular highlights. This suits leaves, fences and
 *  railings. Opaque maps incur no key-testing cost. When drawing depth alone
 *  (SR_3D_COLOR_WRITE_OFF), keyed pixels are also omitted from the depth buffer, leaving holes in
 *  a depth pass; the map then requires a texture coordinate per vertex and a texel read per pixel.
 *  For a banded display to notice a change to the map's key or type, increment
 *  sr_backbuffer_t::version after changing it.
 *
 *  A diffuse map with mipmaps (sr_backbuffer_t::mipmaps_count) is drawn from its smaller copies where
 *  it is far away or seen at a slant, so that its details do not shimmer. With perspective
 *  correction, the level is chosen for each run of 32 pixels, or of SR_3D_PERSPECTIVE_STEP if that
 *  is less. With affine interpolation, it is chosen for each triangle. That is exact under an
 *  orthographic projection, but under a perspective one, neighbouring SR_3D_PERSPECTIVE_AFFINE
 *  triangles can visibly differ in level. Levels are not blended into each other. A map without
 *  mipmaps costs nothing extra.
 *
 *  A material blends over what is behind it if it has non-zero transparency, uses SR_3D_BLEND_ADD
 *  or has an alpha pixmap (sr_backbuffer_type_alpha) as its diffuse map. Every material also
 *  blends when its mesh is drawn with a fade (sr_3d_draw_mesh_args_t::fade):
 *  @code
 *  src = lit colour * (1 - fade) * (1 - transparency)
 *  a   = texel alpha * (1 - fade) * (1 - transparency), or 0 with SR_3D_BLEND_ADD
 *  dst = src + (1 - a) * dst, each channel saturated
 *  @endcode
 *  The lit colour above includes the texel and specular term, and is fogged. With
 *  SR_3D_TEXTURE_REPLACE, the texel is used as-is. Fog fades blended surfaces towards the fog
 *  colour multiplied by a, and additive surfaces towards black. Texel alpha is 1 except for
 *  alpha-pixmap texels: their colour is already premultiplied by alpha, which also scales the
 *  specular highlight so transparent texels do not shine. Texels with alpha 0 are omitted like
 *  keyed pixels, from both colour and depth, including when drawing depth alone. In RGB565, a is
 *  quantised to five bits and dithered like the colour. A keyed map's key is still omitted.
 *  Blending reads the background as it has been drawn so far; surfaces are not sorted. Draw them
 *  after the objects they should appear in front of, usually with SR_3D_DEPTH_WRITE_OFF so later
 *  objects can show through. When drawing depth alone, nothing is blended and depth is written as
 *  for an opaque material. Alpha-pixmap texels require a 32-bit read, compared with 16 bits for
 *  opaque texels. Large minified maps or maps accessed across rows are more likely to miss cache.
 *  @code
 *  static const sr_3d_material_t glass = { .diffuse = ..., .transparency = SR_FLOAT_TO_FIXED(0.3f),
 *      .compositing = SR_3D_DEPTH_WRITE_OFF };
 *  static const sr_3d_material_t glow = { .diffuse_map = &glow_map, .texture_blend = SR_3D_TEXTURE_REPLACE,
 *      .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
 *  static const sr_3d_material_t leaves = { .emissive = ..., .diffuse_map = &leaves_alpha,
 *      .culling = SR_3D_CULL_NONE };
 *  @endcode
 *
 *  A decal drawn on the surface it lies on has the same depth, so the two compete for pixels.
 *  The material's depth offset pulls the decal forward, regardless of distance or surface angle:
 *  @code
 *  static const sr_3d_material_t poster = { .emissive = ..., .diffuse_map = &poster_texture,
 *      .depth_offset_factor = SR_FLOAT_TO_FIXED(-1.0f), .depth_offset_units = SR_FLOAT_TO_FIXED(-1.0f) };
 *  @endcode
 */
typedef struct
{
    sr_3d_color_t emissive;             ///< The colour it gives off whatever the lights, modulated by the mesh colour and texel as diffuse is. The whole of an unlit surface's colour, with no diffuse or specular.
    sr_3d_color_t diffuse;              ///< The diffuse colour, for untextured materials. Times the light's colour, each channel under 128.
    sr_3d_color_t specular;             ///< The specular colour, or { 0, 0, 0 } for none, which costs nothing. Times the light's colour, each channel under 128 (capped at 4 for a textured material).
    sr_fixed_t shininess;               ///< The specular exponent, rounded to a whole number from 0 to 128 (M3G's range): the larger, the smaller and sharper the highlight.
    sr_fixed_t transparency;            ///< How much of what is behind shows through: 0, the default, for opaque, to SR_FIXED_1 for invisible, which draws nothing, depth included. A material with any blends (see above); one that writes no colour (SR_3D_COLOR_WRITE_OFF) ignores it.
    const sr_backbuffer_t* diffuse_map; ///< The diffuse texture, an opaque, keyed or alpha pixmap, or NULL for none. Sampled from the nearest texel, clamped or repeated (texture_wrap). One with mipmaps (sr_pixmap_create_with_args()) is sampled from the level whose texels are about the size of a pixel (see above). A keyed pixmap's key is cut out, and an alpha pixmap blends (see above).
    uint8_t compositing;                ///< SR_3D_DEPTH_TEST_OFF, SR_3D_DEPTH_WRITE_OFF, SR_3D_COLOR_WRITE_OFF and SR_3D_BLEND_ADD flags, or 0 to test and write depth and write colour over what is behind (M3G's defaults). Drawn without a z-buffer, both depth flags are on.
    uint8_t texture_blend;              ///< How the texture combines with the lit colour: SR_3D_TEXTURE_MODULATE (0) or SR_3D_TEXTURE_REPLACE.
    uint8_t texture_wrap;               ///< SR_3D_TEXTURE_REPEAT_U and SR_3D_TEXTURE_REPEAT_V flags, or 0 to clamp both ways (M3G repeats by default).
    uint8_t shading;                    ///< SR_3D_SHADE_SMOOTH (0) or SR_3D_SHADE_FLAT.
    uint8_t culling;                    ///< Which faces are drawn: SR_3D_CULL_BACK (0, front faces only), SR_3D_CULL_FRONT or SR_3D_CULL_NONE.
    uint8_t perspective;                ///< SR_3D_PERSPECTIVE_CORRECT (0) or SR_3D_PERSPECTIVE_AFFINE.
    int8_t layer;                       ///< Its layer, for code that orders what it draws: from -63 to 63, lower ones drawn first, 0 by default, as M3G's Appearance.setLayer(). sr_3d's draw calls don't read it: they draw in call order.
    sr_fixed_t depth_offset_factor;     ///< Moves each triangle in depth by this times its depth's steepest change from one pixel to the next, as M3G's CompositingMode.setDepthOffset(factor, units) does: negative towards the camera. With depth_offset_units, 0 for none. See depth_offset_units.
    sr_fixed_t depth_offset_units;      ///< Moves each triangle in depth by this many of the smallest steps the z-buffer tells apart, added to depth_offset_factor's: negative towards the camera. With both 0, the default, nothing moves. Only depth tests and writes see the offset, and it does nothing without a z-buffer or in builds with a debug overlay (SR_3D_DEBUG_STRIPS, SR_3D_DEBUG_VERTICES, SR_3D_DEBUG_CLIP). A triangle pushed beyond the farthest depth stays there.
    sr_fixed_t texcoord_scale[2];       ///< What u and v are multiplied by, after sr_3d_mesh_t::texcoords0_scale, about the texture's top left corner: 2 fits the texture twice where it fitted once, and a negative scale mirrors it. 0, the default, stands for 1.
    sr_fixed_t texcoord_offset[2];      ///< What is added to u and v once they are scaled: SR_FIXED_1 is the whole texture, and 0 the default. It can keep growing along an axis that repeats (texture_wrap), whose whole turns are dropped. The limits of sr_3d_mesh_t::texcoords0_scale apply to the scaled and offset coordinates.
} sr_3d_material_t;

/**
 *  The most submeshes a mesh can have (sr_3d_mesh_t::submeshes_count): a bit each in
 *  sr_3d_draw_mesh_args_t::submeshes.
 */
#define SR_3D_MESH_MAX_SUBMESHES 32

/**
 *  A set of triangle strips that share one material. The strips array stores the vertex indices
 *  for each strip in sequence; each index refers to the same entry in the mesh's position,
 *  normal, texture-coordinate and vertex-colour arrays. The strip_lengths array gives the number
 *  of vertices in each strip (at least 3). Each vertex after the first two completes a triangle
 *  with the previous two. The first two vertices are swapped on alternate triangles so that the
 *  strip keeps the winding of its first triangle:
 *  @code
 *   s0---s2---s4
 *    |  / |  / |     s0 s1 s2,  s2 s1 s3,  s2 s3 s4,  s4 s3 s5
 *    | /  | /  |
 *   s1---s3---s5
 *  @endcode
 *  A triangle is a front face when its corners are counter-clockwise as the camera sees them, as
 *  s0 s1 s2 is above. Under a mirrored model transform, one with a negative scale, they are
 *  clockwise on the screen and still the front faces. The material's culling picks which faces
 *  are drawn.
 *
 *  The triangle_colors array optionally assigns each triangle its own colour. A strip with n
 *  vertices produces n - 2 triangles, including degenerate ones. Colour entries follow triangle
 *  order, strip by strip; there are strips_count - 2 * strip_lengths_count entries.
 */
typedef struct
{
    const uint16_t* strips;             ///< The vertex indices of every strip, one strip after another, each under sr_3d_mesh_t::vertices_count.
    uint16_t strips_count;              ///< How many vertex indices strips has.
    const uint16_t* strip_lengths;      ///< How many vertices each strip has.
    uint16_t strip_lengths_count;       ///< How many strips there are.
    const uint8_t* triangle_colors;     ///< An index into the mesh's colors for each triangle, or NULL to colour by the mesh's vertex_colors or its color.
    const sr_3d_material_t* material;   ///< The material, or NULL to skip the submesh.
} sr_3d_submesh_t;

/** @} */

/**
 *  @defgroup sr_3d_animation Animation
 *  Key-frame animation, skeletal skinning and an animator for playing and blending clips.
 *  @{
 */

/**
 *  A sequence of key frames played in order. The frames may belong to a mesh's skin
 *  (sr_3d_skin_t::frames_count) or contain caller-defined values, which the caller blends using
 *  the pose. sr_3d_animation_pose() finds the pose at a given time in the clip.
 *
 *  Frames are evenly spaced at frames_per_second, or each can have its own time in frame_times.
 *  Explicit times let you omit frames that interpolation between their neighbours can reproduce.
 *  A looping clip blends its last frame into its first without repeating the first frame:
 *  @code
 *  frame:   first  first+1  ...  first+count-1  first      (looping)
 *  time:    0      t1       ...  t(count-1)     duration
 *  @endcode
 *  It can be in PROGMEM.
 */
typedef struct
{
    const sr_fixed_t* frame_times;  ///< Key-frame times in seconds, one per frame starting at 0. A looping clip has one extra entry for its duration. NULL for evenly spaced frames.
    sr_fixed_t frames_per_second;   ///< The frame rate when frame_times is NULL; must be greater than 0.
    uint16_t first_frame;           ///< The index of the first key frame it plays.
    uint16_t frames_count;          ///< How many key frames it plays; at least 1.
    bool loops;                     ///< Whether it loops back to its first frame; otherwise it holds its last frame.
} sr_3d_animation_clip_t;

/**
 *  The number of fractional bits in an sr_3d_skin_t key frame's rotations: 16384 stands for 1.
 */
#define SR_3D_SKIN_ROTATION_SHIFT 14

/**
 *  The number of fractional bits in an sr_3d_skin_t key frame's scales: 4096 stands for 1, so a
 *  scale reaches just under 8.
 */
#define SR_3D_SKIN_SCALE_SHIFT 12

/**
 *  How many int16_t entries an sr_3d_skin_t key frame holds for each bone: a rotation (4), a
 *  translation (3) and a uniform scale (1).
 */
#define SR_3D_SKIN_BONE_SIZE 8

/**
 *  The bones that move a vertex of a skin (sr_3d_skin_t): one, or two blended by a weight.
 */
typedef struct
{
    uint8_t bones[2];   ///< The bones that move it, each under sr_3d_skin_t::bones_count. The second is ignored with a weight of 0.
    uint8_t weight;     ///< Blend weight for the second bone: 0 uses only the first, 255 only the second.
} sr_3d_skin_vertex_t;

/**
 *  A skin assigns each mesh vertex to one or two bones and stores each bone's transforms for every
 *  key frame. The mesh's positions and normals represent its rest pose. Each key frame contains
 *  transforms from that rest pose to the animated pose in model space. The library does not walk a
 *  skeleton: it moves a vertex with one bone's transform, or blends two transforms using the
 *  vertex's weight. Normals rotate with their bones but are not affected by scale or renormalised.
 *  This is M3G's SkinnedMesh, with each bone's transform and at-rest transform (M B) combined.
 *  Each vertex can be influenced by at most two bones, and scales are uniform.
 *
 *  Each bone's transform occupies SR_3D_SKIN_BONE_SIZE entries in a key frame: a unit-quaternion
 *  rotation (x, y, z and w) with SR_3D_SKIN_ROTATION_SHIFT fractional bits; a translation in the
 *  same steps as the mesh's positions (sr_3d_mesh_t::positions, without positions_center); and a
 *  positive uniform scale with SR_3D_SKIN_SCALE_SHIFT fractional bits. Scale is applied first,
 *  then rotation, then translation. Thus, a bone scales about the model-space origin; to scale
 *  about a joint, the translation must move the joint back. Rotation, translation and scale are
 *  blended separately.
 *  @code
 *  frames:  | frame 0: bone 0 qx qy qz qw tx ty tz s | bone 1 | ... | frame 1 | ...
 *  posed = rotation * (scale * at_rest) + translation
 *  @endcode
 *  The vertices on one bone come first, rigid_count of them, in the mesh's own order. Every array
 *  can be in PROGMEM.
 */
typedef struct
{
    const sr_3d_skin_vertex_t* vertices;    ///< One entry per mesh vertex, with vertices attached to one bone first.
    uint16_t rigid_count;                   ///< How many vertices are attached to one bone; their second bone and weight are ignored.
    const int16_t* frames;                  ///< Each key frame's bone transforms, bones_count of them a frame, frames_count frames.
    uint16_t frames_count;                  ///< How many key frames there are; at least 1. Pose frame indices must be less than this.
    uint8_t bones_count;                    ///< How many bones there are, at least 1.
} sr_3d_skin_t;

/** @} */

/**
 *  @addtogroup sr_3d_meshes
 *  @{
 */

/**
 *  A mesh contains vertices and a colour palette. Its submeshes' strips index the vertices. Each
 *  vertex has a position, normal, texture coordinate and colour, stored at the same index in its
 *  respective array. Each array has vertices_count entries and can be in PROGMEM.
 *
 *  A triangle's colour comes from its submesh's triangle_colors entry, if present. Otherwise, its
 *  vertex_colors entries are interpolated across the triangle; if those are absent, the mesh's
 *  color is used. Each colour entry is an index into colors. A flat-shaded material uses the
 *  triangle colour or, if there is none, the colour of the strip's last vertex.
 *
 *  Positions take 16 bits a coordinate and normals 8. A position in model space is
 *  @code
 *  positions_center + positions[i] * 2^positions_range_log2 / 32768
 *  @endcode
 *  The most precise range is the smallest power of two that contains every position relative to
 *  the centre. Each step is then a power of two in model space and exact in fixed point. Meshes
 *  whose positions use the same steps can therefore meet without cracks. Transforming these
 *  positions costs no more than transforming fixed-point positions.
 *
 *  The bounding box is defined by positions_extents, the half-size along each axis from
 *  positions_center. sr_3d_draw_mesh() and sr_3d_prepare_mesh() use it to reject meshes that
 *  cannot reach the scissor before transforming any positions, such as a mesh wholly behind the
 *  near plane or beyond a side of the scissor. Exported meshes include extents;
 *  sr_3d_mesh_compute_extents() calculates them for meshes built at runtime.
 *
 *  An animated mesh has a skin (sr_3d_skin_t), which assigns vertices to bones and stores their
 *  transforms at each key frame. Draw calls take a pose (sr_3d_pose_t) that blends two frames.
 *  Clips (sr_3d_animation_clip_t) specify when each frame plays. The bounding box includes every
 *  frame.
 *
 *  To define your own mesh, leave serial zero. After changing what a mesh points to, or if its
 *  memory can have held another mesh, call sr_3d_mesh_identify().
 */
typedef struct
{
    const int16_t* positions;               ///< Positions in model space relative to positions_center. 32768 represents 2 to the power of positions_range_log2 (SR_3D_FLOAT_TO_POSITION()). These are an animated mesh's rest-pose positions.
    uint16_t vertices_count;                ///< How many vertices there are: every per-vertex array has this many.
    int8_t positions_range_log2;            ///< From -16 to 15. Positions range from -2^n to just under 2^n on either side of positions_center. The smallest range that contains them gives the greatest precision.
    sr_fixed_t positions_center[3];         ///< The model-space centre added to each position, aligned to the range's steps. Also the bounding box's centre.
    sr_fixed_t positions_extents[3];        ///< Bounding-box half-sizes along x, y and z from positions_center. Include all key-frame positions (sr_3d_mesh_compute_extents()), or set all to 0 for no box, which is never rejected.
    const int8_t* normals;                  ///< Unit-length normals, x, y and z each, from -127 to 127 for -1 to 1 (SR_3D_FLOAT_TO_NORMAL()), or NULL if no material is lit smooth. An animated mesh's at rest.
    const sr_3d_skin_t* skin;               ///< Its skin, or NULL for a mesh without one.
    const sr_3d_animation_clip_t* clips;    ///< The animations of its skin's key frames, or NULL. The library doesn't read them: they are for the caller, with sr_3d_animation_pose().
    uint16_t clips_count;                   ///< How many clips there are.
    const uint16_t* texcoords0;             ///< Texture coordinates, u and v each, from 0 to 65535 (SR_3D_FLOAT_TO_TEXCOORD()), or NULL if no material has a texture.
    sr_fixed_t texcoords0_scale;            ///< What 65536 in texcoords0 stands for, or 0 for 1. Above 1, repeat the texture (texture_wrap); keep each coordinate times the map's width or height under 2^19 texels, and with perspective correction each coordinate times 1/z under 512.
    const uint8_t* colors;                  ///< The palette triangle_colors and vertex_colors index: red, green, blue and alpha each, from 0 to 255, at most 256 colours. Alpha isn't used. NULL if neither is used.
    uint16_t colors_count;                  ///< How many colours colors has.
    const uint8_t* vertex_colors;           ///< An index into colors for each vertex, or NULL. Used by the submeshes without triangle_colors.
    uint8_t color[4];                       ///< The colour of triangles that have neither triangle_colors nor vertex_colors: red, green, blue and alpha (M3G's default colour).
    const sr_3d_submesh_t* submeshes;       ///< The submeshes.
    uint16_t submeshes_count;               ///< How many submeshes there are: at most SR_3D_MESH_MAX_SUBMESHES (32).
    uint32_t serial;                        ///< Internal: a number no other mesh has, so that a mesh is told from another whose data was at the same addresses. 0 for a mesh of your own until sr_3d_mesh_identify().
} sr_3d_mesh_t;

/** @} */

/**
 *  @defgroup sr_3d_cameras Cameras and lights
 *  Projections, cameras and the light that shades meshes.
 *  @{
 */

/**
 *  sr_3d_projection_t::type: a perspective projection, set up by sr_3d_perspective_init(). The
 *  default, so a zeroed projection is one.
 */
#define SR_3D_PROJECTION_PERSPECTIVE 0

/**
 *  sr_3d_projection_t::type: an orthographic projection, set up by sr_3d_orthographic_init().
 */
#define SR_3D_PROJECTION_ORTHOGRAPHIC 1

/**
 *  A camera's projection maps view space onto the viewport, from -1 at one edge to 1 at the
 *  other, and defines the near and far planes. Set it up with sr_3d_perspective_init() or
 *  sr_3d_orthographic_init().
 *
 *  A perspective projection, as set up by gluPerspective(), makes objects appear smaller with
 *  distance. A point (x, y, z) in view space, in front of the camera at negative z, maps to
 *  x_scale * x / -z and y_scale * y / -z. The z-buffer stores 1/z, giving greater precision near
 *  the camera.
 *
 *  An orthographic projection, as set up by glOrtho() for a box centred on the view axis, keeps
 *  objects the same apparent size at every distance. A point maps to x / x_scale and y / y_scale.
 *  The z-buffer stores distance spread evenly between the far and near planes, giving the same
 *  precision at every distance.
 *  @code
 *         perspective                 orthographic
 *     near        far              near          far
 *       |     ____/                  |____________|
 *  eye <|____/                  eye  |            |   -z
 *       |    \____                   |____________|
 *       |         \                  |            |
 *  @endcode
 */
typedef struct
{
    sr_fixed_t x_scale;     ///< Perspective: cot(fovy / 2) / aspect, what x / -z is multiplied by. Orthographic: half the box's width in world units, what x is divided by.
    sr_fixed_t y_scale;     ///< Perspective: cot(fovy / 2), what y / -z is multiplied by. Orthographic: half the box's height in world units, what y is divided by.
    sr_fixed_t near;        ///< The distance to the near plane, which triangles are clipped against.
    sr_fixed_t far;         ///< The distance to the far plane, which nothing is clipped against: beyond it, orthographic depths are all the farthest.
    uint32_t type;          ///< SR_3D_PROJECTION_PERSPECTIVE (0) or SR_3D_PROJECTION_ORTHOGRAPHIC.
    sr_fixed_t depth_scale; ///< Orthographic: internal, set by sr_3d_orthographic_init(). Perspective: 0.
} sr_3d_projection_t;

/** @} */

/**
 *  @defgroup sr_3d_transforms Transforms
 *  Affine transforms, quaternions and placements: where things are in the world and how
 *  they are turned.
 *  @{
 */

/**
 *  An affine transform: the top three rows of a 4x4 matrix, taking a point p to m * p + t. A
 *  mesh's model transform places it in the world. So do the camera's and the light's. As with
 *  OpenGL's matrix stack, sr_3d_transform_translate(), sr_3d_transform_rotate() (and _x, _y, _z)
 *  and sr_3d_transform_scale() multiply the transform on the right, so the last one called is the
 *  first applied to a vertex:
 *  @code
 *  sr_3d_transform_identity(&model);
 *  sr_3d_transform_translate(&model, x, y, z);    // then moves it
 *  sr_3d_transform_rotate_y(&model, sina, cosa);  // turns the mesh first
 *  @endcode
 *  The columns of m are the transform's own x, y and z axes in the space it transforms to, each as
 *  long as the scale along it, and t is its position there. Cameras look and lights shine along
 *  their own -z axis, so the third column points back towards the viewer or the light:
 *  @code
 *  const sr_fixed_t towards_light[3] = { light.transform.m[0][2], light.transform.m[1][2], light.transform.m[2][2] };
 *  @endcode
 */
typedef struct
{
    sr_fixed_t m[3][3]; ///< The linear part, rotation and scale, as m[row][column]. Its columns are the x, y and z axes.
    sr_fixed_t t[3];    ///< The translation: the transform's position.
} sr_3d_transform_t;

/** @} */

/**
 *  @addtogroup sr_3d_cameras
 *  @{
 */

/**
 *  A camera's position and orientation in the world, its projection and the viewport it draws to.
 *  It looks down its own -z axis, with +y pointing up on screen; view space is camera space.
 */
typedef struct
{
    sr_3d_transform_t transform;    ///< From view space to world space: a rotation and a translation, without scale.
    sr_3d_projection_t projection;  ///< The projection: see sr_3d_perspective_init() and sr_3d_orthographic_init().
    sr_fixed_t half_width;          ///< Half the viewport's width in pixels. It spans columns 0 to twice this.
    sr_fixed_t half_height;         ///< Half the viewport's height in pixels. It spans rows 0 to twice this.
} sr_3d_camera_t;

/** sr_3d_light_t::type: a directional light, which shines down its -z axis from far away, as the sun does. */
#define SR_3D_LIGHT_DIRECTIONAL 0

/** sr_3d_light_t::type: an omni light, which shines every way from its position, as a bulb does. */
#define SR_3D_LIGHT_OMNI 1

/** sr_3d_light_t::type: a spot light, which shines a cone from its position down its -z axis, as a torch does. */
#define SR_3D_LIGHT_SPOT 2

/**
 *  A light, one of sr_3d_lighting_t::lights. A light whose colour is black, as a zeroed one's is, is
 *  off and costs nothing.
 *
 *  A directional light shines along its transform's -z axis, as in M3G, so the +z axis points towards
 *  it. The identity transform lights the world from +z. Omni and spot lights shine from their
 *  transform's position, and fade with the distance d from it:
 *  @code
 *  strength = 1 / (attenuation[0] + attenuation[1] * d + attenuation[2] * d * d)
 *  @endcode
 *  A spot light lights only what is inside its cone. There its strength is also multiplied by
 *  c^spot_exponent, where c is the cosine of the angle from the cone's axis.
 */
typedef struct
{
    sr_3d_transform_t transform;    ///< Its placement in the world. A directional light uses its +z axis alone, an omni light its position alone.
    sr_3d_color_t color;            ///< Its colour, which multiplies the diffuse and specular terms but not the emissive. Channels over 1 make a brighter light. Times the material's diffuse and specular colours (white for a textured material's diffuse), each channel under 128.
    sr_fixed_t attenuation[3];      ///< Omni and spot: the constant, linear and quadratic attenuation, each at least 0. All 0, the default, for a light that doesn't fade with distance.
    sr_fixed_t spot_angle;          ///< Spot: the angle in degrees from the cone's axis to its edge, from 0 to 90.
    sr_fixed_t spot_exponent;       ///< Spot: how fast the light fades towards the cone's edge, rounded to a whole number from 0, for not at all, to 128.
    uint8_t type;                   ///< SR_3D_LIGHT_DIRECTIONAL (0), SR_3D_LIGHT_OMNI or SR_3D_LIGHT_SPOT.
    uint8_t reserved[3];            ///< 0.
} sr_3d_light_t;

/**
 *  What lights a mesh: an ambient light and up to SR_3D_MAX_LIGHTS others. Zero it before setting any
 *  of it, as a light left uninitialised would shine:
 *  @code
 *  sr_3d_lighting_t lighting = { .ambient = { SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 4 } };
 *  sr_3d_transform_identity(&lighting.lights[0].transform);
 *  lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
 *  @endcode
 *
 *  One directional light is the fastest. With any omni or spot light, or more than one light, the
 *  mesh's normals are transformed and every vertex is lit by each light in turn. A flat material
 *  (SR_3D_SHADE_FLAT) is lit at each triangle's last vertex. The lights are worked out at the
 *  vertices, so an omni or spot light near a large triangle's middle shows only where the mesh has
 *  vertices.
 */
typedef struct
{
    sr_3d_color_t ambient;                  ///< The ambient light, which reaches every surface from every side. It is multiplied by the diffuse colour, as the other lights are.
    sr_3d_light_t lights[SR_3D_MAX_LIGHTS]; ///< The other lights, in any order. Those whose colour is black are off.
} sr_3d_lighting_t;

/** @} */

/**
 *  @addtogroup sr_3d_transforms
 *  @{
 */

/**
 *  Sets a transform to the identity.
 *  @param transform    the transform.
 */
void sr_3d_transform_identity(sr_3d_transform_t* transform);

/**
 *  Multiplies two transforms: the result applies b, then a.
 *  @param result   the product a * b; it may be a or b.
 *  @param a        the left-hand transform.
 *  @param b        the right-hand transform.
 */
void sr_3d_transform_multiply(sr_3d_transform_t* result, const sr_3d_transform_t* a, const sr_3d_transform_t* b);

/**
 *  Multiplies a transform on the right by a translation.
 *  @param transform    the transform.
 *  @param x            the translation along x.
 *  @param y            the translation along y.
 *  @param z            the translation along z.
 */
void sr_3d_transform_translate(sr_3d_transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z);

/**
 *  Multiplies a transform on the right by a rotation about the x axis: counter-clockwise looking
 *  from +x towards the origin, turning y towards z, as glRotate does.
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void sr_3d_transform_rotate_x(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a rotation about the y axis: counter-clockwise looking
 *  from +y towards the origin, turning z towards x.
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void sr_3d_transform_rotate_y(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a rotation about the z axis: counter-clockwise looking
 *  from +z towards the origin, turning x towards y.
 *  @param transform    the transform.
 *  @param sina         the sine of the angle (sr_maths_trig()).
 *  @param cosa         the cosine of the angle.
 */
void sr_3d_transform_rotate_z(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa);

/**
 *  Multiplies a transform on the right by a scale along each axis. A negative scale mirrors the
 *  mesh, which is still drawn the right way out: its front faces are found and lit as they would
 *  be without the mirror.
 *  @param transform    the transform.
 *  @param x            the scale along x, not 0.
 *  @param y            the scale along y, not 0.
 *  @param z            the scale along z, not 0.
 */
void sr_3d_transform_scale(sr_3d_transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z);

/**
 *  Transforms a point.
 *  @param result       the transformed point, 3 entries; it may be point.
 *  @param transform    the transform.
 *  @param point        the point, 3 entries.
 */
void sr_3d_transform_point(sr_fixed_t* result, const sr_3d_transform_t* transform, const sr_fixed_t* point);

/**
 *  Transforms a direction: by the linear part only, without the translation.
 *  @param result       the transformed direction, 3 entries; it may be direction.
 *  @param transform    the transform.
 *  @param direction    the direction, 3 entries.
 */
void sr_3d_transform_direction(sr_fixed_t* result, const sr_3d_transform_t* transform, const sr_fixed_t* direction);

/**
 *  The number of fractional bits in an sr_3d_quaternion_t's members, which are 2.30 fixed point.
 */
#define SR_3D_QUATERNION_SHIFT 30

/**
 *  1 in an sr_3d_quaternion_t's members.
 */
#define SR_3D_QUATERNION_ONE ((int32_t)1 << SR_3D_QUATERNION_SHIFT)

/**
 *  A rotation, as a unit quaternion in 2.30 fixed point: finer than sr_fixed_t, so that rotations
 *  can be combined many times over without wearing away. A rotation by an angle about a unit axis
 *  is the axis times the sine of half the angle, and w the cosine. The identity is
 *  { 0, 0, 0, SR_3D_QUATERNION_ONE }, and q and -q are the same rotation. Its inverse is
 *  { -x, -y, -z, w }. The functions below return unit quaternions.
 */
typedef struct
{
    int32_t x;  ///< The axis's x times the sine of half the angle.
    int32_t y;  ///< The axis's y times the sine of half the angle.
    int32_t z;  ///< The axis's z times the sine of half the angle.
    int32_t w;  ///< The cosine of half the angle.
} sr_3d_quaternion_t;

/**
 *  Sets a quaternion to a rotation about an axis: counter-clockwise looking from the axis
 *  towards the origin, as glRotate does and sr_3d_transform_rotate_x() turns about x.
 *  @param q        the quaternion.
 *  @param degrees  the angle in degrees, any value: negative or a turn and more.
 *  @param x        the axis's x.
 *  @param y        the axis's y.
 *  @param z        the axis's z. The axis can have any length. A length of 0 gives the identity.
 */
void sr_3d_quaternion_rotation(sr_3d_quaternion_t* q, sr_fixed_t degrees, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z);

/**
 *  Multiplies two rotations: the result turns by b, then by a. To turn q about a fixed axis of
 *  the space it turns in, multiply on the left (q = turn * q). To turn it about one of its own
 *  axes, multiply on the right (q = q * turn), as sr_3d_transform_rotate_x() does.
 *  @param result   the product a * b; it may be a or b.
 *  @param a        the left-hand rotation, a unit quaternion.
 *  @param b        the right-hand rotation, a unit quaternion.
 */
void sr_3d_quaternion_multiply(sr_3d_quaternion_t* result, const sr_3d_quaternion_t* a, const sr_3d_quaternion_t* b);

/**
 *  Blends two rotations, the short way round: a straight line between them, brought back to unit
 *  length. Between nearby rotations, such as two updates of an animation, it turns at close to
 *  an even rate. Between rotations far apart it turns faster in the middle than at the ends.
 *  @param result   the blend; it may be a or b.
 *  @param a        the rotation at f = 0, a unit quaternion.
 *  @param b        the rotation at f = SR_FIXED_1, a unit quaternion.
 *  @param f        how far from a to b, from 0 to SR_FIXED_1.
 */
void sr_3d_quaternion_interpolate(sr_3d_quaternion_t* result, const sr_3d_quaternion_t* a, const sr_3d_quaternion_t* b, sr_fixed_t f);

/**
 *  Scales a quaternion to unit length, for one made or changed by the caller. A quaternion of
 *  length 0 becomes the identity.
 *  @param q    the quaternion, of any length.
 */
void sr_3d_quaternion_normalize(sr_3d_quaternion_t* q);

/**
 *  Multiplies a transform on the right by a rotation, as sr_3d_transform_rotate_x() does by one
 *  about x: the rotation turns the mesh first, then the rest of the transform applies.
 *  @param transform    the transform.
 *  @param q            the rotation, a unit quaternion.
 */
void sr_3d_transform_rotate(sr_3d_transform_t* transform, const sr_3d_quaternion_t* q);

/**
 *  A translation, rotation and scale for placing and animating meshes, cameras and lights. Each
 *  part can be changed or blended independently. The rotation is represented by a quaternion, so
 *  repeated rotations do not cause it to drift from unit length.
 *  sr_3d_transform_from_placement() makes the transform the draw calls take. The scale applies
 *  first, then the rotation, then the translation.
 */
typedef struct
{
    sr_fixed_t position[3];         ///< The translation.
    sr_3d_quaternion_t rotation;    ///< The rotation, a unit quaternion.
    sr_fixed_t scale[3];            ///< The scale along its own x, y and z, none 0. A negative one mirrors, as sr_3d_transform_scale() does.
} sr_3d_placement_t;

/**
 *  Builds a transform from a placement by applying its scale, rotation and translation, rounding
 *  each entry once. To place one object relative to another, multiply their transforms
 *  (sr_3d_transform_multiply()).
 *  @param transform    the transform.
 *  @param placement    the placement.
 */
void sr_3d_transform_from_placement(sr_3d_transform_t* transform, const sr_3d_placement_t* placement);

/**
 *  Linearly interpolates values from a at f = 0 to b at f = SR_FIXED_1. Use it for one value,
 *  such as intensity or fade; three values, such as position, scale or colour; or any sequence
 *  of values. With an animator (sr_3d_animator_t), it can interpolate custom key-frame data; store
 *  only animated values in those frames. Use sr_3d_quaternion_interpolate() for rotations.
 *  Differences are calculated in 64 bits, so even values at opposite ends of sr_fixed_t's range
 *  do not overflow.
 *  @code
 *  sr_3d_animator_pose(&crate_animator, &pose);
 *  sr_3d_linear_interpolate(crate.scale, squash_scales[pose.frame], squash_scales[pose.next_frame],
 *                           pose.blend, 3);
 *  sr_3d_linear_interpolate(&glow, &glows[pose.frame], &glows[pose.next_frame], pose.blend, 1);
 *  sr_3d_transform_from_placement(&model, &crate);
 *  @endcode
 *  @param result   the blend, count entries; it may be a or b.
 *  @param a        the values at f = 0, count entries.
 *  @param b        the values at f = SR_FIXED_1, count entries.
 *  @param f        how far from a to b, from 0 to SR_FIXED_1, such as a pose's blend.
 *  @param count    how many values.
 */
void sr_3d_linear_interpolate(sr_fixed_t* result, const sr_fixed_t* a, const sr_fixed_t* b, sr_fixed_t f, uint32_t count);

/**
 *  Sets a transform like gluLookAt(): the -z axis points from eye to target, and +y points as
 *  close as possible to up. Use it to place a camera or aim a light, which also shines along -z.
 *  The transform contains only rotation and translation; it has no scale.
 *  @param transform    the transform.
 *  @param eye          where it is, 3 entries.
 *  @param target       what it looks at, 3 entries, not eye.
 *  @param up           which way is up, 3 entries of any length but 0, not along target - eye.
 */
void sr_3d_transform_look_at(sr_3d_transform_t* transform, const sr_fixed_t* eye, const sr_fixed_t* target, const sr_fixed_t* up);

/** @} */

/**
 *  @addtogroup sr_3d_cameras
 *  @{
 */

/**
 *  Sets up a perspective projection, as gluPerspective() does. What the camera sees depends on
 *  fovy and aspect alone, as nothing is clipped against the far plane.
 *  @param projection   the projection to set up.
 *  @param fovy         the field of view in degrees, between the viewport's top and bottom edges:
 *                      more than 0 and less than 180.
 *  @param aspect       the viewport's width / height.
 *  @param near         the distance to the near plane, at least 1/128. Triangles are clipped
 *                      against it.
 *  @param far          the distance to the far plane, more than near.
 */
void sr_3d_perspective_init(sr_3d_projection_t* projection, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far);

/**
 *  Sets up an orthographic projection, as glOrtho(-width / 2, width / 2, -height / 2, height / 2,
 *  near, far) does: the camera sees a box of width by height world units, centred on its view
 *  axis, from near to far along it. Give width / height the viewport's aspect, or the picture
 *  stretches. Every material is drawn affine (SR_3D_PERSPECTIVE_AFFINE), which is exact here.
 *  Sprites with a size in world units keep it at every distance.
 *
 *  The z-buffer tells depths apart (far - near) / 65535 units apart at every distance. What lies
 *  beyond the far plane is still drawn, all of it at the farthest depth.
 *  @param projection   the projection to set up.
 *  @param width        the box's width in world units, more than 0.
 *  @param height       the box's height in world units, more than 0.
 *  @param near         the distance to the near plane, at least 0. Triangles are clipped against
 *                      it.
 *  @param far          the distance to the far plane, at least 1/64 more than near.
 */
void sr_3d_orthographic_init(sr_3d_projection_t* projection, sr_fixed_t width, sr_fixed_t height, sr_fixed_t near, sr_fixed_t far);

/** @} */

/**
 *  @addtogroup sr_3d_z_buffer
 *  @{
 */

/**
 *  Creates a z-buffer, cleared.
 *  @param width        the width in pixels, at most 16383: the backbuffer's it is drawn with.
 *  @param height       the height in pixels: the backbuffer's it is drawn with.
 *  @param allocator    the allocator for it: a block for the z-buffer with its masks, 5 bytes per
 *                      row, plus one for the depths, 2 bytes per pixel.
 *  @return the z-buffer, or NULL if width or height is 0, width is too wide or an allocation
 *  fails, which leaves nothing allocated.
 */
sr_3d_z_buffer_t* sr_3d_z_buffer_create(uint16_t width, uint16_t height, sr_allocator_t allocator);

/**
 *  Destroys a z-buffer.
 *  @param z_buffer the z-buffer, or NULL.
 */
void sr_3d_z_buffer_destroy(sr_3d_z_buffer_t* z_buffer);

/**
 *  Clears a z-buffer to the far value, lazily: it only resets which parts of it have been
 *  cleared. Call it once a frame, before drawing, or call sr_3d_clear(), which clears the
 *  backbuffer too. A frame whose materials neither test nor write depth can skip it. The
 *  meshes deferred into a display's backbuffer with this z-buffer are drawn first.
 *
 *  It can be called between two passes of a frame, and the second is then drawn over the first.
 *  sr_3d_clear() with sr_3d_clear_args_t::z_buffer_only gives the same pixels and leaves the
 *  meshes of both passes deferred, for sr_display_wait() to prepare together.
 *
 *  A banded display draws its frame when it is presented, so until then a z-buffer its frame
 *  uses can't be used to draw into another backbuffer.
 *  @param z_buffer the z-buffer.
 */
void sr_3d_z_buffer_clear(sr_3d_z_buffer_t* z_buffer);

/**
 *  Copies the depths of a rectangle of a z-buffer into memory of the caller's, once everything
 *  drawn into the z-buffer so far has been drawn. Use it to find which pixels a mesh covers, such
 *  as to outline it, or how far away they are. Copy all that is needed in one call rather than a
 *  row at a time where memory allows: a renderer may have to wait for its drawing to finish.
 *  - A pixel where nothing wrote depth reads as 0, the far value. That includes what is drawn
 *    with SR_3D_DEPTH_WRITE_OFF, texels that a key or an alpha of 0 cuts out, and what is so far
 *    away that its depth rounds to 0 (sr_3d_depth_t).
 *  - Rely on no exact value but 0. The other depths may differ slightly between renderers.
 *  - A z-buffer cleared to another's depth (sr_3d_clear_args_t::depth) reads as that depth where
 *    nothing has been drawn over it. The other z-buffer must still exist, unchanged.
 *  - The z-buffer must have been drawn into with a NULL backbuffer or with a pixmap. One that is
 *    drawn with a display's backbuffer can't be read: the display may draw its frame only when it
 *    is presented, and skips the bands that haven't changed.
 *  @code
 *  sr_3d_z_buffer_clear(z_buffer);
 *  sr_3d_draw_mesh(NULL, z_buffer, &camera, NULL, mesh, NULL, &model);
 *  sr_3d_z_buffer_read(z_buffer, 0, 0, width, height, depths);
 *  const bool covered = depths[y * width + x] != 0;
 *  @endcode
 *  @param z_buffer the z-buffer.
 *  @param x        the rectangle's first column. The rectangle must lie within the z-buffer.
 *  @param y        the rectangle's first row.
 *  @param width    the rectangle's width in pixels. If it is 0, nothing is copied.
 *  @param height   the rectangle's height in pixels. If it is 0, nothing is copied.
 *  @param depths   where the depths are written: width * height entries, row by row, with no gaps
 *                  between rows.
 */
void sr_3d_z_buffer_read(sr_3d_z_buffer_t* z_buffer, int32_t x, int32_t y, int32_t width, int32_t height, sr_3d_depth_t* depths);

/** @} */

/**
 *  @addtogroup sr_3d_meshes
 *  @{
 */

/**
 *  Works out a mesh's bounding box (sr_3d_mesh_t::positions_extents) from its positions: the
 *  smallest box about positions_center, aligned with model space's axes, that holds them all.
 *  For a mesh built as the program runs, as exported meshes have theirs. Call it again if the
 *  positions change. A centre in the middle of the positions gives the tightest box. An animated
 *  mesh's box holds every key frame: with a skin, its vertices posed in each of the skin's
 *  frames, which costs a pass over the vertices for each bone of each frame. The function also
 *  identifies the mesh, as sr_3d_mesh_identify() does.
 *  @param mesh the mesh.
 */
void sr_3d_mesh_compute_extents(sr_3d_mesh_t* mesh);

/**
 *  Gives a mesh that you define yourself an identity: a serial number that no other mesh has.
 *  A banded display does not draw a mesh again while it looks the same as in the last frame, and
 *  it compares the fields of sr_3d_mesh_t rather than the arrays that they point to. Without a
 *  new identity, a mesh whose arrays have changed can therefore stay on the screen as it was.
 *
 *  Call this function after changing anything that the mesh points to, such as its positions,
 *  colours, strips or skin, and before drawing the mesh again. Also call it for a mesh whose
 *  arrays are in memory that held another mesh's. A change to the fields of sr_3d_mesh_t itself,
 *  or to its materials, is noticed without a call. After drawing into a texture, its own version
 *  tells (sr_backbuffer_t::version).
 *
 *  Do not call this function every frame for a mesh that stays the same, because each call makes
 *  a banded display redraw the bands that show the mesh. A copy of the struct keeps the identity
 *  of the original. Builds with assertions check that a mesh with an unchanged identity has
 *  unchanged arrays.
 *
 *  sr_3d_mesh_compute_extents() already calls this function, and meshes from sr_assets_load()
 *  already have an identity. Constant meshes, such as exported ones in program memory, do not
 *  need one. Threads may call this function at the same time for different meshes.
 *  @code
 *  // The floor's tiles change colour, and its positions stay.
 *  floor_triangle_colors[tile * 2] = floor_triangle_colors[tile * 2 + 1] = LIT;
 *  sr_3d_mesh_identify(&floor_mesh);
 *  @endcode
 *  @param mesh the mesh.
 */
void sr_3d_mesh_identify(sr_3d_mesh_t* mesh);

/**
 *  Whether a material blends with the background (see sr_3d_material_t). Materials with non-zero
 *  transparency, SR_3D_BLEND_ADD or an alpha diffuse map blend and should be drawn after the
 *  objects in front of which they appear. Materials that write no colour
 *  (SR_3D_COLOR_WRITE_OFF) or use a keyed map do not blend. This function does not account for a
 *  mesh-wide fade (sr_3d_draw_mesh_args_t::fade), which makes even opaque materials blend.
 *  @param material the material.
 *  @return true if it blends, false if it is opaque.
 */
bool sr_3d_material_blends(const sr_3d_material_t* material);

/** @} */

/**
 *  @addtogroup sr_3d_animation
 *  @{
 */

/**
 *  A pose identifies two key frames and how far to interpolate between them. The frames may contain
 *  a mesh's skin data (sr_3d_skin_t), which sr_3d_draw_mesh() blends, or caller-defined values such
 *  as placements or colours, which the caller blends. A zero-initialised pose selects the first
 *  frame; an unanimated mesh ignores its pose. An animator (sr_3d_animator_t) plays clips and
 *  provides a pose. Callers managing their own animation can instead use sr_3d_animation_pose() to
 *  compute one from a clip and its time.
 *
 *  All clips refer to the same list of key frames, so a pose can refer to frames from different
 *  clips. This lets an animator blend between clips: it holds the nearest frame from the old clip
 *  and blends towards a frame from the new one.
 */
typedef struct
{
    uint16_t frame;         ///< The key frame to blend from: for a mesh, less than its skin's frames_count.
    uint16_t next_frame;    ///< The key frame to blend to: for a mesh, less than its skin's frames_count.
    sr_fixed_t blend;       ///< How far from frame to next_frame, from 0 to SR_FIXED_1. sr_3d_draw_mesh() blends a skin's bones by it.
} sr_3d_pose_t;

/**
 *  Finds the key frames either side of a time in the clip and how far to blend between them.
 *  Looping clips wrap the time, including negative times. Non-looping clips hold their first frame
 *  before time 0 and their last frame after the clip ends.
 *  @param clip     the clip.
 *  @param time     the clip's time in seconds: the game's time less the time the clip started.
 *                  Any value: a looping clip wraps it, and one that doesn't loop clamps it.
 *  @param pose     the pose, set.
 */
void sr_3d_animation_pose(const sr_3d_animation_clip_t* clip, sr_fixed_t time, sr_3d_pose_t* pose);

/**
 *  Gets the model-space transform that moves a point from the mesh's rest pose to the bone's pose.
 *  To attach something to the bone, such as a sword to a hand, multiply the mesh's model transform
 *  by this transform:
 *  @code
 *  sr_3d_transform_t hand;
 *  sr_3d_skin_bone_transform(hero, &pose, HERO_BONE_HAND_R, &hand);
 *  sr_3d_transform_multiply(&sword_model, &model, &hand);
 *  @endcode
 *  The sword is then placed as it was modelled against the mesh at rest. Unlike M3G's
 *  getBoneTransform(), which gives a bone's at-rest transform, it gives the posed one.
 *  @param mesh         a mesh with a skin (sr_3d_mesh_t::skin).
 *  @param pose         the pose (sr_3d_pose_t), or NULL for its first frame.
 *  @param bone         the bone, under the skin's bones_count.
 *  @param transform    the bone's transform, set.
 */
void sr_3d_skin_bone_transform(const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, uint32_t bone, sr_3d_transform_t* transform);

/**
 *  sr_3d_animator_play(): start at the clip's first frame, or at its end when the animator's
 *  speed is negative. This is the default (0).
 */
#define SR_3D_PLAY_FROM_START 0

/**
 *  sr_3d_animator_play(): start the clip at the corresponding point in the previous clip's cycle.
 *  This suits clips with similar motion, such as walking and running, so the feet carry on from
 *  where they were. It sets only where the clip starts: from there it plays at its own pace.
 */
#define SR_3D_PLAY_SYNCED 1

/**
 *  sr_3d_animator_play(): play the clip once and hold its final pose, even if it loops. This is
 *  useful for a jump or an emote. For a looping clip, the final pose is the same as the first.
 *  sr_3d_animator_finished() reports when playback ends.
 */
#define SR_3D_PLAY_ONCE 2

/**
 *  sr_3d_animator_advance(): the clip wrapped past its end at least once (or, when played
 *  backwards, past its start).
 */
#define SR_3D_ANIMATOR_LOOPED 1

/**
 *  sr_3d_animator_advance(): the clip reached its end and stopped there, or reached its start
 *  when played backwards. This is reported only on the step when it happens;
 *  sr_3d_animator_finished() reports whether the clip is finished now.
 */
#define SR_3D_ANIMATOR_FINISHED 2

/**
 *  sr_3d_animator_advance(): the blend into the clip ended, and the clip plays on.
 */
#define SR_3D_ANIMATOR_BLENDED 4

/**
 *  Tracks playback of clips, such as those belonging to an animated mesh. It stores the current
 *  clip, its time and speed, and any blend into a new clip. Its pose can be used to draw a mesh or
 *  blend caller-defined key-frame data. The caller owns and initialises the animator; it allocates
 *  no memory. The caller can change its speed or pause it at any time. Other state changes only
 *  through the functions.
 *  @code
 *  sr_3d_animator_t hero;
 *  sr_3d_animator_init(&hero, mesh->clips, mesh->clips_count, HERO_CLIP_IDLE);
 *
 *  // When the game changes clip, the walk starts synced and the jump at its beginning.
 *  sr_3d_animator_play(&hero, HERO_CLIP_WALK, SR_FLOAT_TO_FIXED(0.2f), SR_3D_PLAY_SYNCED);
 *  sr_3d_animator_play(&hero, HERO_CLIP_JUMP, SR_FLOAT_TO_FIXED(0.1f), SR_3D_PLAY_ONCE);
 *
 *  // Each frame, advance by the elapsed time, handle events, then get the pose to draw.
 *  const uint32_t events = sr_3d_animator_advance(&hero, seconds);
 *  if (events & SR_3D_ANIMATOR_FINISHED)
 *  {
 *      sr_3d_animator_play(&hero, HERO_CLIP_IDLE, SR_FLOAT_TO_FIXED(0.2f), SR_3D_PLAY_FROM_START);
 *  }
 *  if (hero.clip == HERO_CLIP_WALK && sr_3d_animator_passed(&hero, LEFT_FOOT_DOWN))
 *  {
 *      play_footstep();
 *  }
 *  sr_3d_pose_t pose;
 *  sr_3d_animator_pose(&hero, &pose);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model);
 *  @endcode
 *  During a blend, the animator holds the nearest frame from the old clip. The new clip does not
 *  advance until the blend ends. A short blend (about 0.2 seconds) can make the transition look
 *  continuous.
 *
 *  The nearest frame can be one that the old clip hadn't reached. Values that step from one key
 *  frame to the next, such as which picture to show, should therefore come from stepped_frame during
 *  a blend, and from the pose's frame otherwise:
 *  @code
 *  const uint32_t picture = pictures[hero.blend_duration > 0 ? hero.stepped_frame : pose.frame];
 *  @endcode
 */
typedef struct
{
    const sr_3d_animation_clip_t* clips;    ///< The clips it plays, such as a mesh's.
    sr_fixed_t time;                        ///< The clip's time in seconds, within its duration.
    sr_fixed_t previous_time;               ///< The clip's time before the last sr_3d_animator_advance(), or the time set by play or seek. The interval between this and time is the last step.
    sr_fixed_t speed;                       ///< Playback speed: SR_FIXED_1 (the default) plays at the clip's authored rate; smaller values slow it and negative values play it backwards. Set by the caller.
    sr_fixed_t blend_time;                  ///< How far into the blend, in seconds.
    sr_fixed_t blend_duration;              ///< How long the blend lasts, or 0 when there is none.
    uint16_t clips_count;                   ///< How many clips there are.
    uint16_t clip;                          ///< The clip playing, an index into clips.
    uint16_t blend_frame;                   ///< The key frame that the blend starts from: the nearest when the clip changed.
    uint16_t stepped_frame;                 ///< The key frame whose values are held during a blend, for what steps from one key frame to the next rather than blending: the last at or before the clip's time when the clip changed. Unused when there is no blend: a pose's frame is that key frame then.
    uint16_t step_fraction;                 ///< The library's remainder for accumulating steps smaller than sr_fixed_t's 1/4096-second resolution.
    uint8_t flags;                         ///< How the clip was played: SR_3D_PLAY_FROM_START, SR_3D_PLAY_SYNCED and SR_3D_PLAY_ONCE.
    uint8_t events;                         ///< What the last sr_3d_animator_advance() returned, or 0 after play or seek.
    bool paused;                            ///< Whether playback is paused. Set by the caller.
} sr_3d_animator_t;

/**
 *  Initialises an animator to play a clip from its start at normal speed, unpaused.
 *  @param animator     the animator.
 *  @param clips        the clips it plays, such as an animated mesh's (sr_3d_mesh_t::clips). They
 *                      must stay valid while the animator is used.
 *  @param clips_count  how many clips there are, at least 1.
 *  @param clip         the clip, an index into clips.
 */
void sr_3d_animator_init(sr_3d_animator_t* animator, const sr_3d_animation_clip_t* clips, uint32_t clips_count, uint32_t clip);

/**
 *  Plays a clip, blending from the animator's current pose. If it is already playing that clip,
 *  this restarts it.
 *  @param animator         the animator.
 *  @param clip             the clip, an index into the animator's clips.
 *  @param blend_seconds    how long the blend takes, 0 or more: 0 changes at once.
 *  @param flags            SR_3D_PLAY_FROM_START, or SR_3D_PLAY_SYNCED, with SR_3D_PLAY_ONCE or
 *                          not.
 */
void sr_3d_animator_play(sr_3d_animator_t* animator, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags);

/**
 *  Advances the animator's blend and clip time. Unless paused, the clip advances by seconds times
 *  its speed. Looping clips wrap around; non-looping clips and clips played once hold at the end.
 *  Steps too small to represent in sr_fixed_t, such as short frames at low speed, accumulate across
 *  calls instead of being lost. The return value reports events for the caller to handle in the
 *  same frame, such as playing the next clip when one finishes.
 *  @param animator the animator.
 *  @param seconds  elapsed time in seconds since the previous call, usually one frame's duration.
 *  @return what happened: SR_3D_ANIMATOR_LOOPED, SR_3D_ANIMATOR_FINISHED and
 *          SR_3D_ANIMATOR_BLENDED, or 0.
 */
uint32_t sr_3d_animator_advance(sr_3d_animator_t* animator, sr_fixed_t seconds);

/**
 *  Sets the animator's time in its current clip and ends any blend, for example when scrubbing a
 *  timeline.
 *  @param animator the animator.
 *  @param time     the clip's time in seconds, wrapped or held as sr_3d_animator_advance() does.
 */
void sr_3d_animator_seek(sr_3d_animator_t* animator, sr_fixed_t time);

/**
 *  Gets the animator's current pose, for drawing its mesh or interpolating caller-defined key-frame
 *  data.
 *  @param animator the animator.
 *  @param pose     the pose, set.
 */
void sr_3d_animator_pose(const sr_3d_animator_t* animator, sr_3d_pose_t* pose);

/**
 *  Whether the last sr_3d_animator_advance() crossed a given time in the clip. This can trigger a
 *  footstep or sound at a particular point in the animation. The step includes times after its
 *  start and up to and including its end. It also accounts for wrapping between the clip's end and
 *  start, in either direction. If a step wraps more than once, the time counts as crossed once.
 *  Call this before changing the animator's speed; the current speed determines the direction of
 *  the step.
 *  @param animator the animator.
 *  @param time     the time in the clip, in seconds.
 *  @return whether the step went past it.
 */
bool sr_3d_animator_passed(const sr_3d_animator_t* animator, sr_fixed_t time);

/**
 *  Whether the animator's clip has finished and no blend is under way. This is true for a clip
 *  played once, or a non-looping clip, when it reaches its end (or its start when played
 *  backwards). A looping clip played normally never finishes.
 *  @param animator the animator.
 *  @return whether it has finished.
 */
bool sr_3d_animator_finished(const sr_3d_animator_t* animator);

/** @} */

/**
 *  @defgroup sr_3d_drawing 3D drawing
 *  Starting a frame of 3D, and drawing meshes and sprites as a camera sees them.
 *  @{
 */

/**
 *  Optional arguments for sr_3d_clear(). Clear to a colour, or to an image and its depth saved
 *  from an earlier frame, so that later frames need redraw only what moves.
 *  @code
 *  // Staged once: the scene that doesn't move, its pixels and its depth.
 *  sr_3d_clear(background, background_depth, SR_PIXEL_BLACK);
 *  draw_static_meshes(background, background_depth);
 *  // Each frame: what moves, over it.
 *  sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK, .image = background, .depth = background_depth);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, character, &pose, &model);
 *  @endcode
 */
typedef struct
{
    sr_pixel_t color;                   ///< The clear colour, used where there is no image or where a keyed image's key shows through.
    sr_backbuffer_t* image;             ///< Optional pixmap, drawn over the clear colour as sr_draw_image() does. Keyed pixels show through. If it matches the backbuffer size, pixels within its scissor map directly to the same backbuffer pixels. Otherwise, its scissored area is stretched across the whole backbuffer using nearest-pixel sampling.
    const sr_3d_z_buffer_t* depth;      ///< Optional z-buffer, the same size as the target and cleared to far with the same projection. Its depths are copied lazily into the target z-buffer; NULL means far depth.
    bool z_buffer_only;                 ///< Clear only the target z-buffer to far, leaving pixels unchanged, so the next pass draws over existing content. The colour is ignored; image and depth must be NULL. False by default; clears both colour and depth.
} sr_3d_clear_args_t;

/**
 *  Starts a 3D frame. It clears the backbuffer within its scissor to a colour or image, and
 *  clears the z-buffer (if provided) as sr_3d_z_buffer_clear() does, or initialises it from
 *  another z-buffer's depth. On a display backbuffer, the clear is deferred with subsequent mesh
 *  draws that use the same z-buffer and scissor (sr_3d_draw_mesh()). Like those draws, it can be
 *  called before sr_display_wait(); it writes no pixels until drawing begins. Meshes already
 *  deferred are drawn first.
 *  - Keep the image and source depth unchanged until the frame is drawn, or until it is presented
 *    when using a display backbuffer. A banded display redraws a band if either changes
 *    (sr_backbuffer_t::version, sr_3d_z_buffer_t::version), as it does for any drawn image.
 *  - An image that differs in size from the backbuffer is stretched over the whole backbuffer,
 *    not just the scissor; the scissor clips it. Depth is never scaled.
 *  - Source depth is copied lazily: each part is copied when depth is first tested or written
 *    there, so the cost is proportional to the area drawn. A subsequent clear on a banded display
 *    copies the entire source.
 *  - A frame can be cleared more than once, each clear starting another pass.
 *  - sr_3d_clear_args_t::z_buffer_only clears the whole z-buffer, regardless of the scissor, but
 *    leaves the image unchanged. Use it to draw a weapon or 3D HUD over the world, or the world
 *    over a 2D background. It does nothing without a z-buffer. On a display backbuffer, it is
 *    deferred between the mesh draws before and after it; sr_display_wait() still prepares those
 *    meshes together. Previously deferred meshes are drawn before the clear only if they use a
 *    different z-buffer or scissor. The resulting pixels match those drawn to a pixmap.
 *  @code
 *  sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(30, 34, 46));
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, floor_mesh, NULL, &floor_model);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, character, &pose, &model);
 *  sr_display_wait(display);       // prepares both meshes while the last frame is sent
 *  draw_overlay(backbuffer);       // the clear and the meshes are drawn first
 *  sr_display_present(display);
 *  @endcode
 *  @param backbuffer   the backbuffer: a pixmap, or a display's backbuffer.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t), or NULL for none.
 *  @param args         what to clear, and to what (sr_3d_clear_args_t).
 */
void sr_3d_clear_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, sr_3d_clear_args_t args);

/**
 *  Starts a frame of 3D: sr_3d_clear_with_args() with the colour last, then an image and depth by
 *  name (sr_3d_clear_args_t). Or, within a frame, clears the z-buffer alone.
 *  @code
 *  sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK);
 *  sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK, .image = background, .depth = background_depth);
 *  @endcode
 *  Two passes, the second over the first whatever their depths:
 *  @code
 *  sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, level, NULL, &level_model);
 *  sr_3d_clear(backbuffer, z_buffer, 0, .z_buffer_only = true);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &weapon_camera, &weapon_lighting, weapon, NULL, &weapon_model);
 *  sr_display_wait(display);       // prepares both passes while the last frame is sent
 *  sr_display_present(display);
 *  @endcode
 */
#define sr_3d_clear(backbuffer, z_buffer, ...) \
    sr_3d_clear_with_args(backbuffer, z_buffer, SR_ARGS(sr_3d_clear_args_t){ .color = __VA_ARGS__ })

/**
 *  Fog blends objects towards its colour according to their distance from the camera along the
 *  view. It has no effect before near_distance; from far_distance onwards, objects have the fog's
 *  colour. Clear to that colour so fully fogged objects disappear into the background, and avoid
 *  drawing much beyond far_distance.
 *  @code
 *    the fog's share
 *    1 |            _______
 *      |           /
 *    0 |__________/
 *      +---------+--+------> distance along the view
 *     near_distance  far_distance
 *  @endcode
 *  A mesh is fogged at each vertex, so its triangles shade from one share to the next across
 *  them: split long triangles that reach from near to far. A flat material's triangle takes
 *  the share at its middle, and a sprite the share at its position. A textured material isn't
 *  fogged.
 */
typedef struct
{
    uint8_t color[3];           ///< Its colour: red, green and blue, each 0 to 255.
    sr_fixed_t near_distance;   ///< The distance along the view where it begins, in world units: at least 0.
    sr_fixed_t far_distance;    ///< The distance from which everything is its colour: more than near_distance.
} sr_3d_fog_t;

/**
 *  sr_3d_draw_mesh()'s last argument and the optional ones after it, given by name. Those left out
 *  are zero, which means their defaults.
 */
typedef struct
{
    const sr_3d_transform_t* model;     ///< The mesh's model transform, from model space to world space: sr_3d_draw_mesh()'s last positional argument.
    sr_run_parallel_t run;              ///< The threads to prepare and draw the mesh on: 0 for its display's (sr_display_t::run), or sr_run_serial for the calling thread alone.
    const sr_3d_material_t* material;   ///< The material to draw every submesh with in place of its own, such as a SR_3D_COLOR_WRITE_OFF one for a depth pre-pass, or NULL for their own. Submeshes without a material are still skipped.
    const sr_3d_material_t* const* materials;   ///< Materials to draw single submeshes with in place of their own: an array of sr_3d_mesh_t::submeshes_count pointers, each NULL for the submesh's own. Or NULL, the default, for every submesh's own. The array and the materials are copied, so both can change once the call returns. The materials' textures are not copied. Ignored if material is given. Submeshes without a material are still skipped.
    const sr_3d_fog_t* fog;             ///< The fog to draw it in (sr_3d_fog_t), or NULL for none. Like the material, it must stay as it is until the mesh is drawn: into a display's backbuffer, until the frame is presented.
    sr_fixed_t fade;                    ///< How far the mesh is faded out, every material's colour and opacity scaled together by 1 - fade: 0, the default, for not at all, to SR_FIXED_1 for invisible, which draws nothing, depth included. A faded mesh blends over what is behind it (see sr_3d_material_t).
    uint32_t submeshes;                 ///< Which submeshes to draw, a bit each: bit i for submesh i. 0, the default, draws them all. Bits past the mesh's last submesh draw nothing.
} sr_3d_draw_mesh_args_t;

/**
 *  Draws a mesh placed in the world by a model transform, as seen by the camera. Its materials
 *  determine how it is culled, lit, clipped, depth-tested and textured.
 *  - A mesh whose bounding box is wholly behind the near plane or beyond a side of the scissor
 *    is rejected before any position is transformed.
 *  - Triangles are clipped against the near plane, but not the far plane. Clipping is expensive:
 *    about 50 microseconds on the ESP32, compared with a few microseconds for an unclipped
 *    triangle.
 *  - Meshes drawn into the same z-buffer between clears are depth tested against each other,
 *    except where a material turns depth testing or writing off (sr_3d_material_t::compositing).
 *    Without a z-buffer, nothing is depth tested: draw what is further away first.
 *  - Normals are transformed correctly under both uniform and non-uniform scale. A mesh whose
 *    materials all use SR_3D_TEXTURE_REPLACE, SR_3D_SHADE_FLAT or SR_3D_COLOR_WRITE_OFF needs no
 *    vertex normals.
 *  - sr_3d_draw_mesh_args_t::material draws every submesh with one material in place of its
 *    own, such as a SR_3D_COLOR_WRITE_OFF one for a depth pre-pass.
 *  - sr_3d_draw_mesh_args_t::materials draws single submeshes with other materials, such as one
 *    whose texture scrolls. A replacement that blends (sr_3d_material_blends()) is still drawn in
 *    call order, so draw it after what is behind it. The mesh needs the normals and texture
 *    coordinates that the replacement uses. The call copies the materials that it draws with,
 *    into memory that is allocated as the scratch memory is, grows to the most that one frame
 *    needs and is never freed.
 *  - sr_3d_draw_mesh_args_t::submeshes draws some of the submeshes, such as a car's body before
 *    what is behind its windows, then the windows. Each call transforms every vertex in
 *    the mesh, unless they are prepared together on threads, as sr_3d_prepare_meshes() shares
 *    that work, with sr_3d_draw_mesh_args_t::materials too.
 *  - The function is not re-entrant. It keeps scratch memory for transformed positions and
 *    normals, allocated from the display's allocator or, without a display, the z-buffer's. This
 *    memory grows to fit the largest mesh drawn and is never freed. If it cannot grow, nothing is
 *    drawn. A pixmap with neither a display nor a z-buffer has no allocator for this memory.
 *  - On a display backbuffer, mesh draws are deferred. Calls made in sequence with the same
 *    z-buffer, scissor and thread settings are batched together after a clear using that
 *    z-buffer; the clear need not use the same scissor. Their cameras and lights may differ and
 *    are copied. sr_display_wait() prepares the batch before waiting for the previous frame to
 *    finish sending; meshes with the same camera and light are prepared together, as with
 *    sr_3d_prepare_meshes(). The batch is drawn when another operation draws to the backbuffer,
 *    when sr_3d_z_buffer_clear() clears its z-buffer, or when the frame is presented. You can
 *    therefore call this function before sr_display_wait(); preparation overlaps sending the
 *    previous frame, and no pixels are written until drawing begins. Drawing 2D between meshes is
 *    more expensive than drawing it after them. The pixels are the same as when each mesh is drawn
 *    immediately. Keep the meshes, z-buffer, materials and textures unchanged until presentation,
 *    except for the materials given in sr_3d_draw_mesh_args_t::materials, which are copied.
 *  - On a banded display, triangle drawing is recorded and happens when the frame is presented;
 *    each band draws only the triangles that intersect its rows. Meshes drawn exactly as in the
 *    last frame are only prepared if something else changes in a band that they reach, during
 *    sr_display_present(). Call sr_3d_mesh_identify() after changing a mesh's arrays.
 *  - On a display backbuffer, or when threads are used, triangle data is stored in separately
 *    allocated memory, like the scratch data. It is allocated on the first such call, grows to
 *    the largest frame's needs and is never freed, as is the storage for deferred meshes. If it
 *    cannot grow, meshes are drawn immediately. On a banded display, they are recorded and
 *    transformed again in every band their bounding boxes intersect.
 *  - With threads (sr_3d_draw_mesh_args_t::run or the display's), meshes are prepared as in
 *    sr_3d_prepare_meshes(), with large meshes split between threads. Threads then draw their
 *    share of each row band. The pixels are the same regardless of thread count.
 *  @param backbuffer   the target: a pixmap, a display's backbuffer, or NULL to write depth into
 *                      the z-buffer alone, immediately, on the calling thread or args' threads.
 *                      Every material is then drawn as SR_3D_COLOR_WRITE_OFF.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t), the backbuffer's size, or NULL for none.
 *  @param camera       the camera (sr_3d_camera_t), placed in the world by its transform.
 *  @param lighting     the lights (sr_3d_lighting_t), placed in the world by their transforms, or NULL
 *                      when backbuffer is NULL.
 *  @param mesh         the mesh (sr_3d_mesh_t).
 *  @param pose         an animated mesh's pose (sr_3d_pose_t), the blend of key frames to draw;
 *                      or NULL for its first frame, and for a mesh that isn't animated.
 *  @param args         the mesh's model transform and the optional arguments
 *                      (sr_3d_draw_mesh_args_t).
 *  @see sr_3d_prepare_mesh() and sr_3d_draw_triangle_list(), which split the work in two.
 */
void sr_3d_draw_mesh_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_3d_draw_mesh_args_t args);

/**
 *  Draws a mesh: sr_3d_draw_mesh_with_args() with the model transform last, then any optional
 *  arguments by name (sr_3d_draw_mesh_args_t). In C++, which needs C++20, they go in the order
 *  they are declared.
 *  @code
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model, .run = &sr_run_serial);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model, .submeshes = 1u << 2);
 *
 *  sr_3d_material_t water = *river->submeshes[RIVER_WATER].material;
 *  water.texcoord_offset[1] = scroll;
 *  const sr_3d_material_t* materials[RIVER_SUBMESHES] = { [RIVER_WATER] = &water };
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, river, NULL, &model, .materials = materials);
 *  @endcode
 */
#define sr_3d_draw_mesh(backbuffer, z_buffer, camera, lighting, mesh, pose, ...) \
    sr_3d_draw_mesh_with_args(backbuffer, z_buffer, camera, lighting, mesh, pose, SR_ARGS(sr_3d_draw_mesh_args_t){ .model = __VA_ARGS__ })

/// sr_3d_sprite_t::anchor: the sprite's centre is at its position, as M3G's.
#define SR_3D_SPRITE_CENTER 0
/// sr_3d_sprite_t::anchor: the middle of its bottom edge is at its position, for trees, characters
/// and signs that stand on the ground.
#define SR_3D_SPRITE_BOTTOM 1

/**
 *  A sprite is an image or sprite-sheet frame drawn at a world-space point as a rectangle facing
 *  the screen, like M3G's Sprite3D. It is depth-tested against meshes at that point and is not
 *  lit. Keyed pixels and unset bits in bitmap fonts are not drawn, so sprites can be cut out.
 *  An image's mipmaps are not used, whatever the sprite's size.
 *  A sheet's frame table (sr_sprite_sheet_t::frames) does not change the position or the size of a
 *  sprite: its size, anchor, scale and flips apply to the whole frame. Only the pixels in the
 *  frame's rectangle are drawn, so a sprite with large empty edges draws faster with a frame table.
 *  Alpha pixmaps (sr_backbuffer_type_alpha) blend using their texels' alpha, as in sr_draw_image();
 *  texels with alpha 0 are omitted from both colour and depth. Blended sprites read the background
 *  already drawn, so draw them after the objects they should appear in front of.
 *  @code
 *  static const sr_3d_sprite_t tree = { .sheet = &tree_sheet,
 *      .size = { SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(3.0f) }, .anchor = SR_3D_SPRITE_BOTTOM };
 *  static const sr_3d_sprite_t spark = { .sheet = &spark_sheet,
 *      .size = { SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f) },
 *      .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
 *  @endcode
 */
typedef struct
{
    const sr_sprite_sheet_t* sheet; ///< Its image or sprite sheet.
    sr_fixed_t size[2];             ///< Width and height in world units, shrinking with distance under perspective projection; or { 0, 0 } for the frame's pixel size at any distance, as for a label.
    uint8_t anchor;                 ///< Which point of it is at its position: SR_3D_SPRITE_CENTER (0) or SR_3D_SPRITE_BOTTOM.
    uint8_t compositing;            ///< SR_3D_DEPTH_TEST_OFF, SR_3D_DEPTH_WRITE_OFF and SR_3D_BLEND_ADD flags, as in sr_3d_material_t::compositing. 0 tests and writes depth and draws over the background. Without a z-buffer, both depth flags are on.
    sr_pixel_t color;               ///< The colour of a bitmap's set bits.
    int8_t layer;                   ///< Its layer, from -63 to 63, as sr_3d_material_t::layer: 0 by default, and not read by sr_3d's draw calls.
} sr_3d_sprite_t;

/**
 *  A sprite placed in the world, for sr_3d_draw_sprites() and sr_3d_prepare_sprites().
 */
typedef struct
{
    const sr_3d_sprite_t* sprite;   ///< The sprite.
    sr_fixed_t position[3];         ///< Where its anchor is, in world space.
    uint16_t frame;                 ///< The frame of its sheet.
    uint8_t flags;                  ///< SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y, or 0.
    uint8_t fade;                   ///< Fade amount, scaling colour and alpha by 1 - fade / 255. 0 (default) is fully visible; 255 is invisible and writes no depth. A faded sprite blends with the background.
    sr_fixed_t scale[2];            ///< What the sprite's width and height (sr_3d_sprite_t::size) are multiplied by, or { 0, 0 } (default) for 1. If only one is 0, or either is negative, nothing is drawn. Ignored for a sprite drawn at its frame's pixel size.
} sr_3d_sprite_instance_t;

/**
 *  sr_3d_draw_sprites()'s last argument and the optional ones after it, given by name. Those left
 *  out are zero, which means their defaults.
 */
typedef struct
{
    uint32_t count;                 ///< How many sprites there are: sr_3d_draw_sprites()'s last positional argument.
    sr_run_parallel_t run;          ///< The threads to draw them on: 0 for its display's (sr_display_t::run), or sr_run_serial for the calling thread alone.
    const sr_3d_fog_t* fog;         ///< The fog to draw them in (sr_3d_fog_t), or NULL for none, as sr_3d_draw_mesh_args_t::fog.
} sr_3d_draw_sprites_args_t;

/**
 *  Draws sprites from the camera's viewpoint, in the given order. Each sprite is depth-tested at
 *  its position's depth, according to its compositing settings.
 *  - For a sprite with a size in world units, the pixel width is its width, times its instance's
 *    scale, multiplied by camera.x_scale * camera.half_width / -z; the height is calculated in
 *    the same way using y_scale and half_height. A sprite without one is drawn at its frame's
 *    pixel size. Its corner is aligned to a whole pixel, so its columns do not flicker as it
 *    moves. Scaling uses the nearest pixel.
 *  - A sprite is dropped if its position is nearer than the near plane or its rectangle misses the
 *    scissor. Sprites are not rotated within the screen.
 *  - On a display backbuffer, sprites are deferred with mesh draws, in call order, and prepared
 *    during sr_display_wait(). The sprite instances are copied, but their sheets, the sheets'
 *    tables, images and the z-buffer must remain unchanged until presentation. Sprite storage uses
 *    the same memory as sr_3d_draw_mesh(); if that memory cannot grow, sprites are drawn immediately.
 *  @param backbuffer   the target: a pixmap, a display's backbuffer, or NULL to write depth into
 *                      the z-buffer alone, immediately, on the calling thread or args' threads.
 *                      Depth is written only where the sprite would draw a pixel.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t), the backbuffer's size, or NULL for none.
 *  @param camera       the camera (sr_3d_camera_t), placed in the world by its transform.
 *  @param sprites      the sprites and their positions, in the order to draw them.
 *  @param args         how many sprites there are and the optional arguments
 *                      (sr_3d_draw_sprites_args_t).
 */
void sr_3d_draw_sprites_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_draw_sprites_args_t args);

/**
 *  Draws sprites: sr_3d_draw_sprites_with_args() with the count last, then any optional
 *  arguments by name (sr_3d_draw_sprites_args_t).
 *  @code
 *  sr_3d_draw_sprites(backbuffer, z_buffer, &camera, sprites, count);
 *  sr_3d_draw_sprites(backbuffer, z_buffer, &camera, sprites, count, .run = &sr_run_serial);
 *  @endcode
 */
#define sr_3d_draw_sprites(backbuffer, z_buffer, camera, sprites, ...) \
    sr_3d_draw_sprites_with_args(backbuffer, z_buffer, camera, sprites, SR_ARGS(sr_3d_draw_sprites_args_t){ .count = __VA_ARGS__ })

/** @} */

/**
 *  @defgroup sr_3d_particle_systems Particles
 *  Fire, smoke, sparks and fountains. An emitter says how particles are born and how they change; a
 *  particle system holds an emitter, its place in the world and the particles that are alive, as an
 *  array of sprites for sr_3d_draw_sprites():
 *  @code
 *  static const sr_3d_sprite_t flame = { .sheet = &flame_sheet,
 *      .size = { SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f) },
 *      .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
 *  static const sr_3d_particles_emitter_t fire_emitter = { .sprite = &flame,
 *      .rate = SR_INT32_TO_FIXED(40), .lifetime = SR_FIXED_1,
 *      .velocity = { 0, SR_FIXED_1, 0 },
 *      .velocity_variation = { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 },
 *      .fade_death = 255 };
 *  sr_3d_particles_t* fire = sr_3d_particles_create(&fire_emitter, 50, 1, allocator);
 *
 *  // Each frame, after the objects that the fire is in front of:
 *  sr_3d_particles_advance(fire, seconds);
 *  sr_3d_draw_sprites(backbuffer, z_buffer, &camera, fire->sprites, fire->count);
 *
 *  sr_3d_particles_destroy(fire);
 *  @endcode
 *  Added sprites (SR_3D_BLEND_ADD) look the same in any order. Alpha pixmaps are drawn from the
 *  oldest to the newest, not by distance. In 565 each blend rounds to a step of the format, so many
 *  very faint ones over each other shift the colour behind them: a few denser puffs make smoother
 *  smoke, and draw faster.
 *
 *  In a world of sr_3d_scene.h a node can hold an emitter (sr_3d_node_particles_t): the world then
 *  makes, places, advances and draws the system, in order with what else blends.
 *  @{
 */

/**
 *  sr_3d_particles_emitter_t::flags flag: mirror each particle at random when it is born, left to
 *  right, top to bottom, both or neither. Particles that share an image then look less alike.
 */
#define SR_3D_PARTICLES_FLIP 0x1

/**
 *  How particles are born and how they change. A field of 0 asks for nothing, unless it says
 *  otherwise.
 *
 *  Each particle takes a value of its own, chosen at random when it is born, from the range that a
 *  field and its variation give: from the field less the variation to the field plus the variation.
 *  Each axis is chosen separately.
 *
 *  Distances are in world units and times in seconds. An emitter has a space of its own, which
 *  sr_3d_particles_t::transform places in the world.
 */
typedef struct
{
    const sr_3d_sprite_t* sprite;       ///< What each particle is drawn as. The frames of its sheet play once, evenly, over a particle's life. It must stay valid while particles born with it are alive.
    sr_fixed_t rate;                    ///< How many particles are born a second, from 0 to under 4096. With 0 they come from sr_3d_particles_burst() alone.
    sr_fixed_t lifetime;                ///< How long a particle lives, more than lifetime_variation.
    sr_fixed_t lifetime_variation;      ///< The variation of lifetime, at least 0. The two must add up to less than 256 seconds.
    sr_fixed_t position_variation[3];   ///< Half the size of the box that particles are born in, in the emitter's space. The box is centred on the emitter.
    sr_fixed_t velocity[3];             ///< The velocity that a particle is born with, in the emitter's space.
    sr_fixed_t velocity_variation[3];   ///< The variation of velocity.
    sr_fixed_t acceleration[3];         ///< The acceleration of every particle, in world space, such as gravity and wind.
    sr_fixed_t scale_birth;             ///< What the sprite's size is multiplied by when a particle is born, at least 0. If scale_birth and scale_death are both 0, the scale is 1 throughout. A sprite drawn at its frame's pixel size isn't scaled.
    sr_fixed_t scale_death;             ///< What the sprite's size is multiplied by at the end of a particle's life, at least 0. The scale changes evenly between the two.
    sr_fixed_t scale_variation;         ///< The variation of a particle's size, as a share of it, from 0 to 1: a quarter makes particles from 3/4 to 5/4 of the size that the scales give.
    uint8_t fade_birth;                 ///< The fade (sr_3d_sprite_instance_t::fade) when a particle is born: 0 is fully visible and 255 invisible.
    uint8_t fade_death;                 ///< The fade at the end of a particle's life. The fade changes evenly between the two, so 0 then 255 fades particles out.
    uint8_t flags;                      ///< SR_3D_PARTICLES_FLIP, or 0.
} sr_3d_particles_emitter_t;

/**
 *  A particle system: an emitter and its live particles. Make one with sr_3d_particles_create().
 *
 *  Particles stay where they are in the world when the emitter moves, so a moving emitter leaves a
 *  trail. The particles born in a time step all come from the emitter's place at the end of it: an
 *  emitter that moves far in each step leaves them in clumps.
 */
typedef struct
{
    sr_3d_particles_emitter_t emitter;  ///< The emitter, which can be changed at any time. Every particle takes a change to its acceleration, scale_birth, scale_death and fades at the next sr_3d_particles_advance(). The other fields apply to the particles born afterwards.
    sr_3d_transform_t transform;        ///< The emitter's place in the world, which can be changed at any time. It starts as the identity. It places and turns the particles born afterwards, and its scale applies to their positions and velocities, not to their sprites' size.
    sr_3d_sprite_instance_t* sprites;   ///< The live particles, from the oldest to the newest, for sr_3d_draw_sprites(). They are written by the functions here. Read-only.
    uint32_t count;                     ///< How many particles are alive. Set it to 0 to remove them all; don't change it otherwise.
    uint32_t capacity;                  ///< The most particles that can be alive at once. Read-only.
    struct sr_3d_particle_motion_t* motions;    ///< Internal: what sprites doesn't hold of each particle.
    uint32_t births;                    ///< Internal: the fraction of a particle due to be born, in 1/2^24ths.
    uint32_t random;                    ///< Internal: the state of the random numbers.
    uint16_t remainders[3];             ///< Internal: what the last change of velocity rounded off.
    sr_allocator_t allocator;           ///< Internal: the allocator it was created with.
} sr_3d_particles_t;

/**
 *  Creates a particle system, with no particles.
 *  @param emitter      the emitter, which is copied. Its sprite isn't.
 *  @param capacity     the most particles that can be alive at once. Particles that would be born
 *                      beyond it are left out. An emitter needs up to its rate times its longest
 *                      lifetime, rounded up.
 *  @param seed         where the random numbers start, any value. Two systems with the same seed and
 *                      emitter, advanced by the same steps, hold the same particles. Give fires side
 *                      by side different seeds.
 *  @param allocator    the allocator for the system: a single block, about 56 bytes a particle on the
 *                      ESP32. Nothing is allocated later.
 *  @return the particle system, or NULL if capacity is 0 or too large, or if the allocation fails.
 */
sr_3d_particles_t* sr_3d_particles_create(const sr_3d_particles_emitter_t* emitter, uint32_t capacity, uint32_t seed, sr_allocator_t allocator);

/**
 *  Destroys a particle system. Its sprites may have been queued for drawing, as
 *  sr_3d_draw_sprites() copies them.
 *  @param particles    the particle system, or NULL.
 */
void sr_3d_particles_destroy(sr_3d_particles_t* particles);

/**
 *  Moves a particle system on: ages and moves its particles, removes those at the end of their
 *  lives, then adds those born. Births are spread over the step, so that a low frame rate doesn't
 *  group them.
 *
 *  The motion hardly depends on how time is divided into steps. A step longer than the particles'
 *  lives replaces them all.
 *  @param particles    the particle system.
 *  @param seconds      the time since the last call, at least 0.
 */
void sr_3d_particles_advance(sr_3d_particles_t* particles, sr_fixed_t seconds);

/**
 *  Adds particles at once, as for an explosion or a splash. They can be drawn straight away. They
 *  are born as the emitter says, whatever its rate, at its place at the time of the call.
 *  @param particles    the particle system.
 *  @param count        how many particles to add. Those beyond the system's capacity are left out.
 */
void sr_3d_particles_burst(sr_3d_particles_t* particles, uint32_t count);

/** @} */

/**
 *  @defgroup sr_3d_triangle_lists Triangle lists
 *  Preparing meshes and sprites into triangle lists on several threads, then drawing
 *  the lists.
 *  @{
 */

/**
 *  A list of prepared triangles, for splitting sr_3d_draw_mesh() into two stages, like a GPU
 *  pipeline:
 *  - sr_3d_prepare_mesh() transforms, culls and lights a mesh, then sets up its triangles for
 *    drawing (sr_set_up_triangle()). It does not draw pixels, so it can run while the backbuffer
 *    is busy, for example while sr_display_present() is sending it.
 *  - sr_3d_draw_triangle_list() draws the triangles, applying their materials' texturing and
 *    depth tests.
 *
 *  Each mesh prepared gets a segment of the list with memory of its own, so that
 *  sr_3d_prepare_meshes() can prepare several at once. The memory comes from the list's
 *  allocator, grows as needed and is kept from frame to frame: a few tens of KB for a scene of a
 *  few thousand vertices.
 *
 *  The list is drawn in horizontal bands of rows, which can run on several threads at once. Each
 *  band writes only its own rows of the backbuffer and z-buffer, and draws triangles in
 *  preparation order. The pixels are therefore the same for any number of bands or threads.
 *  During preparation, each triangle is filed under the bands it intersects, as a tiling GPU bins
 *  triangles. A band then examines only its own triangles. Using more bands than threads evens
 *  out the workload because rows can take different amounts of time; a triangle crossing bands
 *  has its edges set up in each band.
 *  @code
 *            +----------------+
 *   band 0   |    /\          |   thread 1
 *   band 1   |   /  \    /\   |   thread 2
 *   band 2   |  /____\  /__\  |   thread 1
 *   band 3   |                |   thread 2
 *            +----------------+
 *  @endcode
 *  For a banded display's backbuffer, the list's bands split each display band within the
 *  scissor, so that no list band crosses two.
 */
typedef struct sr_3d_triangle_list_t sr_3d_triangle_list_t;

/**
 *  Creates an empty triangle list.
 *  @param allocator    the allocator for the list and the memory its triangles are kept in.
 *  @param bands        how many bands of rows to draw it in, at least 1: the number of threads,
 *                      or twice it to even out the load. The bands split the scissor's rows when
 *                      the first mesh is prepared, or for a banded display's backbuffer each
 *                      display band's rows within the scissor.
 *  @return the list, or NULL if it could not be allocated.
 */
sr_3d_triangle_list_t* sr_3d_triangle_list_create(sr_allocator_t allocator, uint16_t bands);

/**
 *  Destroys a triangle list.
 *  @param list the list, or NULL.
 */
void sr_3d_triangle_list_destroy(sr_3d_triangle_list_t* list);

/**
 *  Empties a triangle list without drawing it.
 *  @param list the list.
 */
void sr_3d_triangle_list_clear(sr_3d_triangle_list_t* list);

/**
 *  Prepares a mesh as sr_3d_draw_mesh() would, adding its triangles to a list instead of drawing
 *  them. Each submesh uses its own material; sr_3d_mesh_instance_t::material lets
 *  sr_3d_prepare_meshes() override them. This function writes nothing to the backbuffer or
 *  z-buffer. Draw the list into the same backbuffer and scissor with sr_3d_draw_triangle_list().
 *  Until then, keep the z-buffer, materials and textures unchanged. If the list cannot grow,
 *  triangles that do not fit are omitted. After drawing a list to a banded display's backbuffer,
 *  do not prepare more triangles into it until the frame has been presented.
 *  @param list         the list to add to.
 *  @param backbuffer   the target: only its scissor and allocator are used here.
 *                      Or NULL, with a z-buffer, for depth alone: the list is then drawn into
 *                      NULL, and every segment it holds is prepared so.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t) the triangles will be depth tested against,
 *                      or NULL for none.
 *  @param camera       the camera (sr_3d_camera_t), placed in the world by its transform.
 *  @param lighting     the lights (sr_3d_lighting_t), placed in the world by their transforms: or NULL
 *                      into a NULL backbuffer.
 *  @param mesh         the mesh (sr_3d_mesh_t).
 *  @param pose         an animated mesh's pose (sr_3d_pose_t), or NULL for its first frame, as
 *                      sr_3d_draw_mesh() takes it.
 *  @param model        the mesh's model transform, from model space to world space.
 */
void sr_3d_prepare_mesh(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model);

/**
 *  A mesh, the model transform that places it and its pose, for sr_3d_prepare_meshes().
 */
typedef struct
{
    const sr_3d_mesh_t* mesh;           ///< The mesh.
    sr_3d_transform_t model;            ///< Its model transform, from model space to world space.
    sr_3d_pose_t pose;                  ///< An animated mesh's pose: zeroed for its first frame. A mesh that isn't animated ignores it.
    const sr_3d_material_t* material;   ///< The material to draw every submesh with in place of its own, as sr_3d_draw_mesh_args_t::material, or NULL for their own.
    const sr_3d_fog_t* fog;             ///< The fog to draw it in, as sr_3d_draw_mesh_args_t::fog, or NULL for none.
    sr_fixed_t fade;                    ///< How far it is faded out, as sr_3d_draw_mesh_args_t::fade: 0 for not at all.
    uint32_t submeshes;                 ///< Which submeshes to draw, as sr_3d_draw_mesh_args_t::submeshes: 0 for all.
    const sr_3d_lighting_t* lighting;   ///< The lights of this mesh alone, in place of those given for them all, or NULL for those. Only read while the meshes are prepared.
} sr_3d_mesh_instance_t;

/**
 *  sr_3d_prepare_meshes()'s last argument and the optional ones after it, given by name. Those left
 *  out are zero, which means their defaults.
 */
typedef struct
{
    uint32_t count;                 ///< How many instances there are: sr_3d_prepare_meshes()'s last positional argument.
    sr_run_parallel_t run;          ///< The threads to prepare on: 0 for its display's (sr_display_t::run), or sr_run_serial for the calling thread alone.
} sr_3d_prepare_meshes_args_t;

/**
 *  Prepares each mesh as sr_3d_prepare_mesh() would, but in parallel on the display's threads
 *  (sr_display_t::run) or the threads provided. Each mesh gets its own list segment, preserving
 *  the order in which meshes are drawn. A large mesh (see SR_3D_SPLIT_COST) is split into parts
 *  that can be prepared in parallel, so one mesh does not keep a thread busy while the others
 *  wait. Its triangles remain unchanged and in the same order. On threads, instances that draw
 *  different submeshes of one mesh (sr_3d_mesh_instance_t::submeshes), and are otherwise the same,
 *  share the work of transforming its vertices, wherever they are in the order. Profiling builds
 *  prepare on the calling thread.
 *  @param list         the list to add to.
 *  @param backbuffer   the target: only its scissor, allocator and threads are used here.
 *                      Or NULL, with a z-buffer, for depth alone: the list is then drawn into
 *                      NULL, and every segment it holds is prepared so.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t) the triangles will be depth tested against,
 *                      or NULL for none.
 *  @param camera       the camera (sr_3d_camera_t), placed in the world by its transform.
 *  @param lighting     the lights (sr_3d_lighting_t), placed in the world by their transforms: or NULL
 *                      into a NULL backbuffer.
 *  @param instances    the meshes, their model transforms and poses, in the order to draw them.
 *  @param args         how many instances there are and the optional arguments
 *                      (sr_3d_prepare_meshes_args_t).
 */
void sr_3d_prepare_meshes_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, sr_3d_prepare_meshes_args_t args);

/**
 *  Prepares meshes: sr_3d_prepare_meshes_with_args() with the count last, then any optional
 *  arguments by name (sr_3d_prepare_meshes_args_t).
 *  @code
 *  sr_3d_prepare_meshes(list, backbuffer, z_buffer, &camera, &lighting, instances, count);
 *  sr_3d_prepare_meshes(list, backbuffer, z_buffer, &camera, &lighting, instances, count, .run = &sr_run_serial);
 *  @endcode
 */
#define sr_3d_prepare_meshes(list, backbuffer, z_buffer, camera, lighting, instances, ...) \
    sr_3d_prepare_meshes_with_args(list, backbuffer, z_buffer, camera, lighting, instances, SR_ARGS(sr_3d_prepare_meshes_args_t){ .count = __VA_ARGS__ })

/**
 *  sr_3d_prepare_sprites()'s last argument and the optional ones after it, given by name. Those
 *  left out are zero, which means their defaults.
 */
typedef struct
{
    uint32_t count;                 ///< How many sprites there are: sr_3d_prepare_sprites()'s last positional argument.
    const sr_3d_fog_t* fog;         ///< The fog to draw them in, as sr_3d_draw_mesh_args_t::fog, or NULL for none.
} sr_3d_prepare_sprites_args_t;

/**
 *  Prepares sprites as sr_3d_draw_sprites() would, adding each sprite as two triangles that cover
 *  its rectangle. Sprites are added in the given order, after the triangles already in the list.
 *  Keep their sheets, images and the z-buffer unchanged until the list is drawn.
 *  @param list         the list to add to.
 *  @param backbuffer   the target: only its scissor and allocator are used here.
 *                      Or NULL, with a z-buffer, for depth alone: the list is then drawn into
 *                      NULL, and every segment it holds is prepared so.
 *  @param z_buffer     the z-buffer (sr_3d_z_buffer_t) the sprites will be depth tested against,
 *                      or NULL for none.
 *  @param camera       the camera (sr_3d_camera_t), placed in the world by its transform.
 *  @param sprites      the sprites and their positions, in the order to draw them.
 *  @param args         how many sprites there are and the optional arguments
 *                      (sr_3d_prepare_sprites_args_t).
 */
void sr_3d_prepare_sprites_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_prepare_sprites_args_t args);

/**
 *  Prepares sprites: sr_3d_prepare_sprites_with_args() with the count last, then any optional
 *  arguments by name (sr_3d_prepare_sprites_args_t).
 *  @code
 *  sr_3d_prepare_sprites(list, backbuffer, z_buffer, &camera, sprites, count);
 *  @endcode
 */
#define sr_3d_prepare_sprites(list, backbuffer, z_buffer, camera, sprites, ...) \
    sr_3d_prepare_sprites_with_args(list, backbuffer, z_buffer, camera, sprites, SR_ARGS(sr_3d_prepare_sprites_args_t){ .count = __VA_ARGS__ })

/**
 *  sr_3d_draw_triangle_list()'s last argument and the optional ones after it, given by name. Those
 *  left out are zero, which means their defaults.
 */
typedef struct
{
    sr_backbuffer_t* backbuffer;    ///< The target: sr_3d_draw_triangle_list()'s last positional argument.
    sr_run_parallel_t run;          ///< The threads to draw the bands on: 0 for its display's (sr_display_t::run), or sr_run_serial for the calling thread alone.
} sr_3d_draw_triangle_list_args_t;

/**
 *  Draws the list's triangles in preparation order, producing the same pixels as
 *  sr_3d_draw_mesh(), then empties the list. Bands are drawn in parallel on the display's threads
 *  (sr_display_t::run) or the threads provided; otherwise, they are drawn in sequence on the
 *  calling thread. Profiling builds always draw on the calling thread.
 *
 *  On a banded display backbuffer, drawing is recorded and occurs when the frame is presented.
 *  Each display band draws the list bands within it. The list is emptied after its final row is
 *  drawn. Until then, do not prepare into or draw the list again, and keep the z-buffer, materials
 *  and textures unchanged.
 *  @param list         the list.
 *  @param args         the target the list was prepared for, with the same scissor (NULL if
 *                      it was prepared into NULL), and the optional arguments
 *                      (sr_3d_draw_triangle_list_args_t).
 */
void sr_3d_draw_triangle_list_with_args(sr_3d_triangle_list_t* list, sr_3d_draw_triangle_list_args_t args);

/**
 *  Draws a triangle list: sr_3d_draw_triangle_list_with_args() with the backbuffer last, then any
 *  optional arguments by name (sr_3d_draw_triangle_list_args_t).
 *  @code
 *  sr_3d_draw_triangle_list(list, backbuffer);
 *  sr_3d_draw_triangle_list(list, backbuffer, .run = &sr_run_serial);
 *  @endcode
 */
#define sr_3d_draw_triangle_list(list, ...) \
    sr_3d_draw_triangle_list_with_args(list, SR_ARGS(sr_3d_draw_triangle_list_args_t){ .backbuffer = __VA_ARGS__ })

/** @} */

/**
 *  @defgroup sr_3d_picking Picking
 *  Rays through a camera's viewport, and finding the meshes and sprites they hit.
 *  @{
 */

/**
 *  A world-space ray used to pick meshes (sr_3d_pick_mesh()) and sprites (sr_3d_pick_sprite()).
 *  Its points are origin + t * direction, for t >= near. sr_3d_camera_ray() makes a ray through a
 *  viewport point; for that ray, t is the depth from the camera under either projection:
 *  @code
 *   perspective                  orthographic
 *        t = near  t = 2              t = near  t = 2
 *  eye --|---------|----> pixel   ----|---------|----> pixel
 *  @endcode
 *  A custom ray, such as a line of sight, can have any origin and direction.
 */
typedef struct
{
    sr_fixed_t origin[3];       ///< The point where t is 0, in world space: the camera's eye, or the point on its plane for an orthographic projection.
    sr_fixed_t direction[3];    ///< The world-space direction; it must not be all 0. For camera rays, one unit of t is one unit of depth. Custom rays may use any scale.
    sr_fixed_t near;            ///< The smallest t at which a hit can occur: for a camera ray, the near plane's distance.
} sr_3d_ray_t;

/**
 *  Details of a hit found by sr_3d_pick_mesh() or sr_3d_pick_sprite(). The t field is both an
 *  input limit and the distance of the hit: set it to the farthest distance to search (or
 *  SR_FIXED_MAX for no limit). Each nearer hit updates it, so reusing one hit while checking
 *  meshes and sprites in turn leaves the nearest hit in it.
 *
 *  For a mesh hit, vertices and weights identify the values at the hit. Given a value v at each
 *  vertex, such as a texture coordinate or colour, interpolate it as follows:
 *  @code
 *  (v[vertices[0]] * weights[0] + v[vertices[1]] * weights[1] + v[vertices[2]] * weights[2]) >> SR_FIXED_SHIFT
 *  @endcode
 *  sr_3d_hit_texcoords() interpolates the mesh's texture coordinates this way. A sprite has no
 *  submesh, triangle or vertices, so those fields and the weights are 0. Its texel field gives the
 *  frame pixel under the hit.
 */
typedef struct
{
    sr_fixed_t t;           ///< Input: the farthest hit wanted. Output: the hit's distance; for a camera ray, its depth from the camera.
    sr_fixed_t point[3];    ///< Where it hit, in world space.
    sr_fixed_t normal[3];   ///< The unit-length normal of the triangle's front face in world space. On a back-face hit (SR_3D_CULL_FRONT or SR_3D_CULL_NONE), it points away from the ray. A sprite's normal points towards the camera.
    uint16_t submesh;       ///< The submesh hit.
    uint16_t triangle;      ///< The triangle hit, counted within its submesh as in sr_3d_submesh_t::triangle_colors, including degenerate triangles.
    uint16_t vertices[3];   ///< Its vertices, counter-clockwise seen from its front face.
    sr_fixed_t weights[3];  ///< How much of each vertex is at the hit, each from 0 to SR_FIXED_1, summing to SR_FIXED_1.
    uint16_t texel[2];      ///< For a sprite, the column and row of the texel that was hit, counted from the top-left corner of the whole frame. Flips do not change them, because they are positions in the frame as the image stores it. For a mesh, both are 0.
} sr_3d_hit_t;

/**
 *  Makes a ray through a point in the camera's viewport, for picking with sr_3d_pick_mesh() or
 *  sr_3d_pick_sprite(). The ray's t is depth from the camera, so points at the same t on rays
 *  through different viewport positions lie at the same depth. This lets you drag a hit at its
 *  original depth using rays through the pointer's new positions.
 *  @code
 *  sr_3d_ray_t ray;
 *  sr_3d_camera_ray(&ray, &camera, SR_INT32_TO_FIXED(touch->x), SR_INT32_TO_FIXED(touch->y));
 *  for (int32_t i = 0; i < 3; ++i) { grabbed[i] = ray.origin[i] + SR_FIXED_MUL(grab_t, ray.direction[i]); }
 *  @endcode
 *  @param ray      the ray, set.
 *  @param camera   the camera (sr_3d_camera_t), perspective or orthographic.
 *  @param x        the column in the viewport, in pixels, which spans 0 to twice the camera's
 *                  half_width. A whole number is a pixel's centre, where drawing samples it.
 *  @param y        the row in the viewport, in pixels, from 0 at the top to twice half_height.
 */
void sr_3d_camera_ray(sr_3d_ray_t* ray, const sr_3d_camera_t* camera, sr_fixed_t x, sr_fixed_t y);

/**
 *  Finds the nearest drawn triangle of a mesh that the ray meets at t >= ray->near and nearer
 *  than hit->t. If found, it sets hit to that triangle. To find the nearest of several meshes,
 *  check each in turn using the same hit:
 *  @code
 *  sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
 *  int32_t picked = -1;
 *  for (uint32_t i = 0; i < count; ++i)
 *  {
 *      if (sr_3d_pick_mesh(&ray, instances[i].mesh, &instances[i].pose, &instances[i].model, &hit)) { picked = (int32_t)i; }
 *  }
 *  @endcode
 *  - A triangle is hit on the sides allowed by its submesh material's culling, including under a
 *    mirrored model transform. Submeshes without a material and degenerate triangles are skipped.
 *    Animated meshes are tested in their posed state.
 *  - Textures are not read: pixels omitted by a keyed or alpha diffuse map are hit like any
 *    other. To pick through one, get the texel with sr_3d_hit_texcoords(). If it is the key or has
 *    alpha 0, set ray->near just past hit->t, reset hit->t, and pick again.
 *  - A ray that meets a shared triangle edge always hits at least one of the triangles; it cannot
 *    pass between them. Near a shared mesh edge, it may hit a mesh that drawing missed by less
 *    than a pixel.
 *  - If the ray misses the mesh's bounding box (sr_3d_mesh_t::positions_extents), or reaches it
 *    only beyond hit->t, the mesh costs only the bounding-box test. Otherwise, each strip's
 *    vertices are transformed once, as they are for drawing.
 *  - The function allocates nothing and only reads the mesh, so it can run while the mesh is
 *    drawn or on several threads at once. For full precision, keep the mesh, its points and the
 *    ray within about 512 units of the ray's origin. Precision decreases with each doubling of
 *    that distance.
 *  @param ray      the ray (sr_3d_ray_t), in world space.
 *  @param mesh     the mesh (sr_3d_mesh_t).
 *  @param pose     an animated mesh's pose (sr_3d_pose_t), or NULL for its first frame, as
 *                  sr_3d_draw_mesh() takes it.
 *  @param model    the mesh's model transform, from model space to world space.
 *  @param hit      the hit record. Its t is the farthest distance to search; if a nearer triangle
 *                  is found, all fields are set.
 *  @return true if the mesh was hit nearer than the previous hit->t, and hit was updated.
 */
bool sr_3d_pick_mesh(const sr_3d_ray_t* ray, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, sr_3d_hit_t* hit);

/**
 *  Tests whether the ray hits a pixel drawn for the sprite by the camera, at a t from ray->near
 *  to hit->t. If so, it updates hit. A keyed pixel or a clear bit in a bitmap is not drawn, so a
 *  ray through it misses the sprite and may hit an object behind it. Use the same hit record when
 *  checking sprites and meshes in turn; it retains the nearest hit:
 *  @code
 *  sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
 *  int32_t picked_mesh = -1;
 *  int32_t picked_sprite = -1;
 *  for (uint32_t i = 0; i < mesh_count; ++i)
 *  {
 *      if (sr_3d_pick_mesh(&ray, meshes[i].mesh, NULL, &meshes[i].model, &hit)) { picked_mesh = (int32_t)i; }
 *  }
 *  for (uint32_t i = 0; i < sprite_count; ++i)
 *  {
 *      if (sr_3d_pick_sprite(&ray, &camera, &sprites[i], &hit)) { picked_mesh = -1; picked_sprite = (int32_t)i; }
 *  }
 *  @endcode
 *  - The ray meets the sprite in the camera-facing plane at the sprite's depth. A ray from
 *    sr_3d_camera_ray() meets it at that depth from the camera. The hit point is projected into
 *    the viewport; the sprite is hit if drawing it would cover the nearest pixel centre. The
 *    returned texel is the one drawn at that pixel.
 *  - This applies to scaled and unscaled sprites under either projection. An unscaled sprite is
 *    tested at the size the camera draws it, regardless of distance. A custom ray, such as a line
 *    of sight, is tested against the rectangle visible to the camera at the sprite's depth.
 *  - A sprite that drawing would drop is not hit: this includes sprites nearer than the near
 *    plane, too large or small to draw, fully faded (fade 255) or outside the viewport. Alpha
 *    texels with value 0 and keyed pixels are not hit. A ray parallel to the sprite's plane does
 *    not hit it. Compositing is ignored, so a sprite drawn over everything
 *    (SR_3D_DEPTH_TEST_OFF) is still hit at its depth.
 *  - The function allocates nothing and only reads the sprite, its sheet and image, so it can run
 *    while they are drawn or on several threads at once.
 *  @param ray      the ray (sr_3d_ray_t), in world space.
 *  @param camera   the camera (sr_3d_camera_t) the sprite is drawn with, perspective or
 *                  orthographic.
 *  @param sprite   the sprite and its position (sr_3d_sprite_instance_t), as
 *                  sr_3d_draw_sprites() takes them.
 *  @param hit      the hit record. Its t is the farthest distance to search; if the sprite is hit
 *                  nearer, all fields are set.
 *  @return true if the sprite was hit nearer than the previous hit->t, and hit was updated.
 */
bool sr_3d_pick_sprite(const sr_3d_ray_t* ray, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprite, sr_3d_hit_t* hit);

/**
 *  Gives a mesh's texture coordinates where a ray hit it: its vertices' texcoords0 blended by
 *  the hit's weights, scaled by texcoords0_scale, then scaled and offset as the material says
 *  (sr_3d_material_t::texcoord_scale and texcoord_offset). The texel under the hit is at u times
 *  the diffuse map's width and v times its height, from its top left corner; coordinates outside
 *  0 to 1 repeat the map or are clamped to it, as the material's texture_wrap says.
 *  @code
 *  if (sr_3d_pick_mesh(&ray, mesh, NULL, &model, &hit))
 *  {
 *      sr_fixed_t uv[2];
 *      sr_3d_hit_texcoords(mesh, &hit, NULL, uv);
 *  }
 *  @endcode
 *  @param mesh     the mesh (sr_3d_mesh_t) the hit was picked on with sr_3d_pick_mesh().
 *  @param hit      the hit.
 *  @param material the material that the submesh hit was drawn with in place of its own, or NULL
 *                  for its own.
 *  @param uv       u and v, set: 0 to SR_FIXED_1 across the map once, or both 0 for a mesh
 *                  without texture coordinates.
 */
void sr_3d_hit_texcoords(const sr_3d_mesh_t* mesh, const sr_3d_hit_t* hit, const sr_3d_material_t* material, sr_fixed_t* uv);

/** @} */

/**
 *  @defgroup sr_3d_profiling Profiling
 *  What sr_3d_draw_mesh() does, in SR_3D_PROFILE and SR_3D_PROFILE_COUNTERS builds.
 *  @{
 */

// SR_DOCS: backbuffer.dox documents what the switches add, leaving the switches themselves
// undefined so that it documents them too.
#if SR_3D_PROFILE || defined(SR_DOCS)
/**
 *  The stage at which sr_3d_draw_mesh() stops in SR_3D_PROFILE builds. Each stage includes all
 *  earlier stages.
 */
typedef enum
{
    sr_3d_profile_transform = 0,    ///< Transform and project the vertices and turn the normals.
    sr_3d_profile_assemble,         ///< Also cull the triangles and assemble and light their vertices.
    sr_3d_profile_rasterize,        ///< Also rasterize them, with a scanline function that does nothing.
    sr_3d_profile_depth,            ///< Also test and write depth as each material does, without writing pixels.
    sr_3d_profile_full,             ///< Everything, writing the pixels too: the default.
} sr_3d_profile_stage_t;

extern sr_3d_profile_stage_t sr_3d_profile_stage;   ///< The stage sr_3d_draw_mesh() stops after.

/**
 *  In SR_3D_PROFILE builds, counts pixels that pass the depth test, or have no depth test, during
 *  the depth stage. These are the pixels that would be written. Only this stage counts them,
 *  because counting adds work per pixel. The value accumulates; reset it between measurements.
 */
extern uint32_t sr_3d_profile_written;
#endif

/**
 *  Number of scanline-function kinds counted in sr_3d_profile_counters_t::scanline_pixels.
 */
#define SR_3D_SCANLINE_KINDS 8

#if SR_3D_PROFILE_COUNTERS || defined(SR_DOCS)
/**
 *  Work done by sr_3d_draw_mesh() since the counters were last reset, in
 *  SR_3D_PROFILE_COUNTERS builds.
 */
typedef struct
{
    uint32_t meshes;                                    ///< sr_3d_draw_mesh() calls.
    uint32_t meshes_culled;                             ///< Meshes rejected by their bounding box before transforming any positions.
    uint32_t meshes_in_view;                            ///< Meshes not wholly outside the scissor.
    uint32_t triangles;                                 ///< Triangles in the strips of the meshes in view.
    uint32_t facing;                                    ///< Of those, the triangles that face the way their material draws and were drawn.
    uint32_t clipped;                                   ///< Of those, the triangles clipped against the near plane or the guard band.
    uint32_t clipped_by_plane[5];                       ///< Triangles cut or rejected by each plane: guard-band left, top, right and bottom, then near. A triangle can count at multiple planes, so the total can exceed clipped.
    uint32_t small_triangles;                           ///< Clipped triangles drawn whose screen-space bounding box is at most SR_3D_PROFILE_SMALL_TRIANGLE pixels in each dimension.
    uint32_t big_triangles;                             ///< Triangles drawn whose screen-space bounding box is at least SR_3D_PROFILE_BIG_TRIANGLE pixels in each dimension.
    uint32_t vertices;                                  ///< Vertices assembled, once for each strip that uses them.
    uint32_t lit_vertices;                              ///< Assembled vertices lit by smooth materials other than SR_3D_TEXTURE_REPLACE.
    uint32_t specular_vertices;                         ///< Assembled vertices lit with a specular term.
    uint32_t flat_triangles;                            ///< Front-facing triangles lit once each by SR_3D_SHADE_FLAT materials other than SR_3D_TEXTURE_REPLACE.
    uint32_t spans;                                     ///< Spans drawn.
    uint32_t pixels;                                    ///< Pixels drawn before depth testing.
    uint32_t textured;                                  ///< Of those, the pixels of textured materials.
    uint32_t untested;                                  ///< Of those, the pixels of materials with depth testing off.
    uint32_t untouched;                                 ///< Pixels drawn by a depth-testing material where no depth had been written; they pass without reading the z-buffer.
    uint32_t segments_cleared;                          ///< z-buffer segments cleared.
    uint32_t scanline_pixels[SR_3D_SCANLINE_KINDS][4];  ///< Pixels drawn by each scanline function, grouped by function kind and the SR_3D_DEPTH_TEST_OFF and SR_3D_DEPTH_WRITE_OFF flags. Kinds: untextured, SR_3D_TEXTURE_MODULATE, SR_3D_TEXTURE_REPLACE, untextured flat, SR_3D_TEXTURE_MODULATE flat, SR_3D_TEXTURE_MODULATE with specular, SR_3D_TEXTURE_MODULATE flat with specular, and SR_3D_COLOR_WRITE_OFF. Smooth triangles drawn flat count as smooth.
} sr_3d_profile_counters_t;

extern sr_3d_profile_counters_t sr_3d_profile_counters; ///< The counters.

/**
 *  Resets the counters, in SR_3D_PROFILE_COUNTERS builds. Call it at the start of a frame.
 */
void sr_3d_profile_counters_reset(void);
#endif

/** @} */

#ifdef  __cplusplus
}
#endif

#endif // SR_3D_H_

// Compiled once in the file that defines SR_3D_IMPLEMENTATION, however many of its
// includes reach this header.
#if defined(SR_3D_IMPLEMENTATION) && !defined(SR_3D_IMPLEMENTED_)
#define SR_3D_IMPLEMENTED_

// The implementation may come after the including file's own code: its parameters and locals can
// then share names with that file's globals (display, font, camera), which cl warns of (C4459).
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4459)
#endif

#include <string.h>

// The dot product of two fixed-point 3-vectors whose products fit 32 bits, as SR_FIXED_MUL
// would give it but multiplied in 32 bits rather than 64. Lighting's are well inside: a stored
// normal (-128 to 127) with the light or half vector scaled for normals (sr_3d_scale_for_normals,
// at most about 32 times SR_FIXED_1), or a unit normal with a unit vector, under 2^25 each.
static SR_ALWAYS_INLINE sr_fixed_t sr_3d_dot3(const sr_fixed_t* a, const sr_fixed_t* b)
{
    for (int32_t i = 0; i < 3; ++i)
    {
        assert((int64_t)a[i] * b[i] >= INT32_MIN && (int64_t)a[i] * b[i] <= INT32_MAX);
    }
    return ((a[0] * b[0]) >> SR_FIXED_SHIFT) + ((a[1] * b[1]) >> SR_FIXED_SHIFT) + ((a[2] * b[2]) >> SR_FIXED_SHIFT);
}

// 1/z, u/z and v/z are small (1/z <= 1/near, u, v <= 1), so at SR_FIXED_SHIFT precision
// their per-pixel gradients are only tens of units. Each triangle rounds its gradients
// differently, and the error builds up across a span until the two triangles of a quad
// disagree along their shared edge: a visible texture seam on the diagonal. They are
// computed with this many extra bits instead (sr_3d_camera_project_point
// divides at the full precision; it doesn't scale up a rounded 1/z), and interpolated with
// as many more as each triangle has room for (sr_3d_emit_polygon_adding), but for depth's
// 1/z. The scale is removed as they are corrected.
// The error of a vertex falls with the total precision SR_FIXED_SHIFT + shift, so keep
// that at 22 bits whatever SR_FIXED_SHIFT is (8 at 18.14, 10 at 20.12). The scaled values then peak
// at 2^22 / near (~2^23.7 for a 0.3 near plane), about where colour/z already peaks,
// so slivers have the same headroom as before. Must stay below 2^31: F + shift <= ~29.
// Colour/z is already large (0..255) and is not scaled.
#define SR_3D_ONE_OVER_Z_SHIFT (22 - SR_FIXED_SHIFT)

// Projected coordinates are limited to this (2^17 pixels either side of the origin), and
// the scaled 1/z to the same value (reached 1/128 of a unit from the eye plane with 22
// bits of precision), so that the difference of any two, and of the attribute/z values
// made from them, fits in sr_fixed_t. Triangles are clipped against the near plane (at
// least 1/128 of a unit out) and the guard band, so neither limit is reached.
#define SR_3D_PROJECTED_MAX ((int64_t)1 << 29)

// The guard band: triangles are clipped where they project more than this from the
// viewport's origin (2^16 pixels), half the limit, so that a vertex made on its edge,
// rounded, still projects inside the limit.
#define SR_3D_GUARD_BAND ((sr_fixed_t)(SR_3D_PROJECTED_MAX / 2))

// The scaled 1/z of a vertex at z = 1: attributes assembled with it are not divided by z.
#define SR_3D_ONE_OVER_Z_UNIT ((sr_fixed_t)1 << (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT))

// The z-buffer holds the interpolated 1/z (scaled by SR_3D_ONE_OVER_Z_SHIFT) shifted
// down to SR_3D_DEPTH_BITS fraction bits. The interpolation keeps its full precision.
#define SR_3D_DEPTH_SHIFT (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT - SR_3D_DEPTH_BITS)
#if SR_3D_DEPTH_SHIFT < 0
#error "SR_3D_DEPTH_BITS is too large"
#endif
#define SR_3D_DEPTH_MAX 0xffffu

// Fraction bits of an orthographic projection's depth_scale, the change in depth (as the third
// projected value) for each fixed-point unit in from the far plane (sr_3d_orthographic_init):
// as many as make the nearest depth with them SR_3D_DEPTH_MAX << 16, so that a distance in
// (at most the range) times the scale fits a 32-bit multiply. 8 at SR_3D_DEPTH_BITS 14. The
// scale then fits 31 bits down to the shortest range, 1/64, and its rounding down leaves the
// near plane's depth short of the nearest by at most the range (in fixed-point units) / 2^16
// z-buffer steps, with depth still linear.
#define SR_3D_ORTHOGRAPHIC_DEPTH_SHIFT (16 - SR_3D_DEPTH_SHIFT)
#if SR_3D_ORTHOGRAPHIC_DEPTH_SHIFT < 0
#error "SR_3D_DEPTH_BITS is too small"
#endif

// Sizes of the elements of the mesh arrays, in array entries.
#define SR_3D_POSITION_SIZE 3
#define SR_3D_NORMAL_SIZE 3
#define SR_3D_TEXCOORD_SIZE 2
#define SR_3D_COLOR_SIZE 4

// The vertices handed to sr_interpolate_triangle are { x, y, 1/z, r, g, b, u, v }; an
// untextured material stops at b, so u and v are neither set up nor interpolated. With perspective
// correction another 1/z follows them, and then, if the texture has mipmaps, what chooses the
// level (sr_3d_emit_polygon_adding).
#define SR_3D_VERTEX_Z 2
#define SR_3D_VERTEX_COLOR 3
#define SR_3D_VERTEX_TEXCOORD 6
#define SR_3D_VERTEX_SIZE_ZRGB 6
#define SR_3D_VERTEX_SIZE_ZRGBUV 8
// A SR_3D_TEXTURE_REPLACE material's vertex: x, y, 1/z, u, v.
#define SR_3D_VERTEX_TEXCOORD_REPLACE 3
#define SR_3D_VERTEX_SIZE_ZUV 5
// A textured material's with specular: x, y, 1/z, r, g, b, s, u, v, where s is the specular
// term's strength, added after the texel (see shade). s follows b, so that a flat triangle's
// values that are the same at every vertex (r, g, b and s) are together.
#define SR_3D_VERTEX_SPECULAR 6
#define SR_3D_VERTEX_TEXCOORD_SPECULAR 7
#define SR_3D_VERTEX_SIZE_ZRGBSUV 9
// A SR_3D_COLOR_WRITE_OFF material's: x, y, 1/z.
#define SR_3D_VERTEX_SIZE_Z 3
// The largest of them, which the vertices assembled on the stack have room for.
#define SR_3D_VERTEX_SIZE_MAX SR_3D_VERTEX_SIZE_ZRGBSUV

// The specular colour a scanline adds s times (sr_3d_interpolation_context_t::specular) has 8
// fraction bits, so that s times it has as many as a texel times the lit colour.
#if SR_FIXED_SHIFT < 8
#error "sr_3d.h needs SR_FIXED_SHIFT of at least 8"
#endif
#define SR_3D_SPECULAR_SHIFT 8
// Under 4: s (at most 255, with SR_FIXED_SHIFT fraction bits) times it, plus the texel's
// product, stays under 2^31.
#define SR_3D_SPECULAR_MAX ((4 << SR_3D_SPECULAR_SHIFT) - 1)

// How far from 0 a textured material's lit colour is held at the ends of a span
// (sr_3d_held_step) or a perspective run (sr_3d_hold_corrected), about 8 times white, or 4
// with specular, so that every pixel's sum in sr_3d_modulate_channel fits in 32 bits: the
// colour times a texel (at most 256), plus the dither offset (under a step of red or blue) and
// s (at most 255) times the specular colour, with SR_FIXED_SHIFT + 8 fraction bits. A colour
// stepped between them can't go further than its ends, but for rounding, which the margin of 4
// covers many times over. Only lights several times white reach it, and past it only texels
// too dark to saturate the channel come out darker than unheld.
#define SR_3D_ADD_MAX (SR_INT32_TO_FIXED(1 << (8 - sr_pixel_size_r)) * 256)
#define SR_3D_ADD_MAX_SPECULAR (SR_3D_ADD_MAX + SR_FIXED_255 * SR_3D_SPECULAR_MAX)
#define SR_3D_LIT_MAX ((INT32_MAX - SR_3D_ADD_MAX) / 256 - SR_INT32_TO_FIXED(4))
#define SR_3D_LIT_MAX_SPECULAR ((INT32_MAX - SR_3D_ADD_MAX_SPECULAR) / 256 - SR_INT32_TO_FIXED(4))

#if SR_3D_DEBUG_STRIPS || SR_3D_DEBUG_VERTICES || SR_3D_DEBUG_CLIP
#include <stdio.h>
#include <string.h>
#endif

typedef struct
{
    sr_3d_z_buffer_t* z_buffer;
    const sr_3d_material_t* material;
    int32_t specular[3];            // For a textured material with specular: its specular colour times the light's, with SR_3D_SPECULAR_SHIFT fraction bits, at most SR_3D_SPECULAR_MAX.
#if SR_3D_PROFILE_COUNTERS
    uint32_t* scanline_pixels;      // The material's sr_3d_profile_counters_t::scanline_pixels entry.
#endif
} sr_3d_interpolation_context_t;

// What a blended material's scanline functions (sr_3d_interpolate_scanlines_blended) are given:
// its context, then its blend (sr_3d_blend_submesh). Apart, so that the context sr_3d_emit's
// frame holds for every other material doesn't grow (see sr_3d_emit).
typedef struct
{
    sr_3d_interpolation_context_t mesh;
    uint16_t keep;                  // Its colour's and opacity's scale, 0 to 256 for all of them.
    uint8_t depth_mode;             // Its SR_3D_DEPTH_TEST_OFF and SR_3D_DEPTH_WRITE_OFF flags.
    bool add;                       // Whether it adds (SR_3D_BLEND_ADD).
} sr_3d_blend_context_t;

// What a flat untextured triangle drawn from a list with SR_DITHERING gives its scanline
// function: its colour is the same in every span and the dither offset depends only on x and y
// mod 4, so its pixels are packed once for each row mod 4 rather than four for every span. One
// on the drawing thread's stack for each triangle in each band: the batch's context is shared
// by the bands drawn at the same time.
typedef struct
{
    const sr_3d_interpolation_context_t* context;
    const sr_fixed_t* values;       // Its 1/z, r, g and b at its top vertex: r, g and b are every pixel's.
    uint32_t packed;                // Bit y & 3 set: pixels[y & 3] holds row y's pixels.
    sr_pixel_t pixels[4][8];        // By row mod 4, the pixel for each column mod 4, twice over, so that a span from column x takes pixel i from pixels[y & 3] + (x & 3) at [i & 3], as sr_dither_offsets' rows are read.
} sr_3d_flat_triangle_t;

// The z-buffer entry for an interpolated (scaled) 1/z. A negative 1/z (from a vertex
// behind the eye, against the rules) saturates to the nearest depth.
static inline sr_3d_depth_t sr_3d_depth_from_one_over_z(sr_fixed_t one_over_z)
{
    uint32_t depth = (uint32_t)one_over_z >> SR_3D_DEPTH_SHIFT;
    return (sr_3d_depth_t)(depth < SR_3D_DEPTH_MAX ? depth : SR_3D_DEPTH_MAX);
}

// Depth tests and/or writes a pixel: false if it is hidden. A pixel in front of, or level
// with, what the z-buffer holds passes. test and write are constants in each scanline
// function, so a material that turns both off doesn't touch the z-buffer. So is wide: the depth is
// then kept in 32 bits rather than an sr_3d_depth_t, which GCC masks to 16 again at each pixel. The
// pixels are the same.
static SR_ALWAYS_INLINE bool sr_3d_depth_pass(sr_3d_depth_t* z_buffer, sr_fixed_t one_over_z, bool test, bool write, bool wide)
{
    if (!test && !write)
    {
        return true;
    }
    const uint32_t scaled = (uint32_t)one_over_z >> SR_3D_DEPTH_SHIFT;
    const uint32_t depth = scaled < SR_3D_DEPTH_MAX ? scaled : SR_3D_DEPTH_MAX;
    const sr_3d_depth_t narrow = sr_3d_depth_from_one_over_z(one_over_z);
    if (test && (wide ? depth < *z_buffer : narrow < *z_buffer))
    {
        return false;
    }
    if (write)
    {
        *z_buffer = wide ? (sr_3d_depth_t)depth : narrow;
    }
    return true;
}

// The bits of the z-buffer segments that the pixels [x0, x1) of a row are in.
static inline uint32_t sr_3d_z_buffer_segments(const sr_3d_z_buffer_t* z_buffer, int32_t x0, int32_t x1)
{
    const int32_t shift = z_buffer->segment_shift;
    const uint32_t first = (uint32_t)x0 >> shift;
    const uint32_t last = (uint32_t)(x1 - 1) >> shift;
    const uint32_t up_to_last = last >= 31 ? UINT32_MAX : ((uint32_t)2 << last) - 1u;
    return up_to_last & ~(((uint32_t)1 << first) - 1u);
}

// Fills the given segments of a row of a z-buffer width wide, each run of them at once: from the
// same row of another (from) or, from NULL, with the far value.
static void sr_3d_z_buffer_fill_segments(sr_3d_depth_t* row, const sr_3d_depth_t* from, int32_t width, int32_t shift, uint32_t segments)
{
    while (segments != 0)
    {
        const int32_t first = SR_CTZ32(segments);
        const uint32_t rest = segments >> first;
        const int32_t run = ~rest == 0 ? 32 : SR_CTZ32(~rest);
        const int32_t x = (int32_t)first << shift;
        int32_t end = (int32_t)(first + run) << shift;
        if (end > width) { end = width; }
        if (from != NULL) { memcpy(row + x, from + x, sizeof(sr_3d_depth_t) * (size_t)(end - x)); }
        else { memset(row + x, 0, sizeof(sr_3d_depth_t) * (size_t)(end - x)); }
        segments &= ~((run == 32 ? UINT32_MAX : ((uint32_t)1 << run) - 1u) << first);
    }
}

// Clears the given segments of row y, and marks them cleared: to the far value, or those its
// source (sr_3d_z_buffer_t::source) has cleared to the source's depth, unless the row has been
// cleared to far since.
static void sr_3d_z_buffer_clear_segments(sr_3d_z_buffer_t* z_buffer, int32_t y, uint32_t segments)
{
    assert(segments != 0);
    const int32_t shift = z_buffer->segment_shift;
    const size_t offset = (size_t)z_buffer->width * (size_t)y;
    sr_3d_depth_t* row = z_buffer->depth + offset;
    z_buffer->cleared[y] |= segments;
#if SR_3D_PROFILE_COUNTERS
    sr_3d_profile_counters.segments_cleared += (uint32_t)SR_POPCOUNT32(segments);
#endif
    const sr_3d_z_buffer_t* source = z_buffer->source;
    if (source != NULL && z_buffer->far_rows[y] == 0)
    {
        const uint32_t kept = segments & source->cleared[y];
        sr_3d_z_buffer_fill_segments(row, source->depth + offset, z_buffer->width, shift, kept);
        segments &= ~kept;
    }
    sr_3d_z_buffer_fill_segments(row, NULL, z_buffer->width, shift, segments);
}

// Before a span from x0 up to, but not including, x1 of row y that tests depth without writing
// it: cleared to another's depth (sr_3d_z_buffer_t::source), the segments it touches that aren't
// yet cleared aren't far, as the span would take them, so they are cleared here. The test-only
// scanline functions are reached through wrappers (..._restoring) that call this, which leaves
// their loops as they are; the others clear as they write.
static SR_NOINLINE void sr_3d_z_buffer_restore_span(sr_3d_z_buffer_t* z_buffer, int32_t y, int32_t x0, int32_t x1)
{
    if (z_buffer->source == NULL) { return; }
    const uint32_t untouched = sr_3d_z_buffer_segments(z_buffer, x0, x1) & ~z_buffer->cleared[y];
    if (untouched != 0) { sr_3d_z_buffer_clear_segments(z_buffer, y, untouched); }
}

// The bits of an alpha texel (sr_alpha_texel_t) that hold its colour.
#define SR_3D_ALPHA_TEXEL_COLOR (((sr_alpha_texel_t)1 << SR_ALPHA_TEXEL_SHIFT) - 1u)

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
    sr_pixel_t key;                 // The map's key, read only by the keyed scanline functions.
} sr_3d_texture_t;

static SR_ALWAYS_INLINE sr_3d_texture_t sr_3d_texture_of(const sr_3d_material_t* material)
{
    const sr_backbuffer_t* diffuse_map = material->diffuse_map;
    const bool repeat_x = (material->texture_wrap & SR_3D_TEXTURE_REPEAT_U) != 0;
    const bool repeat_y = (material->texture_wrap & SR_3D_TEXTURE_REPEAT_V) != 0;
    assert(!repeat_x || (diffuse_map->width & (diffuse_map->width - 1)) == 0);
    assert(!repeat_y || (diffuse_map->height & (diffuse_map->height - 1)) == 0);
    const sr_3d_texture_t map = {
        .buffer = diffuse_map->buffer,
        .pitch = diffuse_map->pitch,
        .width = diffuse_map->width,
        .height = diffuse_map->height,
        .wrap_x = repeat_x ? ((uint32_t)diffuse_map->width << SR_FIXED_SHIFT) - 1 : 0,
        .wrap_y = repeat_y ? ((uint32_t)diffuse_map->height << SR_FIXED_SHIFT) - 1 : 0,
        .key = diffuse_map->key
    };
    return map;
}

// The address of the texel at x, y, of size bytes: the texture coordinate times the map's width
// and height (texels, with SR_FIXED_SHIFT fraction bits), clamped to the map or repeated. A
// repeated coordinate can have wrapped around 32 bits: the size is a power of two, so the mask
// still gives the right texel.
static SR_ALWAYS_INLINE const uint8_t* sr_3d_texel_address(const sr_3d_texture_t* map, sr_fixed_t x_texels, sr_fixed_t y_texels, size_t size)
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
    return map->buffer + map->pitch * y + size * (size_t)x;
}

// The texel at x, y (see sr_3d_texel_address): an opaque or keyed map's, or an alpha map's
// (sr_backbuffer_type_alpha).
static SR_ALWAYS_INLINE sr_pixel_t sr_3d_sample_texels(const sr_3d_texture_t* map, sr_fixed_t x_texels, sr_fixed_t y_texels)
{
    return *(const sr_pixel_t*)sr_3d_texel_address(map, x_texels, y_texels, sizeof(sr_pixel_t));
}

static SR_ALWAYS_INLINE sr_alpha_texel_t sr_3d_sample_texels_alpha(const sr_3d_texture_t* map, sr_fixed_t x_texels, sr_fixed_t y_texels)
{
    return *(const sr_alpha_texel_t*)sr_3d_texel_address(map, x_texels, y_texels, sizeof(sr_alpha_texel_t));
}

// The texel at x, y in texels, as sr_3d_sample_texels takes them, when they are inside the map;
// and an alpha map's.
static SR_ALWAYS_INLINE sr_pixel_t sr_3d_texel_at(const sr_3d_texture_t* map, uint32_t x_texels, uint32_t y_texels)
{
    return *(const sr_pixel_t*)(map->buffer + map->pitch * (int32_t)(y_texels >> SR_FIXED_SHIFT) + sizeof(sr_pixel_t) * (x_texels >> SR_FIXED_SHIFT));
}

static SR_ALWAYS_INLINE sr_alpha_texel_t sr_3d_texel_at_alpha(const sr_3d_texture_t* map, uint32_t x_texels, uint32_t y_texels)
{
    return *(const sr_alpha_texel_t*)(map->buffer + map->pitch * (int32_t)(y_texels >> SR_FIXED_SHIFT) + sizeof(sr_alpha_texel_t) * (x_texels >> SR_FIXED_SHIFT));
}

// A lit colour channel that starts at start and steps by step over count pixels, held within
// plus or minus lit_max: an end past it is moved to it, and the step made to go between the
// two, rounded towards 0 so that no pixel passes either. Being linear, the channel is within
// at every pixel if it is at both ends. sr_3d_held_start gives the start, sr_3d_held_step the
// step, each from the channel as it was; one within already is given back as it is. Not
// inlined, and given and giving values rather than pointers: they are for lighting several
// times white, and inline, or with the channel's address taken, they slowed the clamped
// pixel loops before them on the ESP32 (8% on a lit textured fill).
static SR_NOINLINE sr_fixed_t sr_3d_held_start(sr_fixed_t start, sr_fixed_t lit_max)
{
    return start > lit_max ? lit_max : start < -lit_max ? -lit_max : start;
}

static SR_NOINLINE uint32_t sr_3d_held_step(sr_fixed_t start, uint32_t step, int32_t count, sr_fixed_t lit_max)
{
    const int64_t first = start;
    const int64_t last = first + (int64_t)(count - 1) * (int32_t)step;
    if ((first >= -lit_max && first <= lit_max && last >= -lit_max && last <= lit_max) || count < 2)
    {
        return step;
    }
    const sr_fixed_t held_first = first > lit_max ? lit_max : first < -lit_max ? -lit_max : (sr_fixed_t)first;
    const sr_fixed_t held_last = last > lit_max ? lit_max : last < -lit_max ? -lit_max : (sr_fixed_t)last;
    return (uint32_t)((held_last - held_first) / (count - 1));
}

// Whether an attribute that starts at start and steps by step stays within 0 to max over
// count pixels. Being linear, it does if it is at both ends, so that the pixels in between
// need no clamping. Spans are short, so this has to be cheap: with a step under 2^20 and
// fewer than 2^11 pixels the end fits in 32 bits (anything else just takes the clamped
// path), and an unsigned compare tests both bounds at once.
static SR_ALWAYS_INLINE bool sr_3d_span_within(sr_fixed_t start, sr_fixed_t step, int32_t count, uint32_t max)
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
static SR_ALWAYS_INLINE bool sr_3d_span_nonnegative(sr_fixed_t start, sr_fixed_t step, int32_t count)
{
    const int64_t end = (int64_t)start + (int64_t)(count - 1) * step;
    return start >= 0 && end >= 0 && end <= INT32_MAX;
}

// The most a lit colour channel can be for its value, dithered, to need no clamping: 256 less
// a step of that channel. Clamping a channel to it loses nothing: from there up, any offset
// takes it to the top value.
#define SR_3D_COLOR_MAX(size) (SR_DITHERING ? SR_INT32_TO_FIXED(256 - (1 << (8 - (size)))) : SR_FIXED_255)
#define SR_3D_COLOR_MAX_R SR_3D_COLOR_MAX(sr_pixel_size_r)
#define SR_3D_COLOR_MAX_G SR_3D_COLOR_MAX(sr_pixel_size_g)
#define SR_3D_COLOR_MAX_B SR_3D_COLOR_MAX(sr_pixel_size_b)

// sr_pack_pixel_fixed, clamping each channel to at most 255 (clamp_high) and at least 0
// (clamp_low) only where asked to: channels known to be within those bounds need no
// clamping. A clamped span takes the upper bound alone where it can (see sr_3d_span_nonnegative):
// with the lower one too, the loop has a register too few for its counter, and GCC no
// longer turns it into a zero-overhead loop.
static SR_ALWAYS_INLINE sr_pixel_t sr_3d_pack_pixel(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b, bool clamp_high, bool clamp_low)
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

// Each channel's lowest bit in a spread colour (SR_COVERAGE_MASK).
#if defined(SR_PIXEL_RGB565_SWAPPED)
#define SR_3D_SPREAD_SHIFT_R 1
#define SR_3D_SPREAD_SHIFT_G 11
#define SR_3D_SPREAD_SHIFT_B 22
#else
#define SR_3D_SPREAD_SHIFT_R sr_pixel_shift_r
#define SR_3D_SPREAD_SHIFT_G (sizeof(sr_pixel_t) == 2 ? sr_pixel_shift_g + 16 : sr_pixel_shift_g)
#define SR_3D_SPREAD_SHIFT_B sr_pixel_shift_b
#endif

// Channels, each within its size in a pixel, packed as a pixel before SR_PIXEL_FIX_BYTE_ORDER, for
// sr_3d_store_pixel. With spread, a constant, they are packed for blending instead, as
// sr_coverage_spread spreads a pixel: 5 instructions less than packing a pixel and spreading it.
static SR_ALWAYS_INLINE uint32_t sr_3d_pack_channels(uint32_t r, uint32_t g, uint32_t b, const bool spread)
{
    // Added rather than ORed: on a swapped pixel red is shifted by 1, which Xtensa does in the
    // add's one instruction. With any two of them ORed, GCC kept more on the stack or joined two of
    // the alpha maps' loops, and some fills with perspective were 1 to 2% slower than spreading a pixel.
    if (spread) { return (r << SR_3D_SPREAD_SHIFT_R) + (g << SR_3D_SPREAD_SHIFT_G) + (b << SR_3D_SPREAD_SHIFT_B); }
    return (r << sr_pixel_shift_r) | (g << sr_pixel_shift_g) | (b << sr_pixel_shift_b);
}

// sr_3d_pack_pixel of r + offset, green + (offset >> SR_DITHER_GREEN_SHIFT) and b + offset,
// packed as sr_3d_pack_channels packs them (spread), from g_scaled, green times
// 1 << SR_DITHER_GREEN_SHIFT: then every channel takes the same offset and the same shift, which
// saves the loops an instruction and a register a pixel. The pixel is the same: the dither
// offsets are multiples of 1 << SR_DITHER_GREEN_SHIFT (offset is 0 without dithering).
static SR_ALWAYS_INLINE uint32_t sr_3d_pack_pixel_scaled(sr_fixed_t r, sr_fixed_t g_scaled, sr_fixed_t b, sr_fixed_t offset, bool clamp_high, bool clamp_low, const bool spread)
{
    const int32_t shift = SR_FIXED_SHIFT + 8 - sr_pixel_size_r;
    int32_t R = (sr_fixed_t)((uint32_t)r + (uint32_t)offset) >> shift;
    int32_t G = (sr_fixed_t)((uint32_t)g_scaled + (uint32_t)offset) >> shift;
    int32_t B = (sr_fixed_t)((uint32_t)b + (uint32_t)offset) >> shift;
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
    return sr_3d_pack_channels((uint32_t)R, (uint32_t)G, (uint32_t)B, spread);
}

// Stores a pixel packed in the format's channel order, before SR_PIXEL_FIX_BYTE_ORDER. A
// swapped pixel goes in as two bytes, high one first: on the ESP32 that is an instruction less
// than swapping them and storing the halfword.
static SR_ALWAYS_INLINE void sr_3d_store_pixel(sr_pixel_t* to, uint32_t color)
{
#if defined(SR_PIXEL_RGB565_SWAPPED)
    ((uint8_t*)to)[0] = (uint8_t)(color >> 8);
    ((uint8_t*)to)[1] = (uint8_t)color;
#else
    *to = (sr_pixel_t)color;
#endif
}

// weight (0 to 256) dithered by dither (red's and blue's, see sr_dither_offsets), to pass to
// sr_spread_scale with an offset of 0: the weight it makes of weight and of dither as
// sr_alpha_dither_offsets scales it, but dither is added before it is shifted down, which saves
// an instruction a pixel.
static SR_ALWAYS_INLINE uint32_t sr_3d_dither_weight(uint32_t weight, sr_fixed_t dither)
{
#if defined(SR_PIXEL_XRGB8888)
    SR_UNUSED(dither);
    return weight;
#else
    const int32_t cut = 8 - SR_COVERAGE_BITS;
    return ((weight << SR_FIXED_SHIFT) + (uint32_t)dither) >> (SR_FIXED_SHIFT + cut) << cut;
#endif
}

// A channel of the lit colour (sr_fixed_t, 0 to 255, more where the lighting saturates, but
// within plus or minus SR_3D_LIT_MAX or SR_3D_LIT_MAX_SPECULAR) times a texel's channel (0 to
// 255), plus add, as a pixel channel of the given size. The texel is taken to 0 to 256 first (d + d / 128, so that 255 is 1 exactly; within half a
// unit of d * 256 / 255 everywhere), so that the product, with SR_FIXED_SHIFT + 8 fraction
// bits, only needs clamping and shifting down: no division by 255. add has as many fraction
// bits: the specular term (added after the texel) and the dither offset. With the lit
// colour within 0 to SR_3D_COLOR_MAX of the channel's size and no specular term the sum
// is within range already, and clamp false leaves the clamping out.
static SR_ALWAYS_INLINE uint32_t sr_3d_modulate_channel(sr_fixed_t lit, uint32_t texel, int32_t add, int32_t size, bool clamp)
{
    const int32_t sum = lit * (int32_t)(texel + (texel >> 7)) + add;
    const int32_t top = (int32_t)255 << (SR_FIXED_SHIFT + 8);
    const int32_t clamped = !clamp ? sum : sum < 0 ? 0 : sum > top ? top : sum;
    return (uint32_t)clamped >> (SR_FIXED_SHIFT + 16 - size);
}

// The modulated pixel, packed as sr_3d_pack_channels packs it (spread).
static SR_ALWAYS_INLINE uint32_t sr_3d_modulate_pixel(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b, sr_pixel_t texel, int32_t add_r, int32_t add_g, int32_t add_b, bool clamp, const bool spread)
{
    uint8_t texel_r;
    uint8_t texel_g;
    uint8_t texel_b;
    sr_unpack_pixel(texel, &texel_r, &texel_g, &texel_b);
    return sr_3d_pack_channels(sr_3d_modulate_channel(r, texel_r, add_r, sr_pixel_size_r, clamp),
        sr_3d_modulate_channel(g, texel_g, add_g, sr_pixel_size_g, clamp),
        sr_3d_modulate_channel(b, texel_b, add_b, sr_pixel_size_b, clamp), spread);
}

// A flat colour (r, g, b in a[1] to a[3]) dithered by the four offsets from dither (red's and
// blue's; see sr_dither_offsets), packed into pixels. Clamped once, to 0 to SR_3D_COLOR_MAX_R,
// _G and _B, so that the four need no clamping.
static SR_ALWAYS_INLINE void sr_3d_pack_flat(sr_pixel_t* pixels, const sr_fixed_t* a, const sr_fixed_t* dither)
{
    const sr_fixed_t r = a[1] < 0 ? 0 : a[1] > SR_3D_COLOR_MAX_R ? SR_3D_COLOR_MAX_R : a[1];
    const sr_fixed_t g = a[2] < 0 ? 0 : a[2] > SR_3D_COLOR_MAX_G ? SR_3D_COLOR_MAX_G : a[2];
    const sr_fixed_t b = a[3] < 0 ? 0 : a[3] > SR_3D_COLOR_MAX_B ? SR_3D_COLOR_MAX_B : a[3];
    for (int32_t i = 0; i < 4; ++i)
    {
        pixels[i] = sr_3d_pack_pixel(r + dither[i], g + (dither[i] >> SR_DITHER_GREEN_SHIFT), b + dither[i], false, false);
    }
}

// Fills count pixels from dst with four that repeat: pixel i takes pixels[i & 3]. 16-bit pixels go
// two to a 32-bit store from the first 4-byte boundary on, as sr_fill_span's do.
static inline void sr_3d_fill_flat(sr_pixel_t* dst, int32_t count, const sr_pixel_t* pixels)
{
    uint32_t first = 0;                 // The pixel of the four that dst takes.
    if (sizeof(sr_pixel_t) == 2 && count >= 8)
    {
        typedef uint32_t SR_MAY_ALIAS sr_pixel_pair_t;
        if (((uintptr_t)dst & 2) != 0)
        {
            *dst++ = pixels[0];
            --count;
            first = 1;
        }
        // Every platform is little-endian: a pair's first pixel is its low half.
        const uint32_t pair0 = (uint32_t)pixels[first] | (uint32_t)pixels[first + 1] << 16;
        const uint32_t pair1 = (uint32_t)pixels[first + 2] | (uint32_t)pixels[(first + 3) & 3] << 16;
        sr_pixel_pair_t* pairs = (sr_pixel_pair_t*)(void*)dst;
        const uint32_t fours = (uint32_t)count >> 2;
        for (uint32_t i = 0; i < fours; ++i, pairs += 2)
        {
            pairs[0] = pair0;
            pairs[1] = pair1;
        }
        dst += fours << 2;
        count &= 3;
    }
    for (int32_t i = 0; i < count; ++i) { dst[i] = pixels[(first + (uint32_t)i) & 3]; }
}

// Whether a pixel takes its dither offset, one of a row's four, or its flat colour's pixel by its address
// (SR_3D_DITHER_COLUMN), or else by its number in the span: by address, a loop needs no count of its
// pixels beside the pointer, which on the ESP32 leaves it a register. It makes perspective runs and
// affine spans that only test or write depth faster, but took 4 to 25% longer in the other affine ones,
// where GCC then lays the loops out worse.
static SR_ALWAYS_INLINE bool sr_3d_dithers_by_address(bool run, bool test, bool write, bool keyed, bool blend)
{
    return run || ((test || write) && !keyed && !blend);
}

#define SR_3D_DITHER_COLUMN(pixel) ((uint32_t)((uintptr_t)(pixel) / sizeof(sr_pixel_t)) & 3u)

// A row of dither offsets moved so that the pixel in column x, at pixel in memory, takes its own at
// [SR_3D_DITHER_COLUMN(pixel)], and so do those after it.
static SR_ALWAYS_INLINE const sr_fixed_t* sr_3d_dither_from(const sr_fixed_t* row, int32_t x, const sr_pixel_t* pixel)
{
    if (!SR_DITHERING) { return NULL; }
    const sr_fixed_t* from = row + (((uint32_t)x - SR_3D_DITHER_COLUMN(pixel)) & 3u);
#if defined(__GNUC__) || defined(__clang__)
    // Hidden from GCC, which otherwise adds the move to each pixel's index: two instructions a pixel
    // on the ESP32.
    __asm__("" : "+r"(from));
#endif
    return from;
}

// How a curved perspective run's u and v step: as a quadratic, whose steps change by as much at each
// pixel (sr_3d_curve_run).
typedef struct sr_3d_curve_t
{
    uint32_t start[2];  // u and v at the first pixel, in texels with SR_FIXED_SHIFT + SR_3D_CURVE_SHIFT fraction bits, on a repeated axis in its first tile;
    int32_t step[2];    // the step to the second pixel;
    int32_t bend[2];    // how much each step differs from the last;
    bool within[2];     // and whether u and v stay inside the map.
} sr_3d_curve_t;

// The fraction bits that a curve has more than an sr_fixed_t: rounded to an sr_fixed_t's, bend, added
// up twice over 64 pixels, put the last half a texel from its place.
#define SR_3D_CURVE_SHIFT 7

// The count pixels of a span from color_buffer, which starts skip pixels before them (the
// attributes in a are the span's start's), with every attribute stepped linearly (affine). A
// pixel loop for each combination of textured, flat, specular (a textured material's, added
// after the texel, specular_color times s), depth test and depth write, all constants where
// it is inlined. A flat triangle's colour is the same at every pixel (its vertices all have
// it, not divided by z, so its gradients are 0): it is read once per span and not stepped.
// With shade false (SR_3D_COLOR_WRITE_OFF, and SR_3D_PROFILE's depth stage) only the depth is
// tested and/or written, and only a[0] is read, or with keyed 1/z, u, v to cut out the key:
// the pixels that pass are counted. With SR_DITHERING, a pixel takes the dither offset
// dither[SR_3D_DITHER_COLUMN(pixel)] (see sr_3d_dither_from); dither is unused without. A dithered
// flat untextured span takes its pixels from flat_pixels in the same way, packed already, unless it
// is NULL (see sr_3d_flat_triangle_t). Unless sr_3d_dithers_by_address, pixel i of the span takes
// [i & 3] of either.
// A textured span's lit colour is held within plus or minus SR_3D_LIT_MAX (_SPECULAR) (see
// SR_3D_HOLD_COLOR) in the loops that clamp it, unless run says the attributes are a
// perspective run's, whose ends are held already (sr_3d_hold_corrected). The texture
// coordinate and its step are in texels (times the map's width and height), an affine
// triangle's from its vertices (sr_3d_uv) and a run's from its correction. With curved, a constant
// too, they are curve's instead (sr_3d_curve_t); without it curve is NULL.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_pixels_affine(sr_pixel_t* color_buffer, sr_3d_depth_t* z_buffer, int32_t count, int32_t skip, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, const sr_fixed_t* dither, const sr_pixel_t* flat_pixels, const sr_3d_material_t* material, const int32_t* specular_color, const sr_3d_curve_t* curve, bool curved, bool textured, bool replace, bool flat, bool specular, bool test, bool write, bool shade, bool run, bool keyed, bool alpha, bool blend, uint32_t blend_keep, uint32_t blend_cover)
{
    assert(count > 0);
    assert(skip >= 0);
    // A loop over the pixels, counted down or up: on the ESP32, GCC makes a zero-overhead loop of most
    // that test the depth only counted down, but of an unlit textured one only counted up.
    const bool by_address = sr_3d_dithers_by_address(run, test, write, keyed, blend);
    const bool down = by_address && test && !replace;
    // On the ESP32 a depth kept in 32 bits (sr_3d_depth_pass) makes these up to 4% faster, and the
    // others, blended or keyed, mostly slower, by up to 7%.
    const bool wide = !blend && (!keyed || (run && shade));
    #define SR_3D_DITHER_INDEX() (by_address ? SR_3D_DITHER_COLUMN(color_buffer) : i & 3u)
    #define SR_3D_EACH_PIXEL() for (uint32_t i = down ? (uint32_t)count : 0u; down ? i != 0 : (int32_t)i < count; i = down ? i - 1u : i + 1u, ++color_buffer, ++z_buffer)
    // Texel coordinate v as the texel functions take it, and the change in a curve's steps.
    #define SR_3D_TEXELS(v) (curved ? (v) >> SR_3D_CURVE_SHIFT : (v))
    #define SR_3D_BEND() if (curved) { x_step += x_bend; y_step += y_bend; }
    // An attribute at the first pixel. skip is a constant 0 except in a split span.
    #define SR_3D_START(i) (sr_fixed_t)((uint32_t)a[i] + (uint32_t)skip * (uint32_t)a_step[i])
    // Whether the texel coordinates x and y, stepping by x_step and y_step, stay inside the
    // map over the span; and the lit colour r, g, b within 0 to SR_3D_COLOR_MAX_R, _G and
    // _B, so that neither it nor its dithered value needs clamping.
    #define SR_3D_TEXELS_WITHIN() \
        (curved ? curve->within[0] && curve->within[1] : \
         sr_3d_span_within((sr_fixed_t)x, (sr_fixed_t)x_step, count, ((uint32_t)map.width << SR_FIXED_SHIFT) - 1) && \
         sr_3d_span_within((sr_fixed_t)y, (sr_fixed_t)y_step, count, ((uint32_t)map.height << SR_FIXED_SHIFT) - 1))
    #define SR_3D_COLOR_WITHIN() \
        (sr_3d_span_within(r, (sr_fixed_t)r_step, count, SR_3D_COLOR_MAX_R) && \
         sr_3d_span_within(g, (sr_fixed_t)g_step, count, SR_3D_COLOR_MAX_G) && \
         sr_3d_span_within(b, (sr_fixed_t)b_step, count, SR_3D_COLOR_MAX_B))
    // Holds the lit colour r, g, b within plus or minus lit_max over the span (see
    // sr_3d_held_step) unless it is held already: tested as within 0 to 2 * lit_max offset by
    // lit_max, which is cheap; anything sr_3d_span_within can't tell that way goes to the
    // exact test in sr_3d_held_step. A flat span's colour isn't stepped, so it is clamped in
    // place: the calls slowed its loops more.
    #define SR_3D_HOLD_COLOR(lit_max) \
        if (flat) \
        { \
            r = r > (lit_max) ? (lit_max) : r < -(lit_max) ? -(lit_max) : r; \
            g = g > (lit_max) ? (lit_max) : g < -(lit_max) ? -(lit_max) : g; \
            b = b > (lit_max) ? (lit_max) : b < -(lit_max) ? -(lit_max) : b; \
        } \
        else if (!run && \
            !(sr_3d_span_within((sr_fixed_t)((uint32_t)r + (uint32_t)(lit_max)), (sr_fixed_t)r_step, count, 2u * (uint32_t)(lit_max)) && \
              sr_3d_span_within((sr_fixed_t)((uint32_t)g + (uint32_t)(lit_max)), (sr_fixed_t)g_step, count, 2u * (uint32_t)(lit_max)) && \
              sr_3d_span_within((sr_fixed_t)((uint32_t)b + (uint32_t)(lit_max)), (sr_fixed_t)b_step, count, 2u * (uint32_t)(lit_max)))) \
        { \
            r_step = sr_3d_held_step(r, r_step, count, lit_max); \
            g_step = sr_3d_held_step(g, g_step, count, lit_max); \
            b_step = sr_3d_held_step(b, b_step, count, lit_max); \
            r = sr_3d_held_start(r, lit_max); \
            g = sr_3d_held_start(g, lit_max); \
            b = sr_3d_held_start(b, lit_max); \
        }
    // A pixel's dither offset for red and blue (0 without dithering), and for green; and the
    // same, with the SR_FIXED_SHIFT + 8 fraction bits of a modulated texel. (Taken from the
    // table: a word of four offsets rotated a byte each pixel needs none, but cost these
    // loops their zero-overhead loops on the ESP32, which made smooth spans slower.)
    #define SR_3D_DITHER_RB() (SR_DITHERING ? dither[SR_3D_DITHER_INDEX()] : 0)
    #define SR_3D_DITHER_G() (SR_3D_DITHER_RB() >> SR_DITHER_GREEN_SHIFT)
    #define SR_3D_DITHER_RB_MODULATED() (SR_3D_DITHER_RB() * 256)
    #define SR_3D_DITHER_G_MODULATED() (SR_3D_DITHER_G() * 256)
    // A textured pixel: its texel sample drawn by draw, a macro of the texel, where it passes
    // the depth test. Keyed (keyed), a texel that is the key leaves the colour and the depth as
    // they were: it is read and tested first, so that the depth test and write stay one, as
    // opaque, and a key is taken as seldom met, which gave the affine loop a zero-overhead loop
    // on the ESP32. The keyed branch is marked never taken so that the opaque one keeps the code
    // it has without it: tested plainly, it moved the opaque functions' loops (see SR_NEVER_TAKEN).
    // Blended (blend), a pixel goes over the one behind it in an arm of its own, before the others
    // and marked never taken, as the keyed one: tested inside the store, even never taken and
    // out of line, it moved the depth modes' loops other than the test and write (see
    // SR_NEVER_TAKEN). A blended pixel is src, a spread colour, plus the pixel behind it times
    // 1 - blend_cover: blend_keep, or 0 if it adds, whose weight of 1 leaves the pixel behind
    // exactly as it is, so that the loops test nothing. The weight is dithered with the colour's
    // offsets (see sr_alpha_dither_offsets).
    #define SR_3D_BLEND_OFFSET() (SR_DITHERING ? (uint32_t)(dither[SR_3D_DITHER_INDEX()] >> (SR_FIXED_SHIFT - 2)) : 0u)
    // A material's opacity is the same over the span, so 1 - blend_cover is worked out before the
    // loop. An alpha texel's isn't, and the pixel less what the texel covers of it takes fewer
    // instructions.
    #define SR_3D_BLEND_OVER(src) \
        do \
        { \
            const uint32_t behind = sr_coverage_spread(*color_buffer); \
            *color_buffer = sr_spread_add((src), sr_spread_scale(behind, sr_3d_dither_weight((1u << 8) - blend_cover, SR_3D_DITHER_RB()), 0)); \
        } while (0)
    #define SR_3D_BLEND_OVER_BY(src, opacity) \
        do \
        { \
            const uint32_t behind = sr_coverage_spread(*color_buffer); \
            *color_buffer = sr_spread_add((src), behind - sr_spread_scale(behind, (opacity), SR_3D_BLEND_OFFSET())); \
        } while (0)
    // A textured pixel: the texel at(&map, ...) drawn by draw, a macro of the texel, where it
    // passes the depth test, or blended by draw##_BLENDED. Keyed (keyed), a texel that is the key
    // leaves the colour and the depth as they were: it is read and tested first, so that the depth
    // test and write stay one, as opaque, and a key is taken as seldom met, which gave the affine
    // loop a zero-overhead loop on the ESP32. The keyed branch is marked never taken so that the
    // opaque one keeps the code it has without it: tested plainly, it moved the opaque functions'
    // loops (see SR_NEVER_TAKEN). An alpha map's (alpha, blended) texel is read by at##_alpha, cut
    // out as a key where its alpha is 0, and otherwise drawn by draw##_ALPHA, given its opacity,
    // 0 to 256.
    #define SR_3D_TEXEL_PIXEL(draw, at, ...) \
        if (SR_NEVER_TAKEN(blend)) \
        { \
            if (alpha) \
            { \
                const sr_alpha_texel_t texel = at##_alpha(&map, __VA_ARGS__); \
                const uint32_t texel_alpha = SR_ALPHA_TEXEL_ALPHA(texel); \
                if (texel_alpha != 0 && sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
                { \
                    draw##_ALPHA(texel, texel_alpha + (texel_alpha >> 7)); \
                } \
            } \
            else \
            { \
                const sr_pixel_t texel = at(&map, __VA_ARGS__); \
                if ((!keyed || texel != map.key) && sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
                { \
                    draw##_BLENDED(texel); \
                } \
            } \
        } \
        else if (SR_NEVER_TAKEN(keyed)) \
        { \
            const sr_pixel_t texel = at(&map, __VA_ARGS__); \
            if (!SR_UNLIKELY(texel == map.key) && sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
            { \
                draw(texel); \
            } \
        } \
        else if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
        { \
            draw(at(&map, __VA_ARGS__)); \
        }
    // An untextured pixel, pixel or the lit r, g and b (see sr_3d_pack_pixel_scaled), where it
    // passes the depth test.
    #define SR_3D_PUT_PIXEL(pixel) \
        if (SR_NEVER_TAKEN(blend)) \
        { \
            if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) { SR_3D_BLEND_OVER(sr_coverage_spread(pixel)); } \
        } \
        else if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
        { \
            *color_buffer = (pixel); \
        }
    #define SR_3D_PUT_COLOR(clamp_high, clamp_low) \
        if (SR_NEVER_TAKEN(blend)) \
        { \
            if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) { SR_3D_BLEND_OVER(sr_3d_pack_pixel_scaled(r, g, b, SR_3D_DITHER_RB(), clamp_high, clamp_low, true)); } \
        } \
        else if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) \
        { \
            sr_3d_store_pixel(color_buffer, sr_3d_pack_pixel_scaled(r, g, b, SR_3D_DITHER_RB(), clamp_high, clamp_low, false)); \
        }
    #define SR_3D_DRAW_TEXEL(texel) *color_buffer = (texel)
    #define SR_3D_DRAW_SPECULAR(texel) sr_3d_store_pixel(color_buffer, sr_3d_modulate_pixel(r, g, b, (texel), s * specular_r + SR_3D_DITHER_RB_MODULATED(), s * specular_g + SR_3D_DITHER_G_MODULATED(), s * specular_b + SR_3D_DITHER_RB_MODULATED(), true, false))
    #define SR_3D_DRAW_MODULATED(texel) sr_3d_store_pixel(color_buffer, sr_3d_modulate_pixel(r, g, b, (texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), false, false))
    #define SR_3D_DRAW_MODULATED_CLAMPED(texel) sr_3d_store_pixel(color_buffer, sr_3d_modulate_pixel(r, g, b, (texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), true, false))
    // A texel as it is (SR_3D_TEXTURE_REPLACE) blended is scaled by blend_keep: unlit, it has no
    // colour to scale it in.
    #define SR_3D_DRAW_TEXEL_BLENDED(texel) SR_3D_BLEND_OVER(sr_spread_scale(sr_coverage_spread(texel), sr_3d_dither_weight(blend_keep, SR_3D_DITHER_RB()), 0))
    #define SR_3D_DRAW_SPECULAR_BLENDED(texel) SR_3D_BLEND_OVER(sr_3d_modulate_pixel(r, g, b, (texel), s * specular_r + SR_3D_DITHER_RB_MODULATED(), s * specular_g + SR_3D_DITHER_G_MODULATED(), s * specular_b + SR_3D_DITHER_RB_MODULATED(), true, true))
    #define SR_3D_DRAW_MODULATED_BLENDED(texel) SR_3D_BLEND_OVER(sr_3d_modulate_pixel(r, g, b, (texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), false, true))
    #define SR_3D_DRAW_MODULATED_CLAMPED_BLENDED(texel) SR_3D_BLEND_OVER(sr_3d_modulate_pixel(r, g, b, (texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), true, true))
    // An alpha texel of the given opacity (0 to 256): its colour is premultiplied already, so it
    // is lit, or as it is scaled by blend_keep, as an opaque texel blended is; the pixel behind
    // keeps 1 - opacity * blend_cover. The specular highlight is weighed by the opacity, so that a
    // see-through texel doesn't shine. The highlight's pixels test whether they add, which changes
    // no pixel: their loops have the most to keep in registers, and without the branch GCC kept
    // up to 8 more values on the stack, 2.3% slower on the ESP32.
    #define SR_3D_ALPHA_COLOR(texel) ((sr_pixel_t)((texel) & SR_3D_ALPHA_TEXEL_COLOR))
    #define SR_3D_ALPHA_OVER(src, opacity) SR_3D_BLEND_OVER_BY(src, ((opacity) * blend_cover) >> 8)
    #define SR_3D_DRAW_TEXEL_ALPHA(texel, opacity) SR_3D_ALPHA_OVER(sr_spread_scale(sr_coverage_spread(texel), blend_keep, SR_3D_BLEND_OFFSET()), opacity)
    #define SR_3D_ALPHA_OVER_TESTED(src, opacity) \
        do \
        { \
            const uint32_t behind = sr_coverage_spread(*color_buffer); \
            *color_buffer = sr_spread_add((src), blend_cover == 0 ? behind : behind - sr_spread_scale(behind, ((opacity) * blend_cover) >> 8, SR_3D_BLEND_OFFSET())); \
        } while (0)
    #define SR_3D_DRAW_SPECULAR_ALPHA(texel, opacity) \
        do \
        { \
            const sr_fixed_t shine = (s * (int32_t)(opacity)) >> 8; \
            SR_3D_ALPHA_OVER_TESTED(sr_3d_modulate_pixel(r, g, b, SR_3D_ALPHA_COLOR(texel), shine * specular_r + SR_3D_DITHER_RB_MODULATED(), shine * specular_g + SR_3D_DITHER_G_MODULATED(), shine * specular_b + SR_3D_DITHER_RB_MODULATED(), true, true), opacity); \
        } while (0)
    #define SR_3D_DRAW_MODULATED_ALPHA(texel, opacity) SR_3D_ALPHA_OVER(sr_3d_modulate_pixel(r, g, b, SR_3D_ALPHA_COLOR(texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), false, true), opacity)
    #define SR_3D_DRAW_MODULATED_CLAMPED_ALPHA(texel, opacity) SR_3D_ALPHA_OVER(sr_3d_modulate_pixel(r, g, b, SR_3D_ALPHA_COLOR(texel), SR_3D_DITHER_RB_MODULATED(), SR_3D_DITHER_G_MODULATED(), SR_3D_DITHER_RB_MODULATED(), true, true), opacity)

    // A plain counted loop rather than an unrolled one: the Xtensa runs it with no loop
    // overhead, and with one copy of the pixel code the compiler still inlines the
    // per-pixel helpers (sampling, packing) into it.
    if (!shade)
    {
        sr_fixed_t one_over_z = SR_3D_START(0);
        uint32_t passed = 0;
        if (SR_NEVER_TAKEN(keyed))
        {
            // 1/z, u, v, as SR_3D_TEXTURE_REPLACE's: a texel that is the key, or an alpha map's
            // (alpha) of alpha 0, leaves the depth as it was, as it does drawing colour.
            assert(textured && replace && n >= 3);
            assert(material->diffuse_map != NULL);
            const sr_3d_texture_t map = sr_3d_texture_of(material);
            SR_UNUSED(n);
            uint32_t x = curved ? curve->start[0] : (uint32_t)SR_3D_START(1);
            uint32_t y = curved ? curve->start[1] : (uint32_t)SR_3D_START(2);
            const uint32_t one_over_z_step = (uint32_t)a_step[0];
            uint32_t x_step = curved ? (uint32_t)curve->step[0] : (uint32_t)a_step[1];
            uint32_t y_step = curved ? (uint32_t)curve->step[1] : (uint32_t)a_step[2];
            const uint32_t x_bend = curved ? (uint32_t)curve->bend[0] : 0u;
            const uint32_t y_bend = curved ? (uint32_t)curve->bend[1] : 0u;
            if (!curved && map.wrap_x != 0) { x &= map.wrap_x; }
            if (!curved && map.wrap_y != 0) { y &= map.wrap_y; }
            #define SR_3D_DEPTH_TEXEL(at, ...) \
                if (!SR_UNLIKELY(alpha ? SR_ALPHA_TEXEL_ALPHA(at##_alpha(&map, __VA_ARGS__)) == 0 : at(&map, __VA_ARGS__) == map.key) && sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) { ++passed; } \
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
                x += x_step; \
                y += y_step; \
                SR_3D_BEND()
            if (SR_3D_TEXELS_WITHIN())
            {
                // The same loop counted two ways: GCC makes a zero-overhead loop of a perspective
                // run's with an alpha map only counted down, and of some of the others only counted up.
                if (alpha && run)
                {
                    for (uint32_t i = (uint32_t)count; i != 0; --i, ++z_buffer) { SR_3D_DEPTH_TEXEL(sr_3d_texel_at, SR_3D_TEXELS(x), SR_3D_TEXELS(y)); }
                }
                else
                {
                    for (int32_t i = 0; i < count; ++i, ++z_buffer) { SR_3D_DEPTH_TEXEL(sr_3d_texel_at, SR_3D_TEXELS(x), SR_3D_TEXELS(y)); }
                }
            }
            else
            {
                for (int32_t i = 0; i < count; ++i, ++z_buffer) { SR_3D_DEPTH_TEXEL(sr_3d_sample_texels, SR_3D_TEXELS((sr_fixed_t)x), SR_3D_TEXELS((sr_fixed_t)y)); }
            }
            #undef SR_3D_DEPTH_TEXEL
        }
        else
        {
            for (int32_t i = 0; i < count; ++i, ++z_buffer, one_over_z = (sr_fixed_t)((uint32_t)one_over_z + (uint32_t)a_step[0]))
            {
                if (sr_3d_depth_pass(z_buffer, one_over_z, test, write, wide)) { ++passed; }
            }
        }
#if SR_3D_PROFILE
        sr_3d_profile_written += passed;
#else
        SR_UNUSED(passed);
#endif
    }
    else if (textured && replace)
    {
        // 1/z, u, v
        assert(n >= 3);
        assert(material->diffuse_map != NULL);
        const sr_3d_texture_t map = sr_3d_texture_of(material);

        // The cheapest pixels: u and v, in texels, step linearly in locals. 1/z is stepped
        // only for the depth test or write; with neither, the compiler drops it.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = SR_3D_START(0);
        uint32_t x = curved ? curve->start[0] : (uint32_t)SR_3D_START(1);
        uint32_t y = curved ? curve->start[1] : (uint32_t)SR_3D_START(2);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        uint32_t x_step = curved ? (uint32_t)curve->step[0] : (uint32_t)a_step[1];
        uint32_t y_step = curved ? (uint32_t)curve->step[1] : (uint32_t)a_step[2];
        const uint32_t x_bend = curved ? (uint32_t)curve->bend[0] : 0u;
        const uint32_t y_bend = curved ? (uint32_t)curve->bend[1] : 0u;
        // A repeated axis starts in its first tile (the same texels, its size being a power
        // of two), so that a span inside one tile needs no wrapping either.
        if (!curved && map.wrap_x != 0) { x &= map.wrap_x; }
        if (!curved && map.wrap_y != 0) { y &= map.wrap_y; }

        // When x and y are inside the map at both ends of the span, no pixel needs clamping or
        // wrapping.
        if (SR_3D_TEXELS_WITHIN())
        {
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_TEXEL, sr_3d_texel_at, SR_3D_TEXELS(x), SR_3D_TEXELS(y))
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
                SR_3D_BEND()
            }
        }
        else if (map.wrap_x != 0 && (curved ? curve->within[1] : sr_3d_span_within((sr_fixed_t)y, (sr_fixed_t)y_step, count, ((uint32_t)map.height << SR_FIXED_SHIFT) - 1)))
        {
            // Only u leaves the tile it starts in (as along a run of repeated tiles), and it
            // repeats: a mask instead of clamping.
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_TEXEL, sr_3d_texel_at, SR_3D_TEXELS(x) & map.wrap_x, SR_3D_TEXELS(y))
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
                SR_3D_BEND()
            }
        }
        else
        {
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_TEXEL, sr_3d_sample_texels, SR_3D_TEXELS((sr_fixed_t)x), SR_3D_TEXELS((sr_fixed_t)y))
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
                x += x_step;
                y += y_step;
                SR_3D_BEND()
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
        const sr_3d_texture_t map = sr_3d_texture_of(material);
        const int32_t specular_r = specular_color[0];
        const int32_t specular_g = specular_color[1];
        const int32_t specular_b = specular_color[2];
        // As the textured spans below, with s stepped too.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = SR_3D_START(0);
        sr_fixed_t r = flat ? a[1] : SR_3D_START(1);
        sr_fixed_t g = flat ? a[2] : SR_3D_START(2);
        sr_fixed_t b = flat ? a[3] : SR_3D_START(3);
        sr_fixed_t s = flat ? a[4] : SR_3D_START(4);
        uint32_t x = curved ? curve->start[0] : (uint32_t)SR_3D_START(5);
        uint32_t y = curved ? curve->start[1] : (uint32_t)SR_3D_START(6);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        uint32_t r_step = flat ? 0 : (uint32_t)a_step[1];
        uint32_t g_step = flat ? 0 : (uint32_t)a_step[2];
        uint32_t b_step = flat ? 0 : (uint32_t)a_step[3];
        const uint32_t s_step = flat ? 0 : (uint32_t)a_step[4];
        uint32_t x_step = curved ? (uint32_t)curve->step[0] : (uint32_t)a_step[5];
        uint32_t y_step = curved ? (uint32_t)curve->step[1] : (uint32_t)a_step[6];
        const uint32_t x_bend = curved ? (uint32_t)curve->bend[0] : 0u;
        const uint32_t y_bend = curved ? (uint32_t)curve->bend[1] : 0u;
        if (!curved && map.wrap_x != 0) { x &= map.wrap_x; }
        if (!curved && map.wrap_y != 0) { y &= map.wrap_y; }
        SR_3D_HOLD_COLOR(SR_3D_LIT_MAX_SPECULAR)
        #define SR_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step); \
            s = (sr_fixed_t)((uint32_t)s + s_step); \
            x += x_step; \
            y += y_step; \
            SR_3D_BEND()
        if (SR_3D_TEXELS_WITHIN())
        {
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_SPECULAR, sr_3d_texel_at, SR_3D_TEXELS(x), SR_3D_TEXELS(y))
                SR_3D_STEP();
            }
        }
        else
        {
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_SPECULAR, sr_3d_sample_texels, SR_3D_TEXELS((sr_fixed_t)x), SR_3D_TEXELS((sr_fixed_t)y))
                SR_3D_STEP();
            }
        }
        #undef SR_3D_STEP
    }
    else if (textured)
    {
        // 1/z, r, g, b, u, v
        assert(n >= 6);
        assert(material->diffuse_map != NULL);
        const sr_3d_texture_t map = sr_3d_texture_of(material);

        // As for the unlit spans, with the colour stepped in locals too. The colour is linear
        // along the span as well, so when it is within 0 to 255 at both ends it is at every
        // pixel, and modulating needs no clamping either. A flat triangle's colour isn't
        // stepped at all.
        SR_UNUSED(n);
        sr_fixed_t one_over_z = SR_3D_START(0);
        sr_fixed_t r = flat ? a[1] : SR_3D_START(1);
        sr_fixed_t g = flat ? a[2] : SR_3D_START(2);
        sr_fixed_t b = flat ? a[3] : SR_3D_START(3);
        uint32_t x = curved ? curve->start[0] : (uint32_t)SR_3D_START(4);
        uint32_t y = curved ? curve->start[1] : (uint32_t)SR_3D_START(5);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        uint32_t r_step = flat ? 0 : (uint32_t)a_step[1];
        uint32_t g_step = flat ? 0 : (uint32_t)a_step[2];
        uint32_t b_step = flat ? 0 : (uint32_t)a_step[3];
        uint32_t x_step = curved ? (uint32_t)curve->step[0] : (uint32_t)a_step[4];
        uint32_t y_step = curved ? (uint32_t)curve->step[1] : (uint32_t)a_step[5];
        const uint32_t x_bend = curved ? (uint32_t)curve->bend[0] : 0u;
        const uint32_t y_bend = curved ? (uint32_t)curve->bend[1] : 0u;
        // As for the unlit spans.
        if (!curved && map.wrap_x != 0) { x &= map.wrap_x; }
        if (!curved && map.wrap_y != 0) { y &= map.wrap_y; }
        #define SR_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step); \
            x += x_step; \
            y += y_step; \
            SR_3D_BEND()
        if (SR_3D_COLOR_WITHIN() && SR_3D_TEXELS_WITHIN())
        {
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_MODULATED, sr_3d_texel_at, SR_3D_TEXELS(x), SR_3D_TEXELS(y))
                SR_3D_STEP();
            }
        }
        else
        {
            SR_3D_HOLD_COLOR(SR_3D_LIT_MAX)
            SR_3D_EACH_PIXEL()
            {
                SR_3D_TEXEL_PIXEL(SR_3D_DRAW_MODULATED_CLAMPED, sr_3d_sample_texels, SR_3D_TEXELS((sr_fixed_t)x), SR_3D_TEXELS((sr_fixed_t)y))
                SR_3D_STEP();
            }
        }
        #undef SR_3D_STEP
    }
    else if (flat)
    {
        // 1/z, r, g, b: one colour, packed once; dithered, four, one for each offset, unless
        // flat_pixels has them. With them, a has 1/z alone, or without depth nothing
        // (sr_3d_triangle_list_draw_flat).
        assert(flat_pixels != NULL || n >= 4);
        SR_UNUSED(n);
        if (SR_DITHERING && flat_pixels != NULL && !test && !write && !blend)
        {
            sr_3d_fill_flat(color_buffer, count, flat_pixels);
            return;
        }
        sr_fixed_t one_over_z = SR_3D_START(0);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        if (SR_DITHERING)
        {
            sr_pixel_t packed[4];
            const sr_pixel_t* pixels = flat_pixels;
            if (pixels == NULL)
            {
                sr_3d_pack_flat(packed, a, dither);
                pixels = packed;
            }
            else
            {
#if defined(__GNUC__) || defined(__clang__)
                // Hidden from GCC, which otherwise adds the span's first column (in
                // flat_pixels' offset into its row) to each pixel's index: an instruction a
                // pixel on the ESP32.
                __asm__("" : "+r"(pixels));
#endif
            }
            SR_3D_EACH_PIXEL()
            {
                SR_3D_PUT_PIXEL(pixels[SR_3D_DITHER_INDEX()])
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
            }
        }
        else
        {
            const sr_pixel_t pixel = sr_3d_pack_pixel(a[1], a[2], a[3], true, true);
            SR_3D_EACH_PIXEL()
            {
                SR_3D_PUT_PIXEL(pixel)
                one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step);
            }
        }
    }
    else
    {
        // 1/z, r, g, b
        assert(n >= 4);
        // The colour stepped in locals, and packed with no clamping when it is within 0 to
        // 255 at both ends of the span. Green is stepped scaled up by SR_DITHER_GREEN_SHIFT,
        // so that it takes red's and blue's dither offset as it is (see sr_3d_pack_pixel_scaled).
        SR_UNUSED(n);
        sr_fixed_t one_over_z = SR_3D_START(0);
        sr_fixed_t r = SR_3D_START(1);
        sr_fixed_t g = SR_3D_START(2);
        sr_fixed_t b = SR_3D_START(3);
        const uint32_t one_over_z_step = (uint32_t)a_step[0];
        const uint32_t r_step = (uint32_t)a_step[1];
        const uint32_t g_step = (uint32_t)a_step[2];
        const uint32_t b_step = (uint32_t)a_step[3];
        const uint32_t g_scaled_step = g_step * (1u << SR_DITHER_GREEN_SHIFT);
        #define SR_3D_SCALE_GREEN() g = (sr_fixed_t)((uint32_t)g * (1u << SR_DITHER_GREEN_SHIFT))
        #define SR_3D_STEP() \
            one_over_z = (sr_fixed_t)((uint32_t)one_over_z + one_over_z_step); \
            r = (sr_fixed_t)((uint32_t)r + r_step); \
            g = (sr_fixed_t)((uint32_t)g + g_scaled_step); \
            b = (sr_fixed_t)((uint32_t)b + b_step)
        if (SR_3D_COLOR_WITHIN())
        {
            SR_3D_SCALE_GREEN();
            SR_3D_EACH_PIXEL()
            {
                SR_3D_PUT_COLOR(false, false)
                SR_3D_STEP();
            }
        }
        else if (sr_3d_span_nonnegative(r, (sr_fixed_t)r_step, count) && sr_3d_span_nonnegative(g, (sr_fixed_t)g_step, count) && sr_3d_span_nonnegative(b, (sr_fixed_t)b_step, count))
        {
            // Over 255 somewhere (where the lighting saturates), but never below 0.
            SR_3D_SCALE_GREEN();
            SR_3D_EACH_PIXEL()
            {
                SR_3D_PUT_COLOR(true, false)
                SR_3D_STEP();
            }
        }
        else
        {
            SR_3D_SCALE_GREEN();
            SR_3D_EACH_PIXEL()
            {
                SR_3D_PUT_COLOR(true, true)
                SR_3D_STEP();
            }
        }
        #undef SR_3D_SCALE_GREEN
        #undef SR_3D_STEP
    }
    #undef SR_3D_EACH_PIXEL
    #undef SR_3D_DITHER_INDEX
    #undef SR_3D_TEXELS
    #undef SR_3D_BEND
    #undef SR_3D_START
    #undef SR_3D_TEXELS_WITHIN
    #undef SR_3D_COLOR_WITHIN
    #undef SR_3D_HOLD_COLOR
    #undef SR_3D_DITHER_RB
    #undef SR_3D_DITHER_G
    #undef SR_3D_DITHER_RB_MODULATED
    #undef SR_3D_DITHER_G_MODULATED
    #undef SR_3D_TEXEL_PIXEL
    #undef SR_3D_DRAW_TEXEL
    #undef SR_3D_DRAW_SPECULAR
    #undef SR_3D_DRAW_MODULATED
    #undef SR_3D_DRAW_MODULATED_CLAMPED
    #undef SR_3D_BLEND_OFFSET
    #undef SR_3D_BLEND_OVER
    #undef SR_3D_PUT_PIXEL
    #undef SR_3D_PUT_COLOR
    #undef SR_3D_DRAW_TEXEL_BLENDED
    #undef SR_3D_DRAW_SPECULAR_BLENDED
    #undef SR_3D_DRAW_MODULATED_BLENDED
    #undef SR_3D_DRAW_MODULATED_CLAMPED_BLENDED
    #undef SR_3D_BLEND_OVER_BY
    #undef SR_3D_ALPHA_COLOR
    #undef SR_3D_ALPHA_OVER
    #undef SR_3D_ALPHA_OVER_TESTED
    #undef SR_3D_DRAW_TEXEL_ALPHA
    #undef SR_3D_DRAW_SPECULAR_ALPHA
    #undef SR_3D_DRAW_MODULATED_ALPHA
    #undef SR_3D_DRAW_MODULATED_CLAMPED_ALPHA
}

#if (SR_3D_PERSPECTIVE_STEP & (SR_3D_PERSPECTIVE_STEP - 1)) != 0 || SR_3D_PERSPECTIVE_STEP < 1
#error "SR_3D_PERSPECTIVE_STEP must be a power of two"
#endif

// The low bits that sr_3d_correct_perspective drops of its reciprocal.
#define SR_3D_RECIPROCAL_SHIFT (61 - (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT) - 32)

// The perspective-correct values at a pixel of a span, at pixels from its start: corrected takes them
// from first up to count, from a, which are divided by z, and its 0 takes the 1/z that depth is made
// from. a[count] is the 1/z that they were scaled with (sr_3d_emit_polygon_adding): the ratio of the
// two, in which the triangle's scale cancels out. Returns it at the pixel, at least 1. From
// first_texcoord, u and v come out in texels, times map's width and height. They are multiplied
// before the scale is removed, which keeps a texel coordinate to 1/4096 of a texel rather than of the
// map: stepped between corrections, a step rounded to 1/4096 of the map put a run's end up to half
// the run's length of those from where it belongs, a quarter of a texel at 32 on a map 64 wide, and on
// a near surface whose texels are tens of pixels wide, edges bent by up to 14 pixels.
static SR_ALWAYS_INLINE uint32_t sr_3d_correct_perspective(sr_fixed_t* corrected, const sr_fixed_t* a, const sr_fixed_t* a_step, int32_t at, uint32_t first, uint32_t first_texcoord, uint32_t count, const sr_backbuffer_t* map)
{
    #define SR_3D_VALUE_AT(i) ((sr_fixed_t)((uint32_t)a[i] + (uint32_t)at * (uint32_t)a_step[i]))
    // The reciprocal of 1/z with 32-bit divisions (the ESP32's is an instruction; a 64-bit one is
    // a library call several times as long): of its top 16 bits, to about 1 part in 2^15, then a
    // Newton-Raphson step, r * (2 - d * r), which doubles that. Without the step a coordinate
    // tens of tiles from 0 jumped by a texel or more from one correction to the next. 1/z is
    // positive for anything in front of the eye; keep a stray 0 from dividing.
    const sr_fixed_t scaled_with = SR_3D_VALUE_AT(count);
    const uint32_t one_over_z = scaled_with < 1 ? 1u : (uint32_t)scaled_with;
    const int32_t zeros = (int32_t)SR_CLZ32(one_over_z);
    const uint32_t d = one_over_z << zeros;                                 // 2^31 to 2^32.
    const uint32_t estimate = (((uint32_t)1 << 31) / (d >> 16)) << 15;      // About 2^62 / d.
    const uint32_t product = (uint32_t)(((uint64_t)d * estimate) >> 32);    // About 2^30.
    // 2^61 / d, at most 2^30 for a power of two, then 24 bits of it.
    const uint32_t refined = (uint32_t)(((uint64_t)estimate * (((uint32_t)1 << 31) - product)) >> 31);
    const int32_t reciprocal = (int32_t)(refined >> SR_3D_RECIPROCAL_SHIFT);
    // A value divided by 1/z is the value times the reciprocal, over
    // 2^(61 - SR_3D_RECIPROCAL_SHIFT - zeros). It was multiplied by a 1/z in which
    // 2^(SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT) stands for 1, so it takes that many bits back: a
    // colour comes out as an sr_fixed_t, and u and v with SR_3D_ONE_OVER_Z_SHIFT more fraction bits
    // than one. SR_3D_RECIPROCAL_SHIFT makes what is left 32 - zeros, a shift of the product's two
    // halves that the ESP32 has an instruction for.
    corrected[0] = SR_3D_VALUE_AT(0);
    SR_UNROLL
    for (uint32_t i = first; i < count; ++i)
    {
        const int64_t scaled = (int64_t)SR_3D_VALUE_AT(i) * reciprocal;
        const sr_fixed_t value = (sr_fixed_t)(((uint32_t)(scaled >> 32) << zeros) | ((uint32_t)scaled >> (32 - zeros)));
        if (i < first_texcoord)
        {
            corrected[i] = value;
        }
        else
        {
            const int32_t size = i == first_texcoord ? map->width : map->height;
            corrected[i] = (sr_fixed_t)(((int64_t)value * size) >> SR_3D_ONE_OVER_Z_SHIFT);
        }
    }
    return one_over_z;
    #undef SR_3D_VALUE_AT
}

// Holds the corrected colour at a perspective run's end (r, g, b in corrected[1] to [3], and s
// in [4] with specular) within plus or minus SR_3D_LIT_MAX (_SPECULAR), and s within 0 to 255
// (as a vertex's is), so that modulating a texel by it fits in 32 bits. The run steps between
// its ends. Correction, a division by 1/z, can take them hundreds of times past a vertex's
// values near a clipped edge.
// lit is whether the colour is divided by z and modulated: textured, neither replace nor flat.
static SR_ALWAYS_INLINE void sr_3d_hold_corrected(sr_fixed_t* corrected, bool lit, bool specular)
{
    if (!lit)
    {
        return;
    }
    const sr_fixed_t lit_max = specular ? SR_3D_LIT_MAX_SPECULAR : SR_3D_LIT_MAX;
    for (uint32_t i = 1; i < 4; ++i)
    {
        corrected[i] = corrected[i] > lit_max ? lit_max : corrected[i] < -lit_max ? -lit_max : corrected[i];
    }
    if (specular)
    {
        corrected[4] = corrected[4] > SR_FIXED_255 ? SR_FIXED_255 : corrected[4] < 0 ? 0 : corrected[4];
    }
}

// The attributes that a perspective run's pixels are drawn from, 1/z first.
#define SR_3D_RUN_VALUES (SR_3D_VERTEX_SIZE_MAX - 2)

// The steps of a perspective run's values, from first up to count, from the corrected ones at its
// first pixel to those reach pixels on: rounded to nearest, as rounded towards 0 a run's end fell short
// by up to a step, which moves a texel edge a pixel where texels are wide. reciprocal is
// sr_3d_run_reciprocal's.
static SR_ALWAYS_INLINE void sr_3d_step_run(sr_fixed_t* step, const sr_fixed_t* from, const sr_fixed_t* to, int32_t reach, int32_t reciprocal, uint32_t first, uint32_t count)
{
    const uint32_t half = (uint32_t)reach >> 1;
    SR_UNROLL
    for (uint32_t i = first; i < count; ++i)
    {
        const uint32_t difference = (uint32_t)to[i] - (uint32_t)from[i];
        step[i] = reach > 1 ? (sr_fixed_t)(((int64_t)(sr_fixed_t)(difference + half) * reciprocal) >> 32) : (sr_fixed_t)difference;
    }
}

// 2^32 / reach, rounded up, so that a power of two divides exactly: the one division for all of a run's
// steps. Up to 2 it doesn't fit: 2 has just under a half, and 1 and 0 don't use it.
static SR_ALWAYS_INLINE int32_t sr_3d_run_reciprocal(int32_t reach)
{
    return (int32_t)(reach > 2 ? 0xFFFFFFFFu / (uint32_t)reach + 1u : 0x7FFFFFFFu);
}

// The shortest and the longest curved run.
#define SR_3D_CURVE_MIN 8
#define SR_3D_CURVE_MAX 64

// How many of the reach pixels from where 1/z is one_over_z, changing by step a pixel, a curved run
// can take, or 0 if a straight one can take them all: neither may draw a texel over an eighth of a
// pixel from its place. Over n pixels where 1/z changes by e of its least, a straight run is up to
// n * e / 4 pixels out, and a curved one about 0.048 * n * e * e, whose greatest e, in 2^32ths, is in
// changes for runs of up to 64, 32 and 16 pixels. A run of SR_3D_CURVE_MIN is taken whatever its e.
static SR_ALWAYS_INLINE int32_t sr_3d_curve_reach(uint32_t one_over_z, sr_fixed_t step, int32_t reach)
{
    static const uint32_t changes[] = { 866371708u, 1225234620u, 1732743417u };
    #define SR_3D_LEAST() (step >= 0 ? one_over_z : change < one_over_z ? one_over_z - change : 1u)
    const uint32_t slope = step < 0 ? 0u - (uint32_t)step : (uint32_t)step;
    uint32_t change = slope * (uint32_t)reach;
    uint32_t least = SR_3D_LEAST();
    // reach is at most SR_3D_PERSPECTIVE_STEP, so shifted by its bits the product fits.
    const int32_t bits = (int32_t)SR_CTZ32(SR_3D_PERSPECTIVE_STEP);
    if (!SR_UNLIKELY((change >> bits) * (uint32_t)reach > least >> (bits + 1))) { return 0; }
    if (SR_3D_PERSPECTIVE_STEP > SR_3D_CURVE_MAX && reach > SR_3D_CURVE_MAX)
    {
        reach = SR_3D_CURVE_MAX;
        change = slope * (uint32_t)reach;
        least = SR_3D_LEAST();
    }
    const uint32_t* most = changes;
    for (int32_t size = SR_3D_CURVE_MAX / 2; size >= SR_3D_CURVE_MIN; size >>= 1, ++most)
    {
        if (reach <= size) { continue; }
        if (change <= (uint32_t)(((uint64_t)least * *most) >> 32)) { break; }
        reach = size;
        change = slope * (uint32_t)reach;
        least = SR_3D_LEAST();
    }
    return reach;
    #undef SR_3D_LEAST
}

// One axis of sr_3d_curve_run, u (0) or v (1), which goes from from to to in the run's reach pixels and
// is drawn to pixel last. wrap and size are its map's, and k is sr_3d_curve_run's, in 2^32ths.
static SR_ALWAYS_INLINE bool sr_3d_curve_axis(sr_3d_curve_t* curve, uint32_t axis, uint32_t from, uint32_t to, uint32_t wrap, uint32_t size, int32_t k, int32_t reciprocal, uint32_t last)
{
    const uint32_t limit = (uint32_t)1 << (30 - SR_3D_CURVE_SHIFT);
    const uint32_t first = wrap != 0 ? from & wrap : from;
    const uint32_t change = to - from;
    if (first + limit >= 2u * limit || first + change + limit >= 2u * limit) { return false; }
    const uint32_t start = first << SR_3D_CURVE_SHIFT;
    const int32_t chord = (int32_t)(((int64_t)(int32_t)(change << SR_3D_CURVE_SHIFT) * reciprocal) >> 32);
    // Straight where it moves so little that the steps, rounded, could turn it back: a curve would
    // move it by under a 600th of a texel.
    const int32_t turn = (uint32_t)(chord + 128) < 256u ? 0 : (int32_t)(((int64_t)chord * k) >> 32);
    const int32_t bend = -(int32_t)(((int64_t)(turn * 4) * reciprocal) >> 32);
    const int32_t step = chord + 2 * turn + (bend >> 1);
    const int32_t last_step = step + bend * (int32_t)(last - 1u);
    const uint32_t end = start + last * (uint32_t)step + last * (last - 1u) / 2u * (uint32_t)bend;
    curve->start[axis] = start;
    curve->step[axis] = step;
    curve->bend[axis] = bend;
    // Its steps lie between the first and the last: if those go the same way, every pixel is between
    // the ends.
    curve->within[axis] = start < (size << SR_3D_CURVE_SHIFT) && end < (size << SR_3D_CURVE_SHIFT) && (step ^ last_step) >= 0;
    return true;
}

// The curve of u and v over a run of count pixels, between their corrected values from and to, where
// 1/z is from_z and to_z. Along t, 0 to 1, each is
//   from + (to - from) * ((1 + 2 * k) * t - 2 * k * t * t), k = (to_z - from_z) / (to_z + from_z),
// which is right at both ends and in the middle. k is held to a half, where the curve is level at one
// end: past it, it would turn back, and leave the map between two ends inside it. reciprocal is
// sr_3d_run_reciprocal's. Returns false where u or v is over 2048 texels from the map's corner, too far
// for a curve's fraction bits: the run is then straight. Not inlined, which leaves the pixel loops more
// registers.
static SR_NOINLINE bool sr_3d_curve_run(sr_3d_curve_t* curve, const sr_fixed_t* from, const sr_fixed_t* to, uint32_t from_z, uint32_t to_z, int32_t reciprocal, int32_t count, const sr_3d_material_t* material)
{
    const sr_3d_texture_t map = sr_3d_texture_of(material);
    // k in 2^15ths, from 14 bits of the two.
    const int32_t excess = 18 - (int32_t)SR_CLZ32(from_z | to_z);
    const int32_t down = excess > 0 ? excess : 0;
    const int32_t z0 = (int32_t)(from_z >> down) + 1;
    const int32_t z1 = (int32_t)(to_z >> down) + 1;
    const int32_t ratio = (z1 - z0) * (1 << 15) / (z1 + z0);
    const int32_t most = (1 << 14) - 1;
    const int32_t k = (ratio > most ? most : ratio < -most ? -most : ratio) * (1 << 17);
    const uint32_t last = (uint32_t)count - 1u;
    return sr_3d_curve_axis(curve, 0, (uint32_t)from[0], (uint32_t)to[0], map.wrap_x, (uint32_t)map.width << SR_FIXED_SHIFT, k, reciprocal, last) &&
           sr_3d_curve_axis(curve, 1, (uint32_t)from[1], (uint32_t)to[1], map.wrap_y, (uint32_t)map.height << SR_FIXED_SHIFT, k, reciprocal, last);
}

// The count pixels of a span from color_buffer, which starts skip pixels before them (the
// attributes in a are the span's start's). With perspective, a's colour and texture coordinate
// are divided by z: they are corrected at the ends of runs and each run drawn by the affine loops,
// stepping linearly between its ends, or where that would bend texel edges, with u and v on a curve
// (sr_3d_curve_reach). No run crosses a multiple of SR_3D_PERSPECTIVE_STEP pixels from the span's
// start, whether the z-buffer splits the span or not. A run ends at the
// pixel after it, but the last at its own last pixel: the pixel after the span can be past the
// triangle's far edge, beyond the horizon where 1/z is 0 or less, and correcting there
// (saturating z) took the whole run's texture coordinate far off. 1/z steps as it
// does across the span, so depth is exact. A flat untextured triangle has nothing to correct,
// nor has depth alone (shade false) unless it cuts out a keyed map's key.
// With SR_DITHERING, dither_row is the scanline's row of sr_dither_offsets, and x the first
// pixel's column; flat_row is NULL, or for a flat untextured span its row of
// sr_3d_flat_triangle_t::pixels.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_pixels(sr_pixel_t* color_buffer, sr_3d_depth_t* z_buffer, int32_t x, int32_t count, int32_t skip, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, const sr_fixed_t* dither_row, const sr_pixel_t* flat_row, const sr_3d_material_t* material, const int32_t* specular_color, bool textured, bool replace, bool flat, bool specular, bool perspective, bool test, bool write, bool shade, bool keyed, bool alpha, bool blend, uint32_t blend_keep, uint32_t blend_cover)
{
    if (!perspective || (!shade && !keyed) || (flat && !textured))
    {
        const bool by_address = sr_3d_dithers_by_address(false, test, write, keyed, blend);
        const uint32_t column = ((uint32_t)x - (by_address ? SR_3D_DITHER_COLUMN(color_buffer) : 0u)) & 3u;
        sr_3d_interpolate_pixels_affine(color_buffer, z_buffer, count, skip, n, a, a_step, by_address ? sr_3d_dither_from(dither_row, x, color_buffer) : SR_DITHERING ? dither_row + column : NULL, flat_row != NULL ? flat_row + column : NULL, material, specular_color, NULL, false, textured, replace, flat, specular, test, write, shade, false, keyed, alpha, blend, blend_keep, blend_cover);
        return;
    }

    const sr_fixed_t* const dither = sr_3d_dither_from(dither_row, x, color_buffer);
    // 1/z; the colour (r, g, b, and s with specular) unless replace; u, v if textured; then, not
    // counted, the 1/z they were scaled with. A flat triangle's colour isn't divided by z, and
    // isn't stepped.
    const uint32_t values = replace ? 3u : specular ? 7u : textured ? 6u : 4u;
    const uint32_t first_divided = flat ? (specular ? 5u : 4u) : 1u;
    const uint32_t first_texcoord = textured ? values - 2u : values;
    const bool lit = textured && !replace && !flat;
    assert(n > values);
    // The corrected attributes at the run's first pixel and at its end, by turns: a run's end is the next's
    // first pixel.
    sr_fixed_t corrected[2][SR_3D_RUN_VALUES];
    sr_fixed_t step[SR_3D_RUN_VALUES];
    sr_3d_curve_t curve;
    sr_fixed_t* from = corrected[0];
    sr_fixed_t* to = corrected[1];
    for (uint32_t i = 1; i < first_divided; ++i)
    {
        corrected[0][i] = a[i];
        corrected[1][i] = a[i];
    }
    step[0] = a_step[0];
    const int32_t last = skip + count - 1;
    int32_t at = skip;
    uint32_t from_z = sr_3d_correct_perspective(from, a, a_step, at, first_divided, first_texcoord, values, material->diffuse_map);
    sr_3d_hold_corrected(from, lit, specular);
    do
    {
        // How many pixels the run's end is past its first: the pixel after it, or the last run's
        // own last pixel.
        const int32_t boundary = (at | (SR_3D_PERSPECTIVE_STEP - 1)) + 1;
        int32_t reach = (boundary < last ? boundary : last) - at;
        bool curved = false;
        if (textured && SR_3D_PERSPECTIVE_STEP > SR_3D_CURVE_MIN && reach >= SR_3D_CURVE_MIN)
        {
            const int32_t curve_reach = sr_3d_curve_reach(from_z, a_step[values], reach);
            curved = curve_reach != 0;
            if (SR_UNLIKELY(curved)) { reach = curve_reach; }
        }
        const uint32_t to_z = sr_3d_correct_perspective(to, a, a_step, at + reach, first_divided, first_texcoord, values, material->diffuse_map);
        sr_3d_hold_corrected(to, lit, specular);
        // An int16_t so that GCC knows that it is short enough for zero-overhead loops.
        const int32_t length = (int16_t)(at + reach == last ? reach + 1 : reach);
        const int32_t reciprocal = sr_3d_run_reciprocal(reach);
        sr_3d_step_run(step, from, to, reach, reciprocal, first_divided, first_texcoord);
        if (SR_UNLIKELY(curved)) { curved = sr_3d_curve_run(&curve, from + first_texcoord, to + first_texcoord, from_z, to_z, reciprocal, length, material); }
        if (!SR_UNLIKELY(curved)) { sr_3d_step_run(step, from, to, reach, reciprocal, first_texcoord, values); }
        sr_pixel_t* const pixels = shade ? color_buffer + (at - skip) : NULL;
        sr_3d_depth_t* const depths = z_buffer + (at - skip);
        // Two copies of the loops: straight runs' don't pay for the curve.
        if (SR_UNLIKELY(curved))
        {
            sr_3d_interpolate_pixels_affine(pixels, depths, length, 0, n, from, step, dither, NULL, material, specular_color, &curve, true, textured, replace, flat, specular, test, write, shade, true, keyed, alpha, blend, blend_keep, blend_cover);
        }
        else
        {
            sr_3d_interpolate_pixels_affine(pixels, depths, length, 0, n, from, step, dither, NULL, material, specular_color, NULL, false, textured, replace, flat, specular, test, write, shade, true, keyed, alpha, blend, blend_keep, blend_cover);
        }
        sr_fixed_t* const next = to;
        to = from;
        from = next;
        from_z = to_z;
        at += length;
    } while (at <= last);
}

// A scanline of a material, textured or not, depth tested and/or written or not (all
// constants in each of the functions below, which it is inlined into), with the z-buffer's
// lazy clearing. A material that writes depth first clears the segments of the row its
// span touches that haven't been cleared since sr_3d_z_buffer_clear(). One that only tests treats
// those as far: every pixel in them passes, and they are neither read nor cleared; cleared to
// another's depth, its wrapper clears them first (sr_3d_z_buffer_restore_span). It draws
// the pixels x0 up to, but not including, x1 of row y. x0 and x1 are int16_t on purpose,
// though the scanline's coordinates are 32-bit: knowing that a span is shorter than 2^16
// pixels, GCC makes the pixel loops zero-overhead loops (with 32-bit bounds it counted most
// of them down with a branch, which made test_3d_scene 1-2% slower on the ESP32), for two
// sign extensions a row. __builtin_unreachable() assumptions didn't get it there.
// data is the sr_3d_interpolation_context_t, or with cached (for a flat untextured material
// with SR_DITHERING) the triangle's sr_3d_flat_triangle_t, whose row of pixels for y it packs
// the first time a span of that row needs it.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_scanline_material(sr_backbuffer_t* backbuffer, int16_t x0, int32_t y, int16_t x1, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, bool textured, bool replace, bool flat, bool specular, bool perspective, bool test, bool write, bool shade, bool cached, bool keyed, bool alpha, bool blend)
{
    assert(backbuffer != NULL);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    const sr_3d_interpolation_context_t* context;
    const sr_pixel_t* flat_row = NULL;
    if (cached)
    {
        assert(SR_DITHERING && flat && !textured);
        sr_3d_flat_triangle_t* triangle = (sr_3d_flat_triangle_t*)data.ptr;
        assert(triangle != NULL);
        context = triangle->context;
        const uint32_t row = (uint32_t)y & 3u;
        sr_pixel_t* pixels = triangle->pixels[row];
        if ((triangle->packed & (1u << row)) == 0)
        {
            sr_3d_pack_flat(pixels, triangle->values, sr_dither_offsets[row]);
            for (int32_t i = 0; i < 4; ++i) { pixels[4 + i] = pixels[i]; }
            triangle->packed |= 1u << row;
        }
        flat_row = pixels;
    }
    else
    {
        context = (const sr_3d_interpolation_context_t*)data.ptr;
    }
    assert(context != NULL);
    const sr_3d_material_t* material = context->material;
    assert(material != NULL);
    uint32_t blend_keep = 1u << 8;
    uint32_t blend_cover = 0;
    if (SR_NEVER_TAKEN(blend))
    {
        const sr_3d_blend_context_t* blending = (const sr_3d_blend_context_t*)context;
        blend_keep = blending->keep;
        blend_cover = blending->add ? 0u : blend_keep;
    }

    const int32_t dx = x1 - x0;
    assert(dx > 0);
    assert((a != NULL && a_step != NULL) || (cached && !test && !write));
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.spans;
    sr_3d_profile_counters.pixels += (uint32_t)dx;
    if (textured) { sr_3d_profile_counters.textured += (uint32_t)dx; }
    if (!test) { sr_3d_profile_counters.untested += (uint32_t)dx; }
    *context->scanline_pixels += (uint32_t)dx;
#endif

    // Without colour (shade false) the pixel loops never touch the row, which a z-buffer's own
    // backbuffer doesn't have (sr_3d_target), so it has no address; unless it stands in for the
    // depth pointer below, with neither depth test nor write, which sr_3d_emit never picks
    // without colour and SR_3D_PROFILE's depth stage picks only for a backbuffer with pixels.
    sr_pixel_t* color_buffer = shade || (!test && !write) ? (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * x0) : NULL;
    const sr_fixed_t* dither_row = SR_DITHERING ? sr_dither_offsets[y & 3] : NULL;

    if (!test && !write)
    {
        // Nothing here tests or writes depth, so there may be no z-buffer: without one,
        // sr_3d_emit picks these functions for every material. The pixel loops, shared with the
        // depth modes, still step a depth pointer beside the colour one, though they never read
        // or write through it, so it needs a valid address. Not NULL: adding an offset to NULL
        // is undefined behaviour, which UBSan reports. Not a single dummy depth either: stepping
        // a pointer past the end of one object is undefined too. The span's own pixels serve.
        // A pixel is at least as big as a depth, so the depth pointer never gets ahead of the
        // colour pointer and stays inside the row, and both are aligned to 2 bytes. Nothing is
        // accessed through the cast, so it aliases nothing. In these functions the pointer is
        // dead and the compiler drops its arithmetic: the cast costs nothing.
        sr_3d_interpolate_pixels(color_buffer, (sr_3d_depth_t*)color_buffer, x0, dx, 0, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade, keyed, alpha, blend, blend_keep, blend_cover);
        return;
    }

    sr_3d_z_buffer_t* z_buffer = context->z_buffer;
    assert(z_buffer != NULL);
    sr_3d_depth_t* depth = z_buffer->depth + (size_t)z_buffer->width * (size_t)y + (size_t)x0;
    const uint32_t cleared = z_buffer->cleared[y];
    const uint32_t touched = sr_3d_z_buffer_segments(z_buffer, x0, x1);
    const uint32_t untouched = touched & ~cleared;
    if (write)
    {
        if (untouched != 0)
        {
            sr_3d_z_buffer_clear_segments(z_buffer, y, untouched);
        }
        sr_3d_interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, test, true, shade, keyed, alpha, blend, blend_keep, blend_cover);
    }
    else if (!perspective && untouched == 0)
    {
        sr_3d_interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, true, false, shade, keyed, alpha, blend, blend_keep, blend_cover);
    }
    else if (!perspective && untouched == touched)
    {
        // Nothing in front: every pixel passes.
#if SR_3D_PROFILE_COUNTERS
        sr_3d_profile_counters.untouched += (uint32_t)dx;
#endif
        sr_3d_interpolate_pixels(color_buffer, depth, x0, dx, 0, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade, keyed, alpha, blend, blend_keep, blend_cover);
    }
    else
    {
        // Partly in front of something: in runs of segments that have, or haven't, been
        // cleared, tested or not. With perspective, any span, as one run where its segments are
        // alike: skip costs its loops nothing a pixel, and two copies of them rather than four take
        // a third to a half off these functions, the largest there are.
        const int32_t shift = z_buffer->segment_shift;
        int32_t x = x0;
        while (x < x1)
        {
            const bool in_cleared = ((cleared >> (x >> shift)) & 1u) != 0;
            int32_t end = x;
            if (perspective && (untouched == 0 || untouched == touched))
            {
                end = x1;
            }
            else
            {
                do
                {
                    end = ((end >> shift) + 1) << shift;
                } while (end < x1 && (((cleared >> (end >> shift)) & 1u) != 0) == in_cleared);
            }
            if (end > x1) { end = x1; }
            const int32_t skip = x - x0;
            if (in_cleared)
            {
                sr_3d_interpolate_pixels(shade ? color_buffer + skip : NULL, depth + skip, x, end - x, skip, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, true, false, shade, keyed, alpha, blend, blend_keep, blend_cover);
            }
            else
            {
#if SR_3D_PROFILE_COUNTERS
                sr_3d_profile_counters.untouched += (uint32_t)(end - x);
#endif
                sr_3d_interpolate_pixels(shade ? color_buffer + skip : NULL, depth + skip, x, end - x, skip, n, a, a_step, dither_row, flat_row, material, context->specular, textured, replace, flat, specular, perspective, false, false, shade, keyed, alpha, blend, blend_keep, blend_cover);
            }
            x = end;
        }
    }
}

#define SR_3D_SCANLINE_PARAMETERS sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data
#define SR_3D_SCANLINE_ARGUMENTS backbuffer, (int16_t)x, y, (int16_t)(x + width), n, a, a_step, data
static SR_3D_HOT void sr_3d_interpolate_scanline_zrgb(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgb_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgb_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgb_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, false, true, false, false, false, false); }
static SR_3D_HOT void sr_3d_interpolate_scanline_zrgbuv(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbuv_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbuv_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbuv_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, false, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zuv_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zuv_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zuv_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, false, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_flat(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_flat_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgb_flat_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_flat_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgb_flat_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgb_flat_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, false, true, false, false, false, false); }
// The same, given an sr_3d_flat_triangle_t: for a list's triangles with SR_DITHERING.
static void sr_3d_interpolate_scanline_zrgb_flat_cached(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, true, true, true, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_flat_cached_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, true, true, true, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgb_flat_cached_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, true, false, true, true, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_flat_cached_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_flat_triangle_t*)data.ptr)->context->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgb_flat_cached_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgb_flat_cached_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, true, false, false, false, false, true, true, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbuv_flat_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbuv_flat_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, false, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbsuv_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbsuv_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbsuv_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, false, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbsuv_flat_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbsuv_flat_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, false, false, false, true, false, false, false, false); }
// A SR_3D_COLOR_WRITE_OFF material's: depth alone, with no colour (shade false), the same affine
// or not. The one that neither tests nor writes draws nothing, so sr_3d_emit skips its
// submeshes; SR_3D_PROFILE's depth stage still uses it.
static void sr_3d_interpolate_scanline_z(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, true, false, false, false, false, false); }
static void sr_3d_interpolate_scanline_z_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, true, false, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_z_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, true, false, false, false, false, false, false); }
static void sr_3d_interpolate_scanline_z_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_z_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_z_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, false, false, false, false, false, false, false, false); }

// The same, perspective-correct, for the kinds where that changes anything (a flat untextured
// span has only 1/z, which is interpolated as it is either way).
#if SR_3D_PERSPECTIVE_CORRECTION
static void sr_3d_interpolate_scanline_zrgb_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgb_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgb_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgb_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgb_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, false, false, false, false, true, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbuv_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbuv_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbuv_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, false, true, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zuv_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zuv_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zuv_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zuv_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, true, false, false, true, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, false, true, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbsuv_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbsuv_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbsuv_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, false, true, true, false, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_perspective(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, true, true, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, false, true, true, false, false, false, false); }
static SR_NOIPA void sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, true, false, true, false, false, false, false); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_write(backbuffer, x, y, width, n, a, a_step, data); }
static void sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, false, true, true, true, false, false, true, false, false, false, false); }
#endif
// The keyed diffuse maps' (sr_backbuffer_type_keyed) textured scanline functions, as the ones
// above with keyed: name, then name_no_test, _no_write (and its _restoring wrapper) and
// _no_depth. Those of depth alone (shade false) take 1/z, u, v, as _zuv's; with alpha, an alpha
// map's, which cut out its texels of alpha 0.
#define SR_3D_CUTOUT_SCANLINES(name, replace, flat, specular, perspective, shade, alpha) \
    static void name(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, replace, flat, specular, perspective, true, true, shade, false, true, alpha, false); } \
    static void name##_no_test(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, replace, flat, specular, perspective, false, true, shade, false, true, alpha, false); } \
    static SR_NOIPA void name##_no_write(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, replace, flat, specular, perspective, true, false, shade, false, true, alpha, false); } \
    static void name##_no_write_restoring(SR_3D_SCANLINE_PARAMETERS) { sr_3d_z_buffer_restore_span(((const sr_3d_interpolation_context_t*)data.ptr)->z_buffer, y, x, x + width); name##_no_write(backbuffer, x, y, width, n, a, a_step, data); } \
    static void name##_no_depth(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, true, replace, flat, specular, perspective, false, false, shade, false, true, alpha, false); }
#define SR_3D_KEYED_SCANLINES(name, replace, flat, specular, perspective, shade) SR_3D_CUTOUT_SCANLINES(name, replace, flat, specular, perspective, shade, false)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbuv_keyed, false, false, false, false, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zuv_keyed, true, false, false, false, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbuv_flat_keyed, false, true, false, false, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbsuv_keyed, false, false, true, false, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbsuv_flat_keyed, false, true, true, false, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_z_keyed, true, false, false, false, false)
SR_3D_CUTOUT_SCANLINES(sr_3d_interpolate_scanline_z_alpha, true, false, false, false, false, true)
#if SR_3D_PERSPECTIVE_CORRECTION
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbuv_perspective_keyed, false, false, false, true, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zuv_perspective_keyed, true, false, false, true, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbuv_flat_perspective_keyed, false, true, false, true, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbsuv_perspective_keyed, false, false, true, true, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_keyed, false, true, true, true, true)
SR_3D_KEYED_SCANLINES(sr_3d_interpolate_scanline_z_perspective_keyed, true, false, false, true, false)
SR_3D_CUTOUT_SCANLINES(sr_3d_interpolate_scanline_z_perspective_alpha, true, false, false, true, false, true)
#endif
#undef SR_3D_KEYED_SCANLINES
#undef SR_3D_CUTOUT_SCANLINES

// A scanline of a blended material (sr_3d_blend_submesh): the pixels of
// sr_3d_interpolate_scanline_material blended over those behind them, as its context's keep
// and add say. One function a kind and projection, taking the depth mode from the context at run
// time, as it does whether the key is cut out: on the ESP32, a copy of the pixel loops for each
// mode (as blended sprites have) was from 4.6% faster to 1.9% slower, for 23 KB more flash. A
// pixel's lighting and blend outweigh the branches here, unlike a sprite's copy. Never depth
// alone: nothing blends there. With alpha, an alpha map's (sr_backbuffer_type_alpha), whose
// texels blend by their alpha times the keep.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_scanline_blended(SR_3D_SCANLINE_PARAMETERS, bool textured, bool replace, bool flat, bool specular, bool perspective, bool alpha)
{
    const sr_3d_blend_context_t* context = (const sr_3d_blend_context_t*)data.ptr;
    assert(context != NULL && context->mesh.material != NULL);
    assert(!alpha || (context->mesh.material->diffuse_map->type & sr_backbuffer_type_alpha) != 0);
    const bool keyed = textured && !alpha && (context->mesh.material->diffuse_map->type & sr_backbuffer_type_keyed) != 0;
    const uint32_t mode = context->depth_mode;
    if (mode == SR_3D_DEPTH_WRITE_OFF) { sr_3d_z_buffer_restore_span(context->mesh.z_buffer, y, x, x + width); }
    sr_3d_interpolate_scanline_material(SR_3D_SCANLINE_ARGUMENTS, textured, replace, flat, specular, perspective, (mode & SR_3D_DEPTH_TEST_OFF) == 0, (mode & SR_3D_DEPTH_WRITE_OFF) == 0, true, false, keyed, alpha, true);
}
#define SR_3D_BLENDED_SCANLINE(name, textured, replace, flat, specular, perspective) \
    static void name(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_blended(backbuffer, x, y, width, n, a, a_step, data, textured, replace, flat, specular, perspective, false); }
#define SR_3D_ALPHA_SCANLINE(name, replace, flat, specular, perspective) \
    static void name(SR_3D_SCANLINE_PARAMETERS) { sr_3d_interpolate_scanline_blended(backbuffer, x, y, width, n, a, a_step, data, true, replace, flat, specular, perspective, true); }
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgb_blended, false, false, false, false, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_blended, true, false, false, false, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zuv_blended, true, true, false, false, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgb_flat_blended, false, false, true, false, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_flat_blended, true, false, true, false, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_blended, true, false, false, true, false)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_flat_blended, true, false, true, true, false)
#if SR_3D_PERSPECTIVE_CORRECTION
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgb_perspective_blended, false, false, false, false, true)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_perspective_blended, true, false, false, false, true)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zuv_perspective_blended, true, true, false, false, true)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_flat_perspective_blended, true, false, true, false, true)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_perspective_blended, true, false, false, true, true)
SR_3D_BLENDED_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_blended, true, false, true, true, true)
#endif
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_alpha, false, false, false, false)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zuv_alpha, true, false, false, false)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_flat_alpha, false, true, false, false)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_alpha, false, false, true, false)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_flat_alpha, false, true, true, false)
#if SR_3D_PERSPECTIVE_CORRECTION
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_perspective_alpha, false, false, false, true)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zuv_perspective_alpha, true, false, false, true)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbuv_flat_perspective_alpha, false, true, false, true)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_perspective_alpha, false, false, true, true)
SR_3D_ALPHA_SCANLINE(sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_alpha, false, true, true, true)
#endif
#undef SR_3D_BLENDED_SCANLINE
#undef SR_3D_ALPHA_SCANLINE

// What a material whose map has mipmaps (sr_3d_mipmap_submesh) gives its scanline function: the
// context of the function that draws it without them, and that function.
typedef struct
{
    sr_3d_blend_context_t context;
    sr_interpolate_scanline_t interpolate_scanline;
    bool perspective;               // Whether it is one of the perspective-correct ones.
} sr_3d_mipmap_context_t;

// Sets what the scanline functions read of image to a level of a map's mipmaps, laid out as
// sr_pixmap_create_with_args() says: sr_pixmap_mipmap() without what only drawing into the level
// needs, as a span can take several.
static void sr_3d_mipmap(sr_backbuffer_t* image, const sr_backbuffer_t* map, uint32_t level)
{
    uint32_t width = map->width;
    uint32_t height = map->height;
    uint32_t pitch = map->pitch;
    uint8_t* buffer = map->buffer;
    assert(level <= map->mipmaps_count);
    assert((width & (width - 1)) == 0 && (height & (height - 1)) == 0);
    for (uint32_t i = 0; i < level; ++i)
    {
        buffer += (size_t)pitch * height;
        if (width > 1) { width /= 2; pitch /= 2; }
        if (height > 1) { height /= 2; }
    }
    image->buffer = buffer;
    image->width = (uint16_t)width;
    image->height = (uint16_t)height;
    image->pitch = (uint16_t)pitch;
    image->type = map->type;
    image->key = map->key;
}

// The base 2 logarithm of value, at least 1, with SR_3D_LOG2_SHIFT fraction bits, to about 1/100: a
// parabola between powers of two, where it is exact.
#define SR_3D_LOG2_SHIFT 8
static inline int32_t sr_3d_log2(uint64_t value)
{
    const uint32_t zeros = SR_CLZ64(value);
    const uint32_t fraction = (uint32_t)((value << zeros) >> 47) & 0xffffu;
    const uint32_t bend = ((fraction * (0x10000u - fraction)) >> 16) * 11u >> 5;
    return (int32_t)((63u - zeros) << SR_3D_LOG2_SHIFT) + (int32_t)((fraction + bend) >> (16 - SR_3D_LOG2_SHIFT));
}

// The level of a map's mipmaps for texels, the base 2 logarithm (sr_3d_log2) of how many of its texels
// a pixel covers: half of it, as a level has a quarter of the texels, to the nearest one there is.
static inline uint32_t sr_3d_mipmap_level_of(int32_t texels, const sr_backbuffer_t* map)
{
    const int32_t level = (texels + (1 << SR_3D_LOG2_SHIFT)) >> (SR_3D_LOG2_SHIFT + 1);
    return level < 0 ? 0u : level > map->mipmaps_count ? map->mipmaps_count : (uint32_t)level;
}

// The level for a run of a perspective-correct span, whose 1/z, scaled as its triangle's is, goes from
// start to end: that of its middle. The texels a pixel covers are a constant of the triangle, texels
// (sr_3d_mipmap_texels), over the cube of 1/z.
static uint32_t sr_3d_mipmap_level_of_run(sr_fixed_t texels, sr_fixed_t start, sr_fixed_t end, const sr_backbuffer_t* map)
{
    const int64_t middle = ((int64_t)start + end) / 2;      // Positive for anything in front of the eye.
    return sr_3d_mipmap_level_of(texels - 3 * sr_3d_log2(middle < 1 ? 1u : (uint64_t)middle), map);
}

// A scanline of a material whose map has mipmaps: the spans of one level each, drawn by the function
// that draws the material without mipmaps, from a copy of the material that has the level as its map.
// So the pixel loops, those of every other material too, know nothing of levels. The last attribute
// is what chooses them (sr_3d_emit_polygon_adding): for an affine triangle, the level itself.
// Perspective-correct, a level is chosen for each run of SR_3D_MIPMAP_RUN pixels, and runs in
// a row that have the same one are drawn together. 1/z only grows along a span or only shrinks, so if
// its first and last runs have the same level, those between do too and aren't looked at.
#define SR_3D_MIPMAP_RUN (SR_3D_PERSPECTIVE_STEP < 32 ? SR_3D_PERSPECTIVE_STEP : 32)
static void sr_3d_interpolate_scanline_mipmapped(SR_3D_SCANLINE_PARAMETERS)
{
    const sr_3d_mipmap_context_t* mipmapped = (const sr_3d_mipmap_context_t*)data.ptr;
    const sr_backbuffer_t* map = mipmapped->context.mesh.material->diffuse_map;
    sr_3d_blend_context_t context;
    sr_3d_material_t material;
    sr_backbuffer_t image;
    sr_fixed_t start[SR_ATTRIBUTES_MAX_SIZE];
    bool copied = false;
    assert(n >= 4 && n <= SR_ATTRIBUTES_MAX_SIZE);
    const sr_fixed_t chooses = a[n - 1u];
    const sr_fixed_t one_over_z = mipmapped->perspective ? a[n - 2u] : 0;
    const uint32_t one_over_z_step = mipmapped->perspective ? (uint32_t)a_step[n - 2u] : 0u;
    // The level of the run from pixel first of the span.
    #define SR_3D_LEVEL_FROM(first) \
        sr_3d_mipmap_level_of_run(chooses, (sr_fixed_t)((uint32_t)one_over_z + (uint32_t)(first) * one_over_z_step), \
            (sr_fixed_t)((uint32_t)one_over_z + (uint32_t)(width - (first) > SR_3D_MIPMAP_RUN ? (first) + SR_3D_MIPMAP_RUN : width - 1) * one_over_z_step), map)
    uint32_t level = mipmapped->perspective ? SR_3D_LEVEL_FROM(0) : (uint32_t)chooses;
    const int32_t last_run = (width - 1) / SR_3D_MIPMAP_RUN * SR_3D_MIPMAP_RUN;
    const bool one_level = !mipmapped->perspective || last_run == 0 || SR_3D_LEVEL_FROM(last_run) == level;
    for (int32_t done = 0; done < width;)
    {
        int32_t end = one_level ? width : done + SR_3D_MIPMAP_RUN;
        uint32_t next = level;
        while (end < width && (next = SR_3D_LEVEL_FROM(end)) == level) { end += SR_3D_MIPMAP_RUN; }
        if (end > width) { end = width; }

        const sr_fixed_t* from = a;
        const sr_fixed_t* step = a_step;
        sr_fixed_t affine_step[SR_ATTRIBUTES_MAX_SIZE];
        if (done != 0)
        {
            for (uint32_t i = 0; i < n; ++i) { start[i] = (sr_fixed_t)((uint32_t)a[i] + (uint32_t)done * (uint32_t)a_step[i]); }
            from = start;
        }
        sr_handle_t drawn = { .ptr = (void*)&mipmapped->context };
        if (level != 0)
        {
            if (!copied)
            {
                memcpy(&context, &mipmapped->context, sizeof(context));
                memcpy(&material, context.mesh.material, sizeof(material));
                material.diffuse_map = &image;
                context.mesh.material = &material;
                copied = true;
            }
            sr_3d_mipmap(&image, map, level);
            drawn.ptr = &context;
            if (!mipmapped->perspective)
            {
                // u and v are in the whole map's texels already, not times its size as they are corrected.
                for (uint32_t i = 0; i < n; ++i)
                {
                    const uint32_t down = i + 3u == n || i + 2u == n ? level : 0u;
                    start[i] = a[i] >> down;
                    affine_step[i] = a_step[i] >> down;
                }
                from = start;
                step = affine_step;
            }
        }
        mipmapped->interpolate_scanline(backbuffer, x + done, y, end - done, n, from, step, drawn);
        done = end;
        level = next;
    }
    #undef SR_3D_LEVEL_FROM
}

#undef SR_3D_SCANLINE_PARAMETERS
#undef SR_3D_SCANLINE_ARGUMENTS

// The kinds of scanline function, as sr_3d_interpolate_scanlines and
// sr_3d_profile_counters_t::scanline_pixels index them.
#define SR_3D_SCANLINE_ZRGB 0
#define SR_3D_SCANLINE_ZRGBUV 1
#define SR_3D_SCANLINE_ZUV 2
#define SR_3D_SCANLINE_ZRGB_FLAT 3
#define SR_3D_SCANLINE_ZRGBUV_FLAT 4
#define SR_3D_SCANLINE_ZRGBSUV 5
#define SR_3D_SCANLINE_ZRGBSUV_FLAT 6
#define SR_3D_SCANLINE_Z 7

// The scanline functions by [perspective-correct][kind][depth_mode]: affine, and with
// SR_3D_PERSPECTIVE_CORRECTION perspective-correct.
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines[1 + SR_3D_PERSPECTIVE_CORRECTION][SR_3D_SCANLINE_KINDS][4] = {
    {
        { &sr_3d_interpolate_scanline_zrgb, &sr_3d_interpolate_scanline_zrgb_no_test, &sr_3d_interpolate_scanline_zrgb_no_write_restoring, &sr_3d_interpolate_scanline_zrgb_no_depth },
        { &sr_3d_interpolate_scanline_zrgbuv, &sr_3d_interpolate_scanline_zrgbuv_no_test, &sr_3d_interpolate_scanline_zrgbuv_no_write_restoring, &sr_3d_interpolate_scanline_zrgbuv_no_depth },
        { &sr_3d_interpolate_scanline_zuv, &sr_3d_interpolate_scanline_zuv_no_test, &sr_3d_interpolate_scanline_zuv_no_write_restoring, &sr_3d_interpolate_scanline_zuv_no_depth },
        { &sr_3d_interpolate_scanline_zrgb_flat, &sr_3d_interpolate_scanline_zrgb_flat_no_test, &sr_3d_interpolate_scanline_zrgb_flat_no_write_restoring, &sr_3d_interpolate_scanline_zrgb_flat_no_depth },
        { &sr_3d_interpolate_scanline_zrgbuv_flat, &sr_3d_interpolate_scanline_zrgbuv_flat_no_test, &sr_3d_interpolate_scanline_zrgbuv_flat_no_write_restoring, &sr_3d_interpolate_scanline_zrgbuv_flat_no_depth },
        { &sr_3d_interpolate_scanline_zrgbsuv, &sr_3d_interpolate_scanline_zrgbsuv_no_test, &sr_3d_interpolate_scanline_zrgbsuv_no_write_restoring, &sr_3d_interpolate_scanline_zrgbsuv_no_depth },
        { &sr_3d_interpolate_scanline_zrgbsuv_flat, &sr_3d_interpolate_scanline_zrgbsuv_flat_no_test, &sr_3d_interpolate_scanline_zrgbsuv_flat_no_write_restoring, &sr_3d_interpolate_scanline_zrgbsuv_flat_no_depth },
        { &sr_3d_interpolate_scanline_z, &sr_3d_interpolate_scanline_z_no_test, &sr_3d_interpolate_scanline_z_no_write_restoring, &sr_3d_interpolate_scanline_z_no_depth },
    },
#if SR_3D_PERSPECTIVE_CORRECTION
    {
        { &sr_3d_interpolate_scanline_zrgb_perspective, &sr_3d_interpolate_scanline_zrgb_perspective_no_test, &sr_3d_interpolate_scanline_zrgb_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zrgb_perspective_no_depth },
        { &sr_3d_interpolate_scanline_zrgbuv_perspective, &sr_3d_interpolate_scanline_zrgbuv_perspective_no_test, &sr_3d_interpolate_scanline_zrgbuv_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zrgbuv_perspective_no_depth },
        { &sr_3d_interpolate_scanline_zuv_perspective, &sr_3d_interpolate_scanline_zuv_perspective_no_test, &sr_3d_interpolate_scanline_zuv_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zuv_perspective_no_depth },
        { &sr_3d_interpolate_scanline_zrgb_flat, &sr_3d_interpolate_scanline_zrgb_flat_no_test, &sr_3d_interpolate_scanline_zrgb_flat_no_write_restoring, &sr_3d_interpolate_scanline_zrgb_flat_no_depth },
        { &sr_3d_interpolate_scanline_zrgbuv_flat_perspective, &sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_test, &sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zrgbuv_flat_perspective_no_depth },
        { &sr_3d_interpolate_scanline_zrgbsuv_perspective, &sr_3d_interpolate_scanline_zrgbsuv_perspective_no_test, &sr_3d_interpolate_scanline_zrgbsuv_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zrgbsuv_perspective_no_depth },
        { &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective, &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_test, &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_write_restoring, &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_no_depth },
        { &sr_3d_interpolate_scanline_z, &sr_3d_interpolate_scanline_z_no_test, &sr_3d_interpolate_scanline_z_no_write_restoring, &sr_3d_interpolate_scanline_z_no_depth },
    },
#endif
};

// The keyed scanline functions, as sr_3d_interpolate_scanlines: NULL for the kinds without a
// texture. Depth alone (SR_3D_SCANLINE_Z) takes 1/z, u, v.
#define SR_3D_KEYED_ROW(name) { &name, &name##_no_test, &name##_no_write_restoring, &name##_no_depth }
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines_keyed[1 + SR_3D_PERSPECTIVE_CORRECTION][SR_3D_SCANLINE_KINDS][4] = {
    {
        { NULL, NULL, NULL, NULL },
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbuv_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zuv_keyed),
        { NULL, NULL, NULL, NULL },
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbuv_flat_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbsuv_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbsuv_flat_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_z_keyed),
    },
#if SR_3D_PERSPECTIVE_CORRECTION
    {
        { NULL, NULL, NULL, NULL },
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbuv_perspective_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zuv_perspective_keyed),
        { NULL, NULL, NULL, NULL },
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbuv_flat_perspective_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbsuv_perspective_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_keyed),
        SR_3D_KEYED_ROW(sr_3d_interpolate_scanline_z_perspective_keyed),
    },
#endif
};
#undef SR_3D_KEYED_ROW

// The blended scanline functions (sr_3d_interpolate_scanline_blended), by [perspective-correct]
// [kind], as sr_3d_interpolate_scanlines: the depth mode is the context's. None for depth alone.
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines_blended[1 + SR_3D_PERSPECTIVE_CORRECTION][SR_3D_SCANLINE_KINDS] = {
    {
        &sr_3d_interpolate_scanline_zrgb_blended, &sr_3d_interpolate_scanline_zrgbuv_blended, &sr_3d_interpolate_scanline_zuv_blended,
        &sr_3d_interpolate_scanline_zrgb_flat_blended, &sr_3d_interpolate_scanline_zrgbuv_flat_blended,
        &sr_3d_interpolate_scanline_zrgbsuv_blended, &sr_3d_interpolate_scanline_zrgbsuv_flat_blended, NULL,
    },
#if SR_3D_PERSPECTIVE_CORRECTION
    {
        &sr_3d_interpolate_scanline_zrgb_perspective_blended, &sr_3d_interpolate_scanline_zrgbuv_perspective_blended, &sr_3d_interpolate_scanline_zuv_perspective_blended,
        &sr_3d_interpolate_scanline_zrgb_flat_blended, &sr_3d_interpolate_scanline_zrgbuv_flat_perspective_blended,
        &sr_3d_interpolate_scanline_zrgbsuv_perspective_blended, &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_blended, NULL,
    },
#endif
};

// The alpha maps' blended scanline functions (sr_3d_interpolate_scanline_blended with alpha), as
// sr_3d_interpolate_scanlines_blended: NULL for the kinds without a texture.
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines_alpha[1 + SR_3D_PERSPECTIVE_CORRECTION][SR_3D_SCANLINE_KINDS] = {
    {
        NULL, &sr_3d_interpolate_scanline_zrgbuv_alpha, &sr_3d_interpolate_scanline_zuv_alpha,
        NULL, &sr_3d_interpolate_scanline_zrgbuv_flat_alpha,
        &sr_3d_interpolate_scanline_zrgbsuv_alpha, &sr_3d_interpolate_scanline_zrgbsuv_flat_alpha, NULL,
    },
#if SR_3D_PERSPECTIVE_CORRECTION
    {
        NULL, &sr_3d_interpolate_scanline_zrgbuv_perspective_alpha, &sr_3d_interpolate_scanline_zuv_perspective_alpha,
        NULL, &sr_3d_interpolate_scanline_zrgbuv_flat_perspective_alpha,
        &sr_3d_interpolate_scanline_zrgbsuv_perspective_alpha, &sr_3d_interpolate_scanline_zrgbsuv_flat_perspective_alpha, NULL,
    },
#endif
};

// The alpha maps' scanline functions of depth alone, which cut out texels of alpha 0, by
// [perspective-correct][depth_mode].
#define SR_3D_ALPHA_DEPTH_ROW(name) { &name, &name##_no_test, &name##_no_write_restoring, &name##_no_depth }
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines_alpha_depth[1 + SR_3D_PERSPECTIVE_CORRECTION][4] = {
    SR_3D_ALPHA_DEPTH_ROW(sr_3d_interpolate_scanline_z_alpha),
#if SR_3D_PERSPECTIVE_CORRECTION
    SR_3D_ALPHA_DEPTH_ROW(sr_3d_interpolate_scanline_z_perspective_alpha),
#endif
};
#undef SR_3D_ALPHA_DEPTH_ROW

// Marks a copy of a material (sr_3d_emit_apart's) that draws a keyed map's depth alone, drawn
// as SR_3D_TEXTURE_REPLACE (see sr_3d_keyed_depth). Never in a caller's material.
#define SR_3D_KEYED_DEPTH 0x80

// Marks a copy of a material (sr_3d_emit_apart's) that scales or offsets its texture coordinates
// (sr_3d_moves_texcoords). Never in a caller's material, where it would change nothing.
#define SR_3D_TEXCOORDS_MOVED 0x40

// The keyed scanline function (sr_3d_interpolate_scanlines_keyed) in the place of a textured one
// of sr_3d_interpolate_scanlines, or of SR_3D_TEXTURE_REPLACE's for a material marked
// SR_3D_KEYED_DEPTH, the depth-alone one with the same perspective and depth mode; any other
// as it is.
static SR_NOINLINE sr_interpolate_scanline_t sr_3d_keyed_scanline(sr_interpolate_scanline_t opaque, const sr_3d_material_t* copy)
{
    const bool depth = copy != NULL && (copy->compositing & SR_3D_KEYED_DEPTH) != 0;
    for (uint32_t p = 0; p < 1 + SR_3D_PERSPECTIVE_CORRECTION; ++p)
    {
        for (uint32_t kind = 0; kind < SR_3D_SCANLINE_KINDS; ++kind)
        {
            for (uint32_t depth_mode = 0; depth_mode < 4; ++depth_mode)
            {
                if (sr_3d_interpolate_scanlines[p][kind][depth_mode] == opaque && sr_3d_interpolate_scanlines_keyed[p][kind][depth_mode] != NULL)
                {
                    return sr_3d_interpolate_scanlines_keyed[p][depth ? SR_3D_SCANLINE_Z : kind][depth_mode];
                }
            }
        }
    }
    return opaque;
}

// sr_3d_interpolate_scanlines' untextured flat ones by depth_mode, given an
// sr_3d_flat_triangle_t.
static const sr_interpolate_scanline_t sr_3d_interpolate_scanlines_flat_cached[4] = {
    &sr_3d_interpolate_scanline_zrgb_flat_cached, &sr_3d_interpolate_scanline_zrgb_flat_cached_no_test, &sr_3d_interpolate_scanline_zrgb_flat_cached_no_write_restoring, &sr_3d_interpolate_scanline_zrgb_flat_cached_no_depth
};

// A sprite's frame and depth, for its scanline function.
typedef struct
{
    sr_3d_z_buffer_t* z_buffer;         // Or NULL, for none.
    const uint8_t* buffer;              // Its image's pixels.
    int32_t pitch;                      // Its image's pitch: bytes from a row to the next, or bits for an MSB bitmap.
    int16_t x0;                         // The frame's rect in the image, inclusive: samples are kept inside it.
    int16_t y0;
    int16_t x1;
    int16_t y1;
    sr_pixel_t color;                   // A keyed pixmap's key, or the colour of a bitmap's set bits (fogged already).
    sr_3d_depth_t depth;                // The sprite's depth, at every pixel.
    sr_pixel_t fog;                     // A pixmap's fog colour (black for an additive one),
    uint8_t fog_share;                  // and its share of each pixel, 0 to 255 for all of it: 0 for none.
    uint8_t blend;                      // A blended sprite's (sr_3d_interpolate_scanline_sprite_blended): SR_3D_BLEND_ADD, SR_3D_SPRITE_FADED if it fades its texels and SR_3D_SPRITE_FOGGED if it fogs them.
    uint8_t depth_mode;                 // A blended sprite's SR_3D_DEPTH_TEST_OFF and SR_3D_DEPTH_WRITE_OFF flags.
    uint16_t keep;                      // A blended sprite's colour and alpha scale, from its fade: 0 to 256 for all of it.
} sr_3d_sprite_context_t;

// What sr_3d_fog_share multiplies a distance past the fog's beginning by: 2^30 over its depth,
// so that the share of 256 for the whole of it fits 32 bits.
static SR_ALWAYS_INLINE uint32_t sr_3d_fog_scale(const sr_3d_fog_t* fog)
{
    assert(fog->near_distance >= 0 && fog->far_distance > fog->near_distance);
    return (uint32_t)((1u << 30) / (uint32_t)(fog->far_distance - fog->near_distance));
}

// The fog's share at a distance along the view, 0 to 256 for the fog's colour alone. Within the
// fog, the distance past its beginning is less than its depth, so times scale it is under 2^30.
static SR_ALWAYS_INLINE uint32_t sr_3d_fog_share(const sr_3d_fog_t* fog, uint32_t scale, sr_fixed_t distance)
{
    if (distance <= fog->near_distance) { return 0; }
    if (distance >= fog->far_distance) { return 256; }
    return ((uint32_t)(distance - fog->near_distance) * scale) >> 22;
}

// A pixel blended towards the fog's colour by a share of 0 to 255, 255 for the fog's alone: a
// bitmap sprite's one colour. A pixmap's texels take sr_3d_fog_texel.
static SR_NOINLINE sr_pixel_t sr_3d_fog_pixel(sr_pixel_t pixel, sr_pixel_t fog, uint32_t share)
{
    if (share == 255) { return fog; }
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t fog_r;
    uint8_t fog_g;
    uint8_t fog_b;
    sr_unpack_pixel(pixel, &r, &g, &b);
    sr_unpack_pixel(fog, &fog_r, &fog_g, &fog_b);
    const uint32_t keep = 255 - share;
    return sr_pack_pixel((uint8_t)((r * keep + fog_r * share + 127) / 255), (uint8_t)((g * keep + fog_g * share + 127) / 255), (uint8_t)((b * keep + fog_b * share + 127) / 255));
}

// What every pixel of a fogged sprite's span shares (sr_3d_fog_texel): the texel's weight, and the
// fog's part of each pixel, still spread, with the half that rounds the sum to the nearest.
typedef struct
{
    uint32_t keep;                      // 0 to 1 << SR_3D_FOG_BITS for the texel as it is.
    uint32_t fog;
    uint32_t fog_g;                     // XRGB8888's green, which is weighed on its own.
} sr_3d_fog_weights_t;

// The bits of a fogged texel's weight: on 565 as many as a spread colour has room for, so a sprite
// fades into the fog in 32 steps, as many as a pixel's red or blue has.
#define SR_3D_FOG_BITS (sizeof(sr_pixel_t) == 2 ? SR_COVERAGE_BITS : 8)

static SR_ALWAYS_INLINE sr_3d_fog_weights_t sr_3d_fog_weights(sr_pixel_t fog, uint32_t share)
{
    // The share from 0-255 to the weight's range, to the nearest.
    const uint32_t full = 1u << SR_3D_FOG_BITS;
    const uint32_t fog_weight = (share * full + 127) / 255;
    const uint32_t spread = sr_coverage_spread(fog);
    sr_3d_fog_weights_t weights;
    weights.keep = full - fog_weight;
#if defined(SR_PIXEL_XRGB8888)
    weights.fog = (spread & SR_COVERAGE_MASK_RB) * fog_weight + ((SR_COVERAGE_MASK_RB & ~(SR_COVERAGE_MASK_RB << 1)) << (SR_3D_FOG_BITS - 1));
    weights.fog_g = (spread & SR_COVERAGE_MASK_G) * fog_weight + ((SR_COVERAGE_MASK_G & ~(SR_COVERAGE_MASK_G << 1)) << (SR_3D_FOG_BITS - 1));
#else
    weights.fog = spread * fog_weight + ((SR_COVERAGE_MASK & ~(SR_COVERAGE_MASK << 1)) << (SR_3D_FOG_BITS - 1));
    weights.fog_g = 0;
#endif
    return weights;
}

// A texel blended towards the fog's colour: sr_3d_fog_pixel for a span's pixels, in one multiply on
// 565. The two weights add up to 1, so no channel passes its top.
static SR_ALWAYS_INLINE sr_pixel_t sr_3d_fog_texel(sr_pixel_t texel, uint32_t keep, uint32_t fog, uint32_t fog_g)
{
    const uint32_t spread = sr_coverage_spread(texel);
#if defined(SR_PIXEL_XRGB8888)
    return (sr_pixel_t)((((spread & SR_COVERAGE_MASK_RB) * keep + fog) >> SR_3D_FOG_BITS & SR_COVERAGE_MASK_RB) |
        (((spread & SR_COVERAGE_MASK_G) * keep + fog_g) >> SR_3D_FOG_BITS & SR_COVERAGE_MASK_G));
#else
    SR_UNUSED(fog_g);
    // Added to nothing, which only packs it.
    return sr_spread_add((spread * keep + fog) >> SR_3D_FOG_BITS & SR_COVERAGE_MASK, 0);
#endif
}

// What a sprite's image is, for its scanline function: a keyed pixmap, a bitmap with the first
// pixel of each byte in its lowest or highest bit, an opaque pixmap or an alpha pixmap.
#define SR_3D_SPRITE_KEYED 0
#define SR_3D_SPRITE_BITMAP_LSB 1
#define SR_3D_SPRITE_BITMAP_MSB 2
#define SR_3D_SPRITE_PIXMAP 3
#define SR_3D_SPRITE_ALPHA 4
#define SR_3D_SPRITE_FORMATS 5

// sr_3d_sprite_context_t::blend: the sprite fades its texels, and fogs them
// (sr_alpha_texel_fade).
#define SR_3D_SPRITE_FADED 0x1
#define SR_3D_SPRITE_FOGGED 0x2

// The format of a sprite's image (SR_3D_SPRITE_KEYED and the rest).
static uint32_t sr_3d_sprite_format(const sr_backbuffer_t* image)
{
    if ((image->type & sr_backbuffer_type_alpha) != 0) { return SR_3D_SPRITE_ALPHA; }
    if ((image->type & sr_backbuffer_type_pixmap) != 0) { return (image->type & sr_backbuffer_type_keyed) != 0 ? SR_3D_SPRITE_KEYED : SR_3D_SPRITE_PIXMAP; }
    return (image->type & sr_backbuffer_type_bitmap_msb) != 0 ? SR_3D_SPRITE_BITMAP_MSB : SR_3D_SPRITE_BITMAP_LSB;
}

// Draws count pixels of a sprite's span, sampling the image row at row (an MSB bitmap's: the
// image, and the row's first bit row_bit) from U on, depth testing and writing as test and write
// say. The loop of sr_backbuffer.h's image scanlines and blits, which can't take a depth test: a
// keyed pixmap's key and a bitmap's clear bits aren't drawn. A fogged pixmap (a bitmap's colour
// is fogged already) blends each pixel (sr_3d_fog_texel) in a loop of its own, as the blend in the
// one loop cost every sprite's its zero-overhead loop and registers on the ESP32. depth_alone, a
// constant as test and write are, draws the depth of those pixels alone, unfogged: color_buffer
// isn't used.
static SR_ALWAYS_INLINE void sr_3d_sprite_pixels(sr_pixel_t* color_buffer, sr_3d_depth_t* depth_buffer, int32_t count, const uint8_t* row, uint32_t row_bit, sr_fixed_t u, sr_fixed_t u_step, sr_pixel_t color, sr_3d_depth_t depth, sr_pixel_t fog, uint32_t fog_share, uint32_t format, bool test, bool write, bool depth_alone)
{
    if ((format == SR_3D_SPRITE_KEYED || format == SR_3D_SPRITE_PIXMAP) && fog_share != 0)
    {
        const sr_3d_fog_weights_t weights = sr_3d_fog_weights(fog, fog_share);
        const uint32_t keep = weights.keep;
        const uint32_t fog_part = weights.fog;
        const uint32_t fog_part_g = weights.fog_g;
        for (int32_t i = 0; i < count; ++i, u += u_step)
        {
            sr_pixel_t pixel = ((const sr_pixel_t*)row)[SR_FIXED_TO_INT32(u)];
            if (format == SR_3D_SPRITE_KEYED && pixel == color) { continue; }
            if (test && depth < depth_buffer[i]) { continue; }
            if (write) { depth_buffer[i] = depth; }
#if defined(__GNUC__) || defined(__clang__)
            // Hidden from GCC, which otherwise blends each texel before it compares it with the key,
            // and most of a cut-out sprite's are.
            __asm__("" : "+r"(pixel));
#endif
            color_buffer[i] = sr_3d_fog_texel(pixel, keep, fog_part, fog_part_g);
        }
        return;
    }
    for (int32_t i = 0; i < count; ++i, u += u_step)
    {
        const int32_t texel = SR_FIXED_TO_INT32(u);
        sr_pixel_t pixel = color;
        if (format == SR_3D_SPRITE_KEYED)
        {
            pixel = ((const sr_pixel_t*)row)[texel];
            if (pixel == color) { continue; }
        }
        else if (format == SR_3D_SPRITE_PIXMAP)
        {
            pixel = ((const sr_pixel_t*)row)[texel];
        }
        else if (format == SR_3D_SPRITE_ALPHA)
        {
            // Only its depth: sr_3d_sprite_blend_pixels draws its colour.
            assert(depth_alone);
            if (SR_ALPHA_TEXEL_ALPHA(((const sr_alpha_texel_t*)row)[texel]) == 0) { continue; }
        }
        else if (format == SR_3D_SPRITE_BITMAP_LSB)
        {
            if (((row[texel >> 3] >> (texel & 7)) & 1u) == 0) { continue; }
        }
        else
        {
            const uint32_t bit = row_bit + (uint32_t)texel;
            if ((((uint32_t)row[bit >> 3] << (bit & 7)) & 0x80u) == 0) { continue; }
        }
        if (test && depth < depth_buffer[i]) { continue; }
        if (write) { depth_buffer[i] = depth; }
        if (!SR_NEVER_TAKEN(depth_alone)) { color_buffer[i] = pixel; }
    }
}

// The texels a span of width pixels of a sprite samples (its vertices are x, y, u, v): returns
// the frame's row and sets the first pixel's u and the step to the next, kept inside the frame
// whatever rounding did to them, as sr_backbuffer.h's image scanlines keep them. Drawing and
// sr_3d_pick_sprite share it, so that a pick samples the texel drawing does.
static SR_ALWAYS_INLINE int32_t sr_3d_sprite_span(const sr_3d_sprite_context_t* context, int32_t width, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_fixed_t* u_out, sr_fixed_t* u_step_out)
{
    int32_t v = SR_FIXED_TO_INT32(a[1]);
    if (v < context->y0) { v = context->y0; } else if (v > context->y1) { v = context->y1; }
    sr_fixed_t u = a[0];
    sr_fixed_t u_step = a_step[0];
    const int64_t u_min = SR_INT32_TO_FIXED(context->x0);
    const int64_t u_max = (int64_t)SR_INT32_TO_FIXED(context->x1 + 1) - 1;
    int64_t first = u;
    int64_t last = first + (int64_t)(width - 1) * u_step;
    if (first < u_min || first > u_max || last < u_min || last > u_max)
    {
        if (first < u_min) { first = u_min; } else if (first > u_max) { first = u_max; }
        if (last < u_min) { last = u_min; } else if (last > u_max) { last = u_max; }
        u = (sr_fixed_t)first;
        u_step = width > 1 ? (sr_fixed_t)((last - first) / (width - 1)) : 0;
    }
    *u_out = u;
    *u_step_out = u_step;
    return v;
}

// Draws a span of a sprite (whose vertices are x, y, u, v): its frame sampled along a row
// (sr_3d_sprite_span), depth tested and written in runs of z-buffer segments as
// sr_3d_interpolate_scanline_material does. depth_alone (sr_3d_depth_only, with write) draws
// depth alone into a backbuffer without pixels.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_scanline_sprite(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, uint32_t format, bool test, bool write, bool depth_alone)
{
    assert(backbuffer != NULL);
    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);
    assert(n == 2);
    SR_UNUSED(n);
    const sr_3d_sprite_context_t* context = (const sr_3d_sprite_context_t*)data.ptr;
    assert(context != NULL);
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.spans;
    sr_3d_profile_counters.pixels += (uint32_t)width;
    sr_3d_profile_counters.textured += (uint32_t)width;
    if (!test) { sr_3d_profile_counters.untested += (uint32_t)width; }
#endif

    sr_fixed_t u;
    sr_fixed_t u_step;
    const int32_t v = sr_3d_sprite_span(context, width, a, a_step, &u, &u_step);
    const uint8_t* row = context->buffer;
    uint32_t row_bit = 0;
    if (format == SR_3D_SPRITE_BITMAP_MSB) { row_bit = (uint32_t)context->pitch * (uint32_t)v; }
    else { row += context->pitch * v; }
    const sr_pixel_t color = context->color;
    const sr_3d_depth_t depth = context->depth;
    const sr_pixel_t fog = context->fog;
    const uint32_t fog_share = context->fog_share;

    sr_pixel_t* color_buffer = SR_NEVER_TAKEN(depth_alone) ? NULL : (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * (size_t)x);
    if (!test && !write)
    {
        // As in sr_3d_interpolate_scanline_material, the depth pointer is never used.
        sr_3d_sprite_pixels(color_buffer, (sr_3d_depth_t*)color_buffer, width, row, row_bit, u, u_step, color, depth, fog, fog_share, format, false, false, depth_alone);
        return;
    }

    sr_3d_z_buffer_t* z_buffer = context->z_buffer;
    assert(z_buffer != NULL);
    sr_3d_depth_t* depth_buffer = z_buffer->depth + (size_t)z_buffer->width * (size_t)y + (size_t)x;
    const int32_t x1 = x + width;
    const uint32_t cleared = z_buffer->cleared[y];
    const uint32_t touched = sr_3d_z_buffer_segments(z_buffer, x, x1);
    const uint32_t untouched = touched & ~cleared;
    if (write)
    {
        if (untouched != 0) { sr_3d_z_buffer_clear_segments(z_buffer, y, untouched); }
        sr_3d_sprite_pixels(color_buffer, depth_buffer, width, row, row_bit, u, u_step, color, depth, fog, fog_share, format, test, true, depth_alone);
    }
    else if (untouched == 0)
    {
        sr_3d_sprite_pixels(color_buffer, depth_buffer, width, row, row_bit, u, u_step, color, depth, fog, fog_share, format, true, false, depth_alone);
    }
    else if (untouched == touched)
    {
        // Nothing in front: every pixel passes.
        sr_3d_sprite_pixels(color_buffer, depth_buffer, width, row, row_bit, u, u_step, color, depth, fog, fog_share, format, false, false, depth_alone);
    }
    else
    {
        // In runs of segments that have, or haven't, been cleared, tested or not.
        const int32_t shift = z_buffer->segment_shift;
        int32_t from = x;
        while (from < x1)
        {
            const bool in_cleared = ((cleared >> (from >> shift)) & 1u) != 0;
            int32_t end = from;
            do
            {
                end = ((end >> shift) + 1) << shift;
            } while (end < x1 && (((cleared >> (end >> shift)) & 1u) != 0) == in_cleared);
            if (end > x1) { end = x1; }
            const int32_t skip = from - x;
            sr_3d_sprite_pixels(color_buffer + skip, depth_buffer + skip, end - from, row, row_bit, u + skip * u_step, u_step, color, depth, fog, fog_share, format, in_cleared, false, depth_alone);
            from = end;
        }
    }
}

#define SR_3D_SPRITE_SCANLINE(name, format, test, write, depth_alone) \
    static void name(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite(backbuffer, x, y, width, n, a, a_step, data, format, test, write, depth_alone); }
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_keyed, SR_3D_SPRITE_KEYED, true, true, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_keyed_no_test, SR_3D_SPRITE_KEYED, false, true, false)
static SR_NOIPA void sr_3d_interpolate_scanline_sprite_keyed_no_write(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite(backbuffer, x, y, width, n, a, a_step, data, SR_3D_SPRITE_KEYED, true, false, false); }
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_keyed_no_depth, SR_3D_SPRITE_KEYED, false, false, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_lsb, SR_3D_SPRITE_BITMAP_LSB, true, true, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_lsb_no_test, SR_3D_SPRITE_BITMAP_LSB, false, true, false)
static SR_NOIPA void sr_3d_interpolate_scanline_sprite_lsb_no_write(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite(backbuffer, x, y, width, n, a, a_step, data, SR_3D_SPRITE_BITMAP_LSB, true, false, false); }
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_lsb_no_depth, SR_3D_SPRITE_BITMAP_LSB, false, false, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_msb, SR_3D_SPRITE_BITMAP_MSB, true, true, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_msb_no_test, SR_3D_SPRITE_BITMAP_MSB, false, true, false)
static SR_NOIPA void sr_3d_interpolate_scanline_sprite_msb_no_write(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite(backbuffer, x, y, width, n, a, a_step, data, SR_3D_SPRITE_BITMAP_MSB, true, false, false); }
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_msb_no_depth, SR_3D_SPRITE_BITMAP_MSB, false, false, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_pixmap, SR_3D_SPRITE_PIXMAP, true, true, false)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_pixmap_no_test, SR_3D_SPRITE_PIXMAP, false, true, false)
static SR_NOIPA void sr_3d_interpolate_scanline_sprite_pixmap_no_write(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite(backbuffer, x, y, width, n, a, a_step, data, SR_3D_SPRITE_PIXMAP, true, false, false); }
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_pixmap_no_depth, SR_3D_SPRITE_PIXMAP, false, false, false)
// As the material ones, the test-only ones are reached through a wrapper that restores the span.
#define SR_3D_SPRITE_SCANLINE_RESTORING(name) \
    static void name##_restoring(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_z_buffer_restore_span(((const sr_3d_sprite_context_t*)data.ptr)->z_buffer, y, x, x + width); name(backbuffer, x, y, width, n, a, a_step, data); }
SR_3D_SPRITE_SCANLINE_RESTORING(sr_3d_interpolate_scanline_sprite_keyed_no_write)
SR_3D_SPRITE_SCANLINE_RESTORING(sr_3d_interpolate_scanline_sprite_lsb_no_write)
SR_3D_SPRITE_SCANLINE_RESTORING(sr_3d_interpolate_scanline_sprite_msb_no_write)
SR_3D_SPRITE_SCANLINE_RESTORING(sr_3d_interpolate_scanline_sprite_pixmap_no_write)
#undef SR_3D_SPRITE_SCANLINE_RESTORING
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_keyed, SR_3D_SPRITE_KEYED, true, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_keyed_no_test, SR_3D_SPRITE_KEYED, false, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_lsb, SR_3D_SPRITE_BITMAP_LSB, true, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_lsb_no_test, SR_3D_SPRITE_BITMAP_LSB, false, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_msb, SR_3D_SPRITE_BITMAP_MSB, true, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_msb_no_test, SR_3D_SPRITE_BITMAP_MSB, false, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_pixmap, SR_3D_SPRITE_PIXMAP, true, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_pixmap_no_test, SR_3D_SPRITE_PIXMAP, false, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_alpha, SR_3D_SPRITE_ALPHA, true, true, true)
SR_3D_SPRITE_SCANLINE(sr_3d_interpolate_scanline_sprite_depth_alpha_no_test, SR_3D_SPRITE_ALPHA, false, true, true)
#undef SR_3D_SPRITE_SCANLINE

// Draws count pixels of a blended sprite's span from column x on row y, as sr_3d_sprite_pixels
// samples them, each as an alpha texel: an opaque pixmap's and a bitmap's set bits of alpha 255,
// an alpha pixmap's as they are. Keys, clear bits and texels of alpha 0 are cut out, depth
// included. Its texels are faded and fogged where context->blend says (sr_alpha_texel_fade), an
// additive sprite's alpha cleared so that they add, and blended over the pixels
// (sr_blend_alpha_texel, or sr_blend_alpha_store for an alpha pixmap's as they are). The depth
// test and write are constants where it is inlined; fading, fog and adding are flags at run
// time.
static SR_ALWAYS_INLINE void sr_3d_sprite_blend_pixels(sr_pixel_t* color_buffer, sr_3d_depth_t* depth_buffer, int32_t x, int32_t y, int32_t count, const uint8_t* row, uint32_t row_bit, sr_fixed_t u, sr_fixed_t u_step, const sr_3d_sprite_context_t* context, uint32_t format, bool test, bool write)
{
    uint32_t offsets[4];
    sr_alpha_dither_offsets(x, y, offsets);
    const sr_pixel_t key = context->color;
    const sr_alpha_texel_t bitmap_texel = ((sr_alpha_texel_t)context->color & SR_3D_ALPHA_TEXEL_COLOR) | (sr_alpha_texel_t)0xffu << SR_ALPHA_TEXEL_SHIFT;
    const sr_3d_depth_t depth = context->depth;
    const bool faded = (context->blend & SR_3D_SPRITE_FADED) != 0;
    const bool fogged = (context->blend & SR_3D_SPRITE_FOGGED) != 0;
    const bool add = (context->blend & SR_3D_BLEND_ADD) != 0;
    const uint32_t keep = context->keep;
    const sr_pixel_t fog = context->fog;
    const uint32_t share = (uint32_t)context->fog_share + ((uint32_t)context->fog_share >> 7);
    for (int32_t i = 0; i < count; ++i, u += u_step)
    {
        const int32_t t = SR_FIXED_TO_INT32(u);
        sr_alpha_texel_t texel = bitmap_texel;
        if (format == SR_3D_SPRITE_ALPHA)
        {
            texel = ((const sr_alpha_texel_t*)row)[t];
            if (SR_ALPHA_TEXEL_ALPHA(texel) == 0) { continue; }
        }
        else if (format == SR_3D_SPRITE_KEYED || format == SR_3D_SPRITE_PIXMAP)
        {
            const sr_pixel_t pixel = ((const sr_pixel_t*)row)[t];
            if (format == SR_3D_SPRITE_KEYED && pixel == key) { continue; }
            texel = ((sr_alpha_texel_t)pixel & SR_3D_ALPHA_TEXEL_COLOR) | (sr_alpha_texel_t)0xffu << SR_ALPHA_TEXEL_SHIFT;
        }
        else if (format == SR_3D_SPRITE_BITMAP_LSB)
        {
            if (((row[t >> 3] >> (t & 7)) & 1u) == 0) { continue; }
        }
        else
        {
            const uint32_t bit = row_bit + (uint32_t)t;
            if ((((uint32_t)row[bit >> 3] << (bit & 7)) & 0x80u) == 0) { continue; }
        }
        if (test && depth < depth_buffer[i]) { continue; }
        if (write) { depth_buffer[i] = depth; }
        const uint32_t offset = offsets[i & 3];
        if (fogged) { texel = sr_alpha_texel_fade(texel, keep, fog, share, offset); }
        if (faded && !fogged)
        {
            // sr_alpha_texel_fade without fog, whose weight is 0, and without folding the colour
            // only to spread it again: the same pixels.
            // Faded, the alpha is under 255, so it is weighed as sr_blend_alpha_store weighs it.
            const uint32_t a = (SR_ALPHA_TEXEL_ALPHA(texel) * keep) >> 8;
            const uint32_t cover = sizeof(sr_pixel_t) == 2 ? a : a + (a >> 7);
            const uint32_t color = sr_spread_scale(sr_coverage_spread(texel), keep, offset);
            const uint32_t behind = sr_coverage_spread(color_buffer[i]);
            color_buffer[i] = sr_spread_add(color, add ? behind : behind - sr_spread_scale(behind, cover, offset));
        }
        else if (add) { color_buffer[i] = sr_spread_add(sr_coverage_spread(texel), sr_coverage_spread(color_buffer[i])); }
        else if (fogged) { color_buffer[i] = sr_blend_alpha_texel(texel, color_buffer[i], offset); }
        else { sr_blend_alpha_store(&color_buffer[i], texel, offset); }
    }
}

// Draws a span of a blended sprite (sr_3d_sprite_blend_pixels), depth tested and written as its
// context's depth_mode says, in runs of z-buffer segments as sr_3d_interpolate_scanline_sprite
// does. One function a format, which inlines the pixel loop once for each depth mode: with the
// mode a flag at run time, blended sprites took 5% (faded) to 17% (additive) longer on the ESP32.
static SR_ALWAYS_INLINE_LARGE void sr_3d_interpolate_scanline_sprite_blended(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, uint32_t format)
{
    assert(backbuffer != NULL);
    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);
    assert(n == 2);
    SR_UNUSED(n);
    const sr_3d_sprite_context_t* context = (const sr_3d_sprite_context_t*)data.ptr;
    assert(context != NULL);
    const bool test = (context->depth_mode & SR_3D_DEPTH_TEST_OFF) == 0;
    const bool write = (context->depth_mode & SR_3D_DEPTH_WRITE_OFF) == 0;
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.spans;
    sr_3d_profile_counters.pixels += (uint32_t)width;
    sr_3d_profile_counters.textured += (uint32_t)width;
    if (!test) { sr_3d_profile_counters.untested += (uint32_t)width; }
#endif

    sr_fixed_t u;
    sr_fixed_t u_step;
    const int32_t v = sr_3d_sprite_span(context, width, a, a_step, &u, &u_step);
    const uint8_t* row = context->buffer;
    uint32_t row_bit = 0;
    if (format == SR_3D_SPRITE_BITMAP_MSB) { row_bit = (uint32_t)context->pitch * (uint32_t)v; }
    else { row += context->pitch * v; }
    sr_pixel_t* color_buffer = (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * (size_t)x);

    // Each run: its first column, its end, and whether it tests and writes depth.
    sr_3d_z_buffer_t* z_buffer = context->z_buffer;
    // As in sr_3d_interpolate_scanline_sprite, without depth the depth pointer is never used.
    sr_3d_depth_t* depth_buffer = (sr_3d_depth_t*)color_buffer;
    const int32_t x1 = x + width;
    uint32_t cleared = 0;
    bool runs = false;
    bool run_test = test;
    if (test || write)
    {
        assert(z_buffer != NULL);
        depth_buffer = z_buffer->depth + (size_t)z_buffer->width * (size_t)y + (size_t)x;
        // As the _restoring wrappers do, a staged depth comes out before a test without a write.
        if (!write) { sr_3d_z_buffer_restore_span(z_buffer, y, x, x1); }
        cleared = z_buffer->cleared[y];
        const uint32_t touched = sr_3d_z_buffer_segments(z_buffer, x, x1);
        const uint32_t untouched = touched & ~cleared;
        if (write)
        {
            if (untouched != 0) { sr_3d_z_buffer_clear_segments(z_buffer, y, untouched); }
        }
        else if (untouched == touched)
        {
            // Nothing in front: every pixel passes.
            run_test = false;
        }
        else
        {
            // In runs of segments that have, or haven't, been cleared, tested or not.
            runs = untouched != 0;
        }
    }
    int32_t from = x;
    while (from < x1)
    {
        int32_t end = x1;
        if (runs)
        {
            const int32_t shift = z_buffer->segment_shift;
            run_test = ((cleared >> (from >> shift)) & 1u) != 0;
            end = from;
            do
            {
                end = ((end >> shift) + 1) << shift;
            } while (end < x1 && (((cleared >> (end >> shift)) & 1u) != 0) == run_test);
            if (end > x1) { end = x1; }
        }
        const int32_t skip = from - x;
        sr_pixel_t* const colors = color_buffer + skip;
        sr_3d_depth_t* const depths = depth_buffer + skip;
        const sr_fixed_t from_u = u + skip * u_step;
        if (run_test && write) { sr_3d_sprite_blend_pixels(colors, depths, from, y, end - from, row, row_bit, from_u, u_step, context, format, true, true); }
        else if (run_test) { sr_3d_sprite_blend_pixels(colors, depths, from, y, end - from, row, row_bit, from_u, u_step, context, format, true, false); }
        else if (write) { sr_3d_sprite_blend_pixels(colors, depths, from, y, end - from, row, row_bit, from_u, u_step, context, format, false, true); }
        else { sr_3d_sprite_blend_pixels(colors, depths, from, y, end - from, row, row_bit, from_u, u_step, context, format, false, false); }
        from = end;
    }
}

#define SR_3D_SPRITE_BLENDED_SCANLINE(name, format) \
    static void name(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data) { sr_3d_interpolate_scanline_sprite_blended(backbuffer, x, y, width, n, a, a_step, data, format); }
SR_3D_SPRITE_BLENDED_SCANLINE(sr_3d_interpolate_scanline_sprite_blended_keyed, SR_3D_SPRITE_KEYED)
SR_3D_SPRITE_BLENDED_SCANLINE(sr_3d_interpolate_scanline_sprite_blended_lsb, SR_3D_SPRITE_BITMAP_LSB)
SR_3D_SPRITE_BLENDED_SCANLINE(sr_3d_interpolate_scanline_sprite_blended_msb, SR_3D_SPRITE_BITMAP_MSB)
SR_3D_SPRITE_BLENDED_SCANLINE(sr_3d_interpolate_scanline_sprite_blended_pixmap, SR_3D_SPRITE_PIXMAP)
SR_3D_SPRITE_BLENDED_SCANLINE(sr_3d_interpolate_scanline_sprite_blended_alpha, SR_3D_SPRITE_ALPHA)
#undef SR_3D_SPRITE_BLENDED_SCANLINE

// The blended sprite scanline functions by format: an alpha pixmap's, and any sprite's that
// fades or adds.
static const sr_interpolate_scanline_t sr_3d_sprite_blended_scanlines[SR_3D_SPRITE_FORMATS] = {
    &sr_3d_interpolate_scanline_sprite_blended_keyed, &sr_3d_interpolate_scanline_sprite_blended_lsb, &sr_3d_interpolate_scanline_sprite_blended_msb,
    &sr_3d_interpolate_scanline_sprite_blended_pixmap, &sr_3d_interpolate_scanline_sprite_blended_alpha,
};

// The sprite scanline functions by [depth alone][format][depth_mode], as
// sr_3d_interpolate_scanlines: drawing depth alone (sr_3d_depth_only) without a depth write,
// nothing (NULL). An alpha pixmap's colour is always blended (sr_3d_sprite_blended_scanlines).
static const sr_interpolate_scanline_t sr_3d_sprite_scanlines[2][SR_3D_SPRITE_FORMATS][4] = {
    {
        { &sr_3d_interpolate_scanline_sprite_keyed, &sr_3d_interpolate_scanline_sprite_keyed_no_test, &sr_3d_interpolate_scanline_sprite_keyed_no_write_restoring, &sr_3d_interpolate_scanline_sprite_keyed_no_depth },
        { &sr_3d_interpolate_scanline_sprite_lsb, &sr_3d_interpolate_scanline_sprite_lsb_no_test, &sr_3d_interpolate_scanline_sprite_lsb_no_write_restoring, &sr_3d_interpolate_scanline_sprite_lsb_no_depth },
        { &sr_3d_interpolate_scanline_sprite_msb, &sr_3d_interpolate_scanline_sprite_msb_no_test, &sr_3d_interpolate_scanline_sprite_msb_no_write_restoring, &sr_3d_interpolate_scanline_sprite_msb_no_depth },
        { &sr_3d_interpolate_scanline_sprite_pixmap, &sr_3d_interpolate_scanline_sprite_pixmap_no_test, &sr_3d_interpolate_scanline_sprite_pixmap_no_write_restoring, &sr_3d_interpolate_scanline_sprite_pixmap_no_depth },
        { NULL, NULL, NULL, NULL },
    },
    {
        { &sr_3d_interpolate_scanline_sprite_depth_keyed, &sr_3d_interpolate_scanline_sprite_depth_keyed_no_test, NULL, NULL },
        { &sr_3d_interpolate_scanline_sprite_depth_lsb, &sr_3d_interpolate_scanline_sprite_depth_lsb_no_test, NULL, NULL },
        { &sr_3d_interpolate_scanline_sprite_depth_msb, &sr_3d_interpolate_scanline_sprite_depth_msb_no_test, NULL, NULL },
        { &sr_3d_interpolate_scanline_sprite_depth_pixmap, &sr_3d_interpolate_scanline_sprite_depth_pixmap_no_test, NULL, NULL },
        { &sr_3d_interpolate_scanline_sprite_depth_alpha, &sr_3d_interpolate_scanline_sprite_depth_alpha_no_test, NULL, NULL },
    },
};

#if SR_3D_PROFILE_COUNTERS
sr_3d_profile_counters_t sr_3d_profile_counters;

void sr_3d_profile_counters_reset(void)
{
    memset(&sr_3d_profile_counters, 0, sizeof(sr_3d_profile_counters));
}
#endif

#if SR_3D_PROFILE
sr_3d_profile_stage_t sr_3d_profile_stage = sr_3d_profile_full;
uint32_t sr_3d_profile_written;

// The rasterize stage's scanline function: nothing, so that the stage times the rasterizer.
static void sr_3d_interpolate_scanline_none(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(backbuffer); SR_UNUSED(x); SR_UNUSED(y); SR_UNUSED(width); SR_UNUSED(n); SR_UNUSED(a); SR_UNUSED(a_step); SR_UNUSED(data);
}

#endif

void sr_3d_perspective_init(sr_3d_projection_t* projection, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far)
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
    projection->type = SR_3D_PROJECTION_PERSPECTIVE;
    projection->depth_scale = 0;
}

void sr_3d_orthographic_init(sr_3d_projection_t* projection, sr_fixed_t width, sr_fixed_t height, sr_fixed_t near, sr_fixed_t far)
{
    assert(projection != NULL);
    assert(width > 0 && height > 0);
    assert(near >= 0);
    assert(far - near >= SR_FIXED_1 / 64);

    projection->x_scale = width / 2;
    projection->y_scale = height / 2;
    assert(projection->x_scale > 0 && projection->y_scale > 0);
    projection->near = near;
    projection->far = far;
    projection->type = SR_3D_PROJECTION_ORTHOGRAPHIC;
    // The near plane's depth is the nearest the z-buffer holds, the far plane's 0 (see
    // sr_3d_camera_project_point).
    const uint32_t depth_scale = ((uint32_t)SR_3D_DEPTH_MAX << 16) / (uint32_t)(far - near);
    assert(depth_scale > 0 && depth_scale <= (uint32_t)INT32_MAX);
    projection->depth_scale = (sr_fixed_t)depth_scale;
}

static inline sr_fixed_t sr_3d_projected_clamp(int64_t n)
{
    if (n > SR_3D_PROJECTED_MAX) { n = SR_3D_PROJECTED_MAX; }
    if (n < -SR_3D_PROJECTED_MAX) { n = -SR_3D_PROJECTED_MAX; }
    return (sr_fixed_t)n;
}

// scale * coordinate / w, plus the viewport centre, as a multiply by the scaled 1/z
// (2^(SR_FIXED_SHIFT * 2 + SR_3D_ONE_OVER_Z_SHIFT) / w) rather than a second division.
// A product that doesn't fit the 32-bit multiply is far off-screen, and takes the division.
static inline sr_fixed_t sr_3d_project_coordinate(sr_fixed_t scale, sr_fixed_t coordinate, int64_t w, sr_fixed_t one_over_z, sr_fixed_t centre)
{
    const int64_t product = (int64_t)scale * coordinate;
    const int64_t n = product >> SR_FIXED_SHIFT;
    if (n < INT32_MIN || n > INT32_MAX)
    {
        return sr_3d_projected_clamp(product / w + centre);
    }
    const int32_t shift = SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT;
    return sr_3d_projected_clamp((((int64_t)(int32_t)n * one_over_z + ((int64_t)1 << (shift - 1))) >> shift) + centre);
}

// Projects a view-space point to { viewport x, viewport y, 1/z scaled by SR_3D_ONE_OVER_Z_SHIFT }.
// 1/z comes from a single division by w at the full precision, and x and y are multiplied
// by it. A reciprocal of w with only SR_FIXED_SHIFT bits is cheaper, but its rounding
// moves a vertex by up to a pixel at z = 5 (several pixels further out), differently at
// each depth, so that vertices wobble as a mesh turns, and it leaves the 1/z used for
// depth just as coarse. Multiplying by the scaled 1/z keeps x and y within a hundredth
// of a pixel of a full division out to z = 100, with one 64-bit division per vertex
// rather than one each for x, y and 1/z.
// result may be the same array as point. scale_x and scale_y are the viewport pixels per
// unit of x / w and y / w (sr_3d_camera_scale_x, sr_3d_camera_scale_y), worked out once by the caller.
//
// Orthographic (a constant in the vertex loops, which have a copy each way), w is 1 and the
// third value is the depth spread evenly from 0 at the far plane to SR_3D_DEPTH_MAX's at the near
// one (projection.depth_scale), 0 beyond the far plane. It is linear in view space and on the
// screen alike, so it is interpolated, tested and offset as 1/z is; attributes aren't divided by
// it (sr_3d_emit_submesh_affine).
static SR_ALWAYS_INLINE bool sr_3d_camera_orthographic(const sr_3d_camera_t* camera) { return camera->projection.type == SR_3D_PROJECTION_ORTHOGRAPHIC; }
static SR_ALWAYS_INLINE sr_fixed_t sr_3d_camera_scale_x(const sr_3d_camera_t* camera, bool orthographic)
{
    return SR_NEVER_TAKEN(orthographic) ? SR_FIXED_DIV(camera->half_width, camera->projection.x_scale) : SR_FIXED_MUL(camera->projection.x_scale, camera->half_width);
}
static SR_ALWAYS_INLINE sr_fixed_t sr_3d_camera_scale_y(const sr_3d_camera_t* camera, bool orthographic)
{
    return SR_NEVER_TAKEN(orthographic) ? SR_FIXED_DIV(camera->half_height, camera->projection.y_scale) : SR_FIXED_MUL(camera->projection.y_scale, camera->half_height);
}

static SR_ALWAYS_INLINE void sr_3d_camera_project_point(sr_fixed_t* result, const sr_3d_camera_t* camera, sr_fixed_t scale_x, sr_fixed_t scale_y, const sr_fixed_t* point, bool orthographic)
{
    sr_fixed_t point_x = point[0];
    sr_fixed_t point_y = point[1];
    if (SR_NEVER_TAKEN(orthographic))
    {
        const sr_3d_projection_t* projection = &camera->projection;
        // From the far plane in, at most to the near plane: a vertex behind that is never
        // projected and one clipped against it is on it. Both planes are at 0 or in front, so
        // each sum and difference fits, and the product is at most SR_3D_DEPTH_MAX << 16
        // (SR_3D_ORTHOGRAPHIC_DEPTH_SHIFT).
        const sr_fixed_t far = projection->far;
        const sr_fixed_t z = point[2];
        const uint32_t in = z <= -far ? 0u : z >= -projection->near ? (uint32_t)(far - projection->near) : (uint32_t)(far + z);
        const int64_t round = (int64_t)1 << (SR_FIXED_SHIFT - 1);
        result[0] = sr_3d_projected_clamp((((int64_t)scale_x * point_x + round) >> SR_FIXED_SHIFT) + camera->half_width);
        // View-space +y is up, and screen y grows downwards
        result[1] = sr_3d_projected_clamp((((int64_t)-scale_y * point_y + round) >> SR_FIXED_SHIFT) + camera->half_height);
        result[2] = (sr_fixed_t)((in * (uint32_t)projection->depth_scale) >> SR_3D_ORTHOGRAPHIC_DEPTH_SHIFT);
        return;
    }
    int64_t w = -(int64_t)point[2];
    assert(w != 0);
    if (w == 0) { w = 1; }

    sr_fixed_t one_over_z = sr_3d_projected_clamp(((int64_t)1 << (SR_FIXED_SHIFT * 2 + SR_3D_ONE_OVER_Z_SHIFT)) / w);
    result[0] = sr_3d_project_coordinate(scale_x, point_x, w, one_over_z, camera->half_width);
    // View-space +y is up, and screen y grows downwards
    result[1] = sr_3d_project_coordinate(-scale_y, point_y, w, one_over_z, camera->half_height);
    result[2] = one_over_z;
}

// The transform functions are written out in full rather than as loops over rows and
// columns, so that they come out straight-line whatever the compiler unrolls, but for
// sr_3d_transform_multiply().

// A row of a transform's linear part times a vector, rounded to nearest, from 64-bit
// products (each term would otherwise be truncated on its own).
static inline sr_fixed_t sr_3d_transform_row(const sr_fixed_t* row, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    int64_t sum = (int64_t)row[0] * x + (int64_t)row[1] * y + (int64_t)row[2] * z;
    return (sr_fixed_t)((sum + ((int64_t)1 << (SR_FIXED_SHIFT - 1))) >> SR_FIXED_SHIFT);
}

void sr_3d_transform_identity(sr_3d_transform_t* transform)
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

// A row of a linear part times another, rounded as sr_3d_transform_row() does. A function of its
// own, with a loop: written out in sr_3d_transform_multiply(), GCC keeps nearly every product on
// the ESP32's stack, which took twice as long.
static SR_NOINLINE void sr_3d_transform_multiply_row(sr_fixed_t* result, const sr_fixed_t* row, const sr_fixed_t (*m)[3])
{
    for (int32_t i = 0; i < 3; ++i) { result[i] = sr_3d_transform_row(row, m[0][i], m[1][i], m[2][i]); }
}

void sr_3d_transform_multiply(sr_3d_transform_t* result, const sr_3d_transform_t* a, const sr_3d_transform_t* b)
{
    assert(result != NULL);
    assert(a != NULL);
    assert(b != NULL);

    // Into a copy: result may be a or b.
    const sr_fixed_t (*am)[3] = a->m;
    const sr_fixed_t (*bm)[3] = b->m;
    sr_3d_transform_t r;
    sr_3d_transform_multiply_row(r.m[0], am[0], bm);
    sr_3d_transform_multiply_row(r.m[1], am[1], bm);
    sr_3d_transform_multiply_row(r.m[2], am[2], bm);
    r.t[0] = sr_3d_transform_row(am[0], b->t[0], b->t[1], b->t[2]) + a->t[0];
    r.t[1] = sr_3d_transform_row(am[1], b->t[0], b->t[1], b->t[2]) + a->t[1];
    r.t[2] = sr_3d_transform_row(am[2], b->t[0], b->t[1], b->t[2]) + a->t[2];
    *result = r;
}

void sr_3d_transform_translate(sr_3d_transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    assert(transform != NULL);

    transform->t[0] += sr_3d_transform_row(transform->m[0], x, y, z);
    transform->t[1] += sr_3d_transform_row(transform->m[1], x, y, z);
    transform->t[2] += sr_3d_transform_row(transform->m[2], x, y, z);
}

// a0 * b0 + a1 * b1, rounded to nearest as sr_3d_transform_row is.
static inline sr_fixed_t sr_3d_fixed_dot2(sr_fixed_t a0, sr_fixed_t a1, sr_fixed_t b0, sr_fixed_t b1)
{
    int64_t sum = (int64_t)a0 * b0 + (int64_t)a1 * b1;
    return (sr_fixed_t)((sum + ((int64_t)1 << (SR_FIXED_SHIFT - 1))) >> SR_FIXED_SHIFT);
}

// Multiplies the linear part on the right by a rotation in the plane of axes a and b,
// turning a towards b: column a becomes cos * a + sin * b, column b -sin * a + cos * b.
static inline void sr_3d_transform_rotate_row(sr_fixed_t* row, int32_t a, int32_t b, sr_fixed_t sina, sr_fixed_t cosa)
{
    const sr_fixed_t ma = row[a];
    const sr_fixed_t mb = row[b];
    row[a] = sr_3d_fixed_dot2(ma, mb, cosa, sina);
    row[b] = sr_3d_fixed_dot2(ma, mb, -sina, cosa);
}

static inline void sr_3d_transform_rotate_plane(sr_3d_transform_t* transform, int32_t a, int32_t b, sr_fixed_t sina, sr_fixed_t cosa)
{
    assert(transform != NULL);

    sr_3d_transform_rotate_row(transform->m[0], a, b, sina, cosa);
    sr_3d_transform_rotate_row(transform->m[1], a, b, sina, cosa);
    sr_3d_transform_rotate_row(transform->m[2], a, b, sina, cosa);
}

void sr_3d_transform_rotate_x(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { sr_3d_transform_rotate_plane(transform, 1, 2, sina, cosa); }
void sr_3d_transform_rotate_y(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { sr_3d_transform_rotate_plane(transform, 2, 0, sina, cosa); }
void sr_3d_transform_rotate_z(sr_3d_transform_t* transform, sr_fixed_t sina, sr_fixed_t cosa) { sr_3d_transform_rotate_plane(transform, 0, 1, sina, cosa); }

void sr_3d_transform_scale(sr_3d_transform_t* transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    assert(transform != NULL);
    assert(x != 0 && y != 0 && z != 0);

    sr_fixed_t (*m)[3] = transform->m;
    m[0][0] = SR_FIXED_MUL(m[0][0], x); m[0][1] = SR_FIXED_MUL(m[0][1], y); m[0][2] = SR_FIXED_MUL(m[0][2], z);
    m[1][0] = SR_FIXED_MUL(m[1][0], x); m[1][1] = SR_FIXED_MUL(m[1][1], y); m[1][2] = SR_FIXED_MUL(m[1][2], z);
    m[2][0] = SR_FIXED_MUL(m[2][0], x); m[2][1] = SR_FIXED_MUL(m[2][1], y); m[2][2] = SR_FIXED_MUL(m[2][2], z);
}

void sr_3d_transform_point(sr_fixed_t* result, const sr_3d_transform_t* transform, const sr_fixed_t* point)
{
    assert(result != NULL);
    assert(transform != NULL);
    assert(point != NULL);

    const sr_fixed_t x = point[0];
    const sr_fixed_t y = point[1];
    const sr_fixed_t z = point[2];
    result[0] = sr_3d_transform_row(transform->m[0], x, y, z) + transform->t[0];
    result[1] = sr_3d_transform_row(transform->m[1], x, y, z) + transform->t[1];
    result[2] = sr_3d_transform_row(transform->m[2], x, y, z) + transform->t[2];
}

void sr_3d_transform_direction(sr_fixed_t* result, const sr_3d_transform_t* transform, const sr_fixed_t* direction)
{
    assert(result != NULL);
    assert(transform != NULL);
    assert(direction != NULL);

    const sr_fixed_t x = direction[0];
    const sr_fixed_t y = direction[1];
    const sr_fixed_t z = direction[2];
    result[0] = sr_3d_transform_row(transform->m[0], x, y, z);
    result[1] = sr_3d_transform_row(transform->m[1], x, y, z);
    result[2] = sr_3d_transform_row(transform->m[2], x, y, z);
}

// A sum of products with a 2.30 factor back to the other factor's format, rounded to nearest:
// 2.30 values (4.60, in 64 bits) back to 2.30, or sr_fixed_t ones back to sr_fixed_t.
static inline int32_t sr_3d_quaternion_round(int64_t sum)
{
    return (int32_t)((sum + ((int64_t)1 << (SR_3D_QUATERNION_SHIFT - 1))) >> SR_3D_QUATERNION_SHIFT);
}

// The quaternion functions take 32-bit values and multiply them 32 by 32 bits into 64: a
// product of a 64-bit value costs the Xtensa four multiplies, not two.

// Brings q of nearly unit length back to it with a step of Newton's method for 1 / sqrt(|q|^2)
// from 1: q times (3 - |q|^2) / 2. An error e in |q|^2 becomes about 3/4 e^2, so a quaternion
// that rounding has moved a few units from unit length takes one step.
static void sr_3d_quaternion_renormalize(sr_3d_quaternion_t* q)
{
    const int32_t length2 = sr_3d_quaternion_round((int64_t)q->x * q->x + (int64_t)q->y * q->y + (int64_t)q->z * q->z + (int64_t)q->w * q->w);
    const int32_t scale = SR_3D_QUATERNION_ONE + (SR_3D_QUATERNION_ONE - length2) / 2;
    q->x = sr_3d_quaternion_round((int64_t)q->x * scale);
    q->y = sr_3d_quaternion_round((int64_t)q->y * scale);
    q->z = sr_3d_quaternion_round((int64_t)q->z * scale);
    q->w = sr_3d_quaternion_round((int64_t)q->w * scale);
}

// |v|, which an unsigned value holds even for INT32_MIN.
static inline uint32_t sr_3d_magnitude(int32_t v)
{
    return v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
}

// Sets q to (x, y, z, w) scaled to unit length, or to the identity if they are all 0. Scaling
// by a power of two, which doesn't change the direction, brings the largest to [2^29, 2^30),
// so |q|^2 is from 1/4 to 4. sr_maths_reciprocal_sqrt() then takes it to within about 1/1000 of
// unit length, and two steps of Newton's method to within rounding.
static void sr_3d_quaternion_unit(sr_3d_quaternion_t* q, int32_t x, int32_t y, int32_t z, int32_t w)
{
    // Tested before the magnitudes are taken: testing them instead lets GCC turn each
    // magnitude into a branch, where the Xtensa has an abs instruction.
    if ((x | y | z | w) == 0)
    {
        q->x = 0;
        q->y = 0;
        q->z = 0;
        q->w = SR_3D_QUATERNION_ONE;
        return;
    }
    // The largest has the highest bit of them all.
    const uint32_t bits = sr_3d_magnitude(x) | sr_3d_magnitude(y) | sr_3d_magnitude(z) | sr_3d_magnitude(w);
    const int32_t shift = (int32_t)SR_CLZ32(bits) - 2;
    if (shift >= 0)
    {
        const int32_t up = (int32_t)1 << shift;
        x *= up; y *= up; z *= up; w *= up;
    }
    else
    {
        x >>= -shift; y >>= -shift; z >>= -shift; w >>= -shift;
    }
    // |q|^2 in sr_fixed_t, rounded, for its reciprocal square root.
    const int32_t to_fixed = 2 * SR_3D_QUATERNION_SHIFT - SR_FIXED_SHIFT;
    const int64_t length2 = (int64_t)x * x + (int64_t)y * y + (int64_t)z * z + (int64_t)w * w;
    const sr_fixed_t scale = sr_maths_reciprocal_sqrt((sr_fixed_t)((length2 + ((int64_t)1 << (to_fixed - 1))) >> to_fixed));
    const int64_t half = (int64_t)1 << (SR_FIXED_SHIFT - 1);
    q->x = (int32_t)(((int64_t)x * scale + half) >> SR_FIXED_SHIFT);
    q->y = (int32_t)(((int64_t)y * scale + half) >> SR_FIXED_SHIFT);
    q->z = (int32_t)(((int64_t)z * scale + half) >> SR_FIXED_SHIFT);
    q->w = (int32_t)(((int64_t)w * scale + half) >> SR_FIXED_SHIFT);
    sr_3d_quaternion_renormalize(q);
    sr_3d_quaternion_renormalize(q);
}

void sr_3d_quaternion_rotation(sr_3d_quaternion_t* q, sr_fixed_t degrees, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    assert(q != NULL);

    // From the whole angle's sine and cosine, not the half angle's: the matrix made from the
    // quaternion works them back out, and the half angle's, rounded to sr_fixed_t, would make
    // it about twice as far out. (axis sin a, 1 + cos a) is the quaternion times 2 cos a/2, and
    // (axis (1 - cos a), sin a) it times 2 sin a/2, so either one, brought to unit length, is
    // it: the first is short near 180 degrees and the second near 0, so cos a picks. Both are
    // halved in 2.30, as 1 + cos a reaches 2.
    sr_fixed_t angle = degrees % SR_FIXED_360;
    if (angle < 0) { angle += SR_FIXED_360; }
    sr_fixed_t sina, cosa;
    sr_maths_trig(angle, &sina, &cosa);
    const sr_fixed_t sine_part = cosa >= 0 ? sina : SR_FIXED_1 - cosa;
    const sr_fixed_t cosine_part = cosa >= 0 ? SR_FIXED_1 + cosa : sina;
    sr_3d_quaternion_t axis;
    sr_3d_quaternion_unit(&axis, x, y, z, 0);
    const int32_t to_half = SR_FIXED_SHIFT + 1;
    const int64_t half_unit = (int64_t)1 << (to_half - 1);
    sr_3d_quaternion_unit(q,
        (int32_t)(((int64_t)axis.x * sine_part + half_unit) >> to_half),
        (int32_t)(((int64_t)axis.y * sine_part + half_unit) >> to_half),
        (int32_t)(((int64_t)axis.z * sine_part + half_unit) >> to_half),
        cosine_part * ((int32_t)1 << (SR_3D_QUATERNION_SHIFT - SR_FIXED_SHIFT - 1)));
}

void sr_3d_quaternion_multiply(sr_3d_quaternion_t* result, const sr_3d_quaternion_t* a, const sr_3d_quaternion_t* b)
{
    assert(result != NULL);
    assert(a != NULL);
    assert(b != NULL);

    // Into a copy: result may be a or b.
    sr_3d_quaternion_t q;
    q.x = sr_3d_quaternion_round((int64_t)a->w * b->x + (int64_t)a->x * b->w + (int64_t)a->y * b->z - (int64_t)a->z * b->y);
    q.y = sr_3d_quaternion_round((int64_t)a->w * b->y - (int64_t)a->x * b->z + (int64_t)a->y * b->w + (int64_t)a->z * b->x);
    q.z = sr_3d_quaternion_round((int64_t)a->w * b->z + (int64_t)a->x * b->y - (int64_t)a->y * b->x + (int64_t)a->z * b->w);
    q.w = sr_3d_quaternion_round((int64_t)a->w * b->w - (int64_t)a->x * b->x - (int64_t)a->y * b->y - (int64_t)a->z * b->z);
    sr_3d_quaternion_renormalize(&q);
    *result = q;
}

void sr_3d_quaternion_interpolate(sr_3d_quaternion_t* result, const sr_3d_quaternion_t* a, const sr_3d_quaternion_t* b, sr_fixed_t f)
{
    assert(result != NULL);
    assert(a != NULL);
    assert(b != NULL);
    assert(f >= 0 && f <= SR_FIXED_1);

    // The short way round is towards whichever of b and -b is nearer a. Their members then
    // differ by at most sqrt(2), and the blend is at least 1 / sqrt(2) long.
    const int64_t dot = (int64_t)a->x * b->x + (int64_t)a->y * b->y + (int64_t)a->z * b->z + (int64_t)a->w * b->w;
    sr_3d_quaternion_t c = *b;
    if (dot < 0) { c.x = -c.x; c.y = -c.y; c.z = -c.z; c.w = -c.w; }
    sr_3d_quaternion_unit(result,
        a->x + (int32_t)(((int64_t)(c.x - a->x) * f) >> SR_FIXED_SHIFT),
        a->y + (int32_t)(((int64_t)(c.y - a->y) * f) >> SR_FIXED_SHIFT),
        a->z + (int32_t)(((int64_t)(c.z - a->z) * f) >> SR_FIXED_SHIFT),
        a->w + (int32_t)(((int64_t)(c.w - a->w) * f) >> SR_FIXED_SHIFT));
}

void sr_3d_quaternion_normalize(sr_3d_quaternion_t* q)
{
    assert(q != NULL);

    sr_3d_quaternion_unit(q, q->x, q->y, q->z, q->w);
}

// A row of a transform's linear part times a rotation matrix in 2.30, r[row][column], with each
// entry rounded once.
static inline void sr_3d_transform_row_times_rotation(sr_fixed_t* row, const int32_t (*r)[3])
{
    const sr_fixed_t m0 = row[0];
    const sr_fixed_t m1 = row[1];
    const sr_fixed_t m2 = row[2];
    row[0] = sr_3d_quaternion_round((int64_t)m0 * r[0][0] + (int64_t)m1 * r[1][0] + (int64_t)m2 * r[2][0]);
    row[1] = sr_3d_quaternion_round((int64_t)m0 * r[0][1] + (int64_t)m1 * r[1][1] + (int64_t)m2 * r[2][1]);
    row[2] = sr_3d_quaternion_round((int64_t)m0 * r[0][2] + (int64_t)m1 * r[1][2] + (int64_t)m2 * r[2][2]);
}

// The rotation q is as a matrix in 2.30, r[row][column], each entry worked out in 4.60 and
// rounded once.
static void sr_3d_quaternion_matrix(const sr_3d_quaternion_t* q, int32_t (*r)[3])
{
    const int32_t x = q->x;
    const int32_t y = q->y;
    const int32_t z = q->z;
    const int32_t w = q->w;
    const int64_t xx = (int64_t)x * x, yy = (int64_t)y * y, zz = (int64_t)z * z;
    const int64_t xy = (int64_t)x * y, xz = (int64_t)x * z, yz = (int64_t)y * z;
    const int64_t wx = (int64_t)w * x, wy = (int64_t)w * y, wz = (int64_t)w * z;
    const int64_t one = (int64_t)1 << (2 * SR_3D_QUATERNION_SHIFT);
    r[0][0] = sr_3d_quaternion_round(one - 2 * (yy + zz)); r[0][1] = sr_3d_quaternion_round(2 * (xy - wz)); r[0][2] = sr_3d_quaternion_round(2 * (xz + wy));
    r[1][0] = sr_3d_quaternion_round(2 * (xy + wz)); r[1][1] = sr_3d_quaternion_round(one - 2 * (xx + zz)); r[1][2] = sr_3d_quaternion_round(2 * (yz - wx));
    r[2][0] = sr_3d_quaternion_round(2 * (xz - wy)); r[2][1] = sr_3d_quaternion_round(2 * (yz + wx)); r[2][2] = sr_3d_quaternion_round(one - 2 * (xx + yy));
}

void sr_3d_transform_rotate(sr_3d_transform_t* transform, const sr_3d_quaternion_t* q)
{
    assert(transform != NULL);
    assert(q != NULL);

    int32_t r[3][3];
    sr_3d_quaternion_matrix(q, r);
    sr_3d_transform_row_times_rotation(transform->m[0], (const int32_t (*)[3])r);
    sr_3d_transform_row_times_rotation(transform->m[1], (const int32_t (*)[3])r);
    sr_3d_transform_row_times_rotation(transform->m[2], (const int32_t (*)[3])r);
}

void sr_3d_transform_from_placement(sr_3d_transform_t* transform, const sr_3d_placement_t* placement)
{
    assert(transform != NULL);
    assert(placement != NULL);
    const sr_fixed_t* scale = placement->scale;
    assert(scale[0] != 0 && scale[1] != 0 && scale[2] != 0);

    // The rotation's columns times the scale: the rotation in 2.30 times sr_fixed_t, rounded
    // once to sr_fixed_t.
    int32_t r[3][3];
    sr_3d_quaternion_matrix(&placement->rotation, r);
    sr_fixed_t (*m)[3] = transform->m;
    m[0][0] = sr_3d_quaternion_round((int64_t)r[0][0] * scale[0]); m[0][1] = sr_3d_quaternion_round((int64_t)r[0][1] * scale[1]); m[0][2] = sr_3d_quaternion_round((int64_t)r[0][2] * scale[2]);
    m[1][0] = sr_3d_quaternion_round((int64_t)r[1][0] * scale[0]); m[1][1] = sr_3d_quaternion_round((int64_t)r[1][1] * scale[1]); m[1][2] = sr_3d_quaternion_round((int64_t)r[1][2] * scale[2]);
    m[2][0] = sr_3d_quaternion_round((int64_t)r[2][0] * scale[0]); m[2][1] = sr_3d_quaternion_round((int64_t)r[2][1] * scale[1]); m[2][2] = sr_3d_quaternion_round((int64_t)r[2][2] * scale[2]);
    transform->t[0] = placement->position[0];
    transform->t[1] = placement->position[1];
    transform->t[2] = placement->position[2];
}

void sr_3d_linear_interpolate(sr_fixed_t* result, const sr_fixed_t* a, const sr_fixed_t* b, sr_fixed_t f, uint32_t count)
{
    assert(count == 0 || (result != NULL && a != NULL && b != NULL));
    // Each entry is read before it is written, so result may be a or b.
    for (uint32_t i = 0; i < count; ++i)
    {
        result[i] = a[i] + (sr_fixed_t)((((int64_t)b[i] - (int64_t)a[i]) * (int64_t)f) >> SR_FIXED_SHIFT);
    }
}

// a x b for unit vectors in 2.30 (a quaternion's x, y and z), in 2.30.
static void sr_3d_cross_unit(sr_3d_quaternion_t* result, const sr_3d_quaternion_t* a, const sr_3d_quaternion_t* b)
{
    result->x = sr_3d_quaternion_round((int64_t)a->y * b->z - (int64_t)a->z * b->y);
    result->y = sr_3d_quaternion_round((int64_t)a->z * b->x - (int64_t)a->x * b->z);
    result->z = sr_3d_quaternion_round((int64_t)a->x * b->y - (int64_t)a->y * b->x);
    result->w = 0;
}

// A 2.30 value to sr_fixed_t, rounded.
static inline sr_fixed_t sr_3d_unit_to_fixed(int32_t v)
{
    const int32_t shift = SR_3D_QUATERNION_SHIFT - SR_FIXED_SHIFT;
    return (v + ((int32_t)1 << (shift - 1))) >> shift;
}

void sr_3d_transform_look_at(sr_3d_transform_t* transform, const sr_fixed_t* eye, const sr_fixed_t* target, const sr_fixed_t* up)
{
    assert(transform != NULL);
    assert(eye != NULL);
    assert(target != NULL);
    assert(up != NULL);
    assert(eye[0] != target[0] || eye[1] != target[1] || eye[2] != target[2]);

    // Its axes, each brought to unit length in 2.30 (as a quaternion with w 0, which takes any
    // length): back (+z) from target to eye, right (+x) at right angles to up and back, and
    // its own up (+y) at right angles to both, which needs no normalising.
    sr_3d_quaternion_t back, up_hint, right, own_up;
    sr_3d_quaternion_unit(&back, eye[0] - target[0], eye[1] - target[1], eye[2] - target[2], 0);
    sr_3d_quaternion_unit(&up_hint, up[0], up[1], up[2], 0);
    sr_3d_cross_unit(&right, &up_hint, &back);
    assert(right.x != 0 || right.y != 0 || right.z != 0);
    sr_3d_quaternion_unit(&right, right.x, right.y, right.z, 0);
    sr_3d_cross_unit(&own_up, &back, &right);
    sr_fixed_t (*m)[3] = transform->m;
    m[0][0] = sr_3d_unit_to_fixed(right.x); m[0][1] = sr_3d_unit_to_fixed(own_up.x); m[0][2] = sr_3d_unit_to_fixed(back.x);
    m[1][0] = sr_3d_unit_to_fixed(right.y); m[1][1] = sr_3d_unit_to_fixed(own_up.y); m[1][2] = sr_3d_unit_to_fixed(back.y);
    m[2][0] = sr_3d_unit_to_fixed(right.z); m[2][1] = sr_3d_unit_to_fixed(own_up.z); m[2][2] = sr_3d_unit_to_fixed(back.z);
    transform->t[0] = eye[0];
    transform->t[1] = eye[1];
    transform->t[2] = eye[2];
}

// A stored position coordinate in fixed point, less the centre: rounded down, or up, where the
// range's steps are finer than fixed point's.
static inline sr_fixed_t sr_3d_position_to_fixed(int32_t q, int32_t range_log2, bool round_up)
{
    const int32_t shift = 15 - SR_FIXED_SHIFT - range_log2;
    if (shift <= 0) { return q * (1 << -shift); }
    return round_up ? -((-q) >> shift) : q >> shift;
}

// A skin vertex's weight from 0 to 255 as 0 to 256, so that blends shift rather than divide:
// 255 is the second bone alone.
static SR_ALWAYS_INLINE int32_t sr_3d_skin_weight(uint32_t weight)
{
    return (int32_t)((weight * 257 + 128) >> 8);
}

// A bone's transform in one of a skin's key frames: its rotation in 2.30, its translation in
// the positions' steps and its scale as stored.
static int32_t sr_3d_skin_key(const sr_3d_skin_t* skin, uint32_t frame, uint32_t bone, sr_3d_quaternion_t* rotation, int32_t* translation)
{
    const int16_t* key = &skin->frames[(frame * skin->bones_count + bone) * SR_3D_SKIN_BONE_SIZE];
    const int32_t up = (int32_t)1 << (SR_3D_QUATERNION_SHIFT - SR_3D_SKIN_ROTATION_SHIFT);
    rotation->x = key[0] * up;
    rotation->y = key[1] * up;
    rotation->z = key[2] * up;
    rotation->w = key[3] * up;
    translation[0] = key[4];
    translation[1] = key[5];
    translation[2] = key[6];
    return key[7];
}

// A bone's transform in a pose, as sr_3d_skin_bone_transform() gives it, in two parts: the
// rotation and translation, set in transform, and the scale, returned, which applies first.
static sr_fixed_t sr_3d_skin_bone(const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, uint32_t bone, sr_3d_transform_t* transform)
{
    const sr_3d_skin_t* skin = mesh->skin;
    assert(skin != NULL);
    assert(bone < skin->bones_count);
    assert(mesh->positions_range_log2 >= -16 && mesh->positions_range_log2 <= 15);

    uint32_t frame = 0;
    uint32_t next_frame = 0;
    sr_fixed_t blend = 0;
    if (pose != NULL)
    {
        assert(pose->frame < skin->frames_count);
        assert(pose->next_frame < skin->frames_count);
        assert(pose->blend >= 0 && pose->blend <= SR_FIXED_1);
        frame = pose->frame;
        next_frame = pose->next_frame;
        blend = pose->blend;
    }
    sr_3d_quaternion_t rotation;
    int32_t key[3];
    const int32_t key_scale = sr_3d_skin_key(skin, frame, bone, &rotation, key);
    assert(key_scale > 0);
    // The translation in the positions' steps and the scale, each with SR_FIXED_SHIFT more
    // fraction bits, blended at the pose's full precision; the rotation blended the short way
    // round, which brings it to unit length, or a stored one, rounded to 14 bits, brought back
    // to it.
    int64_t translation[3] = { (int64_t)key[0] * SR_FIXED_1, (int64_t)key[1] * SR_FIXED_1, (int64_t)key[2] * SR_FIXED_1 };
    int64_t scale = (int64_t)key_scale * SR_FIXED_1;
    if (blend != 0 && next_frame != frame)
    {
        sr_3d_quaternion_t next_rotation;
        int32_t next_key[3];
        const int32_t next_scale = sr_3d_skin_key(skin, next_frame, bone, &next_rotation, next_key);
        assert(next_scale > 0);
        sr_3d_quaternion_interpolate(&rotation, &rotation, &next_rotation, blend);
        for (int32_t i = 0; i < 3; ++i) { translation[i] += (int64_t)(next_key[i] - key[i]) * blend; }
        scale += (int64_t)(next_scale - key_scale) * blend;
    }
    else
    {
        sr_3d_quaternion_renormalize(&rotation);
    }
    // A step is 2^range_log2 / 32768: down by 15 - range_log2, from 0 to 31, rounded to nearest.
    const int32_t shift = 15 - mesh->positions_range_log2;
    const int64_t half = shift > 0 ? (int64_t)1 << (shift - 1) : 0;
    sr_3d_transform_identity(transform);
    for (int32_t i = 0; i < 3; ++i) { transform->t[i] = (sr_fixed_t)((translation[i] + half) >> shift); }
    sr_3d_transform_rotate(transform, &rotation);
    // The scale down from SR_3D_SKIN_SCALE_SHIFT + SR_FIXED_SHIFT fraction bits to SR_FIXED_SHIFT.
    return (sr_fixed_t)((scale + ((int64_t)1 << (SR_3D_SKIN_SCALE_SHIFT - 1))) >> SR_3D_SKIN_SCALE_SHIFT);
}

// A transform's linear part times a uniform scale, which applies first.
static void sr_3d_transform_scale_linear(sr_3d_transform_t* transform, sr_fixed_t scale)
{
    for (int32_t row = 0; row < 3; ++row)
    {
        for (int32_t column = 0; column < 3; ++column)
        {
            transform->m[row][column] = (sr_fixed_t)(((int64_t)transform->m[row][column] * scale + (SR_FIXED_1 / 2)) >> SR_FIXED_SHIFT);
        }
    }
}

void sr_3d_skin_bone_transform(const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, uint32_t bone, sr_3d_transform_t* transform)
{
    assert(mesh != NULL);
    assert(transform != NULL);
    assert(mesh->skin != NULL);
    sr_3d_transform_scale_linear(transform, sr_3d_skin_bone(mesh, pose, bone, transform));
}

// sr_3d_mesh_compute_extents for a mesh with a skin: every vertex posed in every key frame, a
// bone at a time so that each bone's transform is worked out once a frame (and a blended
// vertex's second bone for it), blended as sr_3d_transform_positions blends.
static void sr_3d_skin_compute_extents(sr_3d_mesh_t* mesh)
{
    const sr_3d_skin_t* skin = mesh->skin;
    assert(skin->frames_count >= 1 && skin->bones_count >= 1);
    const int32_t n = mesh->positions_range_log2;
    const sr_fixed_t* c = mesh->positions_center;
    sr_fixed_t extents[3] = { 0, 0, 0 };
    for (uint32_t frame = 0; frame < skin->frames_count; ++frame)
    {
        const sr_3d_pose_t pose = { (uint16_t)frame, (uint16_t)frame, 0 };
        for (uint32_t bone = 0; bone < skin->bones_count; ++bone)
        {
            sr_3d_transform_t transform;
            sr_3d_skin_bone_transform(mesh, &pose, bone, &transform);
            for (uint32_t v = 0; v < mesh->vertices_count; ++v)
            {
                const sr_3d_skin_vertex_t* skin_vertex = &skin->vertices[v];
                if (skin_vertex->bones[0] != bone) { continue; }
                const int16_t* q = &mesh->positions[v * SR_3D_POSITION_SIZE];
                const sr_fixed_t at_rest[3] = {
                    c[0] + sr_3d_position_to_fixed(q[0], n, false),
                    c[1] + sr_3d_position_to_fixed(q[1], n, false),
                    c[2] + sr_3d_position_to_fixed(q[2], n, false),
                };
                sr_fixed_t posed[3];
                sr_3d_transform_point(posed, &transform, at_rest);
                if (v >= skin->rigid_count && skin_vertex->weight != 0)
                {
                    sr_3d_transform_t second;
                    sr_3d_skin_bone_transform(mesh, &pose, skin_vertex->bones[1], &second);
                    sr_fixed_t other[3];
                    sr_3d_transform_point(other, &second, at_rest);
                    const int32_t weight = sr_3d_skin_weight(skin_vertex->weight);
                    for (int32_t i = 0; i < 3; ++i) { posed[i] += (sr_fixed_t)(((int64_t)(other[i] - posed[i]) * weight) >> 8); }
                }
                for (int32_t i = 0; i < 3; ++i)
                {
                    const sr_fixed_t d = posed[i] - c[i];
                    if (d > extents[i]) { extents[i] = d; }
                    if (-d > extents[i]) { extents[i] = -d; }
                }
            }
        }
    }
    // Rounding in the positions, the transforms and the blends, which the draw calls round
    // differently, is a few units of sr_fixed_t at most.
    for (int32_t i = 0; i < 3; ++i) { mesh->positions_extents[i] = mesh->vertices_count > 0 ? extents[i] + 4 : 0; }
}

// The last serial sr_3d_mesh_identify gave. Atomic, as threads may load packs at once.
static uint32_t sr_3d_mesh_serials = 0;

void sr_3d_mesh_identify(sr_3d_mesh_t* mesh)
{
    assert(mesh != NULL);
    mesh->serial = SR_ATOMIC_INCREMENT32(&sr_3d_mesh_serials);
}

void sr_3d_mesh_compute_extents(sr_3d_mesh_t* mesh)
{
    assert(mesh != NULL);
    assert(mesh->positions_range_log2 >= -16 && mesh->positions_range_log2 <= 15);
    sr_3d_mesh_identify(mesh);
    if (mesh->skin != NULL)
    {
        sr_3d_skin_compute_extents(mesh);
        return;
    }
    const uint32_t entries = (uint32_t)mesh->vertices_count * SR_3D_POSITION_SIZE;
    // One pass over the positions, x y z together as they are stored, from the first (none: an
    // empty box). Written out per axis, as GCC keeps a loop over the axes, with
    // the minima and maxima in memory.
    int32_t min_x = 0, min_y = 0, min_z = 0;
    int32_t max_x = 0, max_y = 0, max_z = 0;
    if (entries > 0)
    {
        min_x = max_x = mesh->positions[0];
        min_y = max_y = mesh->positions[1];
        min_z = max_z = mesh->positions[2];
    }
    const int16_t* positions = mesh->positions;
    for (uint32_t i = 0; i < entries; i += SR_3D_POSITION_SIZE)
    {
        const int32_t x = positions[i];
        const int32_t y = positions[i + 1];
        const int32_t z = positions[i + 2];
        if (x < min_x) { min_x = x; }
        if (x > max_x) { max_x = x; }
        if (y < min_y) { min_y = y; }
        if (y > max_y) { max_y = y; }
        if (z < min_z) { min_z = z; }
        if (z > max_z) { max_z = z; }
    }
    // The farther of each axis's minimum and maximum from the centre, in fixed point, rounded
    // outwards, so that the box holds every position.
    const int32_t n = mesh->positions_range_log2;
    sr_fixed_t* e = mesh->positions_extents;
    e[0] = sr_3d_position_to_fixed(max_x, n, true); if (-sr_3d_position_to_fixed(min_x, n, false) > e[0]) { e[0] = -sr_3d_position_to_fixed(min_x, n, false); }
    e[1] = sr_3d_position_to_fixed(max_y, n, true); if (-sr_3d_position_to_fixed(min_y, n, false) > e[1]) { e[1] = -sr_3d_position_to_fixed(min_y, n, false); }
    e[2] = sr_3d_position_to_fixed(max_z, n, true); if (-sr_3d_position_to_fixed(min_z, n, false) > e[2]) { e[2] = -sr_3d_position_to_fixed(min_z, n, false); }
}

void sr_3d_animation_pose(const sr_3d_animation_clip_t* clip, sr_fixed_t time, sr_3d_pose_t* pose)
{
    assert(clip != NULL);
    assert(pose != NULL);
    assert(clip->frames_count >= 1);
    const int32_t count = clip->frames_count;
    const bool loops = clip->loops;
    int32_t index;
    int32_t next;
    sr_fixed_t blend;
    if (clip->frame_times == NULL)
    {
        // In key frames from the start, in 64 bits so that a long-running time doesn't overflow:
        // wrapped round count of them, or held between the first and the last.
        assert(clip->frames_per_second > 0);
        int64_t at = ((int64_t)time * clip->frames_per_second) >> SR_FIXED_SHIFT;
        if (loops)
        {
            const int64_t period = (int64_t)count << SR_FIXED_SHIFT;
            at %= period;
            if (at < 0) { at += period; }
        }
        else
        {
            const int64_t last = (int64_t)(count - 1) << SR_FIXED_SHIFT;
            if (at < 0) { at = 0; }
            if (at > last) { at = last; }
        }
        index = (int32_t)(at >> SR_FIXED_SHIFT);
        blend = (sr_fixed_t)at & SR_FIXED_FRAC_MASK;
        next = index + 1 < count ? index + 1 : (loops ? 0 : index);
    }
    else
    {
        // Wrapped round the duration, the time after the last frame, or held. Then the last key
        // frame at or before it, found by bisection, and the next, or the first again.
        const sr_fixed_t* times = clip->frame_times;
        assert(times[0] == 0);
        if (loops)
        {
            const sr_fixed_t duration = times[count];
            assert(duration > times[count - 1]);
            time %= duration;
            if (time < 0) { time += duration; }
        }
        else
        {
            if (time < 0) { time = 0; }
            if (time > times[count - 1]) { time = times[count - 1]; }
        }
        int32_t low = 0;
        int32_t high = count - 1;
        while (low < high)
        {
            const int32_t middle = (low + high + 1) / 2;
            if (times[middle] <= time) { low = middle; } else { high = middle - 1; }
        }
        index = low;
        if (index + 1 < count || loops)
        {
            const sr_fixed_t span = times[index + 1] - times[index];
            assert(span > 0);
            next = index + 1 < count ? index + 1 : 0;
            blend = SR_FIXED_DIV(time - times[index], span);
        }
        else
        {
            next = index;
            blend = 0;
        }
    }
    pose->frame = (uint16_t)(clip->first_frame + index);
    pose->next_frame = (uint16_t)(clip->first_frame + next);
    pose->blend = blend;
}

// A clip's key frame's time in seconds from its start, for key 0 to frames_count (frames_count is
// a looping clip's duration).
static sr_fixed_t sr_3d_animation_key_time(const sr_3d_animation_clip_t* clip, uint32_t key)
{
    assert(key <= clip->frames_count);
    if (clip->frame_times != NULL) { return clip->frame_times[key]; }
    return SR_FIXED_DIV(SR_INT32_TO_FIXED((int32_t)key), clip->frames_per_second);
}

// How long a clip takes: round to its first frame again if it loops, to its last if it doesn't.
static sr_fixed_t sr_3d_animation_duration(const sr_3d_animation_clip_t* clip)
{
    return sr_3d_animation_key_time(clip, clip->loops ? clip->frames_count : clip->frames_count - 1u);
}

// The key frame nearest a pose's blend between its two.
static uint32_t sr_3d_pose_nearest(const sr_3d_pose_t* pose)
{
    return pose->blend < SR_FIXED_1 / 2 ? pose->frame : pose->next_frame;
}

// Keeps an animator's time within its clip: wrapped round a looping clip, held at the ends of
// one that doesn't loop or is played once. Whether a looping clip came round.
static bool sr_3d_animator_wrap(sr_3d_animator_t* animator)
{
    const sr_3d_animation_clip_t* clip = &animator->clips[animator->clip];
    const sr_fixed_t duration = sr_3d_animation_duration(clip);
    if (clip->loops && (animator->flags & SR_3D_PLAY_ONCE) == 0)
    {
        if (duration <= 0)
        {
            animator->time = 0;
            return false;
        }
        // Forwards it comes round at its end, into [0, duration); backwards at its start, into
        // (0, duration], so that played backwards from its end it comes round a cycle later.
        if (animator->speed >= 0)
        {
            const bool came_round = animator->time < 0 || animator->time >= duration;
            animator->time %= duration;
            if (animator->time < 0) { animator->time += duration; }
            return came_round;
        }
        const bool came_round = animator->time <= 0 || animator->time > duration;
        animator->time %= duration;
        if (animator->time <= 0) { animator->time += duration; }
        return came_round;
    }
    else
    {
        if (animator->time < 0) { animator->time = 0; }
        if (animator->time > duration) { animator->time = duration; }
    }
    return false;
}

void sr_3d_animator_init(sr_3d_animator_t* animator, const sr_3d_animation_clip_t* clips, uint32_t clips_count, uint32_t clip)
{
    assert(animator != NULL);
    assert(clips != NULL && clip < clips_count && clips_count <= UINT16_MAX);
    animator->clips = clips;
    animator->clips_count = (uint16_t)clips_count;
    animator->time = 0;
    animator->previous_time = 0;
    animator->speed = SR_FIXED_1;
    animator->blend_time = 0;
    animator->blend_duration = 0;
    animator->clip = (uint16_t)clip;
    animator->blend_frame = 0;
    animator->stepped_frame = 0;
    animator->step_fraction = 0;
    animator->flags = SR_3D_PLAY_FROM_START;
    animator->events = 0;
    animator->paused = false;
}

void sr_3d_animator_play(sr_3d_animator_t* animator, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags)
{
    assert(animator != NULL && animator->clips != NULL);
    assert(clip < animator->clips_count);
    assert(blend_seconds >= 0);
    assert((flags & ~(uint32_t)(SR_3D_PLAY_SYNCED | SR_3D_PLAY_ONCE)) == 0);
    const sr_3d_animation_clip_t* from = &animator->clips[animator->clip];
    const sr_3d_animation_clip_t* to = &animator->clips[clip];

    // The blend starts from the frame the mesh is nearest now, mid-blend or not.
    sr_3d_pose_t pose;
    sr_3d_animator_pose(animator, &pose);
    const uint32_t held = sr_3d_pose_nearest(&pose);
    // What steps keeps the frame it shows, which isn't the nearest past half way to the next. A
    // blend cut short already keeps one.
    if (animator->blend_duration <= 0) { animator->stepped_frame = pose.frame; }

    // Synced: the clip's key frame at the same fraction of its cycle as the frame the old clip
    // is nearest at its time (during a blend, the frame the blend is going to).
    uint32_t key = 0;
    if ((flags & SR_3D_PLAY_SYNCED) != 0)
    {
        sr_3d_animation_pose(from, animator->time, &pose);
        key = (sr_3d_pose_nearest(&pose) - from->first_frame) * to->frames_count / from->frames_count;
    }

    animator->clip = (uint16_t)clip;
    animator->flags = (uint8_t)flags;
    // From the start in the direction of play: backwards, the clip's end.
    animator->time = (flags & SR_3D_PLAY_SYNCED) == 0 && animator->speed < 0 ? sr_3d_animation_duration(to) : sr_3d_animation_key_time(to, key);
    sr_3d_animator_wrap(animator);
    animator->previous_time = animator->time;
    animator->events = 0;
    animator->blend_frame = (uint16_t)held;
    animator->step_fraction = 0;
    animator->blend_time = 0;
    animator->blend_duration = blend_seconds;
}

uint32_t sr_3d_animator_advance(sr_3d_animator_t* animator, sr_fixed_t seconds)
{
    assert(animator != NULL && animator->clips != NULL);
    animator->previous_time = animator->time;
    animator->events = 0;
    if (animator->paused) { return 0; }
    uint32_t events = 0;
    // Seconds times speed, with what earlier steps left below 1/4096 s: a sub-millisecond frame
    // at a quarter speed is under one unit, and truncating it each frame stopped the clip. The
    // shift floors, so what is left is never negative, whichever way the clip runs.
    const int64_t product = (int64_t)seconds * animator->speed + animator->step_fraction;
    sr_fixed_t step = (sr_fixed_t)(product >> SR_FIXED_SHIFT);
    animator->step_fraction = (uint16_t)(product - (int64_t)step * SR_FIXED_1);
    if (animator->blend_duration > 0)
    {
        // A blend goes forwards whichever way the clip runs. The clip's time waits until it
        // ends, then takes what is left of the step.
        const sr_fixed_t magnitude = step < 0 ? -step : step;
        animator->blend_time += magnitude;
        if (animator->blend_time < animator->blend_duration) { return 0; }
        const sr_fixed_t left = animator->blend_time - animator->blend_duration;
        step = step < 0 ? -left : left;
        animator->blend_time = 0;
        animator->blend_duration = 0;
        events |= SR_3D_ANIMATOR_BLENDED;
    }
    const bool was_finished = sr_3d_animator_finished(animator);
    animator->time += step;
    if (sr_3d_animator_wrap(animator)) { events |= SR_3D_ANIMATOR_LOOPED; }
    if (!was_finished && sr_3d_animator_finished(animator)) { events |= SR_3D_ANIMATOR_FINISHED; }
    animator->events = (uint8_t)events;
    return events;
}

void sr_3d_animator_seek(sr_3d_animator_t* animator, sr_fixed_t time)
{
    assert(animator != NULL && animator->clips != NULL);
    animator->time = time;
    animator->step_fraction = 0;
    animator->blend_time = 0;
    animator->blend_duration = 0;
    sr_3d_animator_wrap(animator);
    animator->previous_time = animator->time;
    animator->events = 0;
}

void sr_3d_animator_pose(const sr_3d_animator_t* animator, sr_3d_pose_t* pose)
{
    assert(animator != NULL && animator->clips != NULL);
    assert(pose != NULL);
    // A looping clip played once ends at its duration, and one played backwards starts there:
    // the pose wraps it to the first frame, the same pose.
    sr_3d_animation_pose(&animator->clips[animator->clip], animator->time, pose);
    if (animator->blend_duration > 0)
    {
        // From the frame held to the new clip's nearest at its time, which it then plays on from.
        const sr_fixed_t blend = SR_FIXED_DIV(animator->blend_time, animator->blend_duration);
        pose->next_frame = (uint16_t)sr_3d_pose_nearest(pose);
        pose->frame = animator->blend_frame;
        pose->blend = blend < SR_FIXED_1 ? blend : SR_FIXED_1;
    }
}

bool sr_3d_animator_passed(const sr_3d_animator_t* animator, sr_fixed_t time)
{
    assert(animator != NULL);
    const sr_fixed_t from = animator->previous_time;
    const sr_fixed_t to = animator->time;
    const bool came_round = (animator->events & SR_3D_ANIMATOR_LOOPED) != 0;
    if (animator->speed >= 0)
    {
        return came_round ? (time > from || time <= to) : (time > from && time <= to);
    }
    return came_round ? (time < from || time >= to) : (time < from && time >= to);
}

bool sr_3d_animator_finished(const sr_3d_animator_t* animator)
{
    assert(animator != NULL && animator->clips != NULL);
    const sr_3d_animation_clip_t* clip = &animator->clips[animator->clip];
    if (animator->blend_duration > 0 || (clip->loops && (animator->flags & SR_3D_PLAY_ONCE) == 0)) { return false; }
    return animator->speed >= 0 ? animator->time >= sr_3d_animation_duration(clip) : animator->time <= 0;
}

// The reciprocal square root of a 64-bit integer n > 0, as r and a shift such that an
// integer x divided by sqrt(n), as sr_fixed_t, is sr_3d_scale_by_reciprocal(x, r, shift).
// sr_maths_reciprocal_sqrt takes sr_fixed_t, so n is brought into [1, 4) (as a number
// with 2 * SR_FIXED_SHIFT fraction bits) by an even shift first: then the result keeps its
// full precision however long or short the vector is, and the shift is undone after.
static sr_fixed_t sr_3d_reciprocal_sqrt64(int64_t n, int32_t* shift)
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

static inline sr_fixed_t sr_3d_scale_by_reciprocal(int64_t x, sr_fixed_t r, int32_t shift)
{
    const int64_t product = x * r;
    return (sr_fixed_t)(shift >= 0 ? product >> shift : product * ((int64_t)1 << -shift));
}

// Scales a vector to unit length; a short one (from a squashing scale) keeps its
// precision, as its squared length is kept in 64 bits (see sr_3d_reciprocal_sqrt64).
static void sr_3d_normalize3(sr_fixed_t* v)
{
    const int64_t n = (int64_t)v[0] * v[0] + (int64_t)v[1] * v[1] + (int64_t)v[2] * v[2];
    if (n == 0) { return; }
    int32_t shift;
    const sr_fixed_t r = sr_3d_reciprocal_sqrt64(n, &shift);
    v[0] = sr_3d_scale_by_reciprocal(v[0], r, shift);
    v[1] = sr_3d_scale_by_reciprocal(v[1], r, shift);
    v[2] = sr_3d_scale_by_reciprocal(v[2], r, shift);
}

static inline int64_t sr_3d_cofactor(const sr_fixed_t (*m)[3], int32_t i1, int32_t i2, int32_t j1, int32_t j2)
{
    return (int64_t)m[i1][j1] * m[i2][j2] - (int64_t)m[i1][j2] * m[i2][j1];
}

static inline uint64_t sr_3d_magnitude64(int64_t x)
{
    return x < 0 ? (uint64_t)0 - (uint64_t)x : (uint64_t)x;
}

static inline int64_t sr_3d_dot64(const int64_t* a, const int64_t* b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// A row of cofactors divided by the square root of length2, which normal_matrix never
// passes as 0: an all-zero matrix returns before it, and otherwise either the longest row
// or a row within 1/128 of the first's length, all non-zero, comes here.
static inline void sr_3d_normal_matrix_row(sr_fixed_t* n, const int64_t* c, int64_t length2)
{
    int32_t shift;
    const sr_fixed_t r = sr_3d_reciprocal_sqrt64(length2, &shift);
    n[0] = sr_3d_scale_by_reciprocal(c[0], r, shift);
    n[1] = sr_3d_scale_by_reciprocal(c[1], r, shift);
    n[2] = sr_3d_scale_by_reciprocal(c[2], r, shift);
}

// The matrix that takes model-space normals to view space: the inverse transpose of the
// linear part. That is the matrix of its cofactors divided by its determinant; the
// determinant only scales the normals, so the cofactors are used as they are, exact in 64
// bits, and then normalised. Under a mirrored transform (a negative determinant) they point
// inwards, which the lighting allows for (see sr_3d_emit_submesh).
// When the linear part is a rotation times a uniform scale s, the cofactor matrix is the
// rotation times s^2: its rows are scaled to unit length here, once. Otherwise the
// transformed normals come out of different lengths and each has to be renormalised (the
// return value).
static bool sr_3d_normal_matrix(sr_fixed_t n[3][3], const sr_3d_transform_t* transform)
{
    const sr_fixed_t (*m)[3] = transform->m;
    int64_t c[3][3] = {
        { sr_3d_cofactor(m, 1, 2, 1, 2), sr_3d_cofactor(m, 1, 2, 2, 0), sr_3d_cofactor(m, 1, 2, 0, 1) },
        { sr_3d_cofactor(m, 2, 0, 1, 2), sr_3d_cofactor(m, 2, 0, 2, 0), sr_3d_cofactor(m, 2, 0, 0, 1) },
        { sr_3d_cofactor(m, 0, 1, 1, 2), sr_3d_cofactor(m, 0, 1, 2, 0), sr_3d_cofactor(m, 0, 1, 0, 1) },
    };

    // Bring the largest entry under 2^30, so that the squared row lengths fit in 64 bits.
    uint64_t bits = 0;
    bits |= sr_3d_magnitude64(c[0][0]) | sr_3d_magnitude64(c[0][1]) | sr_3d_magnitude64(c[0][2]);
    bits |= sr_3d_magnitude64(c[1][0]) | sr_3d_magnitude64(c[1][1]) | sr_3d_magnitude64(c[1][2]);
    bits |= sr_3d_magnitude64(c[2][0]) | sr_3d_magnitude64(c[2][1]) | sr_3d_magnitude64(c[2][2]);
    if (bits == 0)
    {
        // A degenerate transform: the normals don't matter.
        sr_3d_transform_t identity;
        sr_3d_transform_identity(&identity);
        memcpy(n, identity.m, sizeof(identity.m));
        return false;
    }
    int32_t shift = 0;
    while ((bits >> shift) >= ((uint64_t)1 << 30)) { ++shift; }
    c[0][0] >>= shift; c[0][1] >>= shift; c[0][2] >>= shift;
    c[1][0] >>= shift; c[1][1] >>= shift; c[1][2] >>= shift;
    c[2][0] >>= shift; c[2][1] >>= shift; c[2][2] >>= shift;
    const int64_t length2[3] = { sr_3d_dot64(c[0], c[0]), sr_3d_dot64(c[1], c[1]), sr_3d_dot64(c[2], c[2]) };

    // A rotation times a uniform scale: rows of the same length, at right angles, to
    // within the rounding of the transform's entries.
    const uint64_t tolerance = (uint64_t)length2[0] >> 7;
    const bool uniform =
        sr_3d_magnitude64(length2[1] - length2[0]) <= tolerance &&
        sr_3d_magnitude64(length2[2] - length2[0]) <= tolerance &&
        sr_3d_magnitude64(sr_3d_dot64(c[0], c[1])) <= tolerance &&
        sr_3d_magnitude64(sr_3d_dot64(c[1], c[2])) <= tolerance &&
        sr_3d_magnitude64(sr_3d_dot64(c[2], c[0])) <= tolerance;

    // Uniform: each row to unit length. Otherwise all rows by the longest, which keeps
    // the normals' directions and their entries in range until they are renormalised.
    int64_t longest = length2[0];
    if (length2[1] > longest) { longest = length2[1]; }
    if (length2[2] > longest) { longest = length2[2]; }
    sr_3d_normal_matrix_row(n[0], c[0], uniform ? length2[0] : longest);
    sr_3d_normal_matrix_row(n[1], c[1], uniform ? length2[1] : longest);
    sr_3d_normal_matrix_row(n[2], c[2], uniform ? length2[2] : longest);
    return !uniform;
}

// ---------------------------------------------------------------------------------------
// Picking

void sr_3d_camera_ray(sr_3d_ray_t* ray, const sr_3d_camera_t* camera, sr_fixed_t x, sr_fixed_t y)
{
    assert(ray != NULL);
    assert(camera != NULL);
    // Drawing puts view-space x at half_width + scale_x * x, divided by -z under perspective,
    // with the same scale_x it uses, so the ray passes through what drawing put at the point.
    const bool orthographic = sr_3d_camera_orthographic(camera);
    const sr_fixed_t scale_x = sr_3d_camera_scale_x(camera, orthographic);
    const sr_fixed_t scale_y = sr_3d_camera_scale_y(camera, orthographic);
    assert(scale_x > 0 && scale_y > 0);
    const sr_fixed_t across = (sr_fixed_t)(((int64_t)(x - camera->half_width) * SR_FIXED_1) / scale_x);
    const sr_fixed_t up = (sr_fixed_t)(((int64_t)(camera->half_height - y) * SR_FIXED_1) / scale_y);
    if (orthographic)
    {
        const sr_fixed_t on_plane[3] = { across, up, 0 };
        const sr_fixed_t forwards[3] = { 0, 0, -SR_FIXED_1 };
        sr_3d_transform_point(ray->origin, &camera->transform, on_plane);
        sr_3d_transform_direction(ray->direction, &camera->transform, forwards);
    }
    else
    {
        const sr_fixed_t through[3] = { across, up, -SR_FIXED_1 };
        ray->origin[0] = camera->transform.t[0];
        ray->origin[1] = camera->transform.t[1];
        ray->origin[2] = camera->transform.t[2];
        sr_3d_transform_direction(ray->direction, &camera->transform, through);
    }
    ray->near = camera->projection.near;
}

// The bone transforms sr_3d_pick_mesh keeps, each with the model transform: a vertex's bones
// are mostly its neighbours', so a few, by bone number, save working most of them out again.
#define SR_3D_PICK_BONES 8

// Which sides of a triangle a pick meets: the side its front face is on, or its back.
#define SR_3D_PICK_FRONT 1u
#define SR_3D_PICK_BACK 2u

// sr_3d_pick_mesh's ray and mesh. Triangles are met in world space, relative to the ray's
// origin and shifted down by shift so that every coordinate is under 2^22, with the direction
// g scaled by 2^g_shift so that its largest entry is from 2^13 to 2^14. Then the triple
// products of two vertices and g are exact in 64 bits, so two triangles that share an edge
// find the same product for it, of opposite signs, and a ray never slips between them.
typedef struct
{
    const sr_3d_mesh_t* mesh;
    const sr_3d_pose_t* pose;
    const sr_3d_transform_t* model;
    int64_t origin[3];
    int32_t g[3];
    int32_t g_shift;
    int64_t g2;                                         // g . g
    int32_t shift;
    bool mirrored;                                      // The model transform's determinant is negative: its front faces' normals point the other way.
    int32_t bones[SR_3D_PICK_BONES];                    // The bone each of bone_models is, or -1.
    sr_3d_transform_t bone_models[SR_3D_PICK_BONES];    // The model transform times the bone's.
} sr_3d_pick_t;

// A vertex as sr_3d_pick_mesh meets triangles with it.
typedef struct
{
    sr_fixed_t world[3];    // In world space.
    int32_t a[3];           // Relative to the ray's origin, shifted down by the pick's shift.
    int64_t s;              // a . g, which gives t at a point blended from the vertices.
    uint32_t index;         // The mesh vertex, or UINT32_MAX for none.
} sr_3d_pick_vertex_t;

// A bone's transform in the pick's pose, times the model transform.
static const sr_3d_transform_t* sr_3d_pick_bone(sr_3d_pick_t* pick, uint32_t bone)
{
    const uint32_t slot = bone % SR_3D_PICK_BONES;
    if (pick->bones[slot] != (int32_t)bone)
    {
        sr_3d_transform_t transform;
        sr_3d_skin_bone_transform(pick->mesh, pick->pose, bone, &transform);
        sr_3d_transform_multiply(&pick->bone_models[slot], pick->model, &transform);
        pick->bones[slot] = (int32_t)bone;
    }
    return &pick->bone_models[slot];
}

// A mesh vertex in world space, posed as sr_3d_mesh_compute_extents poses it.
static void sr_3d_pick_world(sr_3d_pick_t* pick, uint32_t v, sr_fixed_t* world)
{
    const sr_3d_mesh_t* mesh = pick->mesh;
    const int32_t n = mesh->positions_range_log2;
    const sr_fixed_t* c = mesh->positions_center;
    const int16_t* q = &mesh->positions[v * SR_3D_POSITION_SIZE];
    const sr_fixed_t at_rest[3] = {
        c[0] + sr_3d_position_to_fixed(q[0], n, false),
        c[1] + sr_3d_position_to_fixed(q[1], n, false),
        c[2] + sr_3d_position_to_fixed(q[2], n, false),
    };
    const sr_3d_skin_t* skin = mesh->skin;
    if (skin == NULL)
    {
        sr_3d_transform_point(world, pick->model, at_rest);
        return;
    }
    const sr_3d_skin_vertex_t* skin_vertex = &skin->vertices[v];
    sr_3d_transform_point(world, sr_3d_pick_bone(pick, skin_vertex->bones[0]), at_rest);
    if (v >= skin->rigid_count && skin_vertex->weight != 0)
    {
        sr_fixed_t other[3];
        sr_3d_transform_point(other, sr_3d_pick_bone(pick, skin_vertex->bones[1]), at_rest);
        const int32_t weight = sr_3d_skin_weight(skin_vertex->weight);
        for (int32_t i = 0; i < 3; ++i) { world[i] += (sr_fixed_t)(((int64_t)(other[i] - world[i]) * weight) >> 8); }
    }
}

static void sr_3d_pick_vertex(const sr_3d_pick_t* pick, const sr_fixed_t* world, uint32_t index, sr_3d_pick_vertex_t* vertex)
{
    vertex->index = index;
    for (int32_t i = 0; i < 3; ++i)
    {
        vertex->world[i] = world[i];
        vertex->a[i] = (int32_t)(((int64_t)world[i] - pick->origin[i]) >> pick->shift);
    }
    vertex->s = (int64_t)vertex->a[0] * pick->g[0] + (int64_t)vertex->a[1] * pick->g[1] + (int64_t)vertex->a[2] * pick->g[2];
}

// g . (p x q), exact: each coordinate is under 2^22 and g's under 2^14, so each term is under
// 2^59 and the sum under 2^61.
static inline int64_t sr_3d_pick_triple(const int32_t* g, const int32_t* p, const int32_t* q)
{
    return (int64_t)g[0] * ((int64_t)p[1] * q[2] - (int64_t)p[2] * q[1]) +
        (int64_t)g[1] * ((int64_t)p[2] * q[0] - (int64_t)p[0] * q[2]) +
        (int64_t)g[2] * ((int64_t)p[0] * q[1] - (int64_t)p[1] * q[0]);
}

// Meets the ray with the triangle a b c, on the sides given (SR_3D_PICK_FRONT, _BACK; front is
// where a b c is counter-clockwise, or clockwise under a mirrored model transform). If it
// does, sets t and the weights of a, b and c and returns true. The triple products are each
// vertex's weight times d = g . ((b - a) x (c - a)), whose sign says which side the ray meets:
// inside, all three have d's sign or are 0.
static bool sr_3d_pick_triangle(const sr_3d_pick_t* pick, const sr_3d_pick_vertex_t* a, const sr_3d_pick_vertex_t* b, const sr_3d_pick_vertex_t* c, uint32_t sides, int64_t* t, sr_fixed_t* weights)
{
    int64_t u = sr_3d_pick_triple(pick->g, b->a, c->a);
    int64_t v = sr_3d_pick_triple(pick->g, c->a, a->a);
    int64_t w = sr_3d_pick_triple(pick->g, a->a, b->a);
    int64_t d = u + v + w;
    if (d == 0) { return false; }
    // The ray meets the front face where it goes against the front face's normal.
    const bool front = (d < 0) != pick->mirrored;
    if ((sides & (front ? SR_3D_PICK_FRONT : SR_3D_PICK_BACK)) == 0) { return false; }
    if (d > 0 ? (u < 0 || v < 0 || w < 0) : (u > 0 || v > 0 || w > 0)) { return false; }

    // The weights, with SR_FIXED_SHIFT fraction bits: u, v and w are each no further from 0
    // than d, brought under 2^50 so that they can be shifted up by those bits.
    const uint64_t magnitude = sr_3d_magnitude64(d);
    const int32_t down = 64 - (int32_t)SR_CLZ64(magnitude) - 50;
    if (down > 0) { u >>= down; v >>= down; w >>= down; d = u + v + w; }
    if (d == 0) { return false; }
    weights[1] = (sr_fixed_t)((v * SR_FIXED_1) / d);
    weights[2] = (sr_fixed_t)((w * SR_FIXED_1) / d);
    weights[0] = SR_FIXED_1 - weights[1] - weights[2];

    // t at the point: its offset from the origin, the blend of the vertices', dotted with the
    // direction and over the direction's length squared. In the pick's units, a coordinate of a
    // is 2^shift / 2^SR_FIXED_SHIFT and of g 2^-g_shift / 2^SR_FIXED_SHIFT, so t, with
    // SR_FIXED_SHIFT fraction bits, is the sum below times 2^(shift + g_shift) over g . g.
    const int64_t sum = weights[0] * a->s + weights[1] * b->s + weights[2] * c->s;
    const int32_t scale = pick->shift + pick->g_shift;
    if (scale >= 0)
    {
        // Under 2^52 over g2, at least 2^26, then up by at most 2^25 (shift at most 12, g_shift
        // at most 13): the quotient can overflow only for a t far beyond sr_fixed_t's.
        const int64_t quotient = sum / pick->g2;
        const int64_t remainder = sum % pick->g2;
        const int64_t limit = (int64_t)1 << (62 - scale);
        *t = quotient >= limit ? INT64_MAX : quotient <= -limit ? INT64_MIN :
            quotient * ((int64_t)1 << scale) + (remainder * ((int64_t)1 << scale)) / pick->g2;
    }
    else
    {
        *t = sum / (pick->g2 * ((int64_t)1 << -scale));
    }
    return true;
}

// The corners of a bounding box, by which bits of their index are set (x 1, y 2, z 4), taken
// two triangles a face.
static const uint8_t sr_3d_pick_box_triangles[12][3] = {
    { 0, 2, 6 }, { 0, 6, 4 }, { 1, 3, 7 }, { 1, 7, 5 },
    { 0, 1, 5 }, { 0, 5, 4 }, { 2, 3, 7 }, { 2, 7, 6 },
    { 0, 1, 3 }, { 0, 3, 2 }, { 4, 5, 7 }, { 4, 7, 6 },
};

bool sr_3d_pick_mesh(const sr_3d_ray_t* ray, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, sr_3d_hit_t* hit)
{
    assert(ray != NULL);
    assert(mesh != NULL);
    assert(model != NULL);
    assert(hit != NULL);
    assert(mesh->positions_range_log2 >= -16 && mesh->positions_range_log2 <= 15);

    sr_3d_pick_t pick;
    pick.mesh = mesh;
    pick.pose = pose;
    pick.model = model;
    for (int32_t i = 0; i < SR_3D_PICK_BONES; ++i) { pick.bones[i] = -1; }

    // The direction, its largest entry brought to [2^13, 2^14).
    const uint32_t largest = sr_3d_magnitude(ray->direction[0]) | sr_3d_magnitude(ray->direction[1]) | sr_3d_magnitude(ray->direction[2]);
    assert(largest != 0);
    if (largest == 0) { return false; }
    const int32_t top = 31 - (int32_t)SR_CLZ32(largest);
    pick.g_shift = 13 - top;
    for (int32_t i = 0; i < 3; ++i)
    {
        pick.origin[i] = ray->origin[i];
        const int64_t d = ray->direction[i];
        pick.g[i] = (int32_t)(pick.g_shift >= 0 ? d * ((int64_t)1 << pick.g_shift) : (d + ((int64_t)1 << (-pick.g_shift - 1))) >> -pick.g_shift);
    }
    pick.g2 = (int64_t)pick.g[0] * pick.g[0] + (int64_t)pick.g[1] * pick.g[1] + (int64_t)pick.g[2] * pick.g[2];

    // Mirrored, as sr_3d_prepare_mesh finds it: the determinant's sign, from cofactors brought
    // down to SR_FIXED_SHIFT fraction bits, so that the products fit in 64 bits.
    const sr_fixed_t (*m)[3] = model->m;
    const int64_t determinant =
        (int64_t)m[0][0] * (sr_3d_cofactor(m, 1, 2, 1, 2) >> SR_FIXED_SHIFT) +
        (int64_t)m[0][1] * (sr_3d_cofactor(m, 1, 2, 2, 0) >> SR_FIXED_SHIFT) +
        (int64_t)m[0][2] * (sr_3d_cofactor(m, 1, 2, 0, 1) >> SR_FIXED_SHIFT);
    pick.mirrored = determinant < 0;

    // How far the mesh reaches from the ray's origin, which sets the shift: from its box's
    // corners, or without a box from every vertex. A shift that brings the reach under 2^21
    // leaves room for vertices that rounding puts a little outside the box.
    const sr_fixed_t* c = mesh->positions_center;
    const sr_fixed_t* e = mesh->positions_extents;
    const bool boxed = e[0] != 0 || e[1] != 0 || e[2] != 0;
    sr_fixed_t corners[8][3];
    uint64_t reach = 0;
    if (boxed)
    {
        for (uint32_t k = 0; k < 8; ++k)
        {
            const sr_fixed_t corner[3] = { (k & 1) ? c[0] + e[0] : c[0] - e[0], (k & 2) ? c[1] + e[1] : c[1] - e[1], (k & 4) ? c[2] + e[2] : c[2] - e[2] };
            sr_3d_transform_point(corners[k], model, corner);
            for (int32_t i = 0; i < 3; ++i) { reach |= sr_3d_magnitude64((int64_t)corners[k][i] - pick.origin[i]); }
        }
    }
    else
    {
        for (uint32_t v = 0; v < mesh->vertices_count; ++v)
        {
            sr_fixed_t world[3];
            sr_3d_pick_world(&pick, v, world);
            for (int32_t i = 0; i < 3; ++i) { reach |= sr_3d_magnitude64((int64_t)world[i] - pick.origin[i]); }
        }
    }
    pick.shift = 0;
    while ((reach >> pick.shift) >= ((uint64_t)1 << 21)) { ++pick.shift; }

    // The box: the ray's line goes through it from the nearest t its faces are met at to the
    // farthest, so the mesh can be met only if that reaches from near to under the hit's t.
    const int64_t near = ray->near;
    int64_t best = hit->t;
    if (boxed)
    {
        sr_3d_pick_vertex_t box[8];
        for (uint32_t k = 0; k < 8; ++k) { sr_3d_pick_vertex(&pick, corners[k], UINT32_MAX, &box[k]); }
        int64_t enter = INT64_MAX;
        int64_t leave = INT64_MIN;
        for (uint32_t f = 0; f < 12; ++f)
        {
            const uint8_t* corner = sr_3d_pick_box_triangles[f];
            int64_t t;
            sr_fixed_t weights[3];
            if (sr_3d_pick_triangle(&pick, &box[corner[0]], &box[corner[1]], &box[corner[2]], SR_3D_PICK_FRONT | SR_3D_PICK_BACK, &t, weights))
            {
                if (t < enter) { enter = t; }
                if (t > leave) { leave = t; }
            }
        }
        if (enter == INT64_MAX || leave < near || enter >= best) { return false; }
    }

    // Each submesh's strips, a window of the last three vertices along each.
    bool found = false;
    sr_3d_pick_vertex_t met[3];
    sr_fixed_t met_weights[3];
    for (uint32_t s = 0; s < mesh->submeshes_count; ++s)
    {
        const sr_3d_submesh_t* submesh = &mesh->submeshes[s];
        const sr_3d_material_t* material = submesh->material;
        if (material == NULL) { continue; }
        const uint32_t sides = material->culling == SR_3D_CULL_NONE ? (SR_3D_PICK_FRONT | SR_3D_PICK_BACK) :
            material->culling == SR_3D_CULL_FRONT ? SR_3D_PICK_BACK : SR_3D_PICK_FRONT;
        const uint16_t* strip = submesh->strips;
        uint32_t triangle = 0;
        for (uint32_t l = 0; l < submesh->strip_lengths_count; ++l)
        {
            const uint32_t length = submesh->strip_lengths[l];
            assert(length >= 3);
            sr_3d_pick_vertex_t window[3];
            for (uint32_t k = 0; k < length; ++k)
            {
                const uint32_t index = strip[k];
                assert(index < mesh->vertices_count);
                sr_3d_pick_vertex_t* vertex = &window[k % 3];
                // A strip turns by repeating a vertex: the one before is still in the window.
                const sr_3d_pick_vertex_t* previous = k > 0 ? &window[(k + 2) % 3] : NULL;
                if (previous != NULL && previous->index == index)
                {
                    *vertex = *previous;
                }
                else
                {
                    sr_fixed_t world[3];
                    sr_3d_pick_world(&pick, index, world);
                    sr_3d_pick_vertex(&pick, world, index, vertex);
                }
                if (k < 2) { continue; }
                // Every other triangle swaps its first two vertices, keeping the strip's winding.
                const bool odd = ((k - 2) & 1) != 0;
                const sr_3d_pick_vertex_t* first = &window[(k + (odd ? 2 : 1)) % 3];
                const sr_3d_pick_vertex_t* second = &window[(k + (odd ? 1 : 2)) % 3];
                int64_t t;
                sr_fixed_t weights[3];
                if (sr_3d_pick_triangle(&pick, first, second, vertex, sides, &t, weights) && t >= near && t < best)
                {
                    best = t;
                    found = true;
                    met[0] = *first;
                    met[1] = *second;
                    met[2] = *vertex;
                    met_weights[0] = weights[0];
                    met_weights[1] = weights[1];
                    met_weights[2] = weights[2];
                    hit->submesh = (uint16_t)s;
                    hit->triangle = (uint16_t)triangle;
                }
                ++triangle;
            }
            strip += length;
        }
    }
    if (!found) { return false; }

    hit->t = (sr_fixed_t)best;
    int64_t normal[3] = {
        ((int64_t)met[1].a[1] - met[0].a[1]) * ((int64_t)met[2].a[2] - met[0].a[2]) - ((int64_t)met[1].a[2] - met[0].a[2]) * ((int64_t)met[2].a[1] - met[0].a[1]),
        ((int64_t)met[1].a[2] - met[0].a[2]) * ((int64_t)met[2].a[0] - met[0].a[0]) - ((int64_t)met[1].a[0] - met[0].a[0]) * ((int64_t)met[2].a[2] - met[0].a[2]),
        ((int64_t)met[1].a[0] - met[0].a[0]) * ((int64_t)met[2].a[1] - met[0].a[1]) - ((int64_t)met[1].a[1] - met[0].a[1]) * ((int64_t)met[2].a[0] - met[0].a[0]),
    };
    // Brought under 2^29, so that sr_3d_normalize3's squared length fits in 64 bits.
    const uint64_t bits = sr_3d_magnitude64(normal[0]) | sr_3d_magnitude64(normal[1]) | sr_3d_magnitude64(normal[2]);
    int32_t down = 0;
    while ((bits >> down) >= ((uint64_t)1 << 29)) { ++down; }
    for (int32_t i = 0; i < 3; ++i)
    {
        hit->vertices[i] = (uint16_t)met[i].index;
        hit->weights[i] = met_weights[i];
        const int64_t point = (int64_t)met[0].world[i] * met_weights[0] + (int64_t)met[1].world[i] * met_weights[1] + (int64_t)met[2].world[i] * met_weights[2];
        hit->point[i] = (sr_fixed_t)((point + (SR_FIXED_1 / 2)) >> SR_FIXED_SHIFT);
        const sr_fixed_t n = (sr_fixed_t)(normal[i] >> down);
        hit->normal[i] = pick.mirrored ? -n : n;
    }
    sr_3d_normalize3(hit->normal);
    hit->texel[0] = 0;
    hit->texel[1] = 0;
    return true;
}

// What a mesh's stored texture coordinates are scaled by along an axis, 0 for u and 1 for v: its
// scale times the material's.
static inline sr_fixed_t sr_3d_texcoord_scale(const sr_3d_mesh_t* mesh, const sr_3d_material_t* material, uint32_t axis)
{
    const sr_fixed_t scale = mesh->texcoords0_scale != 0 ? mesh->texcoords0_scale : SR_FIXED_1;
    return material->texcoord_scale[axis] != 0 ? SR_FIXED_MUL(scale, material->texcoord_scale[axis]) : scale;
}

void sr_3d_hit_texcoords(const sr_3d_mesh_t* mesh, const sr_3d_hit_t* hit, const sr_3d_material_t* material, sr_fixed_t* uv)
{
    assert(mesh != NULL);
    assert(hit != NULL);
    assert(uv != NULL);
    uv[0] = 0;
    uv[1] = 0;
    if (mesh->texcoords0 == NULL) { return; }
    if (material == NULL)
    {
        assert(hit->submesh < mesh->submeshes_count);
        material = mesh->submeshes[hit->submesh].material;
        assert(material != NULL);
    }
    // Blended before scaling, as drawing scales each vertex's (sr_3d_uv): coordinates under
    // 2^16 and weights summing to SR_FIXED_1 make a sum under 2^28, and times a scale under
    // 2^31 it fits 64 bits.
    for (uint32_t i = 0; i < 2; ++i)
    {
        int64_t sum = 0;
        for (uint32_t k = 0; k < 3; ++k)
        {
            assert(hit->vertices[k] < mesh->vertices_count);
            sum += (int64_t)mesh->texcoords0[hit->vertices[k] * SR_3D_TEXCOORD_SIZE + i] * hit->weights[k];
        }
        uv[i] = (sr_fixed_t)(((sum * sr_3d_texcoord_scale(mesh, material, i)) >> (16 + SR_FIXED_SHIFT)) + material->texcoord_offset[i]);
    }
}

// A skin's bone in a pose, as its vertices are transformed: stored positions to view space as
// sr_3d_geometry_t's modelview and positions_translation take them, and its normals as they are
// lit (sr_3d_begin): either the light and half vector turned into the bone's space at rest,
// scaled for normals, so that the mesh's own normals are lit as they are stored, or what turns
// the normals into transformed_normals (into model space, the bone's rotation alone, or into
// view space by the normal matrix).
typedef struct
{
    sr_fixed_t m[3][3];
    sr_fixed_t t[3];
    sr_fixed_t n[3][3];
    sr_fixed_t light[3];
    sr_fixed_t half[3];
} sr_3d_bone_t;

// A light in view space, for a mesh that one directional light isn't all that lights: worked out
// once a mesh, in its scratch, so whole words alone.
typedef struct
{
    sr_fixed_t position[3];             // Omni and spot: where it is.
    sr_fixed_t direction[3];            // Directional and spot: against the way it shines, of unit length.
    sr_fixed_t half[3];                 // Directional: halfway between direction and the viewer, of unit length.
    sr_3d_color_t color;                // Each channel under 128.
    sr_fixed_t attenuation[3];          // Omni and spot.
    sr_fixed_t cutoff;                  // Spot: the cosine of its angle, the least that it lights.
    uint32_t exponent;                  // Spot: 0 to 128.
    sr_fixed_t highlight;               // How bright it is next to the first light, for a textured material's highlights.
    uint32_t type;                      // SR_3D_LIGHT_DIRECTIONAL to SR_3D_LIGHT_SPOT.
} sr_3d_view_light_t;

// How a mesh is lit where one light and half vector don't do for all of it
// (sr_3d_submesh_lighting_t::apart), one of two ways:
// - A skin's mesh per bone: each vertex with its bone's light and half vector, or two bones'
//   blended by its weight, which lights the blended normal as turning it would, specular included.
// - By several lights, or an omni or spot one (lights_count above 0): each vertex by every light,
//   from its position, all in view space. The submesh lighting's diffuse and specular are then the
//   material's own, not times a light's colour.
typedef struct
{
    const sr_3d_skin_vertex_t* vertices; // The skin's vertices,
    const sr_3d_bone_t* bones;          // its bones in the pose, with their light and half vector,
    uint32_t rigid_count;               // and how many vertices are on one bone.
    bool reversed;                      // Whether to reverse the light and half vector, for the triangles drawn clockwise.
    const sr_3d_view_light_t* lights;   // The lights,
    uint32_t lights_count;              // how many there are, 0 for per bone,
    const sr_fixed_t* positions;        // and the mesh's view-space positions.
} sr_3d_apart_lighting_t;

// A submesh's lighting: the light as its normals are lit (in view space for a flat
// material, whose face normals are in view space; otherwise in the mesh's lit space, see
// sr_3d_begin) with the material's colours multiplied by the light's, worked out once per
// submesh rather than per vertex. A skin's mesh may be lit per bone instead. It stays the size
// it was without that: sr_3d_emit keeps two on its stack, and a larger frame took a register
// from the triangle loop that is inlined into it.
typedef struct
{
    sr_fixed_t direction[3];        // Towards the light: L.
    sr_fixed_t half[3];             // Halfway between L and the viewer (view space's +z): H.
    const sr_3d_apart_lighting_t* apart;  // If lit per bone or by several lights, how; otherwise NULL.
    sr_3d_color_t ambient;                // The material's emissive, and the ambient light times its diffuse.
    sr_3d_color_t diffuse;                // The material's diffuse (white for a textured material) times the light's colour.
    sr_3d_color_t specular;               // The material's specular times the light's colour; an untextured material's only (a textured one's is the scanline's: sr_3d_interpolation_context_t::specular).
    uint32_t shininess;             // The material's, as a whole number.
    sr_fixed_t specular_cutoff;     // The least N.H that adds any specular: below it (N.H)^shininess rounds to 0. At least 1; INT32_MAX without specular.
    uint8_t texcoord;               // Where a vertex's texture coordinate goes: SR_3D_VERTEX_TEXCOORD, or after s (SR_3D_VERTEX_TEXCOORD_SPECULAR).
    bool textured;                  // Whether the material has a diffuse map, which diffuse is then the light's colour for.
    bool specular_on;               // Whether specular isn't { 0, 0, 0 }.
    bool shade_apart;               // Whether every vertex is shaded by sr_3d_shade_apart, not inline: with specular, by several lights, or per bone reversed. Per bone, a vertex on two bones is too.
} sr_3d_submesh_lighting_t;

// x^n, for x above 0 (1 for any x from 1 up), by squaring: at most 12 multiplies for n up to 128.
// The result starts at the first power of x it takes (x^(2^k) for n's k low zero bits) rather
// than at 1, which saves multiplying by 1. It doesn't stop early where the squares reach 0:
// sr_3d_shade takes it only for N.H at least the cutoff, where they never do. Past the first
// test every value is under SR_FIXED_1, so their products fit 32 bits (2 * SR_FIXED_SHIFT
// bits) and it multiplies in 32 bits rather than SR_FIXED_MUL's 64.
static inline sr_fixed_t sr_3d_power_of_unit(sr_fixed_t x, uint32_t n)
{
    assert(x > 0);
    if (n == 0 || x >= SR_FIXED_1) { return SR_FIXED_1; }
    while ((n & 1u) == 0)
    {
        x = (x * x) >> SR_FIXED_SHIFT;
        n >>= 1;
    }
    sr_fixed_t result = x;
    n >>= 1;
    while (n != 0)
    {
        x = (x * x) >> SR_FIXED_SHIFT;
        if ((n & 1u) != 0) { result = (result * x) >> SR_FIXED_SHIFT; }
        n >>= 1;
    }
    return result;
}

// The least N.H whose power sr_3d_shade doesn't round to 0, so that it can skip the power below
// it: the least x from 1 with x^shininess above 0. The multiplies truncate values from 0 to 1, so
// x^n doesn't fall as x grows, and a binary search over x finds it exactly: up to 12 powers, once
// per submesh. Below it the specular term adds nothing whatever its colour, so it holds for any
// material and light.
static sr_fixed_t sr_3d_specular_cutoff_of(uint32_t shininess)
{
    sr_fixed_t low = 1;               // The cutoff is at least low (sr_3d_shade wants N.H > 0)...
    sr_fixed_t high = SR_FIXED_1;     // ...and at most high, as 1^n is 1.
    while (low < high)
    {
        const sr_fixed_t middle = low + (high - low) / 2;
        if (sr_3d_power_of_unit(middle, shininess) > 0) { high = middle; }
        else { low = middle + 1; }
    }
    return low;
}

// Adds the ambient light times a material's diffuse. Not inlined, as what runs for every mesh barely
// fits in the ESP32's instruction cache (worlds of small meshes were 5 to 15% slower with this and
// a few more lines among it).
static SR_NOINLINE void sr_3d_add_ambient(sr_3d_color_t* color, const sr_3d_color_t* diffuse, const sr_3d_color_t* ambient)
{
    color->r += SR_FIXED_MUL(diffuse->r, ambient->r);
    color->g += SR_FIXED_MUL(diffuse->g, ambient->g);
    color->b += SR_FIXED_MUL(diffuse->b, ambient->b);
}

// The submesh's lighting for a material, from the light's direction and half vector (as the
// material's normals are lit) and colour, and the ambient light: not per bone (sr_3d_lighting_apart).
static void sr_3d_lighting_of(sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material, const sr_fixed_t* direction, const sr_fixed_t* half, const sr_3d_color_t* color, const sr_3d_color_t* ambient)
{
    for (int32_t i = 0; i < 3; ++i)
    {
        lighting->direction[i] = direction[i];
        lighting->half[i] = half[i];
    }
    lighting->apart = NULL;
    lighting->textured = material->diffuse_map != NULL;
    const sr_3d_color_t diffuse = material->diffuse_map != NULL ? (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } : material->diffuse;
    lighting->ambient = material->emissive;
    if ((ambient->r | ambient->g | ambient->b) != 0) { sr_3d_add_ambient(&lighting->ambient, &diffuse, ambient); }
    lighting->diffuse.r = SR_FIXED_MUL(diffuse.r, color->r);
    lighting->diffuse.g = SR_FIXED_MUL(diffuse.g, color->g);
    lighting->diffuse.b = SR_FIXED_MUL(diffuse.b, color->b);
    lighting->specular.r = SR_FIXED_MUL(material->specular.r, color->r);
    lighting->specular.g = SR_FIXED_MUL(material->specular.g, color->g);
    lighting->specular.b = SR_FIXED_MUL(material->specular.b, color->b);
    // shade multiplies them by N.L and (N.H)^shininess, each at most 1, in 32 bits.
    assert(lighting->diffuse.r < SR_INT32_TO_FIXED(128) && lighting->diffuse.g < SR_INT32_TO_FIXED(128) && lighting->diffuse.b < SR_INT32_TO_FIXED(128));
    assert(lighting->textured || (lighting->specular.r < SR_INT32_TO_FIXED(128) && lighting->specular.g < SR_INT32_TO_FIXED(128) && lighting->specular.b < SR_INT32_TO_FIXED(128)));
    lighting->specular_on = material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0;
    lighting->texcoord = (uint8_t)(lighting->textured && lighting->specular_on ? SR_3D_VERTEX_TEXCOORD_SPECULAR : SR_3D_VERTEX_TEXCOORD);
    sr_fixed_t shininess = (material->shininess + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT;
    lighting->shininess = shininess < 0 ? 0u : shininess > 128 ? 128u : (uint32_t)shininess;
    lighting->specular_cutoff = lighting->specular_on ? sr_3d_specular_cutoff_of(lighting->shininess) : INT32_MAX;
    lighting->shade_apart = lighting->specular_on;
}

// Makes a submesh's lighting (sr_3d_lighting_of's), and lighting_cw if it draws clockwise
// triangles, per bone or by several lights: apart[0] as it is, apart[1] reversed. Not inlined, so
// that sr_3d_emit, which the triangle loop is inlined into, changes as little as it can.
static SR_NOINLINE void sr_3d_lighting_apart(sr_3d_submesh_lighting_t* lighting, sr_3d_submesh_lighting_t* lighting_cw, bool clockwise, const sr_3d_apart_lighting_t* apart)
{
    assert(!apart[0].reversed && apart[1].reversed);
    lighting->apart = &apart[0];
    if (apart[0].lights_count != 0) { lighting->shade_apart = true; }
    if (clockwise)
    {
        lighting_cw->apart = &apart[1];
        lighting_cw->shade_apart = true;
    }
}

static inline bool sr_3d_light_on(const sr_3d_light_t* light)
{
    return (light->color.r | light->color.g | light->color.b) != 0;
}

// The colour of the first light that is on, or black if none is.
static const sr_3d_color_t* sr_3d_first_light(const sr_3d_lighting_t* lighting)
{
    uint32_t first = 0;
    while (first < SR_3D_MAX_LIGHTS - 1 && !sr_3d_light_on(&lighting->lights[first])) { ++first; }
    return &lighting->lights[first].color;
}

// The specular colour a textured material's scanlines add s times
// (sr_3d_interpolation_context_t::specular): the material's times the first light's. Not inlined: it
// is only for textured materials with specular, once per submesh.
static SR_NOINLINE void sr_3d_specular_color_of(int32_t* specular, const sr_3d_material_t* material, const sr_3d_lighting_t* lighting)
{
    const sr_3d_color_t* light = sr_3d_first_light(lighting);
    const sr_fixed_t products[3] = {
        SR_FIXED_MUL(material->specular.r, light->r),
        SR_FIXED_MUL(material->specular.g, light->g),
        SR_FIXED_MUL(material->specular.b, light->b),
    };
    for (int32_t i = 0; i < 3; ++i)
    {
        const int32_t value = products[i] >> (SR_FIXED_SHIFT - SR_3D_SPECULAR_SHIFT);
        specular[i] = value < 0 ? 0 : value > SR_3D_SPECULAR_MAX ? SR_3D_SPECULAR_MAX : value;
    }
}

// A vertex's (or a flat triangle's) lit colour, 0 to 255 (more where the lighting
// saturates), from the light and half vector L and H (the lighting's, or its bones'), divided
// by z as one_over_z has it if perspective (see sr_3d_corrects_perspective): one_over_z is
// scaled by SR_3D_ONE_OVER_Z_SHIFT; colour/z is not, so the scale is removed here. specular is
// a constant where it is inlined: the lighting's specular_on (see sr_3d_shade_vertex). A textured
// material's specular term is added after the texel, per pixel, so it isn't added here: the
// highlight's strength s ((N.H)^shininess, 0 to 255) goes into color[3] instead, divided by
// z likewise, and the scanline adds s times the specular colour.
static SR_ALWAYS_INLINE void sr_3d_shade(sr_fixed_t *color, const sr_3d_submesh_lighting_t* lighting, const sr_fixed_t* L, const sr_fixed_t* H, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, bool specular)
{
    // N.L from 0 to 1. A stored normal is rounded to 8 bits, so it can be a little longer than 1
    // (up to 0.7%), and N.L with it; past 1 is only that error, and would overflow the 32 bits
    // that N.L times the light's colour has below.
    sr_fixed_t NdotL = sr_3d_dot3(N, L);
    if (NdotL < 0) NdotL = 0;
    if (NdotL > SR_FIXED_1) NdotL = SR_FIXED_1;

    // Ambient and diffuse are modulated by the vertex colour (as with OpenGL's
    // GL_COLOR_MATERIAL in its default GL_AMBIENT_AND_DIFFUSE mode, and the PS1's GTE). A
    // textured material's diffuse is the light's colour alone: the whole of it, ambient
    // included, is modulated by the texel per pixel. N.L is at most 1 and the diffuse under 128
    // (sr_3d_lighting_of), so their product fits in 32 bits.
    sr_fixed_t r = lighting->ambient.r * rgba[0];
    sr_fixed_t g = lighting->ambient.g * rgba[1];
    sr_fixed_t b = lighting->ambient.b * rgba[2];
    r += ((NdotL * lighting->diffuse.r) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[0];
    g += ((NdotL * lighting->diffuse.g) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[1];
    b += ((NdotL * lighting->diffuse.b) >> SR_FIXED_SHIFT) * (sr_fixed_t)rgba[2];

    // Blinn-Phong's specular term, only on the side facing the light, and not modulated by
    // the vertex colour.
    sr_fixed_t s = 0;
    if (specular && NdotL > 0)
    {
        const sr_fixed_t NdotH = sr_3d_dot3(N, H);
        if (NdotH >= lighting->specular_cutoff)
        {
            const sr_fixed_t factor = sr_3d_power_of_unit(NdotH, lighting->shininess);
            if (lighting->textured)
            {
                s = factor * 255;
            }
            else
            {
                // At most 1 times under 128 (sr_3d_lighting_of): 32 bits, then 0 to 255.
                r += ((factor * lighting->specular.r) >> SR_FIXED_SHIFT) * 255;
                g += ((factor * lighting->specular.g) >> SR_FIXED_SHIFT) * 255;
                b += ((factor * lighting->specular.b) >> SR_FIXED_SHIFT) * 255;
            }
        }
    }

    if (perspective)
    {
        r = (sr_fixed_t)(((int64_t)r * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        g = (sr_fixed_t)(((int64_t)g * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        b = (sr_fixed_t)(((int64_t)b * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        s = (sr_fixed_t)(((int64_t)s * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
    }
    color[0] = r;
    color[1] = g;
    color[2] = b;
    if (specular && lighting->textured)
    {
        color[3] = s;
    }
}

// The most that a light's strength comes to where its attenuation is under 1: with a colour under
// 128, their product fits in 64 bits, and is brought under 128 again.
#define SR_3D_LIGHT_STRENGTH_MAX SR_INT32_TO_FIXED(128)

// How strongly an omni or spot light reaches view-space position P, and L, the unit vector from P
// towards it: 0 for not at all.
static sr_fixed_t sr_3d_light_reach(sr_fixed_t* L, const sr_3d_view_light_t* light, const sr_fixed_t* P)
{
    int64_t squared = 0;
    int64_t D[3];
    for (int32_t i = 0; i < 3; ++i)
    {
        // A difference of two sr_fixed_t is under 2^32, so three squares could wrap: one past
        // 2^30, a quarter of a million units away, is out of any light's reach.
        D[i] = (int64_t)light->position[i] - P[i];
        if (D[i] > ((int64_t)1 << 30) || D[i] < -((int64_t)1 << 30)) { return 0; }
        squared += D[i] * D[i];
    }
    // At the light itself, it shines from the viewer's side.
    L[0] = 0;
    L[1] = 0;
    L[2] = SR_FIXED_1;
    int64_t distance = 0;
    if (squared != 0)
    {
        int32_t shift;
        const sr_fixed_t r = sr_3d_reciprocal_sqrt64(squared, &shift);
        for (int32_t i = 0; i < 3; ++i)
        {
            L[i] = sr_3d_scale_by_reciprocal(D[i], r, shift);
            distance += (D[i] * L[i]) >> SR_FIXED_SHIFT;
        }
    }
    sr_fixed_t strength = SR_FIXED_1;
    if (light->type == SR_3D_LIGHT_SPOT)
    {
        const sr_fixed_t cosine = sr_3d_dot3(L, light->direction);
        if (cosine < light->cutoff || cosine <= 0) { return 0; }
        strength = sr_3d_power_of_unit(cosine, light->exponent);
    }
    // c + (l + q * d) * d, the distance under 2^31.
    const int64_t slope = light->attenuation[1] + ((light->attenuation[2] * distance) >> SR_FIXED_SHIFT);
    if (slope > INT32_MAX) { return 0; }
    const int64_t divisor = light->attenuation[0] + ((slope * distance) >> SR_FIXED_SHIFT);
    // Past this, a strength of 1 rounds to 0.
    if (divisor > ((int64_t)SR_FIXED_1 << SR_FIXED_SHIFT)) { return 0; }
    const uint32_t fades = divisor < 1 ? 1u : (uint32_t)divisor;
    const uint32_t share = ((uint32_t)SR_FIXED_1 << SR_FIXED_SHIFT) / fades;
    const int64_t reached = ((int64_t)strength * share) >> SR_FIXED_SHIFT;
    return reached > SR_3D_LIGHT_STRENGTH_MAX ? SR_3D_LIGHT_STRENGTH_MAX : (sr_fixed_t)reached;
}

// A sum of lights times a material's colour, from 0 to under 128, so that times a mesh colour it
// fits in 32 bits. Lights of negative colours, which M3G has, can take a sum below 0.
static inline sr_fixed_t sr_3d_lights_times(int64_t sum, sr_fixed_t color)
{
    if (sum <= 0) { return 0; }
    if (sum > INT32_MAX) { sum = INT32_MAX; }
    const int64_t product = (sum * color) >> SR_FIXED_SHIFT;
    return product < 0 ? 0 : product >= SR_INT32_TO_FIXED(128) ? SR_INT32_TO_FIXED(128) - 1 : (sr_fixed_t)product;
}

// shade for vertex v by several lights (sr_3d_apart_lighting_t::lights), with N of unit length as
// sr_fixed_t, in view space. A light that N faces away from is skipped before its distance is
// divided by, and before its specular.
static SR_NOINLINE void sr_3d_shade_lights(sr_fixed_t *color, const sr_3d_submesh_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, uint32_t v)
{
    const sr_3d_apart_lighting_t* apart = lighting->apart;
    const sr_fixed_t* P = &apart->positions[v * SR_3D_POSITION_SIZE];
    const sr_fixed_t facing[3] = { apart->reversed ? -N[0] : N[0], apart->reversed ? -N[1] : N[1], apart->reversed ? -N[2] : N[2] };
    int64_t diffuse[3] = { 0, 0, 0 };
    int64_t specular[3] = { 0, 0, 0 };
    int64_t highlight = 0;
    for (uint32_t i = 0; i < apart->lights_count; ++i)
    {
        const sr_3d_view_light_t* light = &apart->lights[i];
        sr_fixed_t reached[3];
        const sr_fixed_t* L = light->direction;
        sr_fixed_t strength = SR_FIXED_1;
        if (light->type != SR_3D_LIGHT_DIRECTIONAL)
        {
            strength = sr_3d_light_reach(reached, light, P);
            if (strength == 0) { continue; }
            L = reached;
        }
        sr_fixed_t NdotL = sr_3d_dot3(facing, L);
        if (NdotL <= 0) { continue; }
        if (NdotL > SR_FIXED_1) { NdotL = SR_FIXED_1; }
        // Each at most 1 times 128 times 128.
        const int64_t lit = SR_FIXED_MUL(NdotL, strength);
        diffuse[0] += (lit * light->color.r) >> SR_FIXED_SHIFT;
        diffuse[1] += (lit * light->color.g) >> SR_FIXED_SHIFT;
        diffuse[2] += (lit * light->color.b) >> SR_FIXED_SHIFT;
        if (!lighting->specular_on) { continue; }
        sr_fixed_t halfway[3];
        const sr_fixed_t* H = light->half;
        if (light->type != SR_3D_LIGHT_DIRECTIONAL)
        {
            halfway[0] = L[0];
            halfway[1] = L[1];
            halfway[2] = L[2] + SR_FIXED_1;
            sr_3d_normalize3(halfway);
            H = halfway;
        }
        const sr_fixed_t NdotH = sr_3d_dot3(facing, H);
        if (NdotH < lighting->specular_cutoff) { continue; }
        const int64_t factor = SR_FIXED_MUL(sr_3d_power_of_unit(NdotH, lighting->shininess), strength);
        specular[0] += (factor * light->color.r) >> SR_FIXED_SHIFT;
        specular[1] += (factor * light->color.g) >> SR_FIXED_SHIFT;
        specular[2] += (factor * light->color.b) >> SR_FIXED_SHIFT;
        highlight += (factor * light->highlight) >> SR_FIXED_SHIFT;
    }

    // As sr_3d_shade has them.
    sr_fixed_t r = lighting->ambient.r * rgba[0] + sr_3d_lights_times(diffuse[0], lighting->diffuse.r) * rgba[0];
    sr_fixed_t g = lighting->ambient.g * rgba[1] + sr_3d_lights_times(diffuse[1], lighting->diffuse.g) * rgba[1];
    sr_fixed_t b = lighting->ambient.b * rgba[2] + sr_3d_lights_times(diffuse[2], lighting->diffuse.b) * rgba[2];
    sr_fixed_t s = 0;
    if (lighting->specular_on && lighting->textured)
    {
        s = (highlight > SR_FIXED_1 ? SR_FIXED_1 : (sr_fixed_t)highlight) * 255;
    }
    else if (lighting->specular_on)
    {
        r += sr_3d_lights_times(specular[0], lighting->specular.r) * 255;
        g += sr_3d_lights_times(specular[1], lighting->specular.g) * 255;
        b += sr_3d_lights_times(specular[2], lighting->specular.b) * 255;
    }
    if (perspective)
    {
        r = (sr_fixed_t)(((int64_t)r * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        g = (sr_fixed_t)(((int64_t)g * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        b = (sr_fixed_t)(((int64_t)b * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        s = (sr_fixed_t)(((int64_t)s * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
    }
    color[0] = r;
    color[1] = g;
    color[2] = b;
    if (lighting->specular_on && lighting->textured) { color[3] = s; }
}

// shade for vertex v with a specular term, or lit per bone or by several lights (see
// sr_3d_submesh_lighting_t), or both. Not
// inlined: few materials have specular, and with it in the vertex assembly every vertex was
// slower (its colour no longer fitted in registers); likewise blending two bones' light. A vertex
// on two bones is lit with their light and half vector blended by its weight, which N.L and N.H
// are linear in.
static SR_NOINLINE void sr_3d_shade_apart(sr_fixed_t *color, const sr_3d_submesh_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, uint32_t v)
{
    const sr_fixed_t* L = lighting->direction;
    const sr_fixed_t* H = lighting->half;
    sr_fixed_t bone_L[3];
    sr_fixed_t bone_H[3];
    const sr_3d_apart_lighting_t* bones = lighting->apart;
    if (bones != NULL && bones->lights_count != 0)
    {
        // From a stored normal, 127 for 1, to SR_FIXED_1 for 1.
        const sr_fixed_t unit[3] = { (N[0] * 8257 + 128) >> 8, (N[1] * 8257 + 128) >> 8, (N[2] * 8257 + 128) >> 8 };
        sr_3d_shade_lights(color, lighting, unit, rgba, one_over_z, perspective, v);
        return;
    }
    if (bones != NULL)
    {
        const sr_3d_skin_vertex_t* skin_vertex = &bones->vertices[v];
        const sr_3d_bone_t* first = &bones->bones[skin_vertex->bones[0]];
        L = first->light;
        H = first->half;
        if (v >= bones->rigid_count)
        {
            // Scaled for normals, each is at most about 2^17 (sr_3d_dot3), so a difference
            // times a weight up to 256 fits 32 bits.
            const sr_3d_bone_t* second = &bones->bones[skin_vertex->bones[1]];
            const int32_t weight = sr_3d_skin_weight(skin_vertex->weight);
            for (int32_t i = 0; i < 3; ++i)
            {
                bone_L[i] = first->light[i] + (((second->light[i] - first->light[i]) * weight + 128) >> 8);
                bone_H[i] = first->half[i] + (((second->half[i] - first->half[i]) * weight + 128) >> 8);
            }
            L = bone_L;
            H = bone_H;
        }
        if (bones->reversed)
        {
            for (int32_t i = 0; i < 3; ++i)
            {
                bone_L[i] = -L[i];
                bone_H[i] = -H[i];
            }
            L = bone_L;
            H = bone_H;
        }
    }
    if (lighting->specular_on) { sr_3d_shade(color, lighting, L, H, N, rgba, one_over_z, perspective, true); }
    else { sr_3d_shade(color, lighting, L, H, N, rgba, one_over_z, perspective, false); }
}

// shade for vertex v, with a specular term if the lighting has one, and per bone if it is,
// which only a skin's mesh (skinned) can be. A vertex on one bone, lit from the front without
// specular, is shaded here with its bone's light: through sr_3d_shade_apart, a skin's diffuse
// vertices were each slower than turning their normals had been. Without skinned, the meshes
// without a skin don't test for bones: it took them registers (sr_3d_assemble_vertex).
static SR_ALWAYS_INLINE void sr_3d_shade_vertex(sr_fixed_t *color, const sr_3d_submesh_lighting_t* lighting, const sr_fixed_t* N, const uint8_t* rgba, sr_fixed_t one_over_z, bool perspective, uint32_t v, bool skinned)
{
    assert(skinned || lighting->apart == NULL || lighting->shade_apart);
    const sr_fixed_t* L = lighting->direction;
    const sr_fixed_t* H = lighting->half;
    const sr_3d_apart_lighting_t* bones = lighting->apart;
    if (skinned && bones != NULL && !lighting->shade_apart)
    {
        if (v >= bones->rigid_count)
        {
            sr_3d_shade_apart(color, lighting, N, rgba, one_over_z, perspective, v);
            return;
        }
        const sr_3d_bone_t* bone = &bones->bones[bones->vertices[v].bones[0]];
        L = bone->light;
        H = bone->half;
    }
    if (lighting->shade_apart)
    {
        sr_3d_shade_apart(color, lighting, N, rgba, one_over_z, perspective, v);
    }
    else
    {
        sr_3d_shade(color, lighting, L, H, N, rgba, one_over_z, perspective, false);
    }
}

// A texture coordinate. scale is sr_3d_mesh_t::texcoords0_scale's (SR_FIXED_1 for 0). With
// perspective, u and v in the map's units divided by z: one_over_z is scaled by
// SR_3D_ONE_OVER_Z_SHIFT, so u/z and v/z come out scaled too, and are taken to texels as
// they are corrected (sr_3d_correct_perspective). Affine, they are in texels already, times
// map's width and height, as a perspective run's are: interpolated in the map's units, a step
// across a large triangle rounded to 1/4096 of the map built up to more than a texel, and
// differently on each side of an edge, which showed as a seam where the texture repeats.
static inline void sr_3d_uv(sr_fixed_t *uv, const uint16_t* texcoord, sr_fixed_t scale, sr_fixed_t one_over_z, bool perspective, const sr_backbuffer_t* map)
{
    // One multiply for every case, kept small: sr_3d_assemble_vertex inlines it twice, and
    // branches for each case grew it enough to slow untextured meshes too. Affine, scale times
    // the map's size is under 2^31 (sr_3d_mesh_t::texcoords0_scale).
    sr_fixed_t scale_u = scale;
    sr_fixed_t scale_v = scale;
    if (!perspective)
    {
        scale_u = scale * map->width;
        scale_v = scale * map->height;
    }
    sr_fixed_t u = (sr_fixed_t)(((int64_t)*texcoord++ * scale_u) >> 16);
    sr_fixed_t v = (sr_fixed_t)(((int64_t)*texcoord * scale_v) >> 16);
    if (perspective)
    {
        u = SR_FIXED_MUL(u, one_over_z);
        v = SR_FIXED_MUL(v, one_over_z);
    }
    *uv++ = u;
    *uv   = v;
}

// Whether a material has a texture with mipmaps.
static inline bool sr_3d_mipmapped(const sr_3d_material_t* material)
{
    return material->diffuse_map != NULL && material->diffuse_map->mipmaps_count != 0;
}

// Whether a material has a texture and scales or offsets its coordinates.
static inline bool sr_3d_moves_texcoords(const sr_3d_material_t* material)
{
    return material->diffuse_map != NULL && (material->texcoord_scale[0] | material->texcoord_scale[1] | material->texcoord_offset[0] | material->texcoord_offset[1]) != 0;
}

// sr_3d_uv for a material that scales or offsets its texture coordinates
// (sr_3d_moves_texcoords): the same to the bit as sr_3d_uv where only the scale differs from a
// mesh's texcoords0_scale. Along an axis that repeats, an offset's whole turns are dropped, so
// that one that keeps growing stays in range.
static SR_NOINLINE void sr_3d_uv_moved(sr_fixed_t* uv, const uint16_t* texcoord, const sr_3d_mesh_t* mesh, sr_fixed_t one_over_z, bool perspective, const sr_3d_material_t* material)
{
    for (uint32_t i = 0; i < 2; ++i)
    {
        const bool repeats = (material->texture_wrap & (i == 0 ? SR_3D_TEXTURE_REPEAT_U : SR_3D_TEXTURE_REPEAT_V)) != 0;
        const sr_fixed_t offset = repeats ? material->texcoord_offset[i] & SR_FIXED_FRAC_MASK : material->texcoord_offset[i];
        const int64_t scale = sr_3d_texcoord_scale(mesh, material, i);
        if (perspective)
        {
            const sr_fixed_t moved = (sr_fixed_t)(((texcoord[i] * scale) >> 16) + offset);
            uv[i] = SR_FIXED_MUL(moved, one_over_z);
        }
        else
        {
            const int32_t size = i == 0 ? material->diffuse_map->width : material->diffuse_map->height;
            uv[i] = (sr_fixed_t)(((texcoord[i] * scale * size) >> 16) + (int64_t)offset * size);
        }
    }
}

// Which way the triangle's (V1 - V0) x (V2 - V0) faces: negative towards the camera (the eye
// is at the origin of view space; under an orthographic projection, orthographic, a constant,
// every point is seen along -z, so only the normal's z counts), counter-clockwise on the
// screen; positive away from it, clockwise; 0 for a degenerate triangle (a strip's turn) or one
// seen edge-on, which neither side draws. The products are kept whole: rounding each one to sr_fixed_t first
// leaves nothing but noise of the normal of a small triangle, which then gets culled or
// kept at random. Edge vectors are assumed to fit in sr_fixed_t, so every product is a
// 32x32 -> 64-bit multiply, which is much cheaper than a 64x64 one on the ESP32-S3.
// normal gets that cross product, scaled down to fit in sr_fixed_t (not to unit length):
// the face normal, which faces the camera for a counter-clockwise triangle.
static inline int64_t sr_3d_facing_normal(const sr_fixed_t* V0, const sr_fixed_t* V1, const sr_fixed_t* V2, sr_fixed_t* normal, bool orthographic)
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
    if (SR_NEVER_TAKEN(orthographic)) { return -(int64_t)(int32_t)N[2]; }
    return (int64_t)(int32_t)N[0] * V0[0] + (int64_t)(int32_t)N[1] * V0[1] + (int64_t)(int32_t)N[2] * V0[2];
}

// sr_3d_facing_normal's sides, as bits: SR_3D_SIDE_CCW for a triangle counter-clockwise on the
// screen, SR_3D_SIDE_CW for a clockwise one, 0 for neither.
#define SR_3D_SIDE_CCW 1u
#define SR_3D_SIDE_CW 2u

static inline uint32_t sr_3d_facing_side(int64_t facing)
{
    return facing < 0 ? SR_3D_SIDE_CCW : facing > 0 ? SR_3D_SIDE_CW : 0u;
}

// The sides of the screen a material's triangles are drawn on (SR_3D_SIDE_CCW and/or
// SR_3D_SIDE_CW): its front faces' (counter-clockwise, or clockwise under a mirrored
// transform), its back faces' or both, by its culling.
static inline uint32_t sr_3d_culling_sides(const sr_3d_material_t* material, bool mirrored)
{
    const uint32_t front = mirrored ? SR_3D_SIDE_CW : SR_3D_SIDE_CCW;
    return material->culling == SR_3D_CULL_NONE ? (SR_3D_SIDE_CCW | SR_3D_SIDE_CW) :
        material->culling == SR_3D_CULL_FRONT ? (front ^ (SR_3D_SIDE_CCW | SR_3D_SIDE_CW)) : front;
}

// Whether a material writes colour: one with SR_3D_COLOR_WRITE_OFF has vertices of x, y and 1/z
// alone (SR_3D_VERTEX_SIZE_Z), neither lit nor textured.
static inline bool sr_3d_writes_color(const sr_3d_material_t* material)
{
    return (material->compositing & SR_3D_COLOR_WRITE_OFF) == 0;
}

// Whether a material's diffuse map is keyed (sr_backbuffer_type_keyed): its key is cut out of
// the colour and, drawn depth alone, of the depth (sr_3d_keyed_depth).
static inline bool sr_3d_keyed(const sr_3d_material_t* material)
{
    return material->diffuse_map != NULL && (material->diffuse_map->type & sr_backbuffer_type_keyed) != 0;
}

// Whether a material's diffuse map is an alpha pixmap (sr_backbuffer_type_alpha): its texels
// blend by their alpha, and those of alpha 0 are cut out as a key is.
static inline bool sr_3d_alpha(const sr_3d_material_t* material)
{
    return material->diffuse_map != NULL && (material->diffuse_map->type & sr_backbuffer_type_alpha) != 0;
}

// Whether a material blends over what is behind it, in a mesh drawn with fade: it writes
// colour, and has an alpha map, a transparency, SR_3D_BLEND_ADD or a fade.
static inline bool sr_3d_blends(const sr_3d_material_t* material, sr_fixed_t fade)
{
    return sr_3d_writes_color(material) && (fade > 0 || material->transparency > 0 || (material->compositing & SR_3D_BLEND_ADD) != 0 || sr_3d_alpha(material));
}

bool sr_3d_material_blends(const sr_3d_material_t* material)
{
    assert(material != NULL);
    return sr_3d_blends(material, 0);
}

// Whether a material's colour and texture coordinate are corrected for perspective: divided
// by z per vertex and multiplied by it per pixel. Never without SR_3D_PERSPECTIVE_CORRECTION, and
// never without a texture: correcting colours alone costs the division at every run's ends (two
// on a span shorter than a run) for a difference hardly seen.
static inline bool sr_3d_corrects_perspective(const sr_3d_material_t* material)
{
    return SR_3D_PERSPECTIVE_CORRECTION && material->perspective == SR_3D_PERSPECTIVE_CORRECT && material->diffuse_map != NULL && sr_3d_writes_color(material);
}

// Fills in a vertex for sr_interpolate_triangle: the projected position, the lit colour
// (except for a flat material, whose triangles are lit one at a time: see sr_3d_flat_color) and,
// for a textured material, the texture coordinate. The normals are in the light's space:
// view space, or model space (see sr_3d_draw_mesh). v is the vertex's index, and color the
// triangle's colour, or NULL for the vertex's own (sr_3d_vertex_color). skinned is whether the
// lighting is per bone (see sr_3d_shade_vertex), and moved whether the material is a copy marked
// SR_3D_TEXCOORDS_MOVED.
static SR_ALWAYS_INLINE void sr_3d_assemble_attributes(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material, sr_fixed_t one_over_z, bool skinned, bool moved);

// A vertex's colour: the triangle's (color, its triangle colour or the mesh's color), or NULL for
// the vertex's own from vertex_colors.
static SR_ALWAYS_INLINE const uint8_t* sr_3d_vertex_color(const sr_3d_mesh_t* mesh, const uint8_t* color, uint32_t v)
{
    if (color != NULL) { return color; }
    assert(mesh->vertex_colors != NULL && mesh->colors != NULL);
    assert(mesh->vertex_colors[v] < mesh->colors_count);
    return &mesh->colors[mesh->vertex_colors[v] * SR_3D_COLOR_SIZE];
}

// A vertex for sr_interpolate_triangle: its projected position, then sr_3d_assemble_attributes.
static SR_ALWAYS_INLINE void sr_3d_assemble_vertex_as(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const sr_fixed_t* projected_positions, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material, bool skinned, bool moved)
{
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.vertices;
    if (sr_3d_writes_color(material) && !(material->diffuse_map != NULL && material->texture_blend == SR_3D_TEXTURE_REPLACE) && material->shading != SR_3D_SHADE_FLAT)
    {
        ++sr_3d_profile_counters.lit_vertices;
        if (lighting->specular_on) { ++sr_3d_profile_counters.specular_vertices; }
    }
#endif
    assert(v < mesh->vertices_count);
    const sr_fixed_t* V = &projected_positions[v * SR_3D_POSITION_SIZE];
    sr_fixed_t one_over_z = V[SR_3D_VERTEX_Z];
    vertex[0] = V[0];
    vertex[1] = V[1];
    vertex[SR_3D_VERTEX_Z] = one_over_z;
    sr_3d_assemble_attributes(vertex, v, color, mesh, normals, lighting, material, one_over_z, skinned, moved);
}

static SR_NOINLINE void sr_3d_assemble_vertex_skinned(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const sr_fixed_t* projected_positions, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material)
{
    sr_3d_assemble_vertex_as(vertex, v, color, mesh, projected_positions, normals, lighting, material, true, false);
}

static SR_NOINLINE void sr_3d_assemble_vertex_moved(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const sr_fixed_t* projected_positions, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material)
{
    sr_3d_assemble_vertex_as(vertex, v, color, mesh, projected_positions, normals, lighting, material, mesh->skin != NULL, true);
}

// sr_3d_assemble_vertex_as, through sr_3d_assemble_vertex_skinned for a skin's mesh, which may
// be lit per bone: a test on the way in, so that the meshes without a skin keep the registers
// testing the lighting takes (an unlit submesh's is unset). So does a material that scales or
// offsets its texture coordinates, through sr_3d_assemble_vertex_moved: a call to sr_3d_uv_moved
// in here grew the frame, which cost even untextured meshes 2% on the ESP32.
static SR_NOINLINE void sr_3d_assemble_vertex(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const sr_fixed_t* projected_positions, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material)
{
    if (SR_NEVER_TAKEN((material->compositing & SR_3D_TEXCOORDS_MOVED) != 0))
    {
        sr_3d_assemble_vertex_moved(vertex, v, color, mesh, projected_positions, normals, lighting, material);
        return;
    }
    if (mesh->skin != NULL)
    {
        sr_3d_assemble_vertex_skinned(vertex, v, color, mesh, projected_positions, normals, lighting, material);
        return;
    }
    sr_3d_assemble_vertex_as(vertex, v, color, mesh, projected_positions, normals, lighting, material, false, false);
}

// A vertex's attributes (vertex[SR_3D_VERTEX_Z + 1] on), divided by z as one_over_z (scaled
// by SR_3D_ONE_OVER_Z_SHIFT) has it if the material corrects perspective: with
// SR_3D_ONE_OVER_Z_UNIT, not divided at all.
static SR_ALWAYS_INLINE void sr_3d_assemble_attributes(sr_fixed_t* vertex, uint32_t v, const uint8_t* color, const sr_3d_mesh_t* mesh, const int8_t* normals, const sr_3d_submesh_lighting_t* lighting, const sr_3d_material_t* material, sr_fixed_t one_over_z, bool skinned, bool moved)
{
    assert(v < mesh->vertices_count);
    if (!sr_3d_writes_color(material)) { return; }
    const bool perspective = sr_3d_corrects_perspective(material);
    // The texel as it is (SR_3D_TEXTURE_REPLACE): no lighting, so no normal or colour either.
    // One call of sr_3d_uv for both kinds, which keeps sr_3d_assemble_vertex small.
    const bool replace = material->diffuse_map != NULL && material->texture_blend == SR_3D_TEXTURE_REPLACE;
    if (!replace && material->shading != SR_3D_SHADE_FLAT)
    {
        assert(normals != NULL);
        // As stored, 127 for 1: the lighting's light is scaled to match (sr_3d_scale_for_normals).
        const int8_t* n = &normals[v * SR_3D_NORMAL_SIZE];
        const sr_fixed_t N[3] = { n[0], n[1], n[2] };
        sr_3d_shade_vertex(&vertex[SR_3D_VERTEX_COLOR], lighting, N, sr_3d_vertex_color(mesh, color, v), one_over_z, perspective, v, skinned);
    }

    if (material->diffuse_map != NULL)
    {
        assert(mesh->texcoords0 != NULL);
        sr_fixed_t* uv = &vertex[replace ? SR_3D_VERTEX_TEXCOORD_REPLACE : lighting->texcoord];
        const uint16_t* texcoord = &mesh->texcoords0[v * SR_3D_TEXCOORD_SIZE];
        if (moved) { sr_3d_uv_moved(uv, texcoord, mesh, one_over_z, perspective, material); }
        else { sr_3d_uv(uv, texcoord, mesh->texcoords0_scale != 0 ? mesh->texcoords0_scale : SR_FIXED_1, one_over_z, perspective, material->diffuse_map); }
    }
}

// A flat triangle's lit colour, from its face normal (sr_3d_facing_normal's, in view space,
// where the lighting is for a flat material) and its colour (sr_3d_vertex_color's, of its last
// vertex, v, where several lights light it), not divided by z: the same at every pixel. A textured material with specular has s
// too (see shade): lit has room for 4.
static SR_NOINLINE void sr_3d_flat_color(sr_fixed_t* lit, sr_fixed_t* normal, const uint8_t* color, const sr_3d_submesh_lighting_t* lighting, uint32_t v)
{
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.flat_triangles;
#endif
    assert(lighting->apart == NULL || lighting->apart->lights_count != 0);
    if (!lighting->specular_on && (lighting->diffuse.r | lighting->diffuse.g | lighting->diffuse.b) == 0)
    {
        // Ambient alone, as sr_3d_shade works it out with N.L times no diffuse: no normal needed.
        lit[0] = lighting->ambient.r * color[0];
        lit[1] = lighting->ambient.g * color[1];
        lit[2] = lighting->ambient.b * color[2];
        return;
    }
    sr_3d_normalize3(normal);
    if (lighting->apart != NULL)
    {
        sr_3d_shade_lights(lit, lighting, normal, color, 0, false, v);
        return;
    }
    sr_3d_shade_vertex(lit, lighting, normal, color, 0, false, 0, false);
}

// Lights that queued meshes are drawn with: those from first_instance up to the next's.
typedef struct
{
    sr_3d_lighting_t lighting;
    uint32_t first_instance;
} sr_3d_draw_mesh_lighting_t;

// No lighting: a group of sprites before any mesh.
#define SR_3D_DRAW_MESH_UNLIT UINT32_MAX

// A run of what is queued, drawn with one camera: meshes, whose lights differ in omni and spot ones
// at most, prepared together in one sr_3d_prepare_meshes run, or the sprites of one or more sr_3d_draw_sprites calls, in one
// segment.
typedef struct
{
    bool sprites;                       // Sprites, or meshes.
    uint32_t first;                     // Its first in the queue's sprites or instances.
    uint32_t count;
    const sr_3d_fog_t* fog;             // Sprites': the fog they are drawn in (a mesh's is its instance's).
    sr_3d_camera_t camera;
    uint32_t lighting;                  // Meshes': their first's, in the queue's lightings. Sprites, which aren't lit, have the group before's, or SR_3D_DRAW_MESH_UNLIT.
    uint32_t first_segment;             // Its segments of sr_3d_draw_mesh_list, once prepared: from first_segment to before end_segment.
    uint32_t end_segment;
    bool clears_depth;                  // Led by a clear of the z-buffer alone (sr_3d_clear_args_t::z_buffer_only).
    bool claimed;                       // The first group of a batch to record whose inputs are hashed (sr_3d_draw_mesh_claim), as are the next three fields.
    bool postponed;                     // The batch is the last frame's, and prepared only if a band it reaches is drawn.
    int16_t first_row;                  // Postponed: the rows it was recorded in then, none if the last is before the first.
    int16_t last_row;
    uint32_t inputs[2];                 // Claimed: a hash of all that the batch is prepared and drawn from.
} sr_3d_draw_mesh_group_t;

// The meshes sr_3d_draw_mesh and the sprites sr_3d_draw_sprites have deferred into a display's
// backbuffer (sr_backbuffer_defer), in groups drawn in the order called: consecutive calls with
// the same backbuffer, z-buffer, scissor and threads, led or not by an sr_3d_clear with that
// z-buffer and scissor. A call that differs in any of them draws those queued first; one with
// another camera, ambient or directional light, or after a clear of the z-buffer alone, starts a group.
// sr_display_wait prepares them (sr_deferred_mode_prepare); those queued after that are prepared
// as they are drawn. Like the scratch, it is shared by every call, its arrays allocated through
// the first display's allocator, grown and kept.
typedef struct
{
    sr_backbuffer_t* backbuffer;        // The backbuffer they are deferred into, or NULL if none are.
    sr_3d_z_buffer_t* z_buffer;         // Or NULL, for none.
    int16_t scissor_x0;                 // The backbuffer's scissor when they were drawn.
    int16_t scissor_y0;
    int16_t scissor_x1;
    int16_t scissor_y1;
    bool clear;                         // Led by sr_3d_clear: drawing them clears the backbuffer within the scissor and the z-buffer, as clear_args say, first.
    sr_3d_clear_args_t clear_args;
    bool clears_depth;                  // Whether the z-buffer alone has been cleared since the last group, which the next one takes.
    sr_run_parallel_t run;              // The threads, once anything is queued.
    sr_3d_mesh_instance_t* instances;   // The meshes queued.
    uint32_t count;
    size_t capacity;                    // In bytes.
    sr_3d_sprite_instance_t* sprites;   // The sprites queued.
    uint32_t sprite_count;
    size_t sprite_capacity;             // In bytes.
    sr_3d_draw_mesh_group_t* groups;    // What is queued, in order.
    uint32_t group_count;
    size_t group_capacity;              // In bytes.
    sr_3d_draw_mesh_lighting_t* lightings; // The meshes' lights, in order.
    uint32_t lighting_count;
    size_t lighting_capacity;           // In bytes.
    uint32_t prepared_groups;           // How many of the groups sr_display_wait has prepared into sr_3d_draw_mesh_list, or postponed.
    bool holds_list;                    // Whether any are prepared: they then hold the list as a recorded batch does (sr_3d_draw_mesh_pending).
    sr_allocator_t allocator;
} sr_3d_draw_mesh_queue_t;

static sr_3d_draw_mesh_queue_t sr_3d_draw_mesh_queue;

static void sr_3d_draw_mesh_queued(bool discard);
static void sr_3d_draw_mesh_deferred(sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode);
static void sr_3d_clear_depth(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_z_buffer_t* source);

// The banded display's backbuffer whose frame last recorded drawing with a z-buffer, or NULL, so
// that sr_3d_z_buffer_clear, which isn't given it, can record a clear there. It still exists:
// sr_3d_draw_mesh_deferred stays deferred into it until its frame is presented, so that
// destroying it forgets it first (sr_3d_draw_mesh_hold).
static sr_backbuffer_t* sr_3d_recording_backbuffer;
static uint32_t sr_3d_recording_presents;   // Its display's presents then.

// Notes that the backbuffer, which records, has recorded something that draws with a z-buffer (or
// NULL, for none).
static void sr_3d_z_buffer_note_recorded(sr_3d_z_buffer_t* z_buffer, sr_backbuffer_t* backbuffer)
{
    if (z_buffer == NULL) { return; }
    z_buffer->recording = backbuffer->display->serial;
    z_buffer->recording_presents = backbuffer->display->presents;
    sr_3d_recording_presents = backbuffer->display->presents;
    sr_3d_recording_backbuffer = sr_backbuffer_defer(backbuffer, &sr_3d_draw_mesh_deferred) ? backbuffer : NULL;
}

// Whether the backbuffer has recorded something that draws with the z-buffer and is still to be
// drawn.
static bool sr_3d_z_buffer_is_recorded(const sr_3d_z_buffer_t* z_buffer, const sr_backbuffer_t* backbuffer)
{
    const sr_display_t* display = backbuffer->display;
    return display != NULL && z_buffer->recording == display->serial && z_buffer->recording_presents == display->presents;
}

// The last z-buffer's serial. Atomic, as threads may create z-buffers at once.
static uint32_t sr_3d_z_buffer_serials = 0;

sr_3d_z_buffer_t* sr_3d_z_buffer_create(uint16_t width, uint16_t height, sr_allocator_t allocator)
{
    // A row of at most INT16_MAX bytes, as a pixmap's, which also keeps the depths' bytes
    // within a 32-bit size_t.
    if (width == 0 || height == 0 || (uint32_t)sizeof(sr_3d_depth_t) * width > INT16_MAX) { return NULL; }
    assert(allocator.allocate != NULL && allocator.free != NULL);

    // The z-buffer and its masks in one small block (internal RAM, on the ESP32), the depths
    // in a large one.
    sr_3d_z_buffer_t* z_buffer = (sr_3d_z_buffer_t*)allocator.allocate(allocator.data, sizeof(sr_3d_z_buffer_t) + (sizeof(uint32_t) + sizeof(uint8_t)) * height);
    if (z_buffer == NULL) { return NULL; }
    z_buffer->depth = (sr_3d_depth_t*)allocator.allocate(allocator.data, sizeof(sr_3d_depth_t) * width * (size_t)height);
    if (z_buffer->depth == NULL)
    {
        allocator.free(allocator.data, z_buffer);
        return NULL;
    }
    z_buffer->cleared = (uint32_t*)(z_buffer + 1);
    z_buffer->far_rows = (uint8_t*)(z_buffer->cleared + height);
    memset(z_buffer->far_rows, 0, height);
    z_buffer->width = width;
    z_buffer->height = height;
    uint32_t shift = 5;
    while (((uint32_t)32 << shift) < width) { ++shift; }
    z_buffer->segment_shift = shift;
    z_buffer->allocator = allocator;
    memset(&z_buffer->target, 0, sizeof(z_buffer->target));
    z_buffer->target.width = width;
    z_buffer->target.height = height;
    z_buffer->target.type = sr_backbuffer_type_pixmap;
    sr_scissor_reset(&z_buffer->target);
    z_buffer->source = NULL;
    z_buffer->version = 0;
    z_buffer->recording = 0;
    z_buffer->recording_presents = 0;
    z_buffer->serial = SR_ATOMIC_INCREMENT32(&sr_3d_z_buffer_serials);
    sr_3d_z_buffer_clear(z_buffer);
    return z_buffer;
}

void sr_3d_z_buffer_destroy(sr_3d_z_buffer_t* z_buffer)
{
    if (z_buffer == NULL) { return; }
    if (sr_3d_draw_mesh_queue.backbuffer != NULL && sr_3d_draw_mesh_queue.z_buffer == z_buffer) { sr_3d_draw_mesh_queued(true); }
    sr_allocator_t allocator = z_buffer->allocator;
    allocator.free(allocator.data, z_buffer->depth);
    allocator.free(allocator.data, z_buffer);
}

// Clears a z-buffer lazily, at once, to the far value, or to source's depth.
static void sr_3d_z_buffer_restart(sr_3d_z_buffer_t* z_buffer, const sr_3d_z_buffer_t* source)
{
    // Only the masks: segments are cleared to the far value (0), or the source's depth, when
    // depth is first tested or written in them.
    memset(z_buffer->cleared, 0, sizeof(uint32_t) * z_buffer->height);
    if (z_buffer->source != NULL) { memset(z_buffer->far_rows, 0, z_buffer->height); }
    z_buffer->source = source;
    z_buffer->source_covered = false;
    ++z_buffer->version;
}

// Clears rows first_row to last_row of a z-buffer to far, lazily, leaving every other row as it
// is: threads clear rows of their own while others draw (sr_3d_z_buffer_restart resets what they
// share). A row stops starting from the source rather than the z-buffer.
static void sr_3d_z_buffer_clear_rows(sr_3d_z_buffer_t* z_buffer, int32_t first_row, int32_t last_row)
{
    if (first_row < 0) { first_row = 0; }
    if (last_row >= z_buffer->height) { last_row = z_buffer->height - 1; }
    if (first_row > last_row) { return; }
    const size_t rows = (size_t)(last_row - first_row + 1);
    memset(z_buffer->cleared + first_row, 0, sizeof(uint32_t) * rows);
    if (z_buffer->source != NULL) { memset(z_buffer->far_rows + first_row, 1, rows); }
}

void sr_3d_z_buffer_clear(sr_3d_z_buffer_t* z_buffer)
{
    assert(z_buffer != NULL);
    // The meshes deferred are depth tested against what it holds now.
    if (sr_3d_draw_mesh_queue.backbuffer != NULL && sr_3d_draw_mesh_queue.z_buffer == z_buffer) { sr_3d_draw_mesh_queued(false); }
    // Those a banded display has recorded, once its bands are.
    if (sr_3d_recording_backbuffer != NULL) { sr_3d_clear_depth(sr_3d_recording_backbuffer, z_buffer, NULL); }
    else { sr_3d_z_buffer_restart(z_buffer, NULL); }
}

void sr_3d_z_buffer_read(sr_3d_z_buffer_t* z_buffer, int32_t x, int32_t y, int32_t width, int32_t height, sr_3d_depth_t* depths)
{
    assert(z_buffer != NULL && depths != NULL);
    assert(x >= 0 && width >= 0 && width <= z_buffer->width - x);
    assert(y >= 0 && height >= 0 && height <= z_buffer->height - y);
    // Nothing drawn with it is still to be drawn, queued or recorded.
    assert(sr_3d_draw_mesh_queue.backbuffer == NULL || sr_3d_draw_mesh_queue.z_buffer != z_buffer);
    assert(sr_3d_recording_backbuffer == NULL || !sr_3d_z_buffer_is_recorded(z_buffer, sr_3d_recording_backbuffer));
    const int32_t shift = z_buffer->segment_shift;
    const int32_t x1 = x + width;
    for (int32_t row = y; row < y + height; ++row)
    {
        // Each segment is its own if it has been cleared, or else the source's, or else far.
        const size_t offset = (size_t)z_buffer->width * (size_t)row;
        const sr_3d_z_buffer_t* source = z_buffer->far_rows[row] == 0 ? z_buffer->source : NULL;
        const uint32_t own = z_buffer->cleared[row];
        const uint32_t kept = source != NULL ? source->cleared[row] : 0;
        for (int32_t from = x; from < x1;)
        {
            const int32_t segment = from >> shift;
            const int32_t segment_end = (segment + 1) << shift;
            const int32_t count = (segment_end < x1 ? segment_end : x1) - from;
            const size_t bytes = sizeof(sr_3d_depth_t) * (size_t)count;
            if (((own >> segment) & 1u) != 0) { memcpy(depths, z_buffer->depth + offset + from, bytes); }
            else if (((kept >> segment) & 1u) != 0) { memcpy(depths, source->depth + offset + from, bytes); }
            else { memset(depths, 0, bytes); }
            depths += count;
            from += count;
        }
    }
}

// Checked sizes for allocations: a + b, and a x b, in *result, or false (leaving *result as it
// is) if it doesn't fit a size_t, so that a wrapped size never allocates too small a block.
static inline bool sr_3d_size_add(size_t a, size_t b, size_t* result)
{
    if (a > SIZE_MAX - b) { return false; }
    *result = a + b;
    return true;
}

static inline bool sr_3d_size_mul(size_t a, size_t b, size_t* result)
{
    if (b != 0 && a > SIZE_MAX / b) { return false; }
    *result = a * b;
    return true;
}

// The allocator the memory sr_3d keeps for drawing into a backbuffer comes from: its display's,
// or else the z-buffer's. One that allocates nothing for neither.
static sr_allocator_t sr_3d_allocator(const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer)
{
    if (backbuffer->display != NULL) { return backbuffer->display->allocator; }
    if (z_buffer != NULL) { return z_buffer->allocator; }
    const sr_allocator_t none = { { NULL }, NULL, NULL, NULL };
    return none;
}

// The backbuffer a call draws into: the one given, or for NULL the z-buffer's own, which has no
// pixels, so that its meshes and sprites write depth alone (sr_3d_depth_only). Every call that
// draws or prepares with a z-buffer starts here or at sr_3d_prepare_target, which changes its
// version (sr_3d_z_buffer_t::version) for a z-buffer cleared to it.
static sr_backbuffer_t* sr_3d_target(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer)
{
    if (z_buffer != NULL) { ++z_buffer->version; }
    if (backbuffer != NULL) { return backbuffer; }
    assert(z_buffer != NULL);
    return &z_buffer->target;
}

// Whether drawing into backbuffer with z_buffer writes depth alone: backbuffer is the z-buffer's
// own (sr_3d_target), and every material is drawn as SR_3D_COLOR_WRITE_OFF.
static inline bool sr_3d_depth_only(const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer)
{
    return z_buffer != NULL && backbuffer == &z_buffer->target;
}

// The lights meshes are drawn with: drawing depth alone (sr_3d_depth_only) takes NULL for none.
static const sr_3d_lighting_t* sr_3d_lighting_or_none(const sr_3d_lighting_t* lighting, const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer)
{
    static const sr_3d_lighting_t none = { .ambient = { 0, 0, 0 } }; // All zeros: every light is off.
    assert(lighting != NULL || sr_3d_depth_only(backbuffer, z_buffer));
    return lighting != NULL ? lighting : &none;
}

// The scratch memory shared by every sr_3d_draw_mesh() call. It is freed through the allocator
// it was allocated with, whichever backbuffer is being rendered to by then.
// Returns NULL if the allocation fails, the allocator allocates nothing, or size sr_fixed_t don't
// fit a size_t (keeping the buffer it has).
static sr_fixed_t* sr_3d_mesh_scratch_reserve(size_t size, sr_allocator_t allocator)
{
    static sr_fixed_t* buffer;
    static size_t buffer_size;
    static sr_allocator_t buffer_allocator;

    if (buffer_size < size)
    {
        size_t bytes;
        if (!sr_3d_size_mul(sizeof(sr_fixed_t), size, &bytes) || allocator.allocate == NULL) { return NULL; }
        if (buffer != NULL)
        {
            assert(buffer_allocator.free != NULL);
            buffer_allocator.free(buffer_allocator.data, buffer);
        }
        buffer = (sr_fixed_t*)allocator.allocate(allocator.data, bytes);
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
} sr_3d_triangle_list_entry_t;

// One prepared mesh's triangles, with everything preparing it needs of its own (so that meshes
// can be prepared at the same time, each into its own segment). Segments keep their blocks
// from frame to frame. 96 bytes on the ESP32, three lines of its data cache: with 4 more, placing
// a scene graph's 353 nodes timed 4.6% slower.
typedef struct
{
    uint8_t* data;                      // Batches, back to back: a sr_3d_triangle_list_batch_t, then its triangles.
    size_t size;                        // Bytes used.
    size_t capacity;                    // Bytes allocated.
    size_t refused;                     // The fewest bytes data failed to grow to in this prepare, or 0: more aren't asked for again.
    sr_3d_triangle_list_entry_t* entries;     // With bands > 1, each triangle's bands, in order.
    size_t entry_count;
    size_t entry_capacity;              // In bytes.
    size_t entries_refused;             // The fewest bytes entries failed to grow to in this prepare, or 0, as refused.
    uint32_t* band_start;               // band_count + 1 of them: where each band's triangles start in band_index.
    uint32_t* band_cursor;              // band_count of them, for filling band_index.
    uint16_t band_start_bands;          // How many bands band_start and band_cursor have room for.
    uint32_t* band_index;               // The triangles' entries, band by band, in order within each.
    size_t band_index_capacity;         // In bytes.
    sr_fixed_t* scratch;                // Transformed positions and normals, as sr_3d_draw_mesh's.
    size_t scratch_capacity;            // In bytes.
    uint32_t unused[4];                 // Keeps it at three cache lines.
    sr_3d_z_buffer_t* clears;           // sr_3d_draw_mesh_list's: the z-buffer whose rows each band clears to far before drawing it (sr_3d_clear_args_t::z_buffer_only), or NULL.
    sr_3d_z_buffer_t* z_buffer;         // What it was prepared with, or NULL.
} sr_3d_triangle_list_segment_t;

// Adds bytes, a whole number of words, to a hash of two 32-bit lanes, as sr_backbuffer.h hashes a
// band's calls. What it reads may be of any type, pointers included, so it reads through a type
// that may alias them: otherwise the compiler can leave out the store of a pointer hashed next.
static void sr_3d_hash_words(uint32_t* hash, const void* data, size_t bytes)
{
    typedef uint32_t SR_MAY_ALIAS word_t;
    assert(bytes % 4 == 0);
    const word_t* words = (const word_t*)data;
    const uint32_t count = (uint32_t)(bytes / 4);
    uint32_t a = hash[0];
    uint32_t b = hash[1];
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t w = words[i];
        a = (a ^ w) * 0x01000193u;
        a = (a << 5) | (a >> 27);
        b = (b + w) * 0x85ebca6bu;
        b ^= b >> 16;
    }
    hash[0] = a;
    hash[1] = b;
}

// Adds what tells an image's pixels from any others at its address to a hash: its serial and its
// version. NULL adds zeros.
static void sr_3d_hash_image(uint32_t* hash, const sr_backbuffer_t* image)
{
    const uint32_t words[2] = { image != NULL ? image->serial : 0, image != NULL ? image->version : 0 };
    sr_3d_hash_words(hash, words, sizeof(words));
}

// Adds all that a material says of how a mesh is prepared and drawn to a hash, field by field (it
// ends in padding), and its texture's pixels (sr_3d_hash_image): NULL adds a word of its own.
static void sr_3d_hash_material(uint32_t* hash, const sr_3d_material_t* material)
{
    if (material == NULL)
    {
        const uint32_t none = 0;
        sr_3d_hash_words(hash, &none, sizeof(none));
        return;
    }
    sr_3d_hash_words(hash, &material->emissive, sizeof(material->emissive));
    sr_3d_hash_words(hash, &material->diffuse, sizeof(material->diffuse));
    sr_3d_hash_words(hash, &material->specular, sizeof(material->specular));
    sr_3d_hash_words(hash, &material->diffuse_map, sizeof(material->diffuse_map));
    const uint32_t words[10] = {
        (uint32_t)material->compositing | ((uint32_t)material->texture_blend << 8) | ((uint32_t)material->texture_wrap << 16) | ((uint32_t)material->shading << 24),
        (uint32_t)material->culling | ((uint32_t)material->perspective << 8) | (material->diffuse_map != NULL ? (uint32_t)material->diffuse_map->mipmaps_count << 16 : 0u),
        (uint32_t)material->shininess, (uint32_t)material->transparency,
        (uint32_t)material->depth_offset_factor, (uint32_t)material->depth_offset_units,
        (uint32_t)material->texcoord_scale[0], (uint32_t)material->texcoord_scale[1],
        (uint32_t)material->texcoord_offset[0], (uint32_t)material->texcoord_offset[1],
    };
    sr_3d_hash_words(hash, words, sizeof(words));
    sr_3d_hash_image(hash, material->diffuse_map);
}

// Adds fog to a hash, field by field, or a word of its own for NULL.
static void sr_3d_hash_fog(uint32_t* hash, const sr_3d_fog_t* fog)
{
    const uint32_t words[3] = {
        fog != NULL ? (uint32_t)fog->color[0] | ((uint32_t)fog->color[1] << 8) | ((uint32_t)fog->color[2] << 16) | (1u << 24) : 0,
        fog != NULL ? (uint32_t)fog->near_distance : 0,
        fog != NULL ? (uint32_t)fog->far_distance : 0,
    };
    sr_3d_hash_words(hash, words, fog != NULL ? sizeof(words) : sizeof(words[0]));
}

// Adds the fields of a mesh to a hash, not the arrays they point to: its serial tells those from
// any others at their addresses (sr_3d_mesh_identify).
static void sr_3d_hash_mesh(uint32_t* hash, const sr_3d_mesh_t* mesh)
{
    const void* const arrays[7] = { mesh->positions, mesh->normals, mesh->skin, mesh->texcoords0, mesh->colors, mesh->vertex_colors, mesh->submeshes };
    const uint32_t words[5] = {
        (uint32_t)mesh->vertices_count | ((uint32_t)(uint8_t)mesh->positions_range_log2 << 16),
        (uint32_t)mesh->colors_count | ((uint32_t)mesh->submeshes_count << 16),
        (uint32_t)mesh->color[0] | ((uint32_t)mesh->color[1] << 8) | ((uint32_t)mesh->color[2] << 16) | ((uint32_t)mesh->color[3] << 24),
        (uint32_t)mesh->texcoords0_scale,
        mesh->serial,
    };
    sr_3d_hash_words(hash, arrays, sizeof(arrays));
    sr_3d_hash_words(hash, mesh->positions_center, sizeof(mesh->positions_center));
    sr_3d_hash_words(hash, mesh->positions_extents, sizeof(mesh->positions_extents));
    sr_3d_hash_words(hash, words, sizeof(words));
}

#ifndef NDEBUG
// Adds an array of any size and alignment, or NULL, to a hash.
static void sr_3d_hash_array(uint32_t* hash, const void* data, size_t bytes)
{
    if (data == NULL) { return; }
    for (size_t i = 0; i < bytes; i += 4)
    {
        uint32_t word = 0;
        memcpy(&word, (const uint8_t*)data + i, bytes - i < 4 ? bytes - i : 4);
        sr_3d_hash_words(hash, &word, sizeof(word));
    }
}

// Adds what a mesh points to, other than its materials, to a hash: what must stay the same while
// its serial does.
static void sr_3d_hash_mesh_arrays(uint32_t* hash, const sr_3d_mesh_t* mesh)
{
    const size_t vertices = mesh->vertices_count;
    sr_3d_hash_array(hash, mesh->positions, vertices * 3 * sizeof(*mesh->positions));
    sr_3d_hash_array(hash, mesh->normals, vertices * 3 * sizeof(*mesh->normals));
    sr_3d_hash_array(hash, mesh->texcoords0, vertices * 2 * sizeof(*mesh->texcoords0));
    sr_3d_hash_array(hash, mesh->colors, (size_t)mesh->colors_count * 4);
    sr_3d_hash_array(hash, mesh->vertex_colors, vertices);
    if (mesh->skin != NULL)
    {
        const sr_3d_skin_t* skin = mesh->skin;
        for (size_t i = 0; i < vertices; ++i)
        {
            // Field by field, in case it is padded.
            sr_3d_hash_array(hash, skin->vertices[i].bones, sizeof(skin->vertices[i].bones));
            sr_3d_hash_array(hash, &skin->vertices[i].weight, sizeof(skin->vertices[i].weight));
        }
        sr_3d_hash_array(hash, skin->frames, (size_t)skin->frames_count * skin->bones_count * SR_3D_SKIN_BONE_SIZE * sizeof(*skin->frames));
    }
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_submesh_t* submesh = &mesh->submeshes[i];
        sr_3d_hash_array(hash, submesh->strips, submesh->strips_count * sizeof(*submesh->strips));
        sr_3d_hash_array(hash, submesh->strip_lengths, submesh->strip_lengths_count * sizeof(*submesh->strip_lengths));
        if (submesh->strips_count > 2 * (uint32_t)submesh->strip_lengths_count)
        {
            sr_3d_hash_array(hash, submesh->triangle_colors, submesh->strips_count - 2 * (size_t)submesh->strip_lengths_count);
        }
    }
}
#endif

// Adds the lights that are on, where they are and the ambient light to a hash.
static void sr_3d_hash_lighting(uint32_t* hash, const sr_3d_lighting_t* lighting)
{
    sr_3d_hash_words(hash, &lighting->ambient, sizeof(lighting->ambient));
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        if (!sr_3d_light_on(&lighting->lights[i])) { continue; }
        sr_3d_hash_words(hash, &i, sizeof(i));
        sr_3d_hash_words(hash, &lighting->lights[i], sizeof(lighting->lights[i]));
    }
}

// Copies the ambient light and the lights that are on, and zeroes the others, so that equal ones
// record equal bytes whatever the caller left in a light that is off.
static void sr_3d_lighting_copy(sr_3d_lighting_t* to, const sr_3d_lighting_t* from)
{
    to->ambient = from->ambient;
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        if (sr_3d_light_on(&from->lights[i])) { to->lights[i] = from->lights[i]; }
        else { memset(&to->lights[i], 0, sizeof(to->lights[i])); }
    }
}

// Whether two lightings light alike: with placed_too false, but for their omni and spot lights.
static bool sr_3d_lighting_alike(const sr_3d_lighting_t* a, const sr_3d_lighting_t* b, bool placed_too)
{
    if (a->ambient.r != b->ambient.r || a->ambient.g != b->ambient.g || a->ambient.b != b->ambient.b) { return false; }
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        const sr_3d_light_t* one = &a->lights[i];
        const sr_3d_light_t* other = &b->lights[i];
        const bool one_on = sr_3d_light_on(one) && (placed_too || one->type == SR_3D_LIGHT_DIRECTIONAL);
        const bool other_on = sr_3d_light_on(other) && (placed_too || other->type == SR_3D_LIGHT_DIRECTIONAL);
        if (one_on != other_on || (one_on && memcmp(one, other, sizeof(*one)) != 0)) { return false; }
    }
    return true;
}

struct sr_3d_triangle_list_t
{
    sr_3d_triangle_list_segment_t* segments;  // The prepared meshes, in order.
    uint32_t segment_count;
    uint32_t segment_capacity;          // In segments.
    uint8_t* jobs;                      // sr_3d_prepare_meshes' jobs: their order, and the geometries that several use.
    size_t jobs_capacity;               // In bytes.
    uint16_t bands;                     // How many bands each region's rows are split into (sr_3d_triangle_list_create's bands).
    uint16_t band_count;                // How many bands there are in all: bands for each region.
    int16_t band_y0;                    // The first row banded: the scissor's top at the first sr_3d_prepare_mesh.
    int16_t band_rows;                  // How many rows are banded: the scissor's height then.
    int16_t region_rows;                // How many rows each region has, from row 0 (before the scissor cuts the first and last down).
    int16_t* band_tops;                 // band_count + 1 of them: each band's first row, then the row after the last band.
    uint32_t band_tops_capacity;        // How many band_tops there's room for.
    uint8_t sorted;                     // Whether the segments' bands are sorted (TRIANGLE_LIST_SORTED_*).
    bool recorded;                      // Drawn into a backbuffer that records, and not yet drawn to its last row.
    bool draw_mesh;                     // sr_3d_draw_mesh's own (see sr_3d_draw_mesh_list): banded over the backbuffer's every row, so that meshes drawn with any scissor share it.
    sr_allocator_t allocator;
    sr_backbuffer_t* depth_target;      // Prepared with a NULL backbuffer: the z-buffer's own, which sr_3d_draw_triangle_list draws into for NULL (sr_3d_prepare_target). NULL otherwise.
};

// sr_3d_triangle_list_t::sorted: not yet, sorted into bands, or drawn without them (a single band,
// or no room to sort).
#define SR_3D_TRIANGLE_LIST_SORTED_NOT 0
#define SR_3D_TRIANGLE_LIST_SORTED_BANDS 1
#define SR_3D_TRIANGLE_LIST_SORTED_NONE 2

// A submesh's front-facing triangles in a triangle list: what sr_interpolate_triangle is given
// for each, then the triangles' vertices (3 * vertex_size sr_fixed_t each).
typedef struct
{
    union
    {
        sr_3d_interpolation_context_t mesh;
        sr_3d_blend_context_t blended;
        sr_3d_mipmap_context_t mipmapped;
        sr_3d_sprite_context_t sprite;
    } context;                          // What its scanline function is given: a submesh's, a blended submesh's, one's whose map has mipmaps or a sprite's.
    sr_interpolate_scanline_t interpolate_scanline;
    sr_interpolate_scanline_t flat_scanline;    // For a smooth material that can, the flat one, which a triangle whose colour gradients are all 0 is drawn with; otherwise NULL.
    uint32_t triangles;
    uint16_t checked;
    uint16_t vertex_size;
} sr_3d_triangle_list_batch_t;

// Batches start on an 8-byte boundary, which suits their pointers on any target.
#define SR_3D_TRIANGLE_LIST_ALIGN(n) (((size_t)(n) + 7) & ~(size_t)7)

// n aligned as SR_3D_TRIANGLE_LIST_ALIGN does, in *result, or false (leaving *result as it is)
// if that doesn't fit a size_t.
static inline bool sr_3d_size_align(size_t n, size_t* result)
{
    if (n > SIZE_MAX - 7) { return false; }
    *result = SR_3D_TRIANGLE_LIST_ALIGN(n);
    return true;
}

// The most bytes a segment's data holds: its triangles and batches are found by uint32_t
// offsets. A multiple of 8, so that a size within it stays within it when aligned.
#define SR_3D_TRIANGLE_LIST_MOST_BYTES ((size_t)(UINT32_MAX & ~(uint32_t)7))

// The bytes a set-up triangle (sr_set_up_triangle()) takes in a batch of the given vertex
// size: as many as its three vertices.
#define SR_3D_TRIANGLE_LIST_TRIANGLE_BYTES(vertex_size) (sizeof(sr_fixed_t) * 3 * (size_t)(vertex_size))

// block grown to hold needed bytes, keeping the used ones (or NULL, leaving block as it is,
// if it can't be): doubling, from at least minimum bytes. With refused, a block that has
// failed to grow to as many bytes as needed isn't tried again, and a failure is noted
// there: an allocator that has run out would otherwise be asked again for every triangle.
static void* sr_3d_triangle_list_grow_once(sr_allocator_t allocator, void* block, size_t used, size_t* capacity, size_t needed, size_t minimum, size_t* refused)
{
    if (needed <= *capacity) { return block; }
    if (refused != NULL && *refused != 0 && needed >= *refused) { return NULL; }
    size_t grown = *capacity <= SIZE_MAX / 2 ? *capacity * 2 : needed;
    if (grown < needed) { grown = needed; }
    if (grown < minimum) { grown = minimum; }
    void* bigger = allocator.allocate(allocator.data, grown);
    if (bigger == NULL)
    {
        if (refused != NULL) { *refused = needed; }
        return NULL;
    }
    if (block != NULL)
    {
        memcpy(bigger, block, used);
        allocator.free(allocator.data, block);
    }
    *capacity = grown;
    return bigger;
}

// sr_3d_triangle_list_grow_once for a block grown once a frame at most, which tries every time.
static void* sr_3d_triangle_list_grow(sr_allocator_t allocator, void* block, size_t used, size_t* capacity, size_t needed, size_t minimum)
{
    return sr_3d_triangle_list_grow_once(allocator, block, used, capacity, needed, minimum, NULL);
}

sr_3d_triangle_list_t* sr_3d_triangle_list_create(sr_allocator_t allocator, uint16_t bands)
{
    assert(allocator.allocate != NULL);
    assert(bands >= 1);
    sr_3d_triangle_list_t* list = (sr_3d_triangle_list_t*)allocator.allocate(allocator.data, sizeof(sr_3d_triangle_list_t));
    if (list == NULL) { return NULL; }
    memset(list, 0, sizeof(*list));
    list->allocator = allocator;
    list->bands = bands;
    list->band_count = bands;
    return list;
}

void sr_3d_triangle_list_destroy(sr_3d_triangle_list_t* list)
{
    if (list == NULL) { return; }
    sr_allocator_t allocator = list->allocator;
    assert(allocator.free != NULL);
    for (uint32_t i = 0; i < list->segment_capacity; ++i)
    {
        sr_3d_triangle_list_segment_t* segment = &list->segments[i];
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

void sr_3d_triangle_list_clear(sr_3d_triangle_list_t* list)
{
    assert(list != NULL);
    list->segment_count = 0;
    list->sorted = SR_3D_TRIANGLE_LIST_SORTED_NOT;
    list->recorded = false;
}

// The rows of the region a band is in: its first row and how many rows it has.
static void sr_3d_triangle_list_region(const sr_3d_triangle_list_t* list, uint32_t region, int32_t* top, int32_t* rows)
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
// is banded over the backbuffer's scissor, or sr_3d_draw_mesh's over all its rows.
static sr_3d_triangle_list_segment_t* sr_3d_triangle_list_add_segments(sr_3d_triangle_list_t* list, const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, uint32_t count)
{
    // A list drawn into a backbuffer that records is still to be drawn, as it is.
    assert(!list->recorded);
    if (list->segment_count == 0)
    {
        // The rows of the scissor, in regions: the bands the backbuffer is drawn in (a banded
        // display's, each drawn on its own), or the whole scissor; and each region in the
        // list's bands.
        list->band_y0 = list->draw_mesh ? 0 : backbuffer->scissor_y0;
        list->band_rows = (int16_t)(list->draw_mesh ? backbuffer->height : backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1);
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
                sr_3d_triangle_list_region(list, band / list->bands, &top, &rows);
                list->band_tops[band] = (int16_t)(top + (int32_t)((uint32_t)rows * (band % list->bands) / list->bands));
            }
            list->band_tops[list->band_count] = (int16_t)(last_row + 1);
        }
    }
    list->sorted = SR_3D_TRIANGLE_LIST_SORTED_NOT;
    const uint32_t needed = list->segment_count + count;
    if (needed > list->segment_capacity)
    {
        // Segments whose bytes would overflow a uint32_t (and so maybe a size_t) aren't tried.
        const uint32_t most = (uint32_t)(UINT32_MAX / sizeof(sr_3d_triangle_list_segment_t));
        if (needed > most || needed < count) { return NULL; }
        uint32_t capacity = list->segment_capacity <= most / 2 ? list->segment_capacity * 2 : most;
        if (capacity < needed) { capacity = needed; }
        if (capacity < 16) { capacity = 16; }
        sr_3d_triangle_list_segment_t* segments = (sr_3d_triangle_list_segment_t*)list->allocator.allocate(list->allocator.data, sizeof(sr_3d_triangle_list_segment_t) * capacity);
        if (segments == NULL) { return NULL; }
        memset(segments, 0, sizeof(sr_3d_triangle_list_segment_t) * capacity);
        if (list->segments != NULL)
        {
            memcpy(segments, list->segments, sizeof(sr_3d_triangle_list_segment_t) * list->segment_capacity);
            list->allocator.free(list->allocator.data, list->segments);
        }
        list->segments = segments;
        list->segment_capacity = capacity;
    }
    sr_3d_triangle_list_segment_t* first = &list->segments[list->segment_count];
    for (uint32_t i = 0; i < count; ++i)
    {
        first[i].size = 0;
        first[i].refused = 0;
        first[i].entry_count = 0;
        first[i].entries_refused = 0;
        first[i].clears = NULL;
        first[i].z_buffer = z_buffer;
    }
    list->segment_count = needed;
    return first;
}

// Room for bytes more at the end of a segment (not yet counted in its size), or NULL if its
// block can't grow to hold them or they would take it past SR_3D_TRIANGLE_LIST_MOST_BYTES.
// Growing moves the block, so batches are kept by offset.
static uint8_t* sr_3d_triangle_list_reserve(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, size_t bytes)
{
    // The size is never past the most, so neither this nor the sum below can wrap.
    if (bytes > SR_3D_TRIANGLE_LIST_MOST_BYTES - segment->size) { return NULL; }
    uint8_t* data = (uint8_t*)sr_3d_triangle_list_grow_once(list->allocator, segment->data, segment->size, &segment->capacity, segment->size + bytes, 4096, &segment->refused);
    if (data == NULL) { return NULL; }
    segment->data = data;
    return segment->data + segment->size;
}

// A segment's scratch for sr_3d_begin, of at least size sr_fixed_t, or NULL (keeping the
// scratch it has).
static sr_fixed_t* sr_3d_triangle_list_scratch(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, size_t size)
{
    size_t bytes;
    if (!sr_3d_size_mul(sizeof(sr_fixed_t), size, &bytes)) { return NULL; }
    sr_fixed_t* scratch = (sr_fixed_t*)sr_3d_triangle_list_grow(list->allocator, segment->scratch, 0, &segment->scratch_capacity, bytes, 0);
    if (scratch != NULL) { segment->scratch = scratch; }
    return scratch;
}

// The first row of a band (band == band_count gives the row after the last band). A region
// with fewer rows than bands has empty bands, which start where the next band does.
static inline int32_t sr_3d_triangle_list_band_top(const sr_3d_triangle_list_t* list, uint32_t band)
{
    if (list->band_count == 1) { return band == 0 ? list->band_y0 : list->band_y0 + list->band_rows; }
    return list->band_tops[band];
}

// The band a row (within the banded rows) falls in: the last that starts at or above it.
static uint16_t sr_3d_triangle_list_band_of(const sr_3d_triangle_list_t* list, int32_t row)
{
    uint32_t band = (uint32_t)(row - list->band_y0) * list->band_count / (uint32_t)list->band_rows;
    if (band >= list->band_count) { band = list->band_count - 1u; }
    while (band + 1 < list->band_count && sr_3d_triangle_list_band_top(list, band + 1) <= row) { ++band; }
    while (band > 0 && sr_3d_triangle_list_band_top(list, band) > row) { --band; }
    return (uint16_t)band;
}

// Adds the bands of the triangle at offset in a segment, in the batch at batch (its vertices
// v0, v1, v2), or returns false if there's no room. A triangle wholly above or below the
// banded rows has none.
static bool sr_3d_triangle_list_add_bands(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, uint32_t offset, uint32_t batch, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2)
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

    // The entries there are already fit in their block, so only one more can overflow.
    const size_t used = sizeof(sr_3d_triangle_list_entry_t) * segment->entry_count;
    size_t needed;
    if (!sr_3d_size_add(used, sizeof(sr_3d_triangle_list_entry_t), &needed)) { return false; }
    sr_3d_triangle_list_entry_t* entries = (sr_3d_triangle_list_entry_t*)sr_3d_triangle_list_grow_once(list->allocator, segment->entries, used, &segment->entry_capacity, needed,
        sizeof(sr_3d_triangle_list_entry_t) * 256, &segment->entries_refused);
    if (entries == NULL) { return false; }
    segment->entries = entries;
    sr_3d_triangle_list_entry_t* entry = &segment->entries[segment->entry_count++];
    entry->triangle = offset;
    entry->batch = batch;
    entry->first = sr_3d_triangle_list_band_of(list, top);
    entry->last = sr_3d_triangle_list_band_of(list, bottom);
    return true;
}

// Sorts a segment's triangles into their bands (a counting sort, so each band keeps them in
// order), or returns false if there's no room for that. O(bands + entries x the bands each
// spans): two passes over the entries, with no comparisons, so it costs about as much as
// writing the band index; a triangle is only in more than one band where it crosses a
// boundary.
static bool sr_3d_triangle_list_sort_bands(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment)
{
    const uint32_t bands = list->band_count;
    if (segment->band_start == NULL || segment->band_start_bands < bands)
    {
        // Each band's start, then the one after the last band, then each band's cursor.
        size_t count;
        size_t bytes;
        if (!sr_3d_size_mul(bands, 2, &count) || !sr_3d_size_add(count, 1, &count) || !sr_3d_size_mul(sizeof(uint32_t), count, &bytes)) { return false; }
        uint32_t* band_start = (uint32_t*)list->allocator.allocate(list->allocator.data, bytes);
        if (band_start == NULL) { return false; }
        if (segment->band_start != NULL) { list->allocator.free(list->allocator.data, segment->band_start); }
        segment->band_start = band_start;
        segment->band_start_bands = (uint16_t)bands;
    }
    segment->band_cursor = segment->band_start + bands + 1;
    uint32_t* start = segment->band_start;
    for (uint32_t band = 0; band <= bands; ++band) { start[band] = 0; }
    // The index's entries, counted in 64 bits: a total past UINT32_MAX would wrap the starts.
    uint64_t spans = 0;
    for (size_t i = 0; i < segment->entry_count; ++i)
    {
        const sr_3d_triangle_list_entry_t* entry = &segment->entries[i];
        spans += (uint32_t)entry->last - entry->first + 1u;
        for (uint32_t band = entry->first; band <= entry->last; ++band) { ++start[band + 1]; }
    }
    if (spans > UINT32_MAX) { return false; }
    for (uint32_t band = 0; band < bands; ++band) { start[band + 1] += start[band]; }

    size_t bytes;
    if (!sr_3d_size_mul((size_t)spans, sizeof(uint32_t), &bytes)) { return false; }
    uint32_t* index = (uint32_t*)sr_3d_triangle_list_grow(list->allocator, segment->band_index, 0, &segment->band_index_capacity, bytes, 256 * sizeof(uint32_t));
    if (index == NULL) { return false; }
    segment->band_index = index;

    uint32_t* cursor = segment->band_cursor;
    for (uint32_t band = 0; band < bands; ++band) { cursor[band] = start[band]; }
    for (size_t i = 0; i < segment->entry_count; ++i)
    {
        const sr_3d_triangle_list_entry_t* entry = &segment->entries[i];
        for (uint32_t band = entry->first; band <= entry->last; ++band) { index[cursor[band]++] = (uint32_t)i; }
    }
    return true;
}

// Draws a set-up untextured triangle of one colour, packing its pixels as its spans need them: on
// this thread's stack, for this band. It is stepped without its colour, whose gradients are 0, and
// without depth, by its edges alone: a small triangle's rows cost more than its pixels.
static void sr_3d_triangle_list_draw_flat(sr_backbuffer_t* backbuffer, uint16_t checked, const sr_3d_triangle_list_batch_t* batch, const sr_fixed_t* triangle, uint32_t depth_mode)
{
    sr_3d_flat_triangle_t flat;
    flat.context = &batch->context.mesh;
    flat.values = triangle + SR_3D_VERTEX_Z;
    flat.packed = 0;
    // As sr_set_up_triangle lays it out: the top vertex, the others' x and y, then the gradients.
    const sr_fixed_t* others = triangle + batch->vertex_size;
    sr_fixed_t edges[SR_3D_VERTEX_SIZE_Z + 4 + 2];
    uint16_t n = 0;
    edges[n++] = triangle[0];
    edges[n++] = triangle[1];
    const bool depth = depth_mode != (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF);
    if (depth) { edges[n++] = triangle[SR_3D_VERTEX_Z]; }
    for (uint32_t i = 0; i < 4; ++i) { edges[n + i] = others[i]; }
    if (depth)
    {
        edges[n + 4] = others[4];
        edges[n + 5] = others[4 + batch->vertex_size - 2];
    }
    sr_interpolate_set_up_triangle(backbuffer, checked, n, edges, sr_3d_interpolate_scanlines_flat_cached[depth_mode], (sr_handle_t){ .ptr = &flat });
}

// Draws the triangle at offset in a segment, in the batch at batch_offset, with the batch's
// clip mask anded with mask: with the batch's flat scanline if it has one and the triangle's
// colour is the same across it. Checked here rather than as the triangles are prepared: in
// the triangle loop, a check slows smooth meshes' geometry stage more than this costs (a
// triangle in several bands is checked in each, but it is a few loads each time). With
// SR_DITHERING, an untextured flat triangle packs its pixels once (see sr_3d_flat_triangle_t),
// which is found here too: recorded in the batch by sr_3d_emit, it changed the registers of
// the triangle loop inlined there.
static void sr_3d_triangle_list_draw_triangle(const sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, uint32_t offset, uint32_t batch_offset, uint16_t mask)
{
    const sr_3d_triangle_list_batch_t* batch = (const sr_3d_triangle_list_batch_t*)(segment->data + batch_offset);
    const sr_fixed_t* triangle = (const sr_fixed_t*)(segment->data + offset);
    sr_interpolate_scanline_t interpolate_scanline = batch->interpolate_scanline;
    if (batch->flat_scanline != NULL)
    {
        // r, g and b's gradients along x, then along y (see sr_set_up_triangle).
        const uint32_t attributes = batch->vertex_size - 2u;
        const sr_fixed_t* da_dx = triangle + batch->vertex_size + 4 + (SR_3D_VERTEX_COLOR - 2);
        const sr_fixed_t* da_dy = da_dx + attributes;
        if ((da_dx[0] | da_dx[1] | da_dx[2] | da_dy[0] | da_dy[1] | da_dy[2]) == 0) { interpolate_scanline = batch->flat_scanline; }
    }
    const uint16_t checked = (uint16_t)(batch->checked & mask);
    for (uint32_t depth_mode = 0; SR_DITHERING && depth_mode < 4; ++depth_mode)
    {
        if (interpolate_scanline == sr_3d_interpolate_scanlines[0][SR_3D_SCANLINE_ZRGB_FLAT][depth_mode])
        {
            sr_3d_triangle_list_draw_flat(backbuffer, checked, batch, triangle, depth_mode);
            return;
        }
    }
    sr_interpolate_set_up_triangle(backbuffer, checked, batch->vertex_size, triangle, interpolate_scanline, (sr_handle_t){ .ptr = (void*)&batch->context });
}

typedef struct
{
    const sr_3d_triangle_list_t* list;
    sr_backbuffer_t* backbuffer;
    uint32_t first_band;                // The band job 0 draws.
    uint32_t first_segment;             // The segments it draws: first_segment to before end_segment.
    uint32_t end_segment;
    const sr_3d_clear_args_t* clear;    // Or NULL: each band clears its rows of the scissor so before drawing them (sr_3d_clear_backbuffer).
    const uint8_t* order;               // The band, from first_band, that each job draws, or NULL for them in turn.
} sr_3d_triangle_list_draw_t;

// The most bands drawn at once that are put in order (sr_3d_triangle_list_order_bands).
#define SR_3D_TRIANGLE_LIST_ORDER_MAX 32

// Orders bands for threads that each take the next when they are done with one: those with the most
// triangles first, so that a long one doesn't start last and leave the other threads waiting for it.
static void sr_3d_triangle_list_order_bands(const sr_3d_triangle_list_t* list, uint32_t first, uint32_t count, uint32_t first_segment, uint32_t end_segment, uint8_t* order)
{
    assert(count <= SR_3D_TRIANGLE_LIST_ORDER_MAX);
    uint32_t triangles[SR_3D_TRIANGLE_LIST_ORDER_MAX];
    for (uint32_t i = 0; i < count; ++i) { triangles[i] = 0; }
    for (uint32_t s = first_segment; s < end_segment; ++s)
    {
        const sr_3d_triangle_list_segment_t* segment = &list->segments[s];
        if (segment->entry_count == 0) { continue; }
        const uint32_t* start = segment->band_start + first;
        for (uint32_t i = 0; i < count; ++i) { triangles[i] += start[i + 1] - start[i]; }
    }
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t at = i;
        for (; at > 0 && triangles[order[at - 1]] < triangles[i]; --at) { order[at] = order[at - 1]; }
        order[at] = (uint8_t)i;
    }
}

// Clears a backbuffer within its scissor as sr_3d_clear does: to the colour, then the image.
static void sr_3d_clear_backbuffer(sr_backbuffer_t* backbuffer, const sr_3d_clear_args_t* clear)
{
    sr_clear(backbuffer, clear->color);
    // The image's pixels within its own scissor: sr_draw_image scales that part of it to fill the
    // rect, the whole backbuffer, or for an image of its size the same pixels.
    const sr_backbuffer_t* image = clear->image;
    if (image != NULL && !sr_scissor_is_empty(image))
    {
        if (image->width != backbuffer->width || image->height != backbuffer->height)
        {
            sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, 0, 0, (int16_t)backbuffer->width, (int16_t)backbuffer->height, clear->image, 0);
            return;
        }
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, image->scissor_x0, image->scissor_y0, (int16_t)(image->scissor_x1 - image->scissor_x0 + 1), (int16_t)(image->scissor_y1 - image->scissor_y0 + 1), clear->image, 0);
    }
}

// Draws one band of a list (an sr_job_t: band first_band + index): its segments' triangles,
// segment by segment, with the scissor cut down to its rows, first clearing those rows if asked,
// and the z-buffer's before a segment that clears them.
// Bands write disjoint rows of the backbuffer and the z-buffer, so they can be drawn at the same
// time, and a band's rows are still in the cache when its triangles are drawn into them.
static void sr_3d_triangle_list_draw_band(void* data, uint32_t index)
{
    const sr_3d_triangle_list_draw_t* draw = (const sr_3d_triangle_list_draw_t*)data;
    const sr_3d_triangle_list_t* list = draw->list;
    const uint32_t band = draw->first_band + (draw->order != NULL ? draw->order[index] : index);
    sr_backbuffer_t backbuffer = *draw->backbuffer;
    const int32_t top = sr_3d_triangle_list_band_top(list, band);
    const int32_t bottom = sr_3d_triangle_list_band_top(list, band + 1) - 1;
    if (top > backbuffer.scissor_y0) { backbuffer.scissor_y0 = (int16_t)top; }
    if (bottom < backbuffer.scissor_y1) { backbuffer.scissor_y1 = (int16_t)bottom; }
    if (sr_scissor_is_empty(&backbuffer)) { return; }
    SR_PROBE_BEGIN(draw_band_job);
    // Into the band's copy, whose version it alone bumps: nothing is deferred into it by now.
    if (draw->clear != NULL) { sr_3d_clear_backbuffer(&backbuffer, draw->clear); }
    // The batches' clip masks were worked out against the whole scissor, so a triangle is
    // no longer known to be within the band's top and bottom.
    const uint32_t mask = (uint16_t)~(SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_BOTTOM);
    for (uint32_t s = draw->first_segment; s < draw->end_segment; ++s)
    {
        const sr_3d_triangle_list_segment_t* segment = &list->segments[s];
        if (segment->clears != NULL) { sr_3d_z_buffer_clear_rows(segment->clears, backbuffer.scissor_y0, backbuffer.scissor_y1); }
        if (segment->entry_count == 0) { continue; }
        for (uint32_t i = segment->band_start[band]; i < segment->band_start[band + 1]; ++i)
        {
            const sr_3d_triangle_list_entry_t* entry = &segment->entries[segment->band_index[i]];
            sr_3d_triangle_list_draw_triangle(segment, &backbuffer, entry->triangle, entry->batch, mask);
        }
    }
    SR_PROBE_END(draw_band_job);
}

// Draws a segment's triangles in one go, in order, with their batches' clip masks anded with
// mask.
static void sr_3d_triangle_list_draw_segment(const sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, uint16_t mask)
{
    size_t offset = 0;
    while (offset < segment->size)
    {
        const sr_3d_triangle_list_batch_t* batch = (const sr_3d_triangle_list_batch_t*)(segment->data + offset);
        const size_t triangle_bytes = SR_3D_TRIANGLE_LIST_TRIANGLE_BYTES(batch->vertex_size);
        size_t triangle = offset + SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t));
        for (uint32_t i = 0; i < batch->triangles; ++i, triangle += triangle_bytes)
        {
            sr_3d_triangle_list_draw_triangle(segment, backbuffer, (uint32_t)triangle, (uint32_t)offset, mask);
        }
        offset = SR_3D_TRIANGLE_LIST_ALIGN(triangle);
    }
}

// Sorts the list's segments into their bands, once for the triangles prepared, and returns
// whether it is drawn in them.
static bool sr_3d_triangle_list_sort(sr_3d_triangle_list_t* list)
{
    if (list->sorted == SR_3D_TRIANGLE_LIST_SORTED_NOT)
    {
        SR_PROBE_BEGIN(sort_triangles);
        bool banded = list->band_count > 1;
        for (uint32_t s = 0; s < list->segment_count && banded; ++s)
        {
            banded = list->segments[s].entry_count == 0 || sr_3d_triangle_list_sort_bands(list, &list->segments[s]);
        }
        list->sorted = banded ? SR_3D_TRIANGLE_LIST_SORTED_BANDS : SR_3D_TRIANGLE_LIST_SORTED_NONE;
        SR_PROBE_END(sort_triangles);
    }
    return list->sorted == SR_3D_TRIANGLE_LIST_SORTED_BANDS;
}

// Draws segments first_segment to before end_segment of the list, in its bands from first to
// last (or, unbanded, whole) into the backbuffer, within its scissor. With a clear, the list must
// be sorted into bands (sr_3d_triangle_list_sort): each band clears its rows first.
static void sr_3d_triangle_list_draw_bands(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, uint32_t first, uint32_t last, uint32_t first_segment, uint32_t end_segment, sr_run_parallel_t run, const sr_3d_clear_args_t* clear)
{
#if SR_3D_PROFILE || SR_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif

    SR_PROBE_BEGIN(draw_triangles);
    if (sr_3d_triangle_list_sort(list))
    {
        sr_3d_triangle_list_draw_t draw = { list, backbuffer, first, first_segment, end_segment, clear, NULL };
        const uint32_t count = last - first + 1;
        if (run != NULL)
        {
            uint8_t order[SR_3D_TRIANGLE_LIST_ORDER_MAX];
            if (count > 2 && count <= SR_3D_TRIANGLE_LIST_ORDER_MAX)
            {
                sr_3d_triangle_list_order_bands(list, first, count, first_segment, end_segment, order);
                draw.order = order;
            }
            run(&sr_3d_triangle_list_draw_band, &draw, count);
        }
        else
        {
            for (uint32_t index = 0; index < count; ++index) { sr_3d_triangle_list_draw_band(&draw, index); }
        }
    }
    else
    {
        assert(clear == NULL);
        // The batches' clip masks were worked out against the scissor when the list was
        // prepared, which a band backbuffer's can be shorter than.
        const bool same = backbuffer->scissor_y0 == list->band_y0 && backbuffer->scissor_y1 == list->band_y0 + list->band_rows - 1;
        const uint32_t mask = same ? 0xffffu : (uint16_t)~(SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_BOTTOM);
        for (uint32_t s = first_segment; s < end_segment; ++s)
        {
            const sr_3d_triangle_list_segment_t* segment = &list->segments[s];
            if (segment->clears != NULL) { sr_3d_z_buffer_clear_rows(segment->clears, backbuffer->scissor_y0, backbuffer->scissor_y1); }
            sr_3d_triangle_list_draw_segment(segment, backbuffer, mask);
        }
    }
    SR_PROBE_END(draw_triangles);
}

// Draws the part of segments first_segment to before end_segment of a list in the rows of the
// backbuffer's scissor (a band's), keeping the list.
static void sr_3d_triangle_list_draw_rows(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, uint32_t first_segment, uint32_t end_segment, sr_run_parallel_t run)
{
    if (first_segment >= end_segment || sr_scissor_is_empty(backbuffer)) { return; }
    int32_t top = backbuffer->scissor_y0;
    int32_t bottom = backbuffer->scissor_y1;
    const int32_t last_row = list->band_y0 + list->band_rows - 1;
    if (top < list->band_y0) { top = list->band_y0; }
    if (bottom > last_row) { bottom = last_row; }
    if (top > bottom) { return; }
    sr_3d_triangle_list_draw_bands(list, backbuffer, sr_3d_triangle_list_band_of(list, top), sr_3d_triangle_list_band_of(list, bottom), first_segment, end_segment, run, NULL);
}

// sr_3d_draw_triangle_list into a backbuffer that records: what it records.
typedef struct
{
    sr_3d_triangle_list_t* list;
    sr_run_parallel_t run;
    int16_t last_row;                   // The last row it draws in.
    uint32_t version;                   // The recording's, which only grows, so that the bands it reaches are drawn every frame: nothing recorded tells whether the triangles changed.
} sr_3d_triangle_list_recorded_t;

// Draws a recorded list in a band (an sr_draw_callback_t), emptying it after its last row:
// the band's scissor is the one it was drawn with, clipped to the band, so it reaches that
// row in the last band only.
static void sr_3d_triangle_list_draw_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const sr_3d_triangle_list_recorded_t* recorded = (const sr_3d_triangle_list_recorded_t*)data;
    sr_3d_triangle_list_draw_rows(recorded->list, backbuffer, 0, recorded->list->segment_count, recorded->run);
    if (backbuffer->scissor_y1 >= recorded->last_row)
    {
        sr_3d_triangle_list_clear(recorded->list);
    }
}

// The threads a call runs on: those it was given, or else the backbuffer's, or NULL for the
// calling thread alone (sr_run_serial, or none).
static sr_run_parallel_t sr_3d_run(const sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    if (run == NULL && backbuffer->display != NULL) { run = backbuffer->display->run; }
    return run == &sr_run_serial ? NULL : run;
}

void sr_3d_draw_triangle_list_with_args(sr_3d_triangle_list_t* list, sr_3d_draw_triangle_list_args_t args)
{
    assert(list != NULL);
    sr_backbuffer_t* backbuffer = args.backbuffer;
    // NULL: the z-buffer the list was prepared for alone; with nothing prepared, nothing to draw.
    if (backbuffer == NULL)
    {
        assert(list->segment_count == 0 || list->depth_target != NULL);
        if (list->segment_count == 0) { return; }
        backbuffer = list->depth_target;
    }
    assert(list->depth_target == NULL || list->segment_count == 0 || backbuffer == list->depth_target);
    assert(!list->recorded);
    // After the meshes deferred into it.
    if (sr_3d_draw_mesh_queue.backbuffer == backbuffer) { sr_3d_draw_mesh_queued(false); }
    // Its threads draw into copies of the backbuffer, which leave its version as it was.
    ++backbuffer->version;
    const sr_run_parallel_t run = sr_3d_run(backbuffer, args.run);

    if (sr_backbuffer_is_recording(backbuffer))
    {
        // The rows the list was banded over, within the scissor.
        int32_t top = list->band_y0;
        int32_t bottom = list->band_y0 + list->band_rows - 1;
        if (top < backbuffer->scissor_y0) { top = backbuffer->scissor_y0; }
        if (bottom > backbuffer->scissor_y1) { bottom = backbuffer->scissor_y1; }
        if (list->segment_count > 0 && top <= bottom)
        {
            const sr_3d_triangle_list_recorded_t recorded = { list, run, (int16_t)bottom, backbuffer->version };
            list->recorded = sr_draw_callback(backbuffer, (int16_t)top, (int16_t)bottom, &sr_3d_triangle_list_draw_recorded, &recorded, sizeof(recorded));
            for (uint32_t s = 0; s < list->segment_count; ++s) { sr_3d_z_buffer_note_recorded(list->segments[s].z_buffer, backbuffer); }
        }
        if (!list->recorded) { sr_3d_triangle_list_clear(list); }
        return;
    }

    if (list->segment_count > 0)
    {
        sr_3d_triangle_list_draw_bands(list, backbuffer, 0, list->band_count - 1u, 0, list->segment_count, run, NULL);
    }
    sr_3d_triangle_list_clear(list);
}

// The geometry stage (sr_3d_geometry, then sr_3d_emit) is sr_3d_draw_mesh's, or with a list
// sr_3d_prepare_mesh's: the same work, except that the triangles go into the list instead of being
// drawn. Inlined into both, so that each is compiled for its own case.
// Where a submesh's triangles go: drawn straight away (list NULL) or into a list's batch.
typedef struct
{
    const sr_3d_triangle_list_t* list;
    sr_3d_triangle_list_segment_t* segment;
    sr_backbuffer_t* backbuffer;
    const void* context;            // What the scanline function is given: an sr_3d_interpolation_context_t, or a sprite's sr_3d_sprite_context_t.
    sr_interpolate_scanline_t interpolate_scanline;
    size_t batch_offset;
    uint16_t checked;
    uint16_t vertex_size;           // Its vertices' as they are assembled, without what sr_3d_emit_polygon_adding adds.
    bool flat;                      // Whether the material is flat: its triangles' colours are the same at every vertex, and not divided by z.
    uint8_t flat_values;            // For a flat material, how many values after 1/z are its triangles' own (r, g, b, and s for a textured one with specular); 0 for a smooth one.
    uint8_t adds;                   // SR_3D_ADDS_PERSPECTIVE and SR_3D_ADDS_MIPMAPS flags: the values its vertices take more than they are assembled with.
} sr_3d_emit_t;

// sr_3d_emit_t::adds: the material corrects perspective. Its other values are divided by z, and the
// 1/z that they are scaled with follows them.
#define SR_3D_ADDS_PERSPECTIVE 1u
// sr_3d_emit_t::adds: the material's texture has mipmaps. What chooses the level is last.
#define SR_3D_ADDS_MIPMAPS 2u

// Emits a triangle as it is, its vertices of vertex_size values.
static SR_ALWAYS_INLINE void sr_3d_emit_triangle_as(const sr_3d_emit_t* emit, uint16_t vertex_size, const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2)
{
#if SR_3D_PROFILE_COUNTERS
    {
        // Small and big, by the triangle's bounding box on screen.
        const sr_fixed_t min_x = s0[0] < s1[0] ? (s0[0] < s2[0] ? s0[0] : s2[0]) : (s1[0] < s2[0] ? s1[0] : s2[0]);
        const sr_fixed_t max_x = s0[0] > s1[0] ? (s0[0] > s2[0] ? s0[0] : s2[0]) : (s1[0] > s2[0] ? s1[0] : s2[0]);
        const sr_fixed_t min_y = s0[1] < s1[1] ? (s0[1] < s2[1] ? s0[1] : s2[1]) : (s1[1] < s2[1] ? s1[1] : s2[1]);
        const sr_fixed_t max_y = s0[1] > s1[1] ? (s0[1] > s2[1] ? s0[1] : s2[1]) : (s1[1] > s2[1] ? s1[1] : s2[1]);
        const sr_fixed_t width = max_x - min_x;
        const sr_fixed_t height = max_y - min_y;
        if (width <= SR_INT32_TO_FIXED(SR_3D_PROFILE_SMALL_TRIANGLE) && height <= SR_INT32_TO_FIXED(SR_3D_PROFILE_SMALL_TRIANGLE)) { ++sr_3d_profile_counters.small_triangles; }
        if (width >= SR_INT32_TO_FIXED(SR_3D_PROFILE_BIG_TRIANGLE) && height >= SR_INT32_TO_FIXED(SR_3D_PROFILE_BIG_TRIANGLE)) { ++sr_3d_profile_counters.big_triangles; }
    }
#endif
    if (emit->list == NULL)
    {
        sr_interpolate_triangle(emit->backbuffer, emit->checked, vertex_size, s0, s1, s2, emit->interpolate_scanline, (sr_handle_t){ .ptr = (void*)emit->context });
        return;
    }
    const sr_3d_triangle_list_t* list = emit->list;
    sr_3d_triangle_list_segment_t* segment = emit->segment;
    const size_t triangle_bytes = SR_3D_TRIANGLE_LIST_TRIANGLE_BYTES(vertex_size);
    uint8_t* room = sr_3d_triangle_list_reserve(list, segment, triangle_bytes);
    const uint32_t offset = (uint32_t)segment->size;
    // Set up once here (dropping a triangle that would draw nothing) rather than in each
    // band it is drawn in.
    if (room != NULL && sr_set_up_triangle((sr_fixed_t*)room, vertex_size, s0, s1, s2) &&
        (list->band_count == 1 || sr_3d_triangle_list_add_bands(list, segment, offset, (uint32_t)emit->batch_offset, s0, s1, s2)))
    {
        segment->size += triangle_bytes;
        ++((sr_3d_triangle_list_batch_t*)(segment->data + emit->batch_offset))->triangles;
    }
}

// The most a perspective triangle's values divided by z are scaled up to: 2^25. Any two differ by
// under 2^26, so a gradient fits in 32 bits on a triangle down to 1/32 of a pixel thin, half the grid
// that vertices are snapped to. A thinner one can be dropped (sr_set_up_triangle).
#define SR_3D_PERSPECTIVE_BITS 25

// The base 2 logarithm (sr_3d_log2) of how many of a map's texels a pixel of a triangle covers: with
// perspective, times the cube of its 1/z, scaled as it is in the vertices, which makes it the same all
// over the triangle. The vertices have x and y, then from texcoord u and v, and with perspective the
// 1/z that they are multiplied by. Without, u and v are in texels.
// It is the area of the triangle in the texture over its area on the screen: with perspective, the
// determinant of the three vertices' (u/z, v/z, 1/z), and the scale, common to all of them, cancels
// out once the cube of 1/z is taken off. Of a triangle with no area in either, 0.
static int32_t sr_3d_mipmap_texels(const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2, uint32_t texcoord, bool perspective, const sr_backbuffer_t* map)
{
    const uint64_t area = sr_3d_magnitude64(((int64_t)s1[0] - s0[0]) * ((int64_t)s2[1] - s0[1]) - ((int64_t)s1[1] - s0[1]) * ((int64_t)s2[0] - s0[0]));
    if (area == 0) { return 0; }
    const sr_fixed_t* const t0 = s0 + texcoord;
    const sr_fixed_t* const t1 = s1 + texcoord;
    const sr_fixed_t* const t2 = s2 + texcoord;
    if (!perspective)
    {
        // Both areas have the same fraction bits.
        const uint64_t texels = sr_3d_magnitude64(((int64_t)t1[0] - t0[0]) * ((int64_t)t2[1] - t0[1]) - ((int64_t)t1[1] - t0[1]) * ((int64_t)t2[0] - t0[0]));
        return texels == 0 ? 0 : sr_3d_log2(texels) - sr_3d_log2(area);
    }

    // The values shifted down to SR_3D_PERSPECTIVE_BITS, which those of a texture repeated many times
    // can pass, so that a difference of two has a bit more and the products below fit.
    uint32_t bits = 1;
    for (uint32_t i = 0; i < 3; ++i) { bits |= (uint32_t)((t0[i] ^ (t0[i] >> 31)) | (t1[i] ^ (t1[i] >> 31)) | (t2[i] ^ (t2[i] >> 31))); }
    const int32_t excess = (32 - SR_3D_PERSPECTIVE_BITS) - (int32_t)SR_CLZ32(bits);
    const uint32_t down = excess > 0 ? (uint32_t)excess : 0u;
    int64_t from[3];
    int64_t e1[3];
    int64_t e2[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        from[i] = t0[i] >> down;
        e1[i] = (t1[i] >> down) - from[i];
        e2[i] = (t2[i] >> down) - from[i];
    }
    // The determinant is the first vertex's dot product with the cross product of the edges from it,
    // which has under 2^53 in each part, and here is brought under 2^36.
    int64_t cross[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
    const uint64_t largest = sr_3d_magnitude64(cross[0]) | sr_3d_magnitude64(cross[1]) | sr_3d_magnitude64(cross[2]);
    const uint32_t cross_down = (largest >> 36) != 0 ? 28u - (uint32_t)SR_CLZ64(largest) : 0u;
    const uint64_t determinant = sr_3d_magnitude64((cross[0] >> cross_down) * from[0] + (cross[1] >> cross_down) * from[1] + (cross[2] >> cross_down) * from[2]);
    if (determinant == 0) { return 0; }
    // What was shifted off, the area's fraction bits, and the map's size, powers of two: each a whole
    // number to add.
    const uint32_t shifted = cross_down + 3u * down + 2u * SR_FIXED_SHIFT + (uint32_t)SR_CTZ32((uint32_t)map->width) + (uint32_t)SR_CTZ32((uint32_t)map->height);
    return sr_3d_log2(determinant) - sr_3d_log2(area) + (int32_t)(shifted << SR_3D_LOG2_SHIFT);
}

// The most vertices sr_3d_emit_polygon_adding takes: a triangle's and one for each plane that it is
// clipped against (SR_3D_CLIP_VERTICES).
#define SR_3D_POLYGON_VERTICES 8

// Emits a convex polygon of count vertices, a triangle or what clipping leaves of one, as a fan of
// triangles whose vertices take more values than they are assembled with (emit->adds).
//
// With SR_3D_ADDS_PERSPECTIVE, its values are divided by z. They are scaled up together by the
// largest power of two that keeps them within SR_3D_PERSPECTIVE_BITS, with 1/z scaled like them after
// them: sr_3d_correct_perspective divides one by the other, so the scale cancels out. Gradients are
// rounded to whole units, and far away 1/z is so few units (8,000 at 500 units of distance) that
// the rounding, different on each side of an edge, built up to a hundred texels across a triangle.
// The first 1/z stays as it is, for depth: a depth pass, which corrects nothing, has the same one to
// the bit, and a depth offset (sr_3d_offset_depth) moves it alone. The fan's triangles share one
// scale, so that each vertex is scaled once.
//
// With SR_3D_ADDS_MIPMAPS, a value that is the same at all three vertices is last, so that it reaches
// each span as it is: sr_3d_mipmap_texels, from which each run takes its level, or for an affine
// triangle the level itself.
//
// Not inlined, so that the triangle loop stays small.
static SR_NOINLINE void sr_3d_emit_polygon_adding(const sr_3d_emit_t* emit, const sr_fixed_t* const* vertices, uint32_t count)
{
    assert(count >= 3 && count <= SR_3D_POLYGON_VERTICES);
    const bool perspective = SR_3D_PERSPECTIVE_CORRECTION && (emit->adds & SR_3D_ADDS_PERSPECTIVE) != 0;
    uint32_t size = emit->vertex_size;
    uint32_t first = size;
    uint32_t shift = 0;
    if (perspective)
    {
        first = SR_3D_VERTEX_Z + 1u + emit->flat_values;    // A flat triangle's colour isn't divided.
        // A value's bits but its sign's, those of ~n for a negative n.
        uint32_t bits = 1;
        for (uint32_t v = 0; v < count; ++v)
        {
            const sr_fixed_t* in = vertices[v];
            bits |= (uint32_t)in[SR_3D_VERTEX_Z];
            for (uint32_t i = first; i < size; ++i) { bits |= (uint32_t)(in[i] ^ (in[i] >> 31)); }
        }
        const int32_t room = (int32_t)SR_CLZ32(bits) - (32 - SR_3D_PERSPECTIVE_BITS);
        shift = room > 0 ? (uint32_t)room : 0u;
    }
    sr_fixed_t scaled[SR_3D_POLYGON_VERTICES][SR_3D_VERTEX_SIZE_MAX + 2];
    for (uint32_t v = 0; v < count; ++v)
    {
        const sr_fixed_t* in = vertices[v];
        sr_fixed_t* out = scaled[v];
        for (uint32_t i = 0; i < first; ++i) { out[i] = in[i]; }
        for (uint32_t i = first; i < size; ++i) { out[i] = (sr_fixed_t)((uint32_t)in[i] << shift); }
        if (perspective) { out[size] = (sr_fixed_t)((uint32_t)in[SR_3D_VERTEX_Z] << shift); }
    }
    const uint32_t texcoord = size - 2u;
    if (perspective) { ++size; }
    const bool mipmaps = (emit->adds & SR_3D_ADDS_MIPMAPS) != 0;
    const uint32_t added_at = size;
    if (mipmaps) { ++size; }
    for (uint32_t v = 1; v + 1 < count; ++v)
    {
        sr_fixed_t* s0 = scaled[0];
        sr_fixed_t* s1 = scaled[v];
        sr_fixed_t* s2 = scaled[v + 1];
        if (mipmaps)
        {
            const sr_backbuffer_t* map = ((const sr_3d_interpolation_context_t*)emit->context)->material->diffuse_map;
            const int32_t texels = sr_3d_mipmap_texels(s0, s1, s2, texcoord, perspective, map);
            const sr_fixed_t added = perspective ? texels : (sr_fixed_t)sr_3d_mipmap_level_of(texels, map);
            s0[added_at] = added;
            s1[added_at] = added;
            s2[added_at] = added;
        }
        sr_3d_emit_triangle_as(emit, (uint16_t)size, s0, s1, s2);
    }
}

// The same for a triangle. Not inlined, so that the triangle loop's frame doesn't hold the array.
static SR_NOINLINE void sr_3d_emit_triangle_adding(const sr_3d_emit_t* emit, const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2)
{
    const sr_fixed_t* const vertices[3] = { s0, s1, s2 };
    sr_3d_emit_polygon_adding(emit, vertices, 3);
}

static SR_ALWAYS_INLINE void sr_3d_emit_triangle(const sr_3d_emit_t* emit, const sr_fixed_t* s0, const sr_fixed_t* s1, const sr_fixed_t* s2)
{
    if (emit->adds != 0)
    {
        sr_3d_emit_triangle_adding(emit, s0, s1, s2);
        return;
    }
    sr_3d_emit_triangle_as(emit, emit->vertex_size, s0, s1, s2);
}

// The planes triangles are clipped against, in view space (see sr_3d_draw_mesh()), as bits of a
// vertex's outcode: the guard band's sides, in the order of the SR_CLIP_CHECKED_* sides, then
// the near plane. The same bits, not the same meaning: a bit set here is a side the vertex is
// outside of, there one the caller promises the drawing is inside, and the guard band's sides
// lie far beyond the scissor's. Never pass one for the other. The near plane's bit is the
// highest: sr_3d_clip_triangle counts down from it to clip against it first.
#define SR_3D_CLIP_LEFT 0x01
#define SR_3D_CLIP_TOP 0x02
#define SR_3D_CLIP_RIGHT 0x04
#define SR_3D_CLIP_BOTTOM 0x08
#define SR_3D_CLIP_NEAR 0x10
#define SR_3D_CLIP_PLANES 5
// A triangle clipped against every plane has at most this many vertices.
#define SR_3D_CLIP_VERTICES (3 + SR_3D_CLIP_PLANES)
#if SR_3D_CLIP_VERTICES > SR_3D_POLYGON_VERTICES
#error "SR_3D_POLYGON_VERTICES must hold a clipped triangle's vertices"
#endif
// The attributes a clipped vertex carries: those after x, y and 1/z.
#define SR_3D_CLIP_ATTRIBUTES (SR_3D_VERTEX_SIZE_MAX - SR_3D_VERTEX_Z - 1)

// The planes, as the clipping needs them.
typedef struct
{
    const sr_3d_camera_t* camera;
    sr_fixed_t near_z;              // The near plane's z (-near): a vertex above it is behind the plane.
    sr_fixed_t scale_x;             // Viewport pixels per unit of x / w (sr_3d_camera_scale_x).
    sr_fixed_t scale_y;
    // The x and y a point on the near plane is inside the guard band's sides between, inclusive
    // (sr_3d_clip_near_bounds): set only for a mesh with a position behind the near plane.
    sr_fixed_t near_x_min;
    sr_fixed_t near_x_max;
    sr_fixed_t near_y_min;
    sr_fixed_t near_y_max;
} sr_3d_clip_t;

// The planes a vertex is outside of: the near plane alone if it is behind that (its
// projection, V, is then meaningless), otherwise the guard band's sides it is beyond.
static SR_ALWAYS_INLINE uint8_t sr_3d_clip_outcode(const sr_fixed_t* T, const sr_fixed_t* V, sr_fixed_t near_z)
{
    if (T[2] > near_z) { return SR_3D_CLIP_NEAR; }
    uint32_t outcode = 0;
    if (V[0] < -SR_3D_GUARD_BAND) { outcode |= SR_3D_CLIP_LEFT; } else if (V[0] > SR_3D_GUARD_BAND) { outcode |= SR_3D_CLIP_RIGHT; }
    if (V[1] < -SR_3D_GUARD_BAND) { outcode |= SR_3D_CLIP_TOP; } else if (V[1] > SR_3D_GUARD_BAND) { outcode |= SR_3D_CLIP_BOTTOM; }
    return outcode;
}

// The outcodes of a triangle's vertices (positions T, projected V), 5 bits each, in a
// mesh with a position outside one of the planes. Not inlined: few meshes need it.
static SR_NOINLINE uint32_t sr_3d_clip_outcodes(const sr_fixed_t* T0, const sr_fixed_t* T1, const sr_fixed_t* T2, const sr_fixed_t* V0, const sr_fixed_t* V1, const sr_fixed_t* V2, sr_fixed_t near_z)
{
    return (uint32_t)sr_3d_clip_outcode(T0, V0, near_z) | ((uint32_t)sr_3d_clip_outcode(T1, V1, near_z) << 5) | ((uint32_t)sr_3d_clip_outcode(T2, V2, near_z) << 10);
}

// A vertex being clipped: its view-space position and its attributes not divided by z
// (assembled with SR_3D_ONE_OVER_Z_UNIT), which are linear in view space. One of the
// triangle's own vertices also has its assembled form, which is used as it is.
typedef struct
{
    sr_fixed_t position[3];
    sr_fixed_t attributes[SR_3D_CLIP_ATTRIBUTES];
    const sr_fixed_t* assembled;
} sr_3d_clip_vertex_t;

// How far inside a plane (its SR_3D_CLIP_* bit) a view-space point is (negative outside), in
// units that only mean something against the same plane's. The guard band's sides are only
// measured once the near plane has been clipped against, so w = -z is positive: x_screen =
// scale_x x / w + half_width, so x_screen <= G is (G - half_width) w - scale_x x >= 0 (the
// others likewise). Under an orthographic projection, w is 1.
static SR_ALWAYS_INLINE int64_t sr_3d_clip_distance(const sr_3d_clip_t* clip, uint32_t plane, const sr_fixed_t* P, bool orthographic)
{
    const sr_3d_camera_t* camera = clip->camera;
    const int64_t w = SR_NEVER_TAKEN(orthographic) ? SR_FIXED_1 : -(int64_t)P[2];
    switch (plane)
    {
    case SR_3D_CLIP_NEAR: return (int64_t)clip->near_z - P[2];
    case SR_3D_CLIP_LEFT: return (int64_t)clip->scale_x * P[0] + (int64_t)(SR_3D_GUARD_BAND + camera->half_width) * w;
    case SR_3D_CLIP_RIGHT: return (int64_t)(SR_3D_GUARD_BAND - camera->half_width) * w - (int64_t)clip->scale_x * P[0];
    case SR_3D_CLIP_TOP: return (int64_t)(SR_3D_GUARD_BAND + camera->half_height) * w - (int64_t)clip->scale_y * P[1];
    default: assert(plane == SR_3D_CLIP_BOTTOM); return (int64_t)(SR_3D_GUARD_BAND - camera->half_height) * w + (int64_t)clip->scale_y * P[1];
    }
}

// a / b rounded down, for a >= 0 and b > 0, at most INT32_MAX.
static sr_fixed_t sr_3d_clip_bound(int64_t a, int64_t b)
{
    const int64_t q = a / b;
    return q > INT32_MAX ? INT32_MAX : (sr_fixed_t)q;
}

// Sets the clip's near_* bounds. On the near plane w is near, or 1 under an orthographic
// projection, so each side's distance (see sr_3d_clip_distance) is one product against a
// constant: left, scale_x x + (G + half_width) w >= 0, is x >= -(G + half_width) w / scale_x,
// and as x is whole, x >= the ceiling of that, which is minus the floor of its negation. The
// bounds so rounded give exactly the distances' outcome. Four 64-bit divisions: once for a
// mesh that crosses the near plane.
static void sr_3d_clip_near_bounds(sr_3d_clip_t* clip)
{
    const sr_3d_camera_t* camera = clip->camera;
    const int64_t w = sr_3d_camera_orthographic(camera) ? SR_FIXED_1 : -(int64_t)clip->near_z;
    assert(w > 0 && clip->scale_x > 0 && clip->scale_y > 0);
    assert(camera->half_width < SR_3D_GUARD_BAND && camera->half_height < SR_3D_GUARD_BAND);
    clip->near_x_min = -sr_3d_clip_bound((int64_t)(SR_3D_GUARD_BAND + camera->half_width) * w, clip->scale_x);
    clip->near_x_max = sr_3d_clip_bound((int64_t)(SR_3D_GUARD_BAND - camera->half_width) * w, clip->scale_x);
    clip->near_y_max = sr_3d_clip_bound((int64_t)(SR_3D_GUARD_BAND + camera->half_height) * w, clip->scale_y);
    clip->near_y_min = -sr_3d_clip_bound((int64_t)(SR_3D_GUARD_BAND - camera->half_height) * w, clip->scale_y);
}

// The guard band's sides a view-space point on the near plane is outside of, as
// sr_3d_clip_outcode's bits.
static SR_ALWAYS_INLINE uint32_t sr_3d_clip_near_outcode(const sr_3d_clip_t* clip, const sr_fixed_t* P)
{
    uint32_t outcode = 0;
    if (P[0] < clip->near_x_min) { outcode |= SR_3D_CLIP_LEFT; } else if (P[0] > clip->near_x_max) { outcode |= SR_3D_CLIP_RIGHT; }
    if (P[1] > clip->near_y_max) { outcode |= SR_3D_CLIP_TOP; } else if (P[1] < clip->near_y_min) { outcode |= SR_3D_CLIP_BOTTOM; }
    return outcode;
}

// How far along an edge the plane cuts it: d_a / (d_a - d_b), from the distances of its
// inside vertex (d_a >= 0) and its outside one (d_b < 0), with 30 fraction bits, rounded
// down. The distances are brought under 2^31 first, both shifted down by the same amount
// (those from the guard band's sides are 64-bit products), and the quotient is that of
// (d_a << 30) / span, exactly, without a 64-bit division, which is a libgcc call on the
// ESP32: a 64-by-32-bit long division in two 16-bit digits (Knuth's algorithm D, as
// libgcc's __udiv_qrnnd_c), each from a 32-bit division by the divisor's top 16 bits and
// corrected at most twice.
static uint32_t sr_3d_clip_fraction(int64_t d_a, int64_t d_b)
{
    assert(d_a >= 0 && d_b < 0);
    uint64_t numerator = (uint64_t)d_a;
    uint64_t span = (uint64_t)(d_a - d_b);
    const int32_t excess = 64 - 31 - (int32_t)SR_CLZ64(span);
    if (excess > 0)
    {
        numerator >>= excess;
        span >>= excess;
    }
    // The divisor with its top bit set, and the numerator, at most the divisor, likewise
    // shifted; the dividend is the numerator times 2^30, in two 32-bit halves, the high one
    // below the divisor, so that the quotient fits in 32 bits.
    const uint32_t shift = (uint32_t)SR_CLZ32((uint32_t)span);
    const uint32_t divisor = (uint32_t)span << shift;
    const uint32_t n = (uint32_t)numerator << shift;
    const uint32_t high = n >> 2;
    const uint32_t low = n << 30;
    const uint32_t divisor_high = divisor >> 16;
    const uint32_t divisor_low = divisor & 0xffffu;

    // Each digit is estimated from the remainder's top bits over divisor_high, which can
    // only overshoot, by two at most; a remainder that comes out below the product it
    // must cover means one too many. Adding the divisor back wraps when the remainder
    // has become large enough, which ends the correction.
    uint32_t q1 = high / divisor_high;
    uint32_t r1 = high - q1 * divisor_high;
    uint32_t m = q1 * divisor_low;
    r1 = (r1 << 16) | (low >> 16);
    if (r1 < m)
    {
        --q1;
        r1 += divisor;
        if (r1 >= divisor && r1 < m) { --q1; r1 += divisor; }
    }
    r1 -= m;

    uint32_t q0 = r1 / divisor_high;
    uint32_t r0 = r1 - q0 * divisor_high;
    m = q0 * divisor_low;
    r0 = (r0 << 16) | (low & 0xffffu);
    if (r0 < m)
    {
        --q0;
        r0 += divisor;
        if (r0 >= divisor && r0 < m) { --q0; }
    }
    return (q1 << 16) | q0;
}

// a + (b - a) t, with t in [0, 1] with 30 fraction bits.
static inline sr_fixed_t sr_3d_clip_lerp(sr_fixed_t a, sr_fixed_t b, uint32_t t)
{
    return (sr_fixed_t)(a + ((((int64_t)b - a) * t) >> 30));
}

// A vertex's attributes (vertex[SR_3D_VERTEX_Z + 1] on) from those assembled with
// SR_3D_ONE_OVER_Z_UNIT, divided by its 1/z (vertex[SR_3D_VERTEX_Z]) as sr_3d_assemble_vertex
// divides them: the same values to the bit, as sr_3d_shade and sr_3d_uv round alike. A flat
// triangle's colour (the same at all its vertices) isn't divided.
static SR_ALWAYS_INLINE void sr_3d_clip_divide_attributes(sr_fixed_t* vertex, const sr_fixed_t* attributes, const sr_3d_emit_t* emit)
{
    const uint32_t count = (uint32_t)(emit->vertex_size - SR_3D_VERTEX_Z - 1);
    const uint32_t first_divided = emit->flat_values;
    for (uint32_t k = 0; k < first_divided; ++k) { vertex[SR_3D_VERTEX_Z + 1 + k] = attributes[k]; }
    for (uint32_t k = first_divided; k < count; ++k)
    {
        vertex[SR_3D_VERTEX_Z + 1 + k] = SR_3D_PERSPECTIVE_CORRECTION && (emit->adds & SR_3D_ADDS_PERSPECTIVE) != 0 ?
            (sr_fixed_t)(((int64_t)attributes[k] * vertex[SR_3D_VERTEX_Z]) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT)) :
            attributes[k];
    }
}

// Clips a triangle (its three vertices, in order) against the planes, one after the other
// (Sutherland-Hodgman, as libximage's clip_bound_3d), then emits what is left as a fan of
// triangles. planes has the bits (sr_3d_clip_outcode's) of the planes some vertex is outside
// of, the guard band's sides only for those in front of the near plane: only those planes are
// clipped against. The vertices clipping the near plane makes add their sides to them. One
// made on a side can't be outside another plane that neither end of its edge was. Not inlined
// (sr_3d_clip_triangle and sr_3d_clip_triangle_orthographic): few triangles are clipped and its
// vertices take most of a kilobyte of stack.
static SR_ALWAYS_INLINE void sr_3d_clip_triangle_with(const sr_3d_emit_t* emit, const sr_3d_clip_t* clip, const sr_3d_clip_vertex_t* triangle, uint32_t planes, bool orthographic)
{
    const uint32_t attributes = (uint32_t)(emit->vertex_size - SR_3D_VERTEX_Z - 1);
    sr_3d_clip_vertex_t buffers[2][SR_3D_CLIP_VERTICES];
    sr_3d_clip_vertex_t* in = buffers[0];
    sr_3d_clip_vertex_t* out = buffers[1];
    for (int32_t i = 0; i < 3; ++i) { in[i] = triangle[i]; }
    int32_t count = 3;

    // The near plane first, its bit the highest, then the sides down to SR_3D_CLIP_LEFT: the
    // sides' distances need w > 0 (sr_3d_clip_distance).
    for (uint32_t plane = SR_3D_CLIP_NEAR; plane != 0; plane >>= 1)
    {
        if ((planes & plane) == 0) { continue; }
        int64_t distance[SR_3D_CLIP_VERTICES];
        int32_t inside = 0;
        for (int32_t i = 0; i < count; ++i)
        {
            distance[i] = sr_3d_clip_distance(clip, plane, in[i].position, orthographic);
            if (distance[i] >= 0) { ++inside; }
        }
#if SR_3D_PROFILE_COUNTERS
        // The plane's SR_3D_CLIP_* bit's position is its index.
        if (inside < count) { ++sr_3d_profile_counters.clipped_by_plane[SR_CTZ32(plane)]; }
#endif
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
                // the same vertex.
                const sr_3d_clip_vertex_t* a = distance[i] >= 0 ? &in[i] : &in[j];
                const sr_3d_clip_vertex_t* b = distance[i] >= 0 ? &in[j] : &in[i];
                const uint32_t t = distance[i] >= 0 ? sr_3d_clip_fraction(distance[i], distance[j]) : sr_3d_clip_fraction(distance[j], distance[i]);
                sr_3d_clip_vertex_t* v = &out[clipped++];
                for (int32_t k = 0; k < 3; ++k) { v->position[k] = sr_3d_clip_lerp(a->position[k], b->position[k], t); }
                if (plane == SR_3D_CLIP_NEAR)
                {
                    v->position[2] = clip->near_z;
                    planes |= sr_3d_clip_near_outcode(clip, v->position);
                }
                for (uint32_t k = 0; k < attributes; ++k) { v->attributes[k] = sr_3d_clip_lerp(a->attributes[k], b->attributes[k], t); }
                v->assembled = NULL;
            }
        }
        sr_3d_clip_vertex_t* swap = in;
        in = out;
        out = swap;
        count = clipped;
    }
    if (count < 3) { return; }

    // The new vertices projected, their attributes divided by z as sr_3d_assemble_vertex's are.
    sr_fixed_t made[SR_3D_CLIP_VERTICES][SR_3D_VERTEX_SIZE_MAX];
    const sr_fixed_t* vertices[SR_3D_CLIP_VERTICES];
    for (int32_t i = 0; i < count; ++i)
    {
        if (in[i].assembled != NULL)
        {
            vertices[i] = in[i].assembled;
            continue;
        }
        sr_fixed_t* vertex = made[i];
        sr_3d_camera_project_point(vertex, clip->camera, clip->scale_x, clip->scale_y, in[i].position, orthographic);
        sr_3d_clip_divide_attributes(vertex, in[i].attributes, emit);
        vertices[i] = vertex;
    }
    if (emit->adds != 0)
    {
        sr_3d_emit_polygon_adding(emit, vertices, (uint32_t)count);
        return;
    }
    for (int32_t i = 1; i + 1 < count; ++i)
    {
        sr_3d_emit_triangle_as(emit, emit->vertex_size, vertices[0], vertices[i], vertices[i + 1]);
    }
}
static SR_NOINLINE void sr_3d_clip_triangle(const sr_3d_emit_t* emit, const sr_3d_clip_t* clip, const sr_3d_clip_vertex_t* triangle, uint32_t planes)
{
    sr_3d_clip_triangle_with(emit, clip, triangle, planes, false);
}
static SR_NOINLINE void sr_3d_clip_triangle_orthographic(const sr_3d_emit_t* emit, const sr_3d_clip_t* clip, const sr_3d_clip_vertex_t* triangle, uint32_t planes)
{
    sr_3d_clip_triangle_with(emit, clip, triangle, planes, true);
}

// Everything clipping a mesh's triangles takes besides the triangle: the mesh's, filled in
// before its submeshes, then the submesh's, before its triangles.
typedef struct
{
    sr_3d_emit_t emit;            // The submesh's.
    sr_3d_clip_t clip;
    const sr_3d_mesh_t* mesh;
    const sr_fixed_t* projected_positions;
    const int8_t* normals;          // As lit (see sr_3d_begin).
    const sr_3d_submesh_lighting_t* lighting; // The submesh's: for the side it is drawn on, or, drawn on both, for its triangles counter-clockwise on the screen,
    const sr_3d_submesh_lighting_t* lighting_cw; // and for its clockwise ones: the light and half vector reversed, so that N.L is (-N).L, as if the normals were.
    const sr_3d_material_t* material;     // The submesh's.
    uint8_t sides;                  // The sides of the screen the submesh's triangles are drawn on (sr_3d_culling_sides).
    uint8_t outcodes;               // The planes some position of the mesh is outside of.
    bool fog_perspective;           // Whether the fogged colours are divided by z, as the material corrects perspective.
    const sr_3d_fog_t* fog;         // The fog the submesh's lit colours blend towards, or NULL: none, or a textured material.
    uint32_t fog_scale;             // sr_3d_fog_scale's.
} sr_3d_clip_context_t;

// Blends a lit colour (r, g, b) towards the fog's by its view-space z (negative in front). A
// colour divided by z (as a material that corrects perspective has it) gives its 1/z, which the
// fog's colour is divided by too; one that isn't gives SR_3D_ONE_OVER_Z_UNIT. A colour is at
// most a few times 255 in fixed point, about 2^21, so its difference from the fog's times a
// share up to 256 fits 32 bits. Not inlined, so that the triangle loop stays as it was.
static SR_NOINLINE void sr_3d_fog_color(sr_fixed_t* color, sr_fixed_t view_z, sr_fixed_t one_over_z, const sr_3d_clip_context_t* context)
{
    const sr_3d_fog_t* fog = context->fog;
    const int32_t share = (int32_t)sr_3d_fog_share(fog, context->fog_scale, -view_z);
    if (share == 0) { return; }
    for (int32_t c = 0; c < 3; ++c)
    {
        sr_fixed_t target = (sr_fixed_t)fog->color[c] * SR_FIXED_1;
        if (one_over_z != SR_3D_ONE_OVER_Z_UNIT)
        {
            target = (sr_fixed_t)(((int64_t)target * one_over_z) >> (SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT));
        }
        color[c] += ((target - color[c]) * share) / 256;
    }
}

// sr_3d_fog_color for a smooth vertex assembled into a slot: V its view-space position, P its
// projected one ({ x, y, 1/z }).
static SR_ALWAYS_INLINE void sr_3d_fog_vertex(sr_fixed_t* slot, const sr_fixed_t* V, const sr_fixed_t* P, const sr_3d_clip_context_t* context)
{
    sr_3d_fog_color(&slot[SR_3D_VERTEX_COLOR], V[2], context->fog_perspective ? P[SR_3D_VERTEX_Z] : SR_3D_ONE_OVER_Z_UNIT, context);
}

// A mesh's triangle that is outside one of the planes (outcode, a vertex's): its vertices
// inside every plane assembled into their slots as sr_3d_emit_submesh assembles them, so that
// the triangle's edges still meet its neighbours' (one outside a plane never survives the
// clipping; one behind the near plane can't be projected), then clipped, lit by lighting
// (the triangle's side's). assembled has a bit for each slot that holds its vertex, as lit
// for that side, already; the function returns it updated. A flat triangle's colour (and s)
// is flat (NULL for a smooth one), which its vertices are given; a smooth triangle's vertices
// are lit with color, the triangle's colour, or NULL for their own. Not inlined, so that the
// triangle loop stays small.
static SR_NOINLINE uint8_t sr_3d_clip_mesh_triangle(const sr_3d_clip_context_t* context, const sr_3d_submesh_lighting_t* lighting, const uint32_t v[3], const uint8_t* color, const sr_fixed_t* const T[3], sr_fixed_t* const slot[3], uint8_t assembled, const uint8_t outcode[3], const sr_fixed_t* flat)
{
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.clipped;
#endif
    const sr_3d_emit_t* emit = &context->emit;
    const sr_3d_mesh_t* mesh = context->mesh;
    const int8_t* normals = context->normals;
    const sr_3d_material_t* material = context->material;
    sr_3d_clip_vertex_t triangle[3];
    for (int32_t k = 0; k < 3; ++k)
    {
        sr_fixed_t raw[SR_3D_VERTEX_SIZE_MAX];
        sr_3d_assemble_attributes(raw, v[k], color, mesh, normals, lighting, material, SR_3D_ONE_OVER_Z_UNIT, mesh->skin != NULL, (material->compositing & SR_3D_TEXCOORDS_MOVED) != 0);
        // A fogged material never corrects perspective (its fog is NULL with a texture), so
        // fogging before or after the division by z makes no difference.
        if (context->fog != NULL && flat == NULL) { sr_3d_fog_color(&raw[SR_3D_VERTEX_COLOR], T[k][2], SR_3D_ONE_OVER_Z_UNIT, context); }
        if (flat != NULL)
        {
            for (uint32_t c = 0; c < emit->flat_values; ++c)
            {
                raw[SR_3D_VERTEX_COLOR + c] = flat[c];
                if (outcode[k] == 0) { slot[k][SR_3D_VERTEX_COLOR + c] = flat[c]; }
            }
        }
        // A vertex inside every plane goes into its slot from raw, rather than being assembled
        // again by sr_3d_assemble_vertex, which would give the same values.
        if (outcode[k] == 0 && (assembled & (1u << k)) == 0)
        {
            const sr_fixed_t* P = &context->projected_positions[v[k] * SR_3D_POSITION_SIZE];
            for (int32_t c = 0; c <= SR_3D_VERTEX_Z; ++c) { slot[k][c] = P[c]; }
            sr_3d_clip_divide_attributes(slot[k], &raw[SR_3D_VERTEX_Z + 1], emit);
            assembled |= (uint8_t)(1u << k);
        }
        for (int32_t c = 0; c < 3; ++c) { triangle[k].position[c] = T[k][c]; }
        for (int32_t c = 0; c < emit->vertex_size - SR_3D_VERTEX_Z - 1; ++c) { triangle[k].attributes[c] = raw[SR_3D_VERTEX_Z + 1 + c]; }
        triangle[k].assembled = outcode[k] == 0 ? slot[k] : NULL;
    }
    const uint32_t planes = (uint32_t)(outcode[0] | outcode[1] | outcode[2]);
    if (sr_3d_camera_orthographic(context->clip.camera)) { sr_3d_clip_triangle_orthographic(emit, &context->clip, triangle, planes); }
    else { sr_3d_clip_triangle(emit, &context->clip, triangle, planes); }
    return assembled;
}

// A submesh's triangles, strip by strip: culled, their vertices assembled and emitted. With
// clipping (a mesh with a position outside one of the planes), a triangle with a vertex
// outside one is clipped first. Inlined twice: as it is into sr_3d_emit for the meshes
// that need no clipping, which are most of them; with clipping, into
// sr_3d_emit_submesh_clipped, so that the checks and the calls clipping takes don't slow down
// the others (on the ESP32 the triangle loop with them in it was 7% slower, even for
// triangles that never reached them). Likewise for flat materials (flat, which must be
// emit->flat), whose face normals and lighting per triangle made the loop 3% slower for
// smooth ones: sr_3d_emit_submesh_flat and sr_3d_emit_submesh_clipped_flat.
// A triangle is drawn if it is on a side of the screen the material's culling draws
// (context->sides), and lit for that side: a clockwise one with the light reversed, as if its
// normals were (a back face is lit from its own side, and a mirrored transform's
// cofactor normals point inwards, so either way the lit normal faces the camera). A
// submesh drawn on one side only has that side's lighting in context->lighting, and its
// slots are good for every triangle; one drawn on both (both, which must match
// context->sides) picks the lighting per triangle, and its slots remember which side they
// were lit for. That has a loop of its own, sr_3d_emit_submesh_both and _both_flat, with
// clipping's checks in (an unclipped mesh goes through them unclipped; loops without them
// made no difference to test_3d_scene's bushes): with it in the one-sided loop, the
// geometry of every mesh was 1-1.5% slower on the ESP32, and that of a mesh facing away
// 2.6%. orthographic is the camera's, a constant: sr_3d_emit_apart inlines its own copy
// of the unclipped loop, and the other loops pass an orthographic camera's submeshes on to
// sr_3d_emit_submesh_orthographic.
static SR_ALWAYS_INLINE void sr_3d_emit_submesh(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw, bool clipping, bool flat, bool both, bool orthographic)
{
    const sr_3d_emit_t* emit = &context->emit;
    const sr_3d_mesh_t* mesh = context->mesh;
    const sr_fixed_t* projected_positions = context->projected_positions;
    const int8_t* normals = context->normals;
    const sr_3d_material_t* material = context->material;
    // A one-sided submesh's side: clockwise or not.
    const bool clockwise = context->sides == SR_3D_SIDE_CW;
    assert(both == (context->sides == (SR_3D_SIDE_CCW | SR_3D_SIDE_CW)));
    // A flat material that is lit (not SR_3D_TEXTURE_REPLACE) has its triangles lit one at
    // a time, from their face normals.
    assert(flat == emit->flat);
    // Each triangle's colour: its own, the mesh's one colour, or NULL for its vertices' own.
    const uint8_t* triangle_colors = submesh->triangle_colors;
    const uint8_t* mesh_color = mesh->vertex_colors != NULL ? NULL : mesh->color;
    assert(triangle_colors == NULL || mesh->colors != NULL);
    // Whether a slot's vertex lit for one triangle colour needs lighting again for another:
    // only if it is lit smooth, with a colour.
    const bool colored_slots = triangle_colors != NULL && !flat && sr_3d_writes_color(material) &&
        !(material->diffuse_map != NULL && material->texture_blend == SR_3D_TEXTURE_REPLACE);

    for (uint32_t i = 0, j = 0, t = 0; i < submesh->strip_lengths_count; ++i)
    {
        int32_t strip_length = submesh->strip_lengths[i];
        assert(strip_length >= 3);

        assert(j < submesh->strips_count); uint32_t v0 = submesh->strips[j++];
        assert(j < submesh->strips_count); uint32_t v1 = submesh->strips[j++];
        assert(j < submesh->strips_count); uint32_t v2 = submesh->strips[j];
        bool odd = false;

        // A triangle shares two vertices with the one before it in the strip. Each
        // vertex keeps its assembled (lit) form in one of three slots for as long as
        // it is part of the current triangle, so it is assembled once, and only if a
        // triangle it belongs to gets drawn. Each slot's assembled is what it was lit
        // for, or 0: the side (SR_3D_SIDE_CCW or _CW) and, with triangle colours, the
        // colour above it. Where a strip drawn on both sides turns from one to the other,
        // or turns to a triangle of another colour, the vertices it shares are lit again.
        // A flat material's slots hold nothing lit, so they are good for either.
        sr_fixed_t slots[3][SR_3D_VERTEX_SIZE_MAX];
        sr_fixed_t* s0 = slots[0];
        sr_fixed_t* s1 = slots[1];
        sr_fixed_t* s2 = slots[2];
        uint32_t assembled0 = 0;
        uint32_t assembled1 = 0;
        uint32_t assembled2 = 0;

        for (strip_length -= 3; strip_length >= 0; --strip_length, ++t)
        {
            assert(v0 < mesh->vertices_count);
            const sr_fixed_t* V0 = &transformed_positions[v0 * SR_3D_POSITION_SIZE];
            assert(v1 < mesh->vertices_count);
            const sr_fixed_t* V1 = &transformed_positions[v1 * SR_3D_POSITION_SIZE];
            assert(v2 < mesh->vertices_count);
            const sr_fixed_t* V2 = &transformed_positions[v2 * SR_3D_POSITION_SIZE];

#if SR_3D_PROFILE_COUNTERS
            ++sr_3d_profile_counters.triangles;
#endif
            // Culling. Unclipped, every vertex is projected within the guard band, so the
            // triangle's winding on the screen (y down: negative counter-clockwise, as
            // sr_3d_facing_normal's) takes two products where the view-space test takes nine,
            // and a flat triangle's face normal waits until it is drawn. Within the guard band
            // each difference fits in 32 bits and each product in 2^58.
            sr_fixed_t N[3];
            int64_t facing;
            if (clipping)
            {
                facing = sr_3d_facing_normal(V0, V1, V2, N, orthographic);
            }
            else
            {
                const sr_fixed_t* P0 = &projected_positions[v0 * SR_3D_POSITION_SIZE];
                const sr_fixed_t* P1 = &projected_positions[v1 * SR_3D_POSITION_SIZE];
                const sr_fixed_t* P2 = &projected_positions[v2 * SR_3D_POSITION_SIZE];
                facing = (int64_t)(P1[0] - P0[0]) * (P2[1] - P0[1]) - (int64_t)(P1[1] - P0[1]) * (P2[0] - P0[0]);
            }
            const uint32_t side = both ? sr_3d_facing_side(facing) : SR_3D_SIDE_CCW;
            if (both ? side != 0 : clockwise ? facing > 0 : facing < 0)
            {
#if SR_3D_PROFILE_COUNTERS
                ++sr_3d_profile_counters.facing;
#endif
                const sr_3d_submesh_lighting_t* lighting = side == SR_3D_SIDE_CCW ? context->lighting : context->lighting_cw;
                // The triangle's colour, and what the slots' vertices are lit for: always the
                // same, but for a smooth submesh drawn on both sides or with triangle colours.
                const uint8_t* triangle_color = mesh_color;
                uint32_t lit = flat ? SR_3D_SIDE_CCW : side;
                if (triangle_colors != NULL)
                {
                    const uint32_t index = triangle_colors[t];
                    assert(index < mesh->colors_count);
                    triangle_color = &mesh->colors[index * SR_3D_COLOR_SIZE];
                    if (colored_slots) { lit |= index << 2; }
                }
                sr_fixed_t color[4];
                if (flat)
                {
                    if (!clipping) { sr_3d_facing_normal(V0, V1, V2, N, orthographic); }
                    sr_3d_flat_color(color, N, sr_3d_vertex_color(mesh, triangle_color, v2), lighting, v2);
                    if (context->fog != NULL) { sr_3d_fog_color(color, (V0[2] + V1[2] + V2[2]) / 3, SR_3D_ONE_OVER_Z_UNIT, context); }
                }

                // The planes the triangle's vertices are outside of, if the mesh has any
                // outside one: inside all of them, the triangle is drawn as it is.
                uint32_t outcodes = 0;
                if (clipping)
                {
                    outcodes = sr_3d_clip_outcodes(V0, V1, V2, &projected_positions[v0 * SR_3D_POSITION_SIZE], &projected_positions[v1 * SR_3D_POSITION_SIZE],
                        &projected_positions[v2 * SR_3D_POSITION_SIZE], context->clip.near_z);
                }
                if (outcodes == 0)
                {
                    const bool fogged = !flat && context->fog != NULL;
                    if (assembled0 != lit)
                    {
                        sr_3d_assemble_vertex(s0, v0, triangle_color, mesh, projected_positions, normals, lighting, material);
                        if (fogged) { sr_3d_fog_vertex(s0, V0, &projected_positions[v0 * SR_3D_POSITION_SIZE], context); }
                        assembled0 = lit;
                    }
                    if (assembled1 != lit)
                    {
                        sr_3d_assemble_vertex(s1, v1, triangle_color, mesh, projected_positions, normals, lighting, material);
                        if (fogged) { sr_3d_fog_vertex(s1, V1, &projected_positions[v1 * SR_3D_POSITION_SIZE], context); }
                        assembled1 = lit;
                    }
                    if (assembled2 != lit)
                    {
                        sr_3d_assemble_vertex(s2, v2, triangle_color, mesh, projected_positions, normals, lighting, material);
                        if (fogged) { sr_3d_fog_vertex(s2, V2, &projected_positions[v2 * SR_3D_POSITION_SIZE], context); }
                        assembled2 = lit;
                    }
                    if (flat)
                    {
                        // The triangle's colour at each of its vertices, over the last
                        // triangle's: a vertex keeps its slot, but not its colour. Written
                        // out, as GCC kept a loop with the addresses worked out each time.
                        const sr_fixed_t r = color[0];
                        const sr_fixed_t g = color[1];
                        const sr_fixed_t b = color[2];
                        s0[SR_3D_VERTEX_COLOR] = r; s0[SR_3D_VERTEX_COLOR + 1] = g; s0[SR_3D_VERTEX_COLOR + 2] = b;
                        s1[SR_3D_VERTEX_COLOR] = r; s1[SR_3D_VERTEX_COLOR + 1] = g; s1[SR_3D_VERTEX_COLOR + 2] = b;
                        s2[SR_3D_VERTEX_COLOR] = r; s2[SR_3D_VERTEX_COLOR + 1] = g; s2[SR_3D_VERTEX_COLOR + 2] = b;
                        if (emit->flat_values > 3)
                        {
                            s0[SR_3D_VERTEX_SPECULAR] = color[3];
                            s1[SR_3D_VERTEX_SPECULAR] = color[3];
                            s2[SR_3D_VERTEX_SPECULAR] = color[3];
                        }
                    }
                    if (draw) { sr_3d_emit_triangle(emit, s0, s1, s2); }
                }
                else if ((outcodes & (outcodes >> 5) & (outcodes >> 10) & 0x1fu) == 0 && draw)
                {
                    const uint32_t v[3] = { v0, v1, v2 };
                    const sr_fixed_t* const T[3] = { V0, V1, V2 };
                    sr_fixed_t* const slot[3] = { s0, s1, s2 };
                    const uint8_t outcode[3] = { (uint8_t)(outcodes & 0x1fu), (uint8_t)((outcodes >> 5) & 0x1fu), (uint8_t)(outcodes >> 10) };
                    const uint32_t assembled = sr_3d_clip_mesh_triangle(context, lighting, v, triangle_color, T, slot,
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
            v2 = submesh->strips[j];
        }
    }
}

// Every orthographic submesh's triangles, flat and both as sr_3d_emit_submesh takes them, with
// clipping's checks in for every mesh. One copy, not one for each combination as perspective
// has, reached from the perspective loops' entry rather than from sr_3d_emit: calls to more
// loops from sr_3d_emit moved the registers of the perspective loop inlined into it.
static SR_NOINLINE void sr_3d_emit_submesh_orthographic(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw, bool flat, bool both)
{
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, true, flat, both, true);
}

static SR_NOINLINE void sr_3d_emit_submesh_clipped(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    if (SR_NEVER_TAKEN(sr_3d_camera_orthographic(context->clip.camera)))
    {
        sr_3d_emit_submesh_orthographic(context, submesh, transformed_positions, draw, false, false);
        return;
    }
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, true, false, false, false);
}

static SR_NOINLINE void sr_3d_emit_submesh_flat(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    if (SR_NEVER_TAKEN(sr_3d_camera_orthographic(context->clip.camera)))
    {
        sr_3d_emit_submesh_orthographic(context, submesh, transformed_positions, draw, true, false);
        return;
    }
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, false, true, false, false);
}

static SR_NOINLINE void sr_3d_emit_submesh_clipped_flat(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    if (SR_NEVER_TAKEN(sr_3d_camera_orthographic(context->clip.camera)))
    {
        sr_3d_emit_submesh_orthographic(context, submesh, transformed_positions, draw, true, false);
        return;
    }
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, true, true, false, false);
}

static SR_NOINLINE void sr_3d_emit_submesh_both(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    if (SR_NEVER_TAKEN(sr_3d_camera_orthographic(context->clip.camera)))
    {
        sr_3d_emit_submesh_orthographic(context, submesh, transformed_positions, draw, false, true);
        return;
    }
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, true, false, true, false);
}

static SR_NOINLINE void sr_3d_emit_submesh_both_flat(const sr_3d_clip_context_t* context, const sr_3d_submesh_t* submesh, const sr_fixed_t* transformed_positions, bool draw)
{
    if (SR_NEVER_TAKEN(sr_3d_camera_orthographic(context->clip.camera)))
    {
        sr_3d_emit_submesh_orthographic(context, submesh, transformed_positions, draw, true, true);
        return;
    }
    sr_3d_emit_submesh(context, submesh, transformed_positions, draw, true, true, true, false);
}

// Whether a mesh's submesh at index is drawn: submeshes is sr_3d_draw_mesh_args_t::submeshes.
static inline bool sr_3d_submesh_drawn(uint32_t submeshes, uint32_t index)
{
    return submeshes == 0 || ((submeshes >> index) & 1) != 0;
}

// A mesh's geometry stage, in steps that sr_3d_prepare_meshes can also run a part at a time: the
// mesh's transforms and light (sr_3d_begin), then its positions
// (sr_3d_transform_positions), the bounds they give (sr_3d_bound) and its normals
// (sr_3d_transform_normals), which its strips' triangles then use (sr_3d_emit).
typedef struct
{
    const sr_3d_mesh_t* mesh;
    const sr_3d_material_t* material;         // The material every submesh with one is drawn with, or NULL for their own.
    const sr_3d_skin_t* skin;                 // The mesh's skin, or NULL,
    const sr_3d_bone_t* bones;                // and its bones in the pose, in the scratch.
    const int16_t* positions;                 // The mesh's positions and normals.
    const int8_t* normals;
    sr_3d_transform_t modelview;              // Model space to view space.
    sr_fixed_t positions_translation[3];      // Stored positions to view space: each coordinate times positions_up and shifted right by positions_down,
    int32_t positions_up;                     // to SR_3D_POSITION_SHIFT fraction bits, then modelview's linear part and this, its
    int32_t positions_down;                   // translation with the positions' centre brought in.
    sr_fixed_t light_direction[3];      // Towards the light, as the normals are lit (in view space, or in model space if they are the mesh's own), times SR_FIXED_1 / 127, so that N.L of an 8-bit normal is the cosine.
    sr_fixed_t light_half[3];           // Blinn-Phong's half vector, likewise.
    sr_fixed_t view_light_direction[3]; // The same two in view space and not scaled, as flat materials' face normals are lit.
    sr_fixed_t view_light_half[3];
    sr_3d_color_t light_color;
    sr_fixed_t normal_matrix[3][3];     // If transform_normals: what transforms them into view space.
    const int8_t* lit_normals;          // The normals as lit, 127 for 1: the mesh's own, or transformed_normals.
    sr_fixed_t* transformed_positions;  // View-space positions,
    sr_fixed_t* projected_positions;    // projected positions ({ x, y, 1/z }, so the same size)
    int8_t* transformed_normals;        // and view-space normals, 8 bits as the mesh's, back to back in the scratch.
    uint32_t position_entries;          // Whole elements only. The counts are in 32 bits: a mesh can
    uint32_t normal_entries;            // have enough vertices for the scratch sizes and offsets not to fit in 16.
    sr_fixed_t near_z;                  // The near plane and the projection's scales, worked out once for the mesh.
    sr_fixed_t scale_x;
    sr_fixed_t scale_y;
    int32_t left;                       // The pixels the mesh can touch, [left, right) x [top, bottom),
    int32_t top;                        // brought in to just outside the scissor (sr_3d_bound).
    int32_t right;
    int32_t bottom;
    bool transform_normals;             // Whether the normals are transformed into transformed_normals,
    bool renormalize;                   // and renormalised there.
    bool mirrored;                      // Whether the modelview's determinant is negative: its front faces are clockwise on the screen.
    bool skin_normals;                  // Whether a skin's normals are turned by their bones into transformed_normals, as they are lit,
    bool light_bones;                   // or lit as they are stored, with each bone's light and half vector, as apart_lighting has it.
    uint8_t outcodes;                   // The planes some position is outside of (see sr_3d_clip_outcode).
    uint16_t checked;                   // The scissor's sides the mesh's bounds cross.
    const sr_3d_fog_t* fog;             // The fog it is drawn in, or NULL.
    // Last, so that the fields before it keep the offsets that the ESP32's byte loads reach
    // without another register.
    sr_3d_apart_lighting_t apart_lighting[2]; // If light_bones or several_lights: the bones or lights as they light, and reversed (sr_3d_lighting_apart).
    bool positions_narrow;                  // Whether every position's row sums fit in 32 bits (sr_3d_positions_narrow).
    sr_fixed_t fade;                        // The mesh's fade (sr_3d_draw_mesh_args_t::fade): 0 for none.
    uint32_t submeshes;                     // The submeshes drawn (sr_3d_draw_mesh_args_t::submeshes). sr_3d_emit doesn't look: sr_3d_emit_submeshes gives it those alone.
    const sr_3d_lighting_t* lighting;       // The lights it is prepared with, for the ambient light and the first one's colour.
    bool several_lights;                    // Whether it is lit by sr_3d_shade_lights, with view-space normals: by several lights, or by an omni or spot one.
} sr_3d_geometry_t;

// Some of a mesh's projected positions' bounds, and how many of them are behind the near
// plane (and so not projected).
typedef struct
{
    sr_fixed_t min_x;
    sr_fixed_t min_y;
    sr_fixed_t max_x;
    sr_fixed_t max_y;
    uint32_t behind;
} sr_3d_bounds_t;

// A place in a mesh's strips: a submesh, a strip in it and that strip's first vertex in it.
// { submeshes_count, 0, 0 } is the end.
typedef struct
{
    uint16_t submesh;
    uint16_t strip;
    uint16_t vertex;
} sr_3d_strip_cursor_t;

// The view: the inverse of the camera's transform, a rotation and translation, so its linear
// part's inverse is its transpose, and the translation is minus that times the camera's.
static void sr_3d_camera_view(sr_3d_transform_t* view, const sr_3d_camera_t* camera)
{
    const sr_fixed_t (*placement)[3] = camera->transform.m;
    const sr_fixed_t* position = camera->transform.t;
    for (int32_t row = 0; row < 3; ++row)
    {
        view->m[row][0] = placement[0][row];
        view->m[row][1] = placement[1][row];
        view->m[row][2] = placement[2][row];
        view->t[row] = -sr_3d_transform_row(view->m[row], position[0], position[1], position[2]);
    }
}

// How far a mesh's bounding box reaches along a view-space direction n from its centre:
// sum_j |n . M_j| e_j, where M_j are the modelview's columns and e_j the box's extents, plus
// SR_3D_BOX_SLACK units of the transforms' rounding per component of n (in SR_FIXED_SHIFT * 2
// fraction bits, as n . p is).
#define SR_3D_BOX_SLACK 2
static int64_t sr_3d_box_reach(const sr_3d_transform_t* modelview, const sr_fixed_t* extents, sr_fixed_t nx, sr_fixed_t ny, sr_fixed_t nz)
{
    const sr_fixed_t (*m)[3] = modelview->m;
    int64_t reach = (int64_t)SR_3D_BOX_SLACK * ((nx < 0 ? -(int64_t)nx : nx) + (ny < 0 ? -(int64_t)ny : ny) + (nz < 0 ? -(int64_t)nz : nz));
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
static SR_ALWAYS_INLINE bool sr_3d_box_outside(const sr_3d_transform_t* modelview, const sr_fixed_t* extents, const sr_fixed_t* c, sr_fixed_t nx, sr_fixed_t ny, sr_fixed_t nz, sr_fixed_t offset)
{
    const int64_t at_centre = (int64_t)nx * c[0] + (int64_t)ny * c[1] + (int64_t)nz * c[2] + (int64_t)offset * SR_FIXED_1;
    return at_centre + sr_3d_box_reach(modelview, extents, nx, ny, nz) < 0;
}

// Whether a mesh's bounding box shows it can draw nothing into the scissor: the box wholly
// behind the near plane, as sr_3d_bound would find every position, or wholly beyond a plane
// through the eye (along the view, orthographic) and a pixel outside one of the scissor's sides, so that each of its
// triangles, clipped or not, projects outside that side, where sr_3d_bound would find them
// all or the scissor would clip them away. False for a mesh with no box. scale_x and scale_y
// are sr_3d_camera_scale_x and sr_3d_camera_scale_y. A copy for each projection
// (sr_3d_culled, sr_3d_culled_orthographic).
static SR_ALWAYS_INLINE bool sr_3d_culled_with(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* modelview, const sr_3d_camera_t* camera, const sr_backbuffer_t* backbuffer, sr_fixed_t scale_x, sr_fixed_t scale_y, bool orthographic)
{
    const sr_fixed_t* e = mesh->positions_extents;
    if (e[0] == 0 && e[1] == 0 && e[2] == 0) { return false; }
    sr_fixed_t c[3];
    sr_3d_transform_point(c, modelview, mesh->positions_center);

    // In front of the near plane where -z + near_z >= 0.
    const sr_fixed_t near_z = -camera->projection.near;
    bool culled = sr_3d_box_outside(modelview, e, c, 0, 0, -SR_FIXED_1, near_z);
    // Right of a vertical line at viewport x = left, where x = half_width + scale_x x / -z,
    // where scale_x x + (left - half_width) z >= 0, and likewise for the others (view-space
    // +y is up, and screen y grows downwards). Orthographic, x = half_width + scale_x x, where
    // scale_x x + (half_width - left) >= 0: planes along the view.
    const sr_fixed_t half_width = camera->half_width;
    const sr_fixed_t half_height = camera->half_height;
    const sr_fixed_t left = SR_INT32_TO_FIXED(backbuffer->scissor_x0 - 1);
    const sr_fixed_t right = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 2);
    const sr_fixed_t top = SR_INT32_TO_FIXED(backbuffer->scissor_y0 - 1);
    const sr_fixed_t bottom = SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 2);
    if (SR_NEVER_TAKEN(orthographic))
    {
        culled = culled || sr_3d_box_outside(modelview, e, c, scale_x, 0, 0, half_width - left);
        culled = culled || sr_3d_box_outside(modelview, e, c, -scale_x, 0, 0, right - half_width);
        culled = culled || sr_3d_box_outside(modelview, e, c, 0, -scale_y, 0, half_height - top);
        culled = culled || sr_3d_box_outside(modelview, e, c, 0, scale_y, 0, bottom - half_height);
#if SR_3D_PROFILE_COUNTERS
        if (culled) { ++sr_3d_profile_counters.meshes_culled; }
#endif
        return culled;
    }
    culled = culled || sr_3d_box_outside(modelview, e, c, scale_x, 0, left - half_width, 0);
    culled = culled || sr_3d_box_outside(modelview, e, c, -scale_x, 0, half_width - right, 0);
    culled = culled || sr_3d_box_outside(modelview, e, c, 0, -scale_y, top - half_height, 0);
    culled = culled || sr_3d_box_outside(modelview, e, c, 0, scale_y, half_height - bottom, 0);
#if SR_3D_PROFILE_COUNTERS
    if (culled) { ++sr_3d_profile_counters.meshes_culled; }
#endif
    return culled;
}
static bool sr_3d_culled(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* modelview, const sr_3d_camera_t* camera, const sr_backbuffer_t* backbuffer, sr_fixed_t scale_x, sr_fixed_t scale_y)
{
    return sr_3d_culled_with(mesh, modelview, camera, backbuffer, scale_x, scale_y, false);
}
static SR_NOINLINE bool sr_3d_culled_orthographic(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* modelview, const sr_3d_camera_t* camera, const sr_backbuffer_t* backbuffer, sr_fixed_t scale_x, sr_fixed_t scale_y)
{
    return sr_3d_culled_with(mesh, modelview, camera, backbuffer, scale_x, scale_y, true);
}

// The rows of the scissor a mesh can draw in, from its bounding box: false if it can draw in
// none (sr_3d_culled), otherwise the scissor's rows, narrowed to those the box projects onto
// where the box is wholly in front of the near plane. The box's reach along view space's y
// and z bounds it by a box there, whose every point has a depth of at least d - reach_z and
// a y within reach_y of the centre's, so that its slopes y / depth are within the extremes of
// (y +- reach_y) / (d -+ reach_z): looser than projecting the box's corners, with no divisions
// by a corner's own depth.
static bool sr_3d_rows(const sr_3d_mesh_t* mesh, const sr_3d_camera_t* camera, const sr_backbuffer_t* backbuffer, const sr_3d_transform_t* model, int32_t* first_row, int32_t* last_row)
{
    *first_row = backbuffer->scissor_y0;
    *last_row = backbuffer->scissor_y1;
    const sr_fixed_t* e = mesh->positions_extents;
    if (e[0] == 0 && e[1] == 0 && e[2] == 0) { return true; }

    sr_3d_transform_t view;
    sr_3d_transform_t modelview;
    sr_3d_camera_view(&view, camera);
    sr_3d_transform_multiply(&modelview, &view, model);
    const bool orthographic = sr_3d_camera_orthographic(camera);
    const sr_fixed_t scale_x = sr_3d_camera_scale_x(camera, orthographic);
    const sr_fixed_t scale_y = sr_3d_camera_scale_y(camera, orthographic);
    if (orthographic ? sr_3d_culled_orthographic(mesh, &modelview, camera, backbuffer, scale_x, scale_y) : sr_3d_culled(mesh, &modelview, camera, backbuffer, scale_x, scale_y)) { return false; }

    sr_fixed_t c[3];
    sr_3d_transform_point(c, &modelview, mesh->positions_center);
    // The reaches, at SR_FIXED_SHIFT fraction bits, rounded up.
    const int64_t reach_y = (sr_3d_box_reach(&modelview, e, 0, SR_FIXED_1, 0) + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    const int64_t reach_z = (sr_3d_box_reach(&modelview, e, 0, 0, SR_FIXED_1) + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    const int64_t nearest = -(int64_t)c[2] - reach_z;
    if (nearest < camera->projection.near) { return true; }
    const int64_t furthest = -(int64_t)c[2] + reach_z;
    const int64_t low = (int64_t)c[1] - reach_y;
    const int64_t high = (int64_t)c[1] + reach_y;
    // The extreme slopes, times scale_y (at SR_FIXED_SHIFT fraction bits); orthographic, the
    // extreme ys, times scale_y, rounded outwards.
    const int64_t lowest = orthographic ? ((int64_t)scale_y * low) >> SR_FIXED_SHIFT : (int64_t)scale_y * low / (low >= 0 ? furthest : nearest);
    const int64_t highest = orthographic ? ((int64_t)scale_y * high + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT : (int64_t)scale_y * high / (high >= 0 ? nearest : furthest);
    // Screen y is half_height minus those, a row's margin either side.
    const int64_t first = ((int64_t)camera->half_height - highest) >> SR_FIXED_SHIFT;
    const int64_t last = ((int64_t)camera->half_height - lowest + SR_FIXED_FRAC_MASK) >> SR_FIXED_SHIFT;
    if (first - 1 > *first_row) { *first_row = first - 1 > *last_row ? *last_row : (int32_t)(first - 1); }
    if (last + 1 < *last_row) { *last_row = last + 1 < *first_row ? *first_row : (int32_t)(last + 1); }
    return true;
}

// A stored normal component, -127 to 127, in fixed point: times SR_FIXED_1 / 127, from a
// multiplier with SR_3D_NORMAL_DECODE_SHIFT more fraction bits, rounded to nearest (127 gives
// SR_FIXED_1 exactly). Only for normals that are transformed, and debugging: lighting takes the
// stored values as they are (sr_3d_scale_for_normals).
#define SR_3D_NORMAL_DECODE_SHIFT 10
#define SR_3D_NORMAL_DECODE ((SR_FIXED_1 * (1 << SR_3D_NORMAL_DECODE_SHIFT)) / 127)

static SR_ALWAYS_INLINE sr_fixed_t sr_3d_decode_normal(int32_t n)
{
    return (n * SR_3D_NORMAL_DECODE + (1 << (SR_3D_NORMAL_DECODE_SHIFT - 1))) >> SR_3D_NORMAL_DECODE_SHIFT;
}

// sr_3d_transform_row for a decoded normal, in 32 bits: a normal's matrix has rows no longer
// than 1 (sr_3d_normal_matrix, and a skin's bones turn by a rotation after it), and a decoded
// normal is no longer than 1, so the sum is at most SR_FIXED_1 squared, give or take rounding.
// The same result as in 64 bits, which on the ESP32 took over a third of a skin's normal pass.
#if SR_FIXED_SHIFT > 14
#error "sr_3d_transform_normal_row's 32-bit sum needs SR_FIXED_SHIFT at most 14"
#endif
static SR_ALWAYS_INLINE sr_fixed_t sr_3d_transform_normal_row(const sr_fixed_t* row, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    return (row[0] * x + row[1] * y + row[2] * z + (SR_FIXED_1 >> 1)) >> SR_FIXED_SHIFT;
}

// A component of the light or the half vector, times SR_FIXED_1 / 127 and rounded to nearest,
// so that its dot product (sr_3d_dot3) with a stored normal, -127 to 127, is the one with the
// unit normal that stands for.
static inline sr_fixed_t sr_3d_scale_for_normals(sr_fixed_t v)
{
    return (sr_fixed_t)(((int64_t)v * SR_FIXED_1 * 2 + (v < 0 ? -127 : 127)) / 254);
}

// The fraction bits stored positions are transformed with: the 15 of a range of 1. The 64-bit
// sums are shifted by this constant, as the Xtensa's GCC calls a library function for a 64-bit
// shift by a variable (3 a position made a scene of small meshes' prepare 20% slower).
#define SR_3D_POSITION_SHIFT 15

// Whether sr_3d_transform_positions_blended can sum a mesh's rows in 32 bits, with the same
// result as in 64: true when each row of m has |m0| + |m1| + |m2| at most about 16 (in units,
// about 5 an entry) for a range of 1 or less, half that for each doubling above it, as a stored
// coordinate brought to SR_3D_POSITION_SHIFT fraction bits is at most 2^15 * positions_up. m is
// the modelview, or for a skin each entry's largest magnitude over its bones
// (sr_3d_pose_bones), which bounds a blend of any two, as that lies between them. Not inlined:
// sr_3d_begin is, into each of its callers, and this runs once a mesh.
static SR_NOINLINE bool sr_3d_positions_narrow(const sr_fixed_t (*m)[3], int32_t positions_up)
{
    // A row's sum of products, plus the rounding, must stay under 2^31.
    const uint32_t round = 1u << (SR_3D_POSITION_SHIFT - 1);
    const uint32_t coordinate = (1u << SR_3D_POSITION_SHIFT) * (uint32_t)positions_up;
    const uint32_t limit = (0x7fffffffu - round) / coordinate;
    for (int32_t row = 0; row < 3; ++row)
    {
        // Each magnitude is at most 2^31 and the limit under 2^31: sum in 64 bits, once a mesh.
        const uint64_t sum = (uint64_t)sr_3d_magnitude(m[row][0]) + sr_3d_magnitude(m[row][1]) + sr_3d_magnitude(m[row][2]);
        if (sum > limit) { return false; }
    }
    return true;
}

// A skin's bones in the pose, into bones in the scratch: each bone's transform from the mesh at
// rest, then the modelview, with the positions' centre in the translation as for an unskinned
// mesh. Its normals turn by the bone's rotation, into model space where the light was taken, or
// by the normal matrix after it into view space. The scale doesn't turn them, and they keep
// their length if the modelview's normals do. With light_bones, the light and half vector (in
// model space, not yet scaled for normals) turn the other way instead, into the bone's space
// at rest, as (R n).L = n.(R^T L), scaled for normals (the half vector normalised only if
// specular, as sr_3d_begin's), and the geometry's apart_lighting points at them. Not inlined:
// sr_3d_begin is, into each of its three callers, and this runs once a skinned mesh, so a copy
// in each was 1.4 KB of flash.
static SR_NOINLINE void sr_3d_pose_bones(sr_3d_geometry_t* geometry, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_3d_bone_t* bones, bool light_bones, bool specular)
{
    const sr_fixed_t* L = geometry->light_direction;
    const sr_fixed_t* H = geometry->light_half;
    // Each entry's largest magnitude over the bones, for sr_3d_positions_narrow. The most
    // negative entry's, 2^31, is kept as that, which it reads back as 2^31.
    uint32_t largest[3][3] = { { 0, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 } };
    for (uint32_t b = 0; b < geometry->skin->bones_count; ++b)
    {
        // The normals turn by the rotation alone: the scale is uniform.
        sr_3d_transform_t at_rest_to_pose;
        const sr_fixed_t scale = sr_3d_skin_bone(mesh, pose, b, &at_rest_to_pose);
        const sr_3d_transform_t rotation = at_rest_to_pose;
        sr_3d_transform_scale_linear(&at_rest_to_pose, scale);
        sr_3d_transform_t posed;
        sr_3d_transform_multiply(&posed, &geometry->modelview, &at_rest_to_pose);
        sr_3d_bone_t* bone = &bones[b];
        const sr_fixed_t (*r)[3] = rotation.m;
        for (int32_t row = 0; row < 3; ++row)
        {
            for (int32_t column = 0; column < 3; ++column)
            {
                bone->m[row][column] = posed.m[row][column];
                const uint32_t magnitude = sr_3d_magnitude(posed.m[row][column]);
                if (magnitude > largest[row][column]) { largest[row][column] = magnitude; }
                if (!light_bones) { bone->n[row][column] = geometry->transform_normals ? sr_3d_transform_row(geometry->normal_matrix[row], r[0][column], r[1][column], r[2][column]) : r[row][column]; }
            }
        }
        sr_3d_transform_point(bone->t, &posed, mesh->positions_center);
        if (light_bones)
        {
            // The columns of R are the rows of R^T.
            for (int32_t column = 0; column < 3; ++column)
            {
                const sr_fixed_t row[3] = { r[0][column], r[1][column], r[2][column] };
                bone->light[column] = sr_3d_transform_row(row, L[0], L[1], L[2]);
                bone->half[column] = sr_3d_transform_row(row, H[0], H[1], H[2]);
            }
            sr_3d_normalize3(bone->light);
            if (specular) { sr_3d_normalize3(bone->half); }
            for (int32_t i = 0; i < 3; ++i)
            {
                bone->light[i] = sr_3d_scale_for_normals(bone->light[i]);
                bone->half[i] = sr_3d_scale_for_normals(bone->half[i]);
            }
        }
    }
    geometry->bones = bones;
    const sr_fixed_t bound[3][3] = {
        { (sr_fixed_t)largest[0][0], (sr_fixed_t)largest[0][1], (sr_fixed_t)largest[0][2] },
        { (sr_fixed_t)largest[1][0], (sr_fixed_t)largest[1][1], (sr_fixed_t)largest[1][2] },
        { (sr_fixed_t)largest[2][0], (sr_fixed_t)largest[2][1], (sr_fixed_t)largest[2][2] },
    };
    geometry->positions_narrow = sr_3d_positions_narrow(bound, geometry->positions_up);
    for (int32_t i = 0; i < 2 && light_bones; ++i)
    {
        geometry->apart_lighting[i].vertices = geometry->skin->vertices;
        geometry->apart_lighting[i].bones = bones;
        geometry->apart_lighting[i].rigid_count = geometry->skin->rigid_count;
        geometry->apart_lighting[i].reversed = i == 1;
        geometry->apart_lighting[i].lights = NULL;
        geometry->apart_lighting[i].lights_count = 0;
        geometry->apart_lighting[i].positions = NULL;
    }
}

// What sr_3d_begin takes from the camera and lights alone, the same for every mesh drawn with
// them, so that sr_3d_prepare_meshes works it out once for all of its instances (sr_3d_view_init).
typedef struct
{
    sr_3d_transform_t view;             // The camera's view (sr_3d_camera_view).
    sr_fixed_t scale_x;                 // sr_3d_camera_scale_x.
    sr_fixed_t scale_y;                 // sr_3d_camera_scale_y.
    sr_3d_color_t light_color;          // The one directional light's, black without lights. White with several.
    sr_fixed_t light_direction[3];      // Towards the light, in view space, of unit length.
    sr_fixed_t light_half[3];           // light_direction plus the direction to the viewer, far away along +z, not normalised.
    sr_fixed_t light_half_unit[3];      // light_half normalised: the half vector, for a mesh with a specular material.
    const sr_3d_lighting_t* lighting;   // The lights,
    uint32_t several_lights;            // and how many are on, if sr_3d_shade_lights lights with them: 0 for none, or one directional light.
} sr_3d_view_t;

// Sets the view's lights, once it has its camera's view.
static void sr_3d_view_light(sr_3d_view_t* view, const sr_3d_lighting_t* lighting)
{
    const sr_3d_light_t* first = NULL;
    uint32_t count = 0;
    bool placed = false;
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        const sr_3d_light_t* light = &lighting->lights[i];
        if (!sr_3d_light_on(light)) { continue; }
        assert(light->type <= SR_3D_LIGHT_SPOT);
        if (first == NULL) { first = light; }
        if (light->type != SR_3D_LIGHT_DIRECTIONAL) { placed = true; }
        ++count;
    }
    static const sr_3d_color_t black = { 0, 0, 0 };
    static const sr_3d_color_t white = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    view->lighting = lighting;
    view->several_lights = count > 1 || placed ? count : 0;
    view->light_color = view->several_lights != 0 ? white : first != NULL ? first->color : black;
    sr_fixed_t* L = view->light_direction;
    L[0] = 0;
    L[1] = 0;
    L[2] = SR_FIXED_1;
    if (first != NULL && view->several_lights == 0)
    {
        // The light shines down its own -z axis: towards it is its transform's +z axis.
        const sr_fixed_t (*light_m)[3] = first->transform.m;
        const sr_fixed_t towards_light[3] = { light_m[0][2], light_m[1][2], light_m[2][2] };
        sr_3d_transform_direction(L, &view->view, towards_light);
        sr_3d_normalize3(L);
    }
    view->light_half[0] = L[0];
    view->light_half[1] = L[1];
    view->light_half[2] = L[2] + SR_FIXED_1;
    for (int32_t i = 0; i < 3; ++i) { view->light_half_unit[i] = view->light_half[i]; }
    sr_3d_normalize3(view->light_half_unit);
}

// The view for a camera and lights: a few dozen multiplies and two normalisations, which a scene
// of many small meshes noticed done once a mesh.
static void sr_3d_view_init(sr_3d_view_t* view, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting)
{
    assert(camera != NULL);
    assert(lighting != NULL);
    const bool orthographic = sr_3d_camera_orthographic(camera);
    sr_3d_camera_view(&view->view, camera);
    view->scale_x = sr_3d_camera_scale_x(camera, orthographic);
    view->scale_y = sr_3d_camera_scale_y(camera, orthographic);
    sr_3d_view_light(view, lighting);
}

// The view an instance is prepared with: the one shared by them all, or with lights of its own, a
// copy in own that has those.
static const sr_3d_view_t* sr_3d_view_of(const sr_3d_view_t* shared, const sr_3d_mesh_instance_t* instance, sr_3d_view_t* own)
{
    if (instance->lighting == NULL || instance->lighting == shared->lighting) { return shared; }
    *own = *shared;
    sr_3d_view_light(own, instance->lighting);
    return own;
}

// A colour's brightest channel, at least 0.
static inline sr_fixed_t sr_3d_color_peak(const sr_3d_color_t* color)
{
    sr_fixed_t peak = color->r > color->g ? color->r : color->g;
    if (color->b > peak) { peak = color->b; }
    return peak > 0 ? peak : 0;
}

// Takes a mesh's several lights to view space, into its scratch, and points its apart_lighting at
// them. Not inlined: sr_3d_begin is, and few meshes have them.
static SR_NOINLINE void sr_3d_begin_lights(sr_3d_geometry_t* geometry, const sr_3d_view_t* view, sr_3d_view_light_t* lights)
{
    const sr_fixed_t limit = SR_INT32_TO_FIXED(128) - 1;
    uint32_t count = 0;
    const sr_fixed_t first_peak = sr_3d_color_peak(sr_3d_first_light(view->lighting));
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        const sr_3d_light_t* light = &view->lighting->lights[i];
        if (!sr_3d_light_on(light)) { continue; }
        sr_3d_view_light_t* lit = &lights[count++];
        const sr_fixed_t (*m)[3] = light->transform.m;
        const sr_fixed_t back[3] = { m[0][2], m[1][2], m[2][2] };
        sr_3d_transform_direction(lit->direction, &view->view, back);
        sr_3d_normalize3(lit->direction);
        sr_3d_transform_point(lit->position, &view->view, light->transform.t);
        lit->half[0] = lit->direction[0];
        lit->half[1] = lit->direction[1];
        lit->half[2] = lit->direction[2] + SR_FIXED_1;
        sr_3d_normalize3(lit->half);
        lit->color.r = light->color.r > limit ? limit : light->color.r < -limit ? -limit : light->color.r;
        lit->color.g = light->color.g > limit ? limit : light->color.g < -limit ? -limit : light->color.g;
        lit->color.b = light->color.b > limit ? limit : light->color.b < -limit ? -limit : light->color.b;
        const bool fades = (light->attenuation[0] | light->attenuation[1] | light->attenuation[2]) != 0;
        for (int32_t k = 0; k < 3; ++k) { lit->attenuation[k] = light->attenuation[k] < 0 ? 0 : light->attenuation[k]; }
        if (!fades) { lit->attenuation[0] = SR_FIXED_1; }
        lit->cutoff = 0;
        lit->exponent = 0;
        if (light->type == SR_3D_LIGHT_SPOT)
        {
            const sr_fixed_t angle = light->spot_angle < 0 ? 0 : light->spot_angle > SR_INT32_TO_FIXED(90) ? SR_INT32_TO_FIXED(90) : light->spot_angle;
            sr_fixed_t sina;
            sr_maths_trig(angle, &sina, &lit->cutoff);
            const sr_fixed_t exponent = (light->spot_exponent + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT;
            lit->exponent = exponent < 0 ? 0u : exponent > 128 ? 128u : (uint32_t)exponent;
        }
        const int64_t highlight = first_peak > 0 ? ((int64_t)sr_3d_color_peak(&lit->color) << SR_FIXED_SHIFT) / first_peak : 0;
        lit->highlight = highlight > limit ? limit : (sr_fixed_t)highlight;
        lit->type = light->type;
    }
    assert(count == view->several_lights);
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_apart_lighting_t* apart = &geometry->apart_lighting[i];
        apart->vertices = NULL;
        apart->bones = NULL;
        apart->rigid_count = 0;
        apart->reversed = i == 1;
        apart->lights = lights;
        apart->lights_count = count;
        apart->positions = geometry->transformed_positions;
    }
}

// What the materials a mesh is drawn with need of its geometry, as sr_3d_begin works it out: the
// half vector normalised, for a specular one, and the normals ready to be lit.
#define SR_3D_NEEDS_SPECULAR 1u
#define SR_3D_NEEDS_NORMALS 2u

static SR_ALWAYS_INLINE bool sr_3d_needs_specular(const sr_3d_material_t* material)
{
    return material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0;
}

static SR_ALWAYS_INLINE bool sr_3d_needs_normals(const sr_3d_material_t* material)
{
    return sr_3d_writes_color(material) && !(material->diffuse_map != NULL && material->texture_blend == SR_3D_TEXTURE_REPLACE) && material->shading != SR_3D_SHADE_FLAT;
}

// Starts a mesh's geometry: its modelview transform, the light as its normals will be lit and
// its scratch (a segment's, or sr_3d_draw_mesh's), or false if it is faded to nothing, its
// bounding box shows it can't reach the scissor, or it has no positions or no scratch. orthographic is the camera's
// (sr_3d_camera_orthographic), a constant. needs (SR_3D_NEEDS_*) is what others that share the
// geometry need beside the mesh's own materials, 0 (a constant) for a mesh that shares nothing: more
// than a material needs leaves its pixels the same.
static SR_ALWAYS_INLINE bool sr_3d_begin(sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, uint32_t needs, bool orthographic)
{
    if (fade >= SR_FIXED_1) { return false; }
    geometry->mesh = mesh;
    geometry->material = material;
    geometry->fog = fog;
    geometry->fade = fade;
    geometry->submeshes = submeshes;
    const sr_3d_skin_t* skin = mesh->skin;
    assert(skin == NULL || skin->bones_count >= 1);
    geometry->skin = skin;
    geometry->bones = NULL;
    geometry->skin_normals = false;
    geometry->light_bones = false;
    geometry->several_lights = view->several_lights != 0;
    geometry->lighting = view->lighting;
    geometry->positions = mesh->positions;
    geometry->normals = mesh->normals;

    // Model space to view space, first, to reject a mesh from its bounding box before anything
    // else.
    sr_3d_transform_multiply(&geometry->modelview, &view->view, model);
    geometry->scale_x = view->scale_x;
    geometry->scale_y = view->scale_y;
    if (SR_NEVER_TAKEN(orthographic) ? sr_3d_culled_orthographic(mesh, &geometry->modelview, camera, backbuffer, geometry->scale_x, geometry->scale_y) :
        sr_3d_culled(mesh, &geometry->modelview, camera, backbuffer, geometry->scale_x, geometry->scale_y)) { return false; }

    // Stored positions to view space. A stored coordinate q stands for q * 2^range_log2 with
    // SR_3D_POSITION_SHIFT fraction bits: up from a range of 1 by a 32-bit multiply, down from it
    // by a 32-bit shift (a range under 1 then keeps 1/32768 of a unit), so that the 64-bit sums
    // are shifted by a constant. Exact for ranges from 1 up, as each step is a power of two. The
    // centre goes into the translation.
    assert(mesh->positions_range_log2 >= -16 && mesh->positions_range_log2 <= 15);
    geometry->positions_up = mesh->positions_range_log2 > 0 ? 1 << mesh->positions_range_log2 : 1;
    geometry->positions_down = mesh->positions_range_log2 < 0 ? -mesh->positions_range_log2 : 0;
    sr_3d_transform_point(geometry->positions_translation, &geometry->modelview, mesh->positions_center);

    // The light in view space, where the normals are lit, with the half vector between it and
    // the viewer (sr_3d_view_t).
    // A mirrored modelview (the view is a rotation, so a mirrored model transform) turns its
    // front faces clockwise. The determinant's sign, from cofactors brought down to
    // SR_FIXED_SHIFT fraction bits, so that the products fit in 64 bits.
    const sr_fixed_t (*modelview)[3] = geometry->modelview.m;
    const int64_t determinant =
        (int64_t)modelview[0][0] * (sr_3d_cofactor(modelview, 1, 2, 1, 2) >> SR_FIXED_SHIFT) +
        (int64_t)modelview[0][1] * (sr_3d_cofactor(modelview, 1, 2, 2, 0) >> SR_FIXED_SHIFT) +
        (int64_t)modelview[0][2] * (sr_3d_cofactor(modelview, 1, 2, 0, 1) >> SR_FIXED_SHIFT);
    geometry->mirrored = determinant < 0;
    geometry->light_color = view->light_color;
    sr_fixed_t* L = geometry->view_light_direction;
    sr_fixed_t* H = geometry->view_light_half;
    // The half vector normalised only for a mesh drawn with a specular material: its submeshes'
    // own, or the one given for all of them (as sr_3d_emit draws them). Whichever submeshes are
    // drawn, here and for lit below: this runs from flash for every mesh, and testing each one
    // made it bigger.
    bool specular = (needs & SR_3D_NEEDS_SPECULAR) != 0;
    for (uint32_t i = 0; i < mesh->submeshes_count && !specular; ++i)
    {
        const sr_3d_material_t* drawn = mesh->submeshes[i].material;
        if (drawn != NULL && geometry->material != NULL) { drawn = geometry->material; }
        specular = drawn != NULL && sr_3d_needs_specular(drawn);
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        L[i] = view->light_direction[i];
        H[i] = specular ? view->light_half_unit[i] : view->light_half[i];
        geometry->light_direction[i] = L[i];
        geometry->light_half[i] = H[i];
    }

    geometry->position_entries = (uint32_t)mesh->vertices_count * SR_3D_POSITION_SIZE;
    geometry->normal_entries = mesh->normals != NULL ? (uint32_t)mesh->vertices_count * SR_3D_NORMAL_SIZE : 0;
    if (geometry->position_entries == 0) { return false; }

    // Trading off memory for speed: every triangle that shares a position or a normal reuses
    // them. A segment has scratch of its own, so that meshes can be prepared at the same time,
    // sr_3d_draw_mesh's list's included, which prepares the meshes deferred together. A skin's
    // bones and several lights go between the positions and the normals.
    const uint32_t bone_entries = skin != NULL ? (uint32_t)skin->bones_count * (uint32_t)(sizeof(sr_3d_bone_t) / sizeof(sr_fixed_t)) : 0;
    const uint32_t light_entries = view->several_lights * (uint32_t)(sizeof(sr_3d_view_light_t) / sizeof(sr_fixed_t));
    size_t scratch_size;
    if (!sr_3d_size_mul(geometry->position_entries, 2, &scratch_size) || !sr_3d_size_add(scratch_size, bone_entries + light_entries, &scratch_size) || !sr_3d_size_add(scratch_size, geometry->normal_entries, &scratch_size)) { return false; }
    sr_fixed_t* scratch = segment != NULL ? sr_3d_triangle_list_scratch(list, segment, scratch_size) : sr_3d_mesh_scratch_reserve(scratch_size, sr_3d_allocator(backbuffer, z_buffer));
    if (scratch == NULL) { return false; }
    geometry->transformed_positions = scratch;
    geometry->projected_positions = scratch + geometry->position_entries;
    sr_3d_bone_t* bones = (sr_3d_bone_t*)(geometry->projected_positions + geometry->position_entries);
    geometry->transformed_normals = (int8_t*)(geometry->projected_positions + geometry->position_entries + bone_entries + light_entries);
    if (geometry->several_lights) { sr_3d_begin_lights(geometry, view, (sr_3d_view_light_t*)(geometry->projected_positions + geometry->position_entries + bone_entries)); }

    // A position behind the near plane is counted instead of projected.
    assert(camera->projection.near > 0 || (SR_NEVER_TAKEN(orthographic) && camera->projection.near == 0));
    geometry->near_z = -camera->projection.near;

    // The normals, as lighting needs them. A mesh whose materials are all unlit
    // (SR_3D_TEXTURE_REPLACE or SR_3D_COLOR_WRITE_OFF) or flat needs none. Under a rotation and a uniform scale, the
    // normal matrix is a rotation R, and (R n).L = n.(R^T L): the light (and the half vector)
    // goes into model space once, and the mesh's own normals are lit as they are, rather than
    // each of them being transformed into view space. Otherwise each normal is transformed
    // (and renormalised) into the scratch, in 8 bits as the mesh's.
    geometry->lit_normals = geometry->normals;
    geometry->transform_normals = false;
    geometry->renormalize = false;
    bool lit = (needs & SR_3D_NEEDS_NORMALS) != 0;
    for (uint32_t i = 0; i < mesh->submeshes_count && !lit; ++i)
    {
        const sr_3d_material_t* drawn = mesh->submeshes[i].material;
        if (drawn != NULL && geometry->material != NULL) { drawn = geometry->material; }
        lit = drawn != NULL && sr_3d_needs_normals(drawn);
    }
    if (lit)
    {
        const bool renormalize = sr_3d_normal_matrix(geometry->normal_matrix, &geometry->modelview);
        // SR_3D_DEBUG_STRIPS draws the view-space normals, and several lights light them there.
        if (!renormalize && !SR_3D_DEBUG_STRIPS && !geometry->several_lights)
        {
            // The columns of R are the rows of R^T.
            sr_fixed_t (*normals)[3] = geometry->normal_matrix;
            const sr_fixed_t column0[3] = { normals[0][0], normals[1][0], normals[2][0] };
            const sr_fixed_t column1[3] = { normals[0][1], normals[1][1], normals[2][1] };
            const sr_fixed_t column2[3] = { normals[0][2], normals[1][2], normals[2][2] };
            sr_fixed_t* M = geometry->light_direction;
            M[0] = sr_3d_transform_row(column0, L[0], L[1], L[2]);
            M[1] = sr_3d_transform_row(column1, L[0], L[1], L[2]);
            M[2] = sr_3d_transform_row(column2, L[0], L[1], L[2]);
            sr_3d_normalize3(M);
            if (specular)
            {
                M = geometry->light_half;
                M[0] = sr_3d_transform_row(column0, H[0], H[1], H[2]);
                M[1] = sr_3d_transform_row(column1, H[0], H[1], H[2]);
                M[2] = sr_3d_transform_row(column2, H[0], H[1], H[2]);
                sr_3d_normalize3(M);
            }
        }
        else
        {
            geometry->lit_normals = geometry->transformed_normals;
            geometry->transform_normals = true;
            geometry->renormalize = renormalize;
        }
    }

    // A skin's normals turn with their bones. Where the mesh's own would be lit as they are, so
    // are the skin's, with the light and half vector turned by each bone instead, rather than
    // each normal being turned into the scratch.
    if (skin != NULL)
    {
        geometry->light_bones = lit && geometry->normals != NULL && !geometry->transform_normals;
        sr_3d_pose_bones(geometry, mesh, pose, bones, geometry->light_bones, specular);
        if (lit && geometry->normals != NULL && !geometry->light_bones)
        {
            geometry->skin_normals = true;
            geometry->lit_normals = geometry->transformed_normals;
        }
    }

    // The normals are lit as they are stored, 127 for 1: the light and half vector take the
    // 1/127 instead, once for the mesh, rather than every normal being decoded.
    if (lit)
    {
        for (int32_t i = 0; i < 3; ++i)
        {
            geometry->light_direction[i] = sr_3d_scale_for_normals(geometry->light_direction[i]);
            geometry->light_half[i] = sr_3d_scale_for_normals(geometry->light_half[i]);
        }
    }
    if (skin == NULL) { geometry->positions_narrow = sr_3d_positions_narrow(geometry->modelview.m, geometry->positions_up); }
    return true;
}

// How sr_3d_transform_positions_blended and sr_3d_transform_normals_skinned_run move a run of
// vertices: by the modelview alone (a mesh without a skin), by a skin's one bone each, or by its
// two bones each blended by weight.
#define SR_3D_VERTICES_UNSKINNED 0
#define SR_3D_VERTICES_RIGID 1
#define SR_3D_VERTICES_BLENDED 2

// Two bones' position transforms blended by a weight from 0 to 256, their matrices in 32 bits if
// narrow (sr_3d_geometry_t::positions_narrow), a constant: each entry is then under 2^16, so a
// difference times 256 is under 2^25.
static SR_ALWAYS_INLINE void sr_3d_bone_blend_positions(sr_3d_bone_t* result, const sr_3d_bone_t* a, const sr_3d_bone_t* b, int32_t weight, bool narrow)
{
    for (int32_t row = 0; row < 3; ++row)
    {
        for (int32_t column = 0; column < 3; ++column)
        {
            const sr_fixed_t difference = b->m[row][column] - a->m[row][column];
            result->m[row][column] = a->m[row][column] + (narrow ? (difference * weight + 128) >> 8 : (sr_fixed_t)(((int64_t)difference * weight + 128) >> 8));
        }
        result->t[row] = a->t[row] + (sr_fixed_t)(((int64_t)(b->t[row] - a->t[row]) * weight + 128) >> 8);
    }
}

// Transforms and projects the positions from entry first up to end, and gives their bounds:
// moved as mode says (SR_3D_VERTICES_*), projected as orthographic says, its rows summed in 32
// bits if narrow (sr_3d_geometry_t::positions_narrow), a constant, or else in 64.
static SR_ALWAYS_INLINE void sr_3d_transform_positions_blended(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds, uint32_t mode, bool orthographic, bool narrow)
{
    const int16_t* positions = geometry->positions;
    sr_fixed_t* transformed_positions = geometry->transformed_positions;
    sr_fixed_t* projected_positions = geometry->projected_positions;
    const sr_fixed_t (*modelview)[3] = geometry->modelview.m;
    const sr_fixed_t* translation = geometry->positions_translation;
    const sr_3d_bone_t* bones = geometry->bones;
    const sr_3d_skin_vertex_t* skin_vertices = geometry->skin != NULL ? geometry->skin->vertices : NULL;
    const int32_t up = geometry->positions_up;
    const int32_t down = geometry->positions_down;
    const int64_t round = (int64_t)1 << (SR_3D_POSITION_SHIFT - 1);
    const sr_fixed_t near_z = geometry->near_z;
    const sr_fixed_t scale_x = geometry->scale_x;
    const sr_fixed_t scale_y = geometry->scale_y;
    sr_fixed_t min_x = SR_FIXED_MAX;
    sr_fixed_t min_y = SR_FIXED_MAX;
    sr_fixed_t max_x = -SR_FIXED_MAX;
    sr_fixed_t max_y = -SR_FIXED_MAX;
    uint32_t behind = 0;

    uint32_t v = first / SR_3D_POSITION_SIZE;
    for (uint32_t i = first; i < end; i += SR_3D_POSITION_SIZE, ++v)
    {
        // As sr_3d_transform_point, from coordinates with SR_3D_POSITION_SHIFT fraction bits:
        // each row's sum of products rounded to nearest. In 32 bits when the matrices are small
        // enough (sr_3d_positions_narrow): on the ESP32 each 64-bit product takes a second
        // multiply and each sum the carries.
        const sr_fixed_t (*m)[3] = modelview;
        const sr_fixed_t* t = translation;
        sr_3d_bone_t blended;
        if (mode == SR_3D_VERTICES_RIGID)
        {
            const sr_3d_bone_t* bone = &bones[skin_vertices[v].bones[0]];
            m = bone->m;
            t = bone->t;
        }
        else if (mode == SR_3D_VERTICES_BLENDED)
        {
            const sr_3d_skin_vertex_t* skin_vertex = &skin_vertices[v];
            sr_3d_bone_blend_positions(&blended, &bones[skin_vertex->bones[0]], &bones[skin_vertex->bones[1]], sr_3d_skin_weight(skin_vertex->weight), narrow);
            m = blended.m;
            t = blended.t;
        }
        sr_fixed_t* T = &transformed_positions[i];
        const int32_t x = (positions[i] * up) >> down;
        const int32_t y = (positions[i + 1] * up) >> down;
        const int32_t z = (positions[i + 2] * up) >> down;
        if (narrow)
        {
            T[0] = ((m[0][0] * x + m[0][1] * y + m[0][2] * z + (int32_t)round) >> SR_3D_POSITION_SHIFT) + t[0];
            T[1] = ((m[1][0] * x + m[1][1] * y + m[1][2] * z + (int32_t)round) >> SR_3D_POSITION_SHIFT) + t[1];
            T[2] = ((m[2][0] * x + m[2][1] * y + m[2][2] * z + (int32_t)round) >> SR_3D_POSITION_SHIFT) + t[2];
        }
        else
        {
            T[0] = (sr_fixed_t)(((int64_t)m[0][0] * x + (int64_t)m[0][1] * y + (int64_t)m[0][2] * z + round) >> SR_3D_POSITION_SHIFT) + t[0];
            T[1] = (sr_fixed_t)(((int64_t)m[1][0] * x + (int64_t)m[1][1] * y + (int64_t)m[1][2] * z + round) >> SR_3D_POSITION_SHIFT) + t[1];
            T[2] = (sr_fixed_t)(((int64_t)m[2][0] * x + (int64_t)m[2][1] * y + (int64_t)m[2][2] * z + round) >> SR_3D_POSITION_SHIFT) + t[2];
        }
        sr_fixed_t* V = &projected_positions[i];
        if (T[2] > near_z)
        {
            // Behind the near plane, where it can't be projected: only ever clipped.
            V[0] = V[1] = V[2] = 0;
            ++behind;
            continue;
        }
        sr_3d_camera_project_point(V, camera, scale_x, scale_y, T, orthographic);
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

// Where a range of a skin's entries, size a vertex, divides: its rigid vertices' entries
// before, its blended ones' after.
static inline uint32_t sr_3d_skin_split(const sr_3d_skin_t* skin, uint32_t first, uint32_t end, uint32_t size)
{
    const uint32_t rigid_end = (uint32_t)skin->rigid_count * size;
    return rigid_end < first ? first : rigid_end > end ? end : rigid_end;
}

// sr_3d_transform_positions_blended under an orthographic projection: one copy for every mode,
// in 64 bits, out of the way of the perspective loops.
static SR_NOINLINE void sr_3d_transform_positions_orthographic(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds, uint32_t mode)
{
    sr_3d_transform_positions_blended(geometry, camera, first, end, bounds, mode, true, false);
}

// sr_3d_transform_positions_blended under a perspective projection in 64 bits: one copy for
// every mode, out of line, as the 32-bit loops take nearly every mesh.
static SR_NOINLINE void sr_3d_transform_positions_wide(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds, uint32_t mode)
{
    sr_3d_transform_positions_blended(geometry, camera, first, end, bounds, mode, false, false);
}

// sr_3d_transform_positions_blended for a skin: its rigid vertices in the range, then its
// blended ones, their bounds together. A copy for each projection
// (sr_3d_transform_positions_skinned, sr_3d_transform_positions_skinned_orthographic); under
// perspective, inlined in 32 bits if narrow, a constant, or else sr_3d_transform_positions_wide.
static SR_ALWAYS_INLINE void sr_3d_transform_positions_skinned_with(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds, bool orthographic, bool narrow)
{
    const uint32_t split = sr_3d_skin_split(geometry->skin, first, end, SR_3D_POSITION_SIZE);
    sr_3d_bounds_t blended;
    if (SR_NEVER_TAKEN(orthographic))
    {
        sr_3d_transform_positions_orthographic(geometry, camera, first, split, bounds, SR_3D_VERTICES_RIGID);
        sr_3d_transform_positions_orthographic(geometry, camera, split, end, &blended, SR_3D_VERTICES_BLENDED);
    }
    else if (narrow)
    {
        sr_3d_transform_positions_blended(geometry, camera, first, split, bounds, SR_3D_VERTICES_RIGID, false, true);
        sr_3d_transform_positions_blended(geometry, camera, split, end, &blended, SR_3D_VERTICES_BLENDED, false, true);
    }
    else
    {
        sr_3d_transform_positions_wide(geometry, camera, first, split, bounds, SR_3D_VERTICES_RIGID);
        sr_3d_transform_positions_wide(geometry, camera, split, end, &blended, SR_3D_VERTICES_BLENDED);
    }
    if (blended.min_x < bounds->min_x) { bounds->min_x = blended.min_x; }
    if (blended.min_y < bounds->min_y) { bounds->min_y = blended.min_y; }
    if (blended.max_x > bounds->max_x) { bounds->max_x = blended.max_x; }
    if (blended.max_y > bounds->max_y) { bounds->max_y = blended.max_y; }
    bounds->behind += blended.behind;
}
static void sr_3d_transform_positions_skinned(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds)
{
    if (geometry->positions_narrow) { sr_3d_transform_positions_skinned_with(geometry, camera, first, end, bounds, false, true); }
    else { sr_3d_transform_positions_skinned_with(geometry, camera, first, end, bounds, false, false); }
}
static SR_NOINLINE void sr_3d_transform_positions_skinned_orthographic(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds)
{
    sr_3d_transform_positions_skinned_with(geometry, camera, first, end, bounds, true, false);
}

// sr_3d_transform_positions_blended, with a loop of its own for a pose that blends and for a
// skin, so that meshes without either lose nothing to them, and in 32 bits where the mesh's
// matrices allow. orthographic is the camera's, a constant.
static SR_ALWAYS_INLINE void sr_3d_transform_positions(const sr_3d_geometry_t* geometry, const sr_3d_camera_t* camera, uint32_t first, uint32_t end, sr_3d_bounds_t* bounds, bool orthographic)
{
    if (geometry->bones != NULL && SR_NEVER_TAKEN(orthographic)) { sr_3d_transform_positions_skinned_orthographic(geometry, camera, first, end, bounds); }
    else if (geometry->bones != NULL) { sr_3d_transform_positions_skinned(geometry, camera, first, end, bounds); }
    else if (SR_NEVER_TAKEN(orthographic)) { sr_3d_transform_positions_orthographic(geometry, camera, first, end, bounds, SR_3D_VERTICES_UNSKINNED); }
    else if (geometry->positions_narrow) { sr_3d_transform_positions_blended(geometry, camera, first, end, bounds, SR_3D_VERTICES_UNSKINNED, false, true); }
    else { sr_3d_transform_positions_wide(geometry, camera, first, end, bounds, SR_3D_VERTICES_UNSKINNED); }
}

// Turns a skin's normals from entry first up to end by their bones into transformed_normals,
// where they are lit in view space (renormalised, or drawn by SR_3D_DEBUG_STRIPS; otherwise
// they are lit per bone, see sr_3d_begin), in 8 bits as the mesh's: by one bone each (mode
// SR_3D_VERTICES_RIGID) or two blended by weight (SR_3D_VERTICES_BLENDED).
static SR_ALWAYS_INLINE void sr_3d_transform_normals_skinned_run(const sr_3d_geometry_t* geometry, uint32_t first, uint32_t end, uint32_t mode)
{
    const int8_t* normals = geometry->normals;
    int8_t* transformed_normals = geometry->transformed_normals;
    const sr_3d_bone_t* bones = geometry->bones;
    const sr_3d_skin_vertex_t* skin_vertices = geometry->skin->vertices;
    const bool renormalize = geometry->renormalize;
    uint32_t v = first / SR_3D_NORMAL_SIZE;
    for (uint32_t i = first; i < end; i += SR_3D_NORMAL_SIZE, ++v)
    {
        const sr_3d_skin_vertex_t* skin_vertex = &skin_vertices[v];
        const sr_fixed_t (*matrix)[3] = bones[skin_vertex->bones[0]].n;
        sr_fixed_t blended[3][3];
        if (mode == SR_3D_VERTICES_BLENDED)
        {
            const sr_fixed_t (*second)[3] = bones[skin_vertex->bones[1]].n;
            const int32_t weight = sr_3d_skin_weight(skin_vertex->weight);
            for (int32_t row = 0; row < 3; ++row)
            {
                for (int32_t column = 0; column < 3; ++column)
                {
                    blended[row][column] = matrix[row][column] + (sr_fixed_t)(((int64_t)(second[row][column] - matrix[row][column]) * weight + 128) >> 8);
                }
            }
            matrix = (const sr_fixed_t (*)[3])blended;
        }
        const sr_fixed_t x = sr_3d_decode_normal(normals[i]);
        const sr_fixed_t y = sr_3d_decode_normal(normals[i + 1]);
        const sr_fixed_t z = sr_3d_decode_normal(normals[i + 2]);
        sr_fixed_t N[3] = {
            sr_3d_transform_normal_row(matrix[0], x, y, z),
            sr_3d_transform_normal_row(matrix[1], x, y, z),
            sr_3d_transform_normal_row(matrix[2], x, y, z),
        };
        if (renormalize) { sr_3d_normalize3(N); }
        transformed_normals[i] = SR_3D_FIXED_TO_NORMAL(N[0]);
        transformed_normals[i + 1] = SR_3D_FIXED_TO_NORMAL(N[1]);
        transformed_normals[i + 2] = SR_3D_FIXED_TO_NORMAL(N[2]);
    }
}

// sr_3d_transform_normals_skinned_run over a range: its rigid vertices, then its blended ones.
static void sr_3d_transform_normals_skinned(const sr_3d_geometry_t* geometry, uint32_t first, uint32_t end)
{
    const uint32_t split = sr_3d_skin_split(geometry->skin, first, end, SR_3D_NORMAL_SIZE);
    sr_3d_transform_normals_skinned_run(geometry, first, split, SR_3D_VERTICES_RIGID);
    sr_3d_transform_normals_skinned_run(geometry, split, end, SR_3D_VERTICES_BLENDED);
}

// Transforms the normals from entry first up to end into view space, in 8 bits as the mesh's,
// if the mesh's lighting needs them there, blending them first if the pose blends: either way
// into transformed_normals.
static SR_ALWAYS_INLINE void sr_3d_transform_normals(const sr_3d_geometry_t* geometry, uint32_t first, uint32_t end)
{
    if (geometry->skin_normals)
    {
        sr_3d_transform_normals_skinned(geometry, first, end);
        return;
    }
    if (!geometry->transform_normals) { return; }
    const int8_t* normals = geometry->normals;
    int8_t* transformed_normals = geometry->transformed_normals;
    const sr_fixed_t (*matrix)[3] = geometry->normal_matrix;
    const bool renormalize = geometry->renormalize;
    for (uint32_t i = first; i < end; i += SR_3D_NORMAL_SIZE)
    {
        const sr_fixed_t x = sr_3d_decode_normal(normals[i]);
        const sr_fixed_t y = sr_3d_decode_normal(normals[i + 1]);
        const sr_fixed_t z = sr_3d_decode_normal(normals[i + 2]);
        sr_fixed_t N[3] = {
            sr_3d_transform_normal_row(matrix[0], x, y, z),
            sr_3d_transform_normal_row(matrix[1], x, y, z),
            sr_3d_transform_normal_row(matrix[2], x, y, z),
        };
        if (renormalize) { sr_3d_normalize3(N); }
        transformed_normals[i] = SR_3D_FIXED_TO_NORMAL(N[0]);
        transformed_normals[i + 1] = SR_3D_FIXED_TO_NORMAL(N[1]);
        transformed_normals[i + 2] = SR_3D_FIXED_TO_NORMAL(N[2]);
    }
}

// Works out from all of a mesh's positions' bounds which planes its triangles may need
// clipping against and which sides of the scissor they cross, or returns false if they
// can't reach the scissor.
static SR_ALWAYS_INLINE bool sr_3d_bound(sr_3d_geometry_t* geometry, sr_backbuffer_t* backbuffer, const sr_3d_bounds_t* bounds)
{
    sr_fixed_t min_x = bounds->min_x;
    sr_fixed_t min_y = bounds->min_y;
    sr_fixed_t max_x = bounds->max_x;
    sr_fixed_t max_y = bounds->max_y;
    const uint32_t behind = bounds->behind;

    // Every position behind the near plane: nothing to draw.
    if (behind * SR_3D_POSITION_SIZE == geometry->position_entries) { return false; }
    // The planes some position is outside of (see sr_3d_clip_outcode): the near plane if one is
    // behind it, then the guard band's sides, from the bounds.
    uint32_t outcodes_any = behind != 0 ? SR_3D_CLIP_NEAR : 0;
    if (min_x < -SR_3D_GUARD_BAND) { outcodes_any |= SR_3D_CLIP_LEFT; }
    if (max_x > SR_3D_GUARD_BAND) { outcodes_any |= SR_3D_CLIP_RIGHT; }
    if (min_y < -SR_3D_GUARD_BAND) { outcodes_any |= SR_3D_CLIP_TOP; }
    if (max_y > SR_3D_GUARD_BAND) { outcodes_any |= SR_3D_CLIP_BOTTOM; }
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
#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.meshes_in_view;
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

// The whole geometry stage up to the triangles, as sr_3d_draw_mesh and sr_3d_prepare_mesh do it: false
// if there is nothing to draw. orthographic is the camera's, a constant.
static SR_ALWAYS_INLINE bool sr_3d_geometry(sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, bool orthographic)
{
    assert(backbuffer != NULL);
    assert(z_buffer == NULL || (z_buffer->width == backbuffer->width && z_buffer->height == backbuffer->height));
    assert(camera != NULL);
    assert(view != NULL);
    assert(mesh != NULL);
    assert(model != NULL);

#if SR_3D_PROFILE_COUNTERS
    ++sr_3d_profile_counters.meshes;
#endif

    if (sr_scissor_is_empty(backbuffer)) { return false; }
    if (!sr_3d_begin(geometry, list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, 0, orthographic)) { return false; }
    sr_3d_bounds_t bounds;
    sr_3d_transform_positions(geometry, camera, 0, geometry->position_entries, &bounds, orthographic);
    if (!sr_3d_bound(geometry, backbuffer, &bounds)) { return false; }
    sr_3d_transform_normals(geometry, 0, geometry->normal_entries);

#if SR_3D_PROFILE
    if (sr_3d_profile_stage == sr_3d_profile_transform) { return false; }
#endif
    return true;
}

// Moves count set-up triangles of the given vertex size in depth by material's offset
// (sr_3d_material_t::depth_offset_factor and depth_offset_units). Adding it to a triangle's 1/z
// at its top vertex moves the whole triangle, as its gradients stay. An orthographic projection's
// depth is in its place, within the same range and as linear on the screen, so the same holds.
//
// A 1/z, and so each of a triangle's three, is within 0 and SR_3D_PROJECTED_MAX (2^29), so an
// offset clamped to within that of 0 keeps their sums in 32 bits. Only the products take 64,
// scaled down at the end as SR_FIXED_MUL does: the factor (31 bits) times a gradient (31), the
// units times 2^SR_3D_DEPTH_SHIFT, and a gradient times a vertex's distance from the top one
// (30 bits along each axis, as coordinates are within SR_3D_PROJECTED_MAX of the origin).
static void sr_3d_offset_depth(sr_fixed_t* triangles, uint32_t count, uint16_t vertex_size, const sr_3d_material_t* material)
{
    const int32_t most = (int32_t)SR_3D_PROJECTED_MAX;
    // Towards the camera is a larger 1/z, so the offsets are subtracted. One unit is one
    // z-buffer step; the slope is the scaled 1/z's change per pixel, as the gradients hold it.
    const int64_t scaled_units = ((int64_t)material->depth_offset_units * ((int64_t)1 << SR_3D_DEPTH_SHIFT)) >> SR_FIXED_SHIFT;
    const int32_t units = (int32_t)(scaled_units < -most ? -most : (scaled_units > most ? most : scaled_units));
    const uint32_t n = vertex_size;
    for (uint32_t i = 0; i < count; ++i, triangles += 3 * n)
    {
        const sr_fixed_t dz_dx = triangles[n + 4];
        const sr_fixed_t dz_dy = triangles[n + 4 + (n - 2)];
        const uint32_t slope_x = dz_dx < 0 ? 0u - (uint32_t)dz_dx : (uint32_t)dz_dx;
        const uint32_t slope_y = dz_dy < 0 ? 0u - (uint32_t)dz_dy : (uint32_t)dz_dy;
        const int64_t scaled_slope = ((int64_t)material->depth_offset_factor * (slope_x > slope_y ? slope_x : slope_y)) >> SR_FIXED_SHIFT;
        int32_t offset = -units - (int32_t)(scaled_slope < -most ? -most : (scaled_slope > most ? most : scaled_slope));
        if (offset == 0) { continue; }

        // The 1/z at the three vertices (the top one, then the two whose x and y follow it), to
        // keep the triangle's within what a pixel's can be: pushed away, its farthest vertex stays
        // a z-buffer step and the error the gradients build up across it (a unit a pixel) above
        // 0, where 1/z would wrap round to the nearest depth; pulled in, its nearest stays within
        // SR_3D_PROJECTED_MAX, where it saturates to the nearest depth anyway.
        const sr_fixed_t x0 = triangles[0];
        const sr_fixed_t y0 = triangles[1];
        const int32_t z0 = triangles[SR_3D_VERTEX_Z];
        int32_t lowest = z0;
        int32_t highest = z0;
        int32_t extent = 0;
        for (uint32_t v = 0; v < 2; ++v)
        {
            const sr_fixed_t dx = triangles[n + 2 * v] - x0;
            const sr_fixed_t dy = triangles[n + 2 * v + 1] - y0;
            const int32_t z = z0 + (int32_t)(((int64_t)dz_dx * dx + (int64_t)dz_dy * dy) >> SR_FIXED_SHIFT);
            if (z < lowest) { lowest = z; }
            if (z > highest) { highest = z; }
            extent += SR_FIXED_TO_INT32(dx < 0 ? -dx : dx) + SR_FIXED_TO_INT32(dy < 0 ? -dy : dy);
        }
        if (offset < 0)
        {
            const int32_t farthest = (1 << SR_3D_DEPTH_SHIFT) + extent + 2;
            if (lowest + offset < farthest) { offset = farthest - lowest < 0 ? farthest - lowest : 0; }
        }
        else if (highest + offset > most)
        {
            offset = most - highest > 0 ? most - highest : 0;
        }
        triangles[SR_3D_VERTEX_Z] = z0 + offset;
    }
}

// Turns a copy of a material (sr_3d_emit_apart's) that draws a keyed or an alpha map's depth
// alone (sr_3d_keyed, sr_3d_alpha) into one that draws it as SR_3D_TEXTURE_REPLACE, marked
// SR_3D_KEYED_DEPTH: its vertices take 1/z and the texture coordinate, corrected for perspective
// as the material says, and sr_3d_keyed_scanline (an alpha map's, sr_3d_blend_submesh) its
// depth-alone scanline function, which reads the texel and writes no colour. Any other copy as
// it is. Out of line: see sr_3d_emit.
static SR_NOINLINE void sr_3d_keyed_depth(sr_3d_material_t* copy)
{
    const uint32_t no_depth = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF;
    if (sr_3d_writes_color(copy) || !(sr_3d_keyed(copy) || sr_3d_alpha(copy)) || (copy->compositing & no_depth) == no_depth) { return; }
    copy->compositing = (uint8_t)((copy->compositing & ~SR_3D_COLOR_WRITE_OFF) | SR_3D_KEYED_DEPTH);
    copy->texture_blend = SR_3D_TEXTURE_REPLACE;
}

// What sr_3d_emit_apart holds for a submesh that blends (sr_3d_blend_submesh) or whose map has
// mipmaps, beside the copy of its material.
typedef struct
{
    sr_3d_blend_context_t context;  // Its scanline functions' context, if it blends:
    bool blended;                   // true if it does.
    sr_3d_fog_t fog;                // The mesh's fog, its colour times the submesh's keep, or black if it adds,
    bool fogged;                    // in place of the mesh's if true.
    sr_3d_mipmap_context_t mipmap;  // Its scanline function's context, if its map has mipmaps (sr_3d_mipmap_submesh).
} sr_3d_blending_t;

// How much of a blended material's colour and opacity stays, from its transparency and the
// mesh's fade: (1 - transparency) * (1 - fade), 0 to 256 for all of it.
static uint32_t sr_3d_blend_keep(sr_fixed_t transparency, sr_fixed_t fade)
{
    const sr_fixed_t t = transparency < 0 ? 0 : transparency > SR_FIXED_1 ? SR_FIXED_1 : transparency;
    const sr_fixed_t f = fade < 0 ? 0 : fade > SR_FIXED_1 ? SR_FIXED_1 : fade;
    const uint32_t kept = (uint32_t)(SR_FIXED_1 - t) * (uint32_t)(SR_FIXED_1 - f) >> SR_FIXED_SHIFT;
    return (kept * 256u + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT;
}

// A colour times keep (0 to 256).
static sr_3d_color_t sr_3d_color_kept(sr_3d_color_t color, uint32_t keep)
{
    return (sr_3d_color_t){ (sr_fixed_t)(color.r * (int32_t)keep / 256), (sr_fixed_t)(color.g * (int32_t)keep / 256), (sr_fixed_t)(color.b * (int32_t)keep / 256) };
}

// Sets up a submesh of sr_3d_emit_apart's whose material, copied into copy, blends
// (sr_3d_blends): premultiplies what it is lit with by its keep (sr_3d_blend_keep), so that its
// vertex colours are src already: the lighting's colours (lighting_cw's too if clockwise), a
// textured material's specular colour in context, and the fog's colour, into blending. A
// SR_3D_TEXTURE_REPLACE material isn't lit: its scanlines scale its texels. Then puts the keep, the
// depth mode and whether it adds in blending's context, for the blended scanline functions it
// swaps in (sr_3d_interpolate_scanlines_blended, or an alpha map's
// sr_3d_interpolate_scanlines_alpha) by kind and perspective; sr_3d_emit copies the submesh's
// context in. A copy that draws an alpha map's depth alone (sr_3d_keyed_depth) takes its
// depth-alone function here. Returns false if the submesh draws nothing: its keep is 0. Out of
// line, as sr_3d_keyed_scanline is (see sr_3d_emit).
static SR_NOINLINE bool sr_3d_blend_submesh(const sr_3d_material_t* copy, sr_3d_blending_t* blending, const sr_3d_geometry_t* geometry, sr_3d_interpolation_context_t* context, sr_3d_submesh_lighting_t* lighting, sr_3d_submesh_lighting_t* lighting_cw, bool clockwise, sr_interpolate_scanline_t* interpolate_scanline, sr_interpolate_scanline_t* flat_scanline, uint32_t kind, bool perspective, uint32_t depth_mode)
{
    blending->blended = false;
    blending->fogged = false;
    // A copy that draws a keyed or an alpha map's depth alone (sr_3d_keyed_depth) writes no
    // colour, though it is marked as if it did: nothing blends there.
    if ((copy->compositing & SR_3D_KEYED_DEPTH) != 0)
    {
        if (sr_3d_alpha(copy)) { *interpolate_scanline = sr_3d_interpolate_scanlines_alpha_depth[perspective ? 1 : 0][depth_mode]; }
        return true;
    }
    if (!sr_3d_blends(copy, geometry->fade)) { return true; }
    const uint32_t keep = sr_3d_blend_keep(copy->transparency, geometry->fade);
    if (keep == 0) { return false; }
    const bool add = (copy->compositing & SR_3D_BLEND_ADD) != 0;
    blending->blended = true;
    blending->context.keep = (uint16_t)keep;
    blending->context.depth_mode = (uint8_t)depth_mode;
    blending->context.add = add;
    if (kind != SR_3D_SCANLINE_ZUV)
    {
        sr_3d_submesh_lighting_t* lightings[2] = { lighting, clockwise ? lighting_cw : NULL };
        for (uint32_t i = 0; i < 2; ++i)
        {
            if (lightings[i] == NULL) { continue; }
            lightings[i]->ambient = sr_3d_color_kept(lightings[i]->ambient, keep);
            lightings[i]->diffuse = sr_3d_color_kept(lightings[i]->diffuse, keep);
            lightings[i]->specular = sr_3d_color_kept(lightings[i]->specular, keep);
        }
    }
    if (kind == SR_3D_SCANLINE_ZRGBSUV || kind == SR_3D_SCANLINE_ZRGBSUV_FLAT)
    {
        for (uint32_t c = 0; c < 3; ++c) { context->specular[c] = context->specular[c] * (int32_t)keep / 256; }
    }
    if (geometry->fog != NULL)
    {
        blending->fog = *geometry->fog;
        for (uint32_t c = 0; c < 3; ++c) { blending->fog.color[c] = add ? 0 : (uint8_t)(((uint32_t)blending->fog.color[c] * keep + 128u) >> 8); }
        blending->fogged = true;
    }
    blending->context.mesh = *context;
    const sr_interpolate_scanline_t (*scanlines)[SR_3D_SCANLINE_KINDS] = sr_3d_alpha(copy) ? sr_3d_interpolate_scanlines_alpha : sr_3d_interpolate_scanlines_blended;
    *interpolate_scanline = scanlines[perspective ? 1 : 0][kind];
    if (*flat_scanline != NULL) { *flat_scanline = scanlines[0][kind == SR_3D_SCANLINE_ZRGB ? SR_3D_SCANLINE_ZRGB_FLAT : SR_3D_SCANLINE_ZRGBUV_FLAT]; }
    assert(*interpolate_scanline != NULL);
    return true;
}

// Sets up a submesh of sr_3d_emit_apart's whose map has mipmaps, once sr_3d_blend_submesh has:
// sr_3d_interpolate_scanline_mipmapped takes the place of its scanline function, which goes with its
// context into blending.
static SR_NOINLINE void sr_3d_mipmap_submesh(sr_3d_blending_t* blending, const sr_3d_interpolation_context_t* context, sr_interpolate_scanline_t* interpolate_scanline, sr_interpolate_scanline_t* flat_scanline, bool perspective)
{
    // Zeroed, padding and all, as it is copied into a batch.
    memset(&blending->mipmap, 0, sizeof(blending->mipmap));
    if (blending->blended) { blending->mipmap.context = blending->context; }
    else { blending->mipmap.context.mesh = *context; }
    blending->mipmap.interpolate_scanline = *interpolate_scanline;
    blending->mipmap.perspective = perspective;
    *interpolate_scanline = sr_3d_interpolate_scanline_mipmapped;
    *flat_scanline = NULL;
}

// Emits the triangles of a mesh's strips from the one at start up to the one before end, so
// that slices split at the same place meet exactly: culls, lights, clips and sets up each one,
// then draws it at once or, with a list, appends it to the list's segment. In a segment, each
// submesh's triangles follow a batch that holds what drawing them takes (its scanline function
// and material). Returns false if the segment's block has to grow and can't. orthographic is the
// camera's (sr_3d_camera_orthographic), a constant: false compiles as if it were never there,
// and sr_3d_emit_apart holds the copies with it true. depth_only (sr_3d_depth_only) draws every
// material as SR_3D_COLOR_WRITE_OFF. apart, a constant, is true in sr_3d_emit_apart's copies
// alone, with either: their vertices are assembled from a copy of each material in copy, room
// for one, and a submesh that blends is set up in blending (sr_3d_blend_submesh); otherwise both
// are NULL.
static SR_ALWAYS_INLINE bool sr_3d_emit(const sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, sr_3d_strip_cursor_t start, sr_3d_strip_cursor_t end, bool apart, bool orthographic, bool depth_only, sr_3d_material_t* copy, sr_3d_blending_t* blending)
{
    const sr_3d_mesh_t* mesh = geometry->mesh;
    sr_3d_interpolation_context_t context = { 0 };
    context.z_buffer = z_buffer;

    sr_3d_clip_context_t clip_context;
    clip_context.clip.camera = camera;
    clip_context.clip.near_z = geometry->near_z;
    clip_context.clip.scale_x = geometry->scale_x;
    clip_context.clip.scale_y = geometry->scale_y;
    if ((geometry->outcodes & SR_3D_CLIP_NEAR) != 0) { sr_3d_clip_near_bounds(&clip_context.clip); }
    clip_context.mesh = mesh;
    clip_context.projected_positions = geometry->projected_positions;
    clip_context.normals = geometry->lit_normals;
    sr_3d_submesh_lighting_t lighting;
    sr_3d_submesh_lighting_t lighting_cw;
    clip_context.lighting = &lighting;
    clip_context.lighting_cw = &lighting_cw;
    clip_context.outcodes = geometry->outcodes;
    const uint32_t checked = geometry->checked;

    for (uint32_t submesh_index = start.submesh; submesh_index < mesh->submeshes_count && (submesh_index < end.submesh || (submesh_index == end.submesh && end.strip != 0)); ++submesh_index)
    {
        const sr_3d_submesh_t* whole = &mesh->submeshes[submesh_index];
        const sr_3d_material_t* material = whole->material;
        if (material == NULL) { continue; }
        if (geometry->material != NULL) { material = geometry->material; }

        // The submesh's strips from the cursors. A copy of the submesh field by field: copying
        // the struct can call memcpy (ESP-IDF builds with -fno-builtin-memcpy).
        const uint32_t first_strip = submesh_index == start.submesh ? start.strip : 0;
        const uint32_t first_vertex = submesh_index == start.submesh ? start.vertex : 0;
        const uint32_t end_strip = submesh_index == end.submesh ? end.strip : whole->strip_lengths_count;
        const uint32_t end_vertex = submesh_index == end.submesh ? end.vertex : whole->strips_count;
        if (first_strip >= end_strip) { continue; }
        sr_3d_submesh_t part;
        part.strips = whole->strips + first_vertex;
        part.strips_count = (uint16_t)(end_vertex - first_vertex);
        part.strip_lengths = whole->strip_lengths + first_strip;
        part.strip_lengths_count = (uint16_t)(end_strip - first_strip);
        // The strips before the first make 2 triangles fewer than they have vertices.
        part.triangle_colors = whole->triangle_colors != NULL ? whole->triangle_colors + (first_vertex - 2 * first_strip) : NULL;
        part.material = material;
        const sr_3d_submesh_t* submesh = &part;
        context.material = material;

        // The vertex size has to make sense for the scanline interpolator:
        // sr_3d_interpolate_scanline_zrgb expects 1 sr_fixed_t for 1/z and 3 for color after x and y,
        // sr_3d_interpolate_scanline_zrgbuv 2 more for the texcoord, sr_3d_interpolate_scanline_zrgbsuv s
        // between the colour and the texcoord, sr_3d_interpolate_scanline_zuv only 1/z and the
        // texcoord. A flat one's vertices have the same layout, the colour (and s) the same at
        // all three. sr_3d_interpolate_scanline_z takes 1/z alone, neither lit nor textured;
        // sr_3d_interpolate_scanline_z_keyed 1/z and the texcoord, as _zuv (sr_3d_keyed_depth).
        // Under an orthographic projection, affine is exact: every material is drawn affine.
        // Drawing depth alone, every material is drawn without colour. Either way its vertices
        // are assembled from a copy in copy (the batch keeps the material itself). The branch is
        // never taken as far as GCC knows: it estimates this function's branches before inlining
        // it, when apart isn't yet a constant, and any other test of orthographic or depth_only
        // here moved the perspective copy's blocks and registers, though it folds away there.
        const sr_3d_material_t* assembled = material;
        if (SR_NEVER_TAKEN(apart))
        {
            memcpy(copy, material, sizeof(*copy));
            if (orthographic) { copy->perspective = SR_3D_PERSPECTIVE_AFFINE; }
            if (depth_only) { copy->compositing |= SR_3D_COLOR_WRITE_OFF; }
            sr_3d_keyed_depth(copy);
            if (sr_3d_moves_texcoords(copy)) { copy->compositing |= SR_3D_TEXCOORDS_MOVED; }
            assembled = copy;
        }
        const bool color = sr_3d_writes_color(assembled);
        const bool textured = color && material->diffuse_map != NULL;
        const bool replace = textured && assembled->texture_blend == SR_3D_TEXTURE_REPLACE;
        const bool flat = color && !replace && material->shading == SR_3D_SHADE_FLAT;
        const bool specular = textured && !replace && (material->specular.r != 0 || material->specular.g != 0 || material->specular.b != 0);
        const uint32_t kind = !color ? SR_3D_SCANLINE_Z :
            replace ? SR_3D_SCANLINE_ZUV :
            specular ? (flat ? SR_3D_SCANLINE_ZRGBSUV_FLAT : SR_3D_SCANLINE_ZRGBSUV) :
            textured ? (flat ? SR_3D_SCANLINE_ZRGBUV_FLAT : SR_3D_SCANLINE_ZRGBUV) :
            (flat ? SR_3D_SCANLINE_ZRGB_FLAT : SR_3D_SCANLINE_ZRGB);
        const bool perspective = sr_3d_corrects_perspective(assembled);
        // Without a z-buffer, every material draws as if it turned depth testing and writing off.
        const uint32_t depth_mode = z_buffer == NULL ? (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF) : (material->compositing & (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF));
        // Depth alone with no depth to test or write draws nothing.
        if (!color && depth_mode == (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF)) { continue; }
        sr_interpolate_scanline_t interpolate_scanline = sr_3d_interpolate_scanlines[perspective ? 1 : 0][kind][depth_mode];
        // With a list, an affine smooth material's triangles of one colour are drawn flat
        // (see sr_3d_triangle_list_draw_triangle): with the same vertices, the colour the same at
        // all three. A perspective-correct one's colour is divided by z, so isn't.
        sr_interpolate_scanline_t flat_scanline = perspective || (kind != SR_3D_SCANLINE_ZRGB && kind != SR_3D_SCANLINE_ZRGBUV) ? NULL :
            sr_3d_interpolate_scanlines[0][kind == SR_3D_SCANLINE_ZRGB ? SR_3D_SCANLINE_ZRGB_FLAT : SR_3D_SCANLINE_ZRGBUV_FLAT][depth_mode];
        // A keyed map's texels equal to its key are cut out, by scanline functions of their own:
        // swapped in out of line, in a branch marked never taken, as choosing from their table
        // here moved the triangle loop's registers, which cost every mesh's prepare 2%. A copy
        // that draws a keyed map's depth alone (sr_3d_keyed_depth) takes the depth-alone ones.
        if (SR_NEVER_TAKEN(textured && (material->diffuse_map->type & sr_backbuffer_type_keyed) != 0))
        {
            interpolate_scanline = sr_3d_keyed_scanline(interpolate_scanline, copy);
            if (flat_scanline != NULL) { flat_scanline = sr_3d_keyed_scanline(flat_scanline, copy); }
        }
        const uint32_t vertex_size = !color ? SR_3D_VERTEX_SIZE_Z : replace ? SR_3D_VERTEX_SIZE_ZUV : specular ? SR_3D_VERTEX_SIZE_ZRGBSUV : textured ? SR_3D_VERTEX_SIZE_ZRGBUV : SR_3D_VERTEX_SIZE_ZRGB;
        if (specular) { sr_3d_specular_color_of(context.specular, material, geometry->lighting); }
#if SR_3D_PROFILE_COUNTERS
        context.scanline_pixels = &sr_3d_profile_counters.scanline_pixels[kind][depth_mode];
#endif
        // The light as the submesh's normals are lit, and its colours; reversed for the
        // triangles drawn clockwise, if there are any (see sr_3d_emit_submesh).
        const uint32_t sides = sr_3d_culling_sides(material, geometry->mirrored);
        if (color && !replace)
        {
            const sr_fixed_t* direction = flat ? geometry->view_light_direction : geometry->light_direction;
            const sr_fixed_t* half = flat ? geometry->view_light_half : geometry->light_half;
            sr_3d_lighting_of(&lighting, material, direction, half, &geometry->light_color, &geometry->lighting->ambient);
            if ((sides & SR_3D_SIDE_CW) != 0)
            {
                const sr_fixed_t reversed_direction[3] = { -direction[0], -direction[1], -direction[2] };
                const sr_fixed_t reversed_half[3] = { -half[0], -half[1], -half[2] };
                sr_3d_lighting_of(&lighting_cw, material, reversed_direction, reversed_half, &geometry->light_color, &geometry->lighting->ambient);
            }
            if (geometry->several_lights || (geometry->light_bones && !flat)) { sr_3d_lighting_apart(&lighting, &lighting_cw, (sides & SR_3D_SIDE_CW) != 0, geometry->apart_lighting); }
        }
        // A submesh that blends, premultiplied and with blended scanline functions, only apart; and one
        // whose map has mipmaps.
        bool mipmapped = false;
        if (SR_NEVER_TAKEN(apart))
        {
            if (!sr_3d_blend_submesh(copy, blending, geometry, &context, &lighting, &lighting_cw, (sides & SR_3D_SIDE_CW) != 0, &interpolate_scanline, &flat_scanline, kind, perspective, depth_mode)) { continue; }
            mipmapped = textured && sr_3d_mipmapped(material);
            if (mipmapped) { sr_3d_mipmap_submesh(blending, &context, &interpolate_scanline, &flat_scanline, perspective); }
        }
        bool draw = true;
#if SR_3D_PROFILE
        draw = sr_3d_profile_stage != sr_3d_profile_assemble;
        if (sr_3d_profile_stage == sr_3d_profile_rasterize) { interpolate_scanline = &sr_3d_interpolate_scanline_none; }
        if (sr_3d_profile_stage == sr_3d_profile_depth) { interpolate_scanline = sr_3d_interpolate_scanlines[0][SR_3D_SCANLINE_Z][depth_mode]; }
        if (sr_3d_profile_stage == sr_3d_profile_rasterize || sr_3d_profile_stage == sr_3d_profile_depth) { flat_scanline = NULL; }
#endif
        // A blended submesh's scanline functions take its blend after its context.
        const sr_3d_interpolation_context_t* scanline_context = &context;
        if (SR_NEVER_TAKEN(apart))
        {
            if (blending->blended) { scanline_context = &blending->context.mesh; }
            if (mipmapped) { scanline_context = &blending->mipmap.context.mesh; }
        }

        // With a list, the submesh's triangles go into a batch of their own, which records
        // what drawing them takes. It is kept by its offset, as the list's block can move.
        size_t batch_offset = 0;
        if (list != NULL && draw)
        {
            uint8_t* room = sr_3d_triangle_list_reserve(list, segment, SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t)));
            if (room == NULL) { return false; }
            sr_3d_triangle_list_batch_t* batch = (sr_3d_triangle_list_batch_t*)room;
            // Zeroed, padding and all, so that the same triangles are the same bytes.
            memset(batch, 0, sizeof(*batch));
            batch->context.mesh = context;
            if (SR_NEVER_TAKEN(apart))
            {
                if (blending->blended) { batch->context.blended = blending->context; }
                if (mipmapped) { batch->context.mipmapped = blending->mipmap; }
            }
            batch->interpolate_scanline = interpolate_scanline;
            batch->flat_scanline = flat_scanline;
            batch->triangles = 0;
            batch->checked = checked;
            batch->vertex_size = (uint16_t)(vertex_size + (perspective ? 1u : 0u) + (mipmapped ? 1u : 0u));
            batch_offset = segment->size;
            segment->size += SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t));
        }
        const sr_3d_emit_t emit = { list, segment, backbuffer, scanline_context, interpolate_scanline, batch_offset, checked, vertex_size, flat, (uint8_t)(flat ? (specular ? 4 : 3) : 0),
            (uint8_t)((perspective ? SR_3D_ADDS_PERSPECTIVE : 0u) | (mipmapped ? SR_3D_ADDS_MIPMAPS : 0u)) };
        clip_context.emit = emit;
        clip_context.material = assembled;
        // Fog blends the lit colour, so not a textured material's (the texel multiplies it).
        clip_context.fog = geometry->fog != NULL && sr_3d_writes_color(assembled) && material->diffuse_map == NULL ? geometry->fog : NULL;
        clip_context.fog_scale = clip_context.fog != NULL ? sr_3d_fog_scale(clip_context.fog) : 0;
        if (SR_NEVER_TAKEN(apart))
        {
            // Towards the fog's colour premultiplied as the submesh's is (sr_3d_blend_submesh).
            if (clip_context.fog != NULL && blending->fogged) { clip_context.fog = &blending->fog; }
        }
        clip_context.fog_perspective = sr_3d_corrects_perspective(assembled);
        clip_context.sides = (uint8_t)sides;
        clip_context.lighting = sides == SR_3D_SIDE_CW ? &lighting_cw : &lighting;

        if (sides == (SR_3D_SIDE_CCW | SR_3D_SIDE_CW))
        {
            if (flat) { sr_3d_emit_submesh_both_flat(&clip_context, submesh, geometry->transformed_positions, draw); }
            else { sr_3d_emit_submesh_both(&clip_context, submesh, geometry->transformed_positions, draw); }
        }
        else if (clip_context.outcodes != 0)
        {
            if (flat) { sr_3d_emit_submesh_clipped_flat(&clip_context, submesh, geometry->transformed_positions, draw); }
            else { sr_3d_emit_submesh_clipped(&clip_context, submesh, geometry->transformed_positions, draw); }
        }
        else if (flat)
        {
            sr_3d_emit_submesh_flat(&clip_context, submesh, geometry->transformed_positions, draw);
        }
        else
        {
            // A copy whose address isn't taken, so that it can live in registers.
            const sr_3d_clip_context_t context_copy = clip_context;
            sr_3d_emit_submesh(&context_copy, submesh, geometry->transformed_positions, draw, false, false, false, orthographic);
        }

        if (list != NULL && draw)
        {
            // A batch with no triangles is dropped; otherwise the next one starts aligned.
            const sr_3d_triangle_list_batch_t* batch = (const sr_3d_triangle_list_batch_t*)(segment->data + batch_offset);
            segment->size = batch->triangles == 0 ? batch_offset : SR_3D_TRIANGLE_LIST_ALIGN(segment->size);
        }
    }
    return true;
}

// The cursors at the start and the end of a mesh's strips.
static const sr_3d_strip_cursor_t sr_3d_strips_start = { 0, 0, 0 };
static SR_ALWAYS_INLINE sr_3d_strip_cursor_t sr_3d_strips_end(const sr_3d_mesh_t* mesh)
{
    const sr_3d_strip_cursor_t end = { mesh->submeshes_count, 0, 0 };
    return end;
}

#if SR_3D_DEBUG_STRIPS || SR_3D_DEBUG_VERTICES || SR_3D_DEBUG_CLIP
// sr_3d_draw_mesh_debug's font: font8x8's glyphs (github.com/dhepper/font8x8, public domain)
// from ' ' (which every font needs) to '9', the characters the overlays draw, so that sr_3d.h
// needs no font from outside. tools/fonts/make_fonts.py --debug-font makes these tables.
static const uint8_t sr_3d_debug_font_bitmaps[] PROGMEM = {
    0x00, 0x6F, 0xF6, 0x60, 0x60, 0xDE, 0xC0, 0x6C, 0xDB, 0xFB, 0x6F, 0xED,
    0x9B, 0x00, 0x31, 0xFC, 0x1E, 0x0F, 0xE3, 0x00, 0xC7, 0x98, 0x61, 0x86,
    0x78, 0xC0, 0x38, 0xD8, 0xE3, 0xBD, 0xD9, 0x9D, 0x80, 0x6F, 0x00, 0x36,
    0xCC, 0xC6, 0x30, 0xC6, 0x33, 0x36, 0xC0, 0x66, 0x3C, 0xFF, 0x3C, 0x66,
    0x30, 0xCF, 0xCC, 0x30, 0x6F, 0x00, 0xFC, 0xF0, 0x06, 0x18, 0x61, 0x86,
    0x18, 0x20, 0x00, 0x7D, 0x8F, 0x3E, 0xFF, 0x7C, 0xDF, 0x00, 0x31, 0xC3,
    0x0C, 0x30, 0xCF, 0xC0, 0x7B, 0x30, 0xCE, 0x63, 0x3F, 0xC0, 0x7B, 0x30,
    0xCE, 0x0F, 0x37, 0x80, 0x1C, 0x79, 0xB6, 0x6F, 0xE1, 0x87, 0x80, 0xFF,
    0x0F, 0x83, 0x0F, 0x37, 0x80, 0x39, 0x8C, 0x3E, 0xCF, 0x37, 0x80, 0xFF,
    0x30, 0xC6, 0x30, 0xC3, 0x00, 0x7B, 0x3C, 0xDE, 0xCF, 0x37, 0x80, 0x7B,
    0x3C, 0xDF, 0x0C, 0x67, 0x00,
};
static const sr_glyph_t sr_3d_debug_font_glyphs[] PROGMEM = {
    {      0,    0,   1,   1,   8,    0,    0 },   // 0x20 ' '
    {      1,    0,   4,   7,   8,    2,   -6 },   // 0x21 '!'
    {      5,    0,   5,   2,   8,    1,   -6 },   // 0x22 '"'
    {      7,    0,   7,   7,   8,    0,   -6 },   // 0x23 '#'
    {     14,    0,   6,   7,   8,    0,   -6 },   // 0x24 '$'
    {     20,    0,   7,   6,   8,    0,   -5 },   // 0x25 '%'
    {     26,    0,   7,   7,   8,    0,   -6 },   // 0x26 '&'
    {     33,    0,   3,   3,   8,    0,   -6 },   // 0x27 '''
    {     35,    0,   4,   7,   8,    1,   -6 },   // 0x28 '('
    {     39,    0,   4,   7,   8,    1,   -6 },   // 0x29 ')'
    {     43,    0,   8,   5,   8,    0,   -5 },   // 0x2A '*'
    {     48,    0,   6,   5,   8,    0,   -5 },   // 0x2B '+'
    {     52,    0,   3,   3,   8,    1,   -1 },   // 0x2C ','
    {     54,    0,   6,   1,   8,    0,   -3 },   // 0x2D '-'
    {     55,    0,   2,   2,   8,    2,   -1 },   // 0x2E '.'
    {     56,    0,   7,   7,   8,    0,   -6 },   // 0x2F '/'
    {     63,    0,   7,   7,   8,    0,   -6 },   // 0x30 '0'
    {     70,    0,   6,   7,   8,    0,   -6 },   // 0x31 '1'
    {     76,    0,   6,   7,   8,    0,   -6 },   // 0x32 '2'
    {     82,    0,   6,   7,   8,    0,   -6 },   // 0x33 '3'
    {     88,    0,   7,   7,   8,    0,   -6 },   // 0x34 '4'
    {     95,    0,   6,   7,   8,    0,   -6 },   // 0x35 '5'
    {    101,    0,   6,   7,   8,    0,   -6 },   // 0x36 '6'
    {    107,    0,   6,   7,   8,    0,   -6 },   // 0x37 '7'
    {    113,    0,   6,   7,   8,    0,   -6 },   // 0x38 '8'
    {    119,    0,   6,   7,   8,    0,   -6 },   // 0x39 '9'
};
static const sr_font_t sr_3d_debug_font = { (uint8_t*)sr_3d_debug_font_bitmaps, (sr_glyph_t*)sr_3d_debug_font_glyphs, 0x20, 0x39, 9, 6, sr_font_concat_bitmaps };

// Draws sr_3d_draw_mesh's debugging overlays for a mesh whose triangles it has drawn.
static void sr_3d_draw_mesh_debug(const sr_3d_geometry_t* geometry, sr_backbuffer_t* backbuffer, const sr_3d_camera_t* camera)
{
    const sr_3d_mesh_t* mesh = geometry->mesh;
    const sr_fixed_t* transformed_positions = geometry->transformed_positions;
    const sr_fixed_t* projected_positions = geometry->projected_positions;
    const int8_t* transformed_normals = geometry->transformed_normals;
    const uint32_t position_entries = geometry->position_entries;
    const sr_font_t* debug_font = &sr_3d_debug_font;
    SR_UNUSED(debug_font);
    SR_UNUSED(mesh);
    SR_UNUSED(transformed_positions);
    SR_UNUSED(projected_positions);
    SR_UNUSED(transformed_normals);
    SR_UNUSED(position_entries);
    SR_UNUSED(camera);

    #if SR_3D_DEBUG_STRIPS
    for (uint32_t submesh_index = 0; submesh_index < mesh->submeshes_count; ++submesh_index)
    {
        const sr_3d_submesh_t* submesh = &mesh->submeshes[submesh_index];
        if (submesh->material == NULL || !sr_3d_submesh_drawn(geometry->submeshes, submesh_index)) { continue; }
        for (uint32_t i = 0, j = 0; i < submesh->strip_lengths_count; ++i)
        {
            int32_t strip_length = submesh->strip_lengths[i];
            assert(strip_length >= 3);

            assert(j < submesh->strips_count); uint32_t v0 = submesh->strips[j++];
            assert(j < submesh->strips_count); uint32_t v1 = submesh->strips[j++];
            assert(j < submesh->strips_count); uint32_t v2 = submesh->strips[j];
            bool odd = false;

            for (strip_length -= 3; strip_length >= 0; --strip_length)
            {
                assert(v0 < mesh->vertices_count);
                const sr_fixed_t* V0 = &transformed_positions[v0 * SR_3D_POSITION_SIZE];
                assert(v1 < mesh->vertices_count);
                const sr_fixed_t* V1 = &transformed_positions[v1 * SR_3D_POSITION_SIZE];
                assert(v2 < mesh->vertices_count);
                const sr_fixed_t* V2 = &transformed_positions[v2 * SR_3D_POSITION_SIZE];

                // Culling
                sr_fixed_t N[3];
                if ((sr_3d_facing_side(sr_3d_facing_normal(V0, V1, V2, N, sr_3d_camera_orthographic(camera))) & sr_3d_culling_sides(submesh->material, geometry->mirrored)) != 0)
                {
                    const int8_t* n0 = &transformed_normals[v0 * SR_3D_NORMAL_SIZE];
                    const sr_fixed_t N0[3] = { sr_3d_decode_normal(n0[0]), sr_3d_decode_normal(n0[1]), sr_3d_decode_normal(n0[2]) };

                    sr_fixed_t V[3] = {
                        (V0[0] + V1[0] + V2[0]) / 3,
                        (V0[1] + V1[1] + V2[1]) / 3,
                        (V0[2] + V1[2] + V2[2]) / 3
                    };
                    sr_fixed_t VN[3] = { V[0] + N0[0], V[1] + N0[1], V[2] + N0[2] };
                    sr_3d_camera_project_point(V, camera, geometry->scale_x, geometry->scale_y, V, sr_3d_camera_orthographic(camera));
                    sr_3d_camera_project_point(VN, camera, geometry->scale_x, geometry->scale_y, VN, sr_3d_camera_orthographic(camera));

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
                v2 = submesh->strips[j];
            }
        }
    }
    #endif

    #if SR_3D_DEBUG_VERTICES
    for (uint32_t i = 0, j = 0; j < position_entries; ++i, j += SR_3D_POSITION_SIZE)
    {
        const sr_fixed_t* v = &projected_positions[j];
        int32_t x = SR_FIXED_TO_INT32(v[0]);
        int32_t y = SR_FIXED_TO_INT32(v[1]);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, x - 1, y - 1, 3, 3, SR_PIXEL_WHITE);
        char s[16]; snprintf(s, sizeof(s), "%d", (int)i);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(s), s, x + 2, y + 2 + debug_font->baseline, 0, 0, debug_font, SR_PIXEL_WHITE);
    }
    #endif

    #if SR_3D_DEBUG_CLIP
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)geometry->left, (int16_t)geometry->top, (int16_t)(geometry->right - geometry->left), (int16_t)(geometry->bottom - geometry->top), SR_PIXEL_CYAN);
    #endif
}
#endif

// True if a mesh drawn with material (or with its own, if NULL) into z_buffer has a depth offset
// (sr_3d_material_t::depth_offset_factor and depth_offset_units) to apply.
static bool sr_3d_offsets_depth(const sr_3d_z_buffer_t* z_buffer, const sr_3d_mesh_t* mesh, const sr_3d_material_t* material)
{
    if (z_buffer == NULL) { return false; }
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* m = material != NULL ? material : mesh->submeshes[i].material;
        if (m != NULL && (m->depth_offset_factor | m->depth_offset_units) != 0) { return true; }
    }
    return false;
}

// True if a mesh's geometry (its material, or its submeshes' own) has one of submeshes that draws a
// keyed or an alpha map's depth alone into z_buffer (SR_3D_COLOR_WRITE_OFF, sr_3d_keyed,
// sr_3d_alpha), that blends (sr_3d_blends), that scales or offsets its texture coordinates
// (sr_3d_moves_texcoords), or whose texture has mipmaps (sr_3d_mipmapped), which sr_3d_emit_apart
// draws.
static SR_ALWAYS_INLINE bool sr_3d_materials_draw_apart(const sr_3d_z_buffer_t* z_buffer, const sr_3d_geometry_t* geometry, uint32_t submeshes)
{
    const sr_3d_mesh_t* mesh = geometry->mesh;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* m = geometry->material != NULL ? geometry->material : mesh->submeshes[i].material;
        if (m == NULL || !sr_3d_submesh_drawn(submeshes, i)) { continue; }
        if (z_buffer != NULL && !sr_3d_writes_color(m) && (sr_3d_keyed(m) || sr_3d_alpha(m))) { return true; }
        if (sr_3d_blends(m, geometry->fade) || sr_3d_moves_texcoords(m) || sr_3d_mipmapped(m)) { return true; }
    }
    return false;
}

// Whether sr_3d_emit_apart draws a mesh's geometry: drawing depth alone (sr_3d_depth_only), a
// keyed map's, blending, moving texture coordinates or with mipmaps (sr_3d_materials_draw_apart). Not an
// orthographic camera, which its callers test on its own.
static SR_ALWAYS_INLINE bool sr_3d_emits_apart(const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer, const sr_3d_geometry_t* geometry, uint32_t submeshes)
{
    return sr_3d_depth_only(backbuffer, z_buffer) || sr_3d_materials_draw_apart(z_buffer, geometry, submeshes);
}

// sr_3d_emit under an orthographic projection, or drawing depth alone (sr_3d_emits_apart): copies
// of their own, out of line, so that the perspective one compiles as it would without them (see
// sr_3d_emit), and their frame alone holds the material copied and what blending takes. The
// orthographic copy takes depth alone and blending as they come; in perspective a copy of its
// own draws depth alone, and the meshes that draw a keyed map's depth alone into a colour
// target, that blend, that move texture coordinates or that have mipmaps (sr_3d_materials_draw_apart). It works out
// which from the camera and the target, so that its callers pass what sr_3d_emit takes.
static SR_NOINLINE bool sr_3d_emit_apart(const sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, sr_3d_strip_cursor_t start, sr_3d_strip_cursor_t end)
{
    sr_3d_material_t copy;
    sr_3d_blending_t blending;
    const bool depth_only = sr_3d_depth_only(backbuffer, z_buffer);
    if (sr_3d_camera_orthographic(camera)) { return sr_3d_emit(geometry, list, segment, backbuffer, z_buffer, camera, start, end, true, true, depth_only, &copy, &blending); }
    return sr_3d_emit(geometry, list, segment, backbuffer, z_buffer, camera, start, end, true, false, depth_only, &copy, &blending);
}

static SR_NOINLINE void sr_3d_prepare_mesh_emit(const sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, sr_3d_strip_cursor_t start, sr_3d_strip_cursor_t end);

// Emits a mesh's strips from start up to the one before end in the submeshes drawn alone
// (sr_3d_geometry_t::submeshes), one submesh at a time, so that sr_3d_emit needs no test of its
// own (see lib/sr_3d/AGENTS.md). Without a list, sr_3d_emit_apart draws them: it draws any
// material, and the other copy that could is inlined into sr_3d_draw_mesh_perspective.
static SR_NOINLINE void sr_3d_emit_submeshes(const sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, sr_3d_strip_cursor_t start, sr_3d_strip_cursor_t end)
{
    const bool apart = list == NULL || sr_3d_camera_orthographic(camera) || sr_3d_emits_apart(backbuffer, z_buffer, geometry, geometry->submeshes);
    for (uint32_t i = start.submesh; i < geometry->mesh->submeshes_count && i <= end.submesh; ++i)
    {
        if (!sr_3d_submesh_drawn(geometry->submeshes, i)) { continue; }
        const sr_3d_strip_cursor_t whole_start = { (uint16_t)i, 0, 0 };
        const sr_3d_strip_cursor_t whole_end = { (uint16_t)(i + 1), 0, 0 };
        const sr_3d_strip_cursor_t first = i == start.submesh ? start : whole_start;
        const sr_3d_strip_cursor_t last = i == end.submesh ? end : whole_end;
        if (apart) { sr_3d_emit_apart(geometry, list, segment, backbuffer, z_buffer, camera, first, last); }
        else { sr_3d_prepare_mesh_emit(geometry, list, segment, backbuffer, z_buffer, camera, first, last); }
    }
}

// Renders a mesh straight into a backbuffer that doesn't record (or into a band of one that
// does, as it is replayed). orthographic is the camera's, a constant: a copy for each
// projection (sr_3d_draw_mesh_to), so that the perspective one compiles as it would without
// the other.
static SR_ALWAYS_INLINE void sr_3d_draw_mesh_with(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, bool orthographic)
{
    sr_3d_geometry_t geometry;
    if (!sr_3d_geometry(&geometry, NULL, NULL, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, orthographic)) { return; }
    // Each flag tested alone (see sr_3d_emit), though both take sr_3d_emit_apart.
    const bool apart = sr_3d_emits_apart(backbuffer, z_buffer, &geometry, 0);
    const bool some = submeshes != 0;
    bool emitted = true;
    if (SR_NEVER_TAKEN(some)) { sr_3d_emit_submeshes(&geometry, NULL, NULL, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)); }
    else
    {
        emitted = SR_NEVER_TAKEN(orthographic) ? sr_3d_emit_apart(&geometry, NULL, NULL, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)) :
            SR_NEVER_TAKEN(apart) ? sr_3d_emit_apart(&geometry, NULL, NULL, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)) :
            sr_3d_emit(&geometry, NULL, NULL, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh), false, false, false, NULL, NULL);
    }
    if (!emitted) { return; }
#if SR_3D_DEBUG_STRIPS || SR_3D_DEBUG_VERTICES || SR_3D_DEBUG_CLIP
    // Drawn straight away, so not when preparing.
    sr_3d_draw_mesh_debug(&geometry, backbuffer, camera);
#endif
}
static SR_NOINLINE void sr_3d_draw_mesh_perspective(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    sr_3d_draw_mesh_with(backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, false);
}
static SR_NOINLINE void sr_3d_draw_mesh_orthographic(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    sr_3d_draw_mesh_with(backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, true);
}
static void sr_3d_draw_mesh_to(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    sr_3d_view_t view;
    sr_3d_view_init(&view, camera, lighting);
    if (sr_3d_camera_orthographic(camera)) { sr_3d_draw_mesh_orthographic(backbuffer, z_buffer, camera, &view, mesh, pose, model, material, fog, fade, submeshes); }
    else { sr_3d_draw_mesh_perspective(backbuffer, z_buffer, camera, &view, mesh, pose, model, material, fog, fade, submeshes); }
}

// A sprite placed on the screen: its rect's corners, as x, y, u and v, top left, top right,
// bottom right then bottom left; what its scanline function is given; and the rows it can reach.
typedef struct
{
    sr_fixed_t corners[4][4];
    sr_3d_sprite_context_t context;
    sr_interpolate_scanline_t interpolate_scanline;
    uint16_t checked;
    int16_t first_row;                  // The rows of the scissor it can reach.
    int16_t last_row;
} sr_3d_sprite_placed_t;

// Sets the rows of the scissor that a sprite's rect can reach, and which of its sides are inside the
// scissor, from its edges: it covers the columns from ceil(left) to before ceil(right). Returns false
// if it is off the scissor.
static SR_ALWAYS_INLINE bool sr_3d_sprite_reach(sr_3d_sprite_placed_t* placed, const sr_backbuffer_t* backbuffer, sr_fixed_t left, sr_fixed_t top, sr_fixed_t right, sr_fixed_t bottom)
{
    const int32_t first_column = SR_FIXED_TO_INT32(left);
    const int32_t last_column = SR_FIXED_TO_INT32(right);
    int32_t first_row = SR_FIXED_TO_INT32(top);
    int32_t last_row = SR_FIXED_TO_INT32(bottom);
    if (last_column < backbuffer->scissor_x0 || first_column > backbuffer->scissor_x1 || last_row < backbuffer->scissor_y0 || first_row > backbuffer->scissor_y1) { return false; }
    placed->checked = (uint16_t)((first_column >= backbuffer->scissor_x0 ? SR_CLIP_CHECKED_LEFT : 0) | (last_column <= backbuffer->scissor_x1 ? SR_CLIP_CHECKED_RIGHT : 0) |
        (first_row >= backbuffer->scissor_y0 ? SR_CLIP_CHECKED_TOP : 0) | (last_row <= backbuffer->scissor_y1 ? SR_CLIP_CHECKED_BOTTOM : 0));
    if (first_row < backbuffer->scissor_y0) { first_row = backbuffer->scissor_y0; }
    if (last_row > backbuffer->scissor_y1) { last_row = backbuffer->scissor_y1; }
    placed->first_row = (int16_t)first_row;
    placed->last_row = (int16_t)last_row;
    return true;
}

// Cuts a placed sprite whose sheet has a table to the pixels that sample its frame's rect. Returns
// false if there are none on the scissor. Out of line, so that the sprites without a table, which
// don't come here, take no longer for it.
static SR_NOINLINE bool sr_3d_sprite_cut(sr_3d_sprite_placed_t* placed, const sr_backbuffer_t* backbuffer, const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, frame);
    // The frame's corner in the image, if all of it were there.
    const sr_fixed_t frame_u = SR_INT32_TO_FIXED(rect.x - rect.offset_x);
    const sr_fixed_t frame_v = SR_INT32_TO_FIXED(rect.y - rect.offset_y);
    const sr_fixed_t* near_corner = placed->corners[0];
    const sr_fixed_t* far_corner = placed->corners[2];
    sr_fixed_t x[2] = { near_corner[0], far_corner[0] };
    sr_fixed_t y[2] = { near_corner[1], far_corner[1] };
    sr_fixed_t u[2] = { near_corner[2] - frame_u, far_corner[2] - frame_u };
    sr_fixed_t v[2] = { near_corner[3] - frame_v, far_corner[3] - frame_v };
    if (rect.w != sheet->w && !sr_internal_sprite_cut(x, u, sheet->w, rect.offset_x, rect.w)) { return false; }
    if (rect.h != sheet->h && !sr_internal_sprite_cut(y, v, sheet->h, rect.offset_y, rect.h)) { return false; }
    if (!sr_3d_sprite_reach(placed, backbuffer, x[0], y[0], x[1], y[1])) { return false; }
    const sr_fixed_t u0 = u[0] + frame_u;
    const sr_fixed_t u1 = u[1] + frame_u;
    const sr_fixed_t v0 = v[0] + frame_v;
    const sr_fixed_t v1 = v[1] + frame_v;
    const sr_fixed_t corners[4][4] = { { x[0], y[0], u0, v0 }, { x[1], y[0], u1, v0 }, { x[1], y[1], u1, v1 }, { x[0], y[1], u0, v1 } };
    memcpy(placed->corners, corners, sizeof(corners));
    return true;
}

// Places a sprite (see sr_3d_draw_sprites()), given the camera's view and its scales
// (sr_3d_camera_view, sr_3d_camera_scale_x, sr_3d_camera_scale_y). Returns false if it is dropped:
// nearer than the near plane, too big or small to draw, or off the scissor. A copy for each
// projection (sr_3d_sprite_place, sr_3d_sprite_place_orthographic).
static SR_ALWAYS_INLINE bool sr_3d_sprite_place_with(sr_3d_sprite_placed_t* placed, const sr_3d_sprite_instance_t* instance, const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_transform_t* view, sr_fixed_t scale_x, sr_fixed_t scale_y, const sr_3d_fog_t* fog, bool orthographic)
{
    const sr_3d_sprite_t* sprite = instance->sprite;
    assert(sprite != NULL && sprite->sheet != NULL && sprite->sheet->image != NULL);
    const sr_sprite_sheet_t* sheet = sprite->sheet;
    const sr_backbuffer_t* image = sheet->image;
    if (instance->fade == 255) { return false; }
    // The whole frame, whose corner in the image can be outside it when a table gives a rect of the frame.
    const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, instance->frame);
    if (rect.w <= 0 || rect.h <= 0) { return false; }
    const bool table = sheet->frames != NULL;
    const int32_t frame_w = table ? sheet->w : rect.w;
    const int32_t frame_h = table ? sheet->h : rect.h;
    const int32_t frame_x = rect.x - rect.offset_x;
    const int32_t frame_y = rect.y - rect.offset_y;

    sr_fixed_t position[3];
    sr_3d_transform_point(position, view, instance->position);
    if (position[2] > -camera->projection.near) { return false; }
    sr_fixed_t projected[3];
    sr_3d_camera_project_point(projected, camera, scale_x, scale_y, position, orthographic);
    const sr_fixed_t one_over_z = projected[2];

    // Its size in pixels: in world units times scale / -z, by the scaled 1/z; orthographic,
    // times scale alone.
    int64_t w = SR_INT32_TO_FIXED(frame_w);
    int64_t h = SR_INT32_TO_FIXED(frame_h);
    const bool scaled = sprite->size[0] != 0 || sprite->size[1] != 0;
    int64_t size_x = sprite->size[0];
    int64_t size_y = sprite->size[1];
    if (scaled && (instance->scale[0] | instance->scale[1]) != 0)
    {
        if (instance->scale[0] <= 0 || instance->scale[1] <= 0) { return false; }
        size_x = (size_x * instance->scale[0]) >> SR_FIXED_SHIFT;
        size_y = (size_y * instance->scale[1]) >> SR_FIXED_SHIFT;
        // Larger, the products below could overflow.
        if (size_x > SR_FIXED_MAX || size_y > SR_FIXED_MAX) { return false; }
    }
    if (scaled && SR_NEVER_TAKEN(orthographic))
    {
        w = (size_x * scale_x) >> SR_FIXED_SHIFT;
        h = (size_y * scale_y) >> SR_FIXED_SHIFT;
    }
    else if (scaled)
    {
        const int32_t shift = SR_FIXED_SHIFT + SR_3D_ONE_OVER_Z_SHIFT;
        w = (((size_x * scale_x) >> SR_FIXED_SHIFT) * one_over_z) >> shift;
        h = (((size_y * scale_y) >> SR_FIXED_SHIFT) * one_over_z) >> shift;
    }
    // Within the guard band, its corners fit sr_fixed_t, as the projected position does.
    if (w <= 0 || h <= 0 || w > SR_3D_GUARD_BAND || h > SR_3D_GUARD_BAND) { return false; }
    sr_fixed_t left = projected[0] - (sr_fixed_t)(w / 2);
    sr_fixed_t top = projected[1] - (sr_fixed_t)(sprite->anchor == SR_3D_SPRITE_BOTTOM ? h : h / 2);
    if (!scaled)
    {
        // On a whole pixel, so that its columns don't come and go as it moves.
        left = (left + SR_FIXED_HALF) & ~SR_FIXED_FRAC_MASK;
        top = (top + SR_FIXED_HALF) & ~SR_FIXED_FRAC_MASK;
    }
    const sr_fixed_t right = left + (sr_fixed_t)w;
    const sr_fixed_t bottom = top + (sr_fixed_t)h;
    if (!sr_3d_sprite_reach(placed, backbuffer, left, top, right, bottom)) { return false; }

    // Texels a pixel, sampled at pixel centres as sr_draw_image samples them: from half a pixel's
    // worth in from the near edge, which a flip makes the far one. A sprite so narrow that this
    // doesn't fit is less than a pixel across.
    const int64_t du = ((int64_t)SR_INT32_TO_FIXED(frame_w) << SR_FIXED_SHIFT) / w;
    const int64_t dv = ((int64_t)SR_INT32_TO_FIXED(frame_h) << SR_FIXED_SHIFT) / h;
    if (du > SR_3D_GUARD_BAND || dv > SR_3D_GUARD_BAND) { return false; }
    const sr_fixed_t half_u = (sr_fixed_t)(du / 2);
    const sr_fixed_t half_v = (sr_fixed_t)(dv / 2);
    sr_fixed_t u0 = SR_INT32_TO_FIXED(frame_x) + half_u;
    sr_fixed_t u1 = SR_INT32_TO_FIXED(frame_x + frame_w) + half_u;
    sr_fixed_t v0 = SR_INT32_TO_FIXED(frame_y) + half_v;
    sr_fixed_t v1 = SR_INT32_TO_FIXED(frame_y + frame_h) + half_v;
    if ((instance->flags & SR_SPRITE_FLIP_X) != 0)
    {
        u0 = SR_INT32_TO_FIXED(frame_x + frame_w) - half_u;
        u1 = SR_INT32_TO_FIXED(frame_x) - half_u;
    }
    if ((instance->flags & SR_SPRITE_FLIP_Y) != 0)
    {
        v0 = SR_INT32_TO_FIXED(frame_y + frame_h) - half_v;
        v1 = SR_INT32_TO_FIXED(frame_y) - half_v;
    }
    const sr_fixed_t corners[4][4] = { { left, top, u0, v0 }, { right, top, u1, v0 }, { right, bottom, u1, v1 }, { left, bottom, u0, v1 } };
    memcpy(placed->corners, corners, sizeof(corners));
    if (table && !sr_3d_sprite_cut(placed, backbuffer, sheet, instance->frame)) { return false; }

    const bool pixmap = (image->type & sr_backbuffer_type_pixmap) != 0;
    const uint32_t format = sr_3d_sprite_format(image);
    const uint32_t depth_mode = z_buffer == NULL ? (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF) : (sprite->compositing & (SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF));
    sr_3d_sprite_context_t* context = &placed->context;
    memset(context, 0, sizeof(*context));
    context->z_buffer = z_buffer;
    context->buffer = image->buffer;
    context->pitch = image->pitch;
    context->x0 = rect.x;
    context->y0 = rect.y;
    context->x1 = (int16_t)(rect.x + rect.w - 1);
    context->y1 = (int16_t)(rect.y + rect.h - 1);
    context->color = pixmap ? image->key : sprite->color;
    context->depth = sr_3d_depth_from_one_over_z(one_over_z);
    const bool add = (sprite->compositing & SR_3D_BLEND_ADD) != 0;
    if (fog != NULL)
    {
        // The share at the sprite's distance along the view: a bitmap's one colour takes it
        // here, a pixmap's pixels as they are drawn. An additive sprite fades towards black.
        const uint32_t share = sr_3d_fog_share(fog, sr_3d_fog_scale(fog), -position[2]);
        const uint32_t share_255 = share >= 256 ? 255 : share;
        const sr_pixel_t fog_color = add ? 0 : sr_pack_pixel(fog->color[0], fog->color[1], fog->color[2]);
        if (!pixmap) { context->color = share_255 != 0 ? sr_3d_fog_pixel(context->color, fog_color, share_255) : context->color; }
        else
        {
            context->fog = fog_color;
            context->fog_share = (uint8_t)share_255;
        }
    }
    if (sr_3d_depth_only(backbuffer, z_buffer))
    {
        // Depth alone: an alpha pixmap's texels of alpha 0 are cut out, and nothing blends.
        placed->interpolate_scanline = sr_3d_sprite_scanlines[1][format][depth_mode];
    }
    else if (format == SR_3D_SPRITE_ALPHA || instance->fade != 0 || add)
    {
        const uint32_t fade = instance->fade;
        context->keep = (uint16_t)(256u - (fade + (fade >> 7)));
        context->blend = (uint8_t)((add ? SR_3D_BLEND_ADD : 0) | (fade != 0 ? SR_3D_SPRITE_FADED : 0) | (context->fog_share != 0 ? SR_3D_SPRITE_FOGGED : 0));
        context->depth_mode = (uint8_t)depth_mode;
        placed->interpolate_scanline = sr_3d_sprite_blended_scanlines[format];
    }
    else
    {
        placed->interpolate_scanline = sr_3d_sprite_scanlines[0][format][depth_mode];
    }
    return placed->interpolate_scanline != NULL;
}

// Draws a placed sprite's two triangles, or with a list adds them to a segment in a batch of
// their own.
static void sr_3d_emit_sprite(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, const sr_3d_sprite_placed_t* placed)
{
    size_t batch_offset = 0;
    const uint32_t vertex_size = 4;
    if (list != NULL)
    {
        uint8_t* room = sr_3d_triangle_list_reserve(list, segment, SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t)));
        if (room == NULL) { return; }
        sr_3d_triangle_list_batch_t* batch = (sr_3d_triangle_list_batch_t*)room;
        // Zeroed, padding and all, so that the same triangles are the same bytes.
        memset(batch, 0, sizeof(*batch));
        batch->context.sprite = placed->context;
        batch->interpolate_scanline = placed->interpolate_scanline;
        batch->flat_scanline = NULL;
        batch->triangles = 0;
        batch->checked = placed->checked;
        batch->vertex_size = (uint16_t)vertex_size;
        batch_offset = segment->size;
        segment->size += SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t));
    }
    const sr_3d_emit_t emit = { list, segment, backbuffer, &placed->context, placed->interpolate_scanline, batch_offset, placed->checked, (uint16_t)vertex_size, false, 0, 0 };
    sr_3d_emit_triangle(&emit, placed->corners[0], placed->corners[1], placed->corners[2]);
    sr_3d_emit_triangle(&emit, placed->corners[0], placed->corners[2], placed->corners[3]);
    if (list != NULL)
    {
        // A batch with no triangles is dropped; otherwise the next one starts aligned.
        const sr_3d_triangle_list_batch_t* batch = (const sr_3d_triangle_list_batch_t*)(segment->data + batch_offset);
        segment->size = batch->triangles == 0 ? batch_offset : SR_3D_TRIANGLE_LIST_ALIGN(segment->size);
    }
}

static bool sr_3d_sprite_place(sr_3d_sprite_placed_t* placed, const sr_3d_sprite_instance_t* instance, const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_transform_t* view, sr_fixed_t scale_x, sr_fixed_t scale_y, const sr_3d_fog_t* fog)
{
    return sr_3d_sprite_place_with(placed, instance, backbuffer, z_buffer, camera, view, scale_x, scale_y, fog, false);
}
static SR_NOINLINE bool sr_3d_sprite_place_orthographic(sr_3d_sprite_placed_t* placed, const sr_3d_sprite_instance_t* instance, const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_transform_t* view, sr_fixed_t scale_x, sr_fixed_t scale_y, const sr_3d_fog_t* fog)
{
    return sr_3d_sprite_place_with(placed, instance, backbuffer, z_buffer, camera, view, scale_x, scale_y, fog, true);
}

// Draws sprites (list NULL), or adds them to a segment of a list, in order.
static void sr_3d_emit_sprites(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, uint32_t count, const sr_3d_fog_t* fog)
{
    sr_3d_transform_t view;
    sr_3d_camera_view(&view, camera);
    const bool orthographic = sr_3d_camera_orthographic(camera);
    const sr_fixed_t scale_x = sr_3d_camera_scale_x(camera, orthographic);
    const sr_fixed_t scale_y = sr_3d_camera_scale_y(camera, orthographic);
    for (uint32_t i = 0; i < count; ++i)
    {
        sr_3d_sprite_placed_t placed;
        if (orthographic ? sr_3d_sprite_place_orthographic(&placed, &sprites[i], backbuffer, z_buffer, camera, &view, scale_x, scale_y, fog) :
            sr_3d_sprite_place(&placed, &sprites[i], backbuffer, z_buffer, camera, &view, scale_x, scale_y, fog))
        {
            sr_3d_emit_sprite(list, segment, backbuffer, &placed);
        }
    }
}

// What sr_3d_pick_sprite's scanline function is given, the placed sprite and the column picked,
// and what it finds: whether drawing draws a pixel there, and the texel in the image.
typedef struct
{
    const sr_3d_sprite_context_t* context;
    uint32_t format;                    // sr_3d_sprite_format's.
    int32_t column;
    bool drawn;
    int32_t texel_x;
    int32_t texel_y;
} sr_3d_sprite_pick_t;

// Finds whether a span of a sprite draws its pick's column, sampling the image as
// sr_3d_interpolate_scanline_sprite and sr_3d_sprite_pixels do (an sr_interpolate_scanline_t).
static void sr_3d_pick_sprite_scanline(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(y);
    SR_UNUSED(n);
    sr_3d_sprite_pick_t* pick = (sr_3d_sprite_pick_t*)data.ptr;
    if (pick->column < x || pick->column >= x + width) { return; }
    const sr_3d_sprite_context_t* context = pick->context;
    sr_fixed_t u;
    sr_fixed_t u_step;
    const int32_t v = sr_3d_sprite_span(context, width, a, a_step, &u, &u_step);
    // Drawing adds the step a pixel at a time, in 32 bits: the same sum.
    const int32_t texel = SR_FIXED_TO_INT32((sr_fixed_t)((uint32_t)u + (uint32_t)(pick->column - x) * (uint32_t)u_step));
    const uint8_t* buffer = context->buffer;
    bool drawn;
    if (pick->format == SR_3D_SPRITE_KEYED)
    {
        drawn = ((const sr_pixel_t*)(buffer + context->pitch * v))[texel] != context->color;
    }
    else if (pick->format == SR_3D_SPRITE_PIXMAP)
    {
        drawn = true;
    }
    else if (pick->format == SR_3D_SPRITE_ALPHA)
    {
        drawn = SR_ALPHA_TEXEL_ALPHA(((const sr_alpha_texel_t*)(buffer + context->pitch * v))[texel]) != 0;
    }
    else if (pick->format == SR_3D_SPRITE_BITMAP_LSB)
    {
        const uint8_t* row = buffer + context->pitch * v;
        drawn = ((row[texel >> 3] >> (texel & 7)) & 1u) != 0;
    }
    else
    {
        const uint32_t bit = (uint32_t)context->pitch * (uint32_t)v + (uint32_t)texel;
        drawn = (((uint32_t)buffer[bit >> 3] << (bit & 7)) & 0x80u) != 0;
    }
    pick->drawn = drawn;
    pick->texel_x = texel;
    pick->texel_y = v;
}

bool sr_3d_pick_sprite(const sr_3d_ray_t* ray, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprite, sr_3d_hit_t* hit)
{
    assert(ray != NULL);
    assert(camera != NULL);
    assert(sprite != NULL && sprite->sprite != NULL);
    assert(hit != NULL);
    sr_3d_transform_t view;
    sr_3d_camera_view(&view, camera);
    const bool orthographic = sr_3d_camera_orthographic(camera);
    const sr_fixed_t scale_x = sr_3d_camera_scale_x(camera, orthographic);
    const sr_fixed_t scale_y = sr_3d_camera_scale_y(camera, orthographic);

    // The sprite lies in the plane facing the camera at its position's depth: in view space,
    // where the ray's z is the position's.
    sr_fixed_t position[3];
    sr_3d_transform_point(position, &view, sprite->position);
    if (position[2] > -camera->projection.near) { return false; }
    sr_fixed_t origin[3];
    sr_fixed_t direction[3];
    sr_3d_transform_point(origin, &view, ray->origin);
    sr_3d_transform_direction(direction, &view, ray->direction);
    if (direction[2] == 0) { return false; }
    const int64_t t = (((int64_t)position[2] - origin[2]) * SR_FIXED_1) / direction[2];
    if (t < ray->near || t >= hit->t) { return false; }
    sr_fixed_t crossing[3] = { 0, 0, position[2] };
    for (int32_t i = 0; i < 2; ++i)
    {
        const int64_t c = origin[i] + ((t * direction[i]) >> SR_FIXED_SHIFT);
        if (c < INT32_MIN || c > INT32_MAX) { return false; }
        crossing[i] = (sr_fixed_t)c;
    }

    // The pixel whose centre is nearest the crossing, in the viewport.
    sr_fixed_t projected[3];
    sr_3d_camera_project_point(projected, camera, scale_x, scale_y, crossing, orthographic);
    const int32_t column = SR_FIXED_TO_INT32(projected[0] + SR_FIXED_HALF);
    const int32_t row = SR_FIXED_TO_INT32(projected[1] + SR_FIXED_HALF);
    int32_t columns = SR_FIXED_TO_INT32(2 * camera->half_width);
    const int32_t rows = SR_FIXED_TO_INT32(2 * camera->half_height);
    if (columns > INT16_MAX + 1) { columns = INT16_MAX + 1; }
    if (column < 0 || column >= columns || row < 0 || row >= rows || row > INT16_MAX) { return false; }

    // The sprite placed and drawn as a display draws it, through set-up triangles, into the
    // viewport's row: the whole row, as a span's ends set how its texels are kept inside the
    // frame (sr_3d_sprite_span). Nothing is written: the scanline function only samples.
    sr_backbuffer_t target;
    memset(&target, 0, sizeof(target));
    target.type = sr_backbuffer_type_pixmap;
    target.width = (uint16_t)columns;
    target.height = (uint16_t)(row + 1);
    target.scissor_x0 = 0;
    target.scissor_y0 = (int16_t)row;
    target.scissor_x1 = (int16_t)(columns - 1);
    target.scissor_y1 = (int16_t)row;
    sr_3d_sprite_placed_t placed;
    if (!(orthographic ? sr_3d_sprite_place_orthographic(&placed, sprite, &target, NULL, camera, &view, scale_x, scale_y, NULL) :
        sr_3d_sprite_place(&placed, sprite, &target, NULL, camera, &view, scale_x, scale_y, NULL))) { return false; }
    const sr_backbuffer_t* image = sprite->sprite->sheet->image;
    sr_3d_sprite_pick_t pick;
    memset(&pick, 0, sizeof(pick));
    pick.context = &placed.context;
    pick.format = sr_3d_sprite_format(image);
    pick.column = column;
    // Its two triangles, as sr_3d_emit_sprite emits them: they share an edge, so one at most
    // draws the pixel. A set-up triangle is its vertices and gradients: 4 + 4 + 2 * 2 values.
    const sr_fixed_t (*corners)[4] = placed.corners;
    const sr_fixed_t* triangles[2][3] = { { corners[0], corners[1], corners[2] }, { corners[0], corners[2], corners[3] } };
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_fixed_t triangle[12];
        if (sr_set_up_triangle(triangle, 4, triangles[i][0], triangles[i][1], triangles[i][2]))
        {
            sr_interpolate_set_up_triangle(&target, placed.checked, 4, triangle, &sr_3d_pick_sprite_scanline, (sr_handle_t){ .ptr = &pick });
        }
    }
    if (!pick.drawn) { return false; }

    hit->t = (sr_fixed_t)t;
    for (int32_t i = 0; i < 3; ++i)
    {
        hit->point[i] = (sr_fixed_t)(ray->origin[i] + ((t * ray->direction[i]) >> SR_FIXED_SHIFT));
        // View space's z, towards the camera, in world space: the camera's transform is rigid.
        hit->normal[i] = camera->transform.m[i][2];
        hit->vertices[i] = 0;
        hit->weights[i] = 0;
    }
    hit->submesh = 0;
    hit->triangle = 0;
    // In the whole frame, whatever part of it the image holds.
    const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sprite->sprite->sheet, sprite->frame);
    hit->texel[0] = (uint16_t)(pick.texel_x - rect.x + rect.offset_x);
    hit->texel[1] = (uint16_t)(pick.texel_y - rect.y + rect.offset_y);
    return true;
}

// sr_3d_draw_sprites into a backbuffer that records, without a list: what it records for each
// sprite.
typedef struct
{
    sr_3d_z_buffer_t* z_buffer;
    sr_3d_camera_t camera;
    sr_3d_sprite_instance_t sprite;
    const sr_3d_fog_t* fog;
    uint32_t version;                   // The recording's, which only grows, so that the bands it reaches are drawn every frame.
} sr_3d_draw_sprite_recorded_t;

// Draws a recorded sprite in a band (an sr_draw_callback_t).
static void sr_3d_draw_sprite_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const sr_3d_draw_sprite_recorded_t* recorded = (const sr_3d_draw_sprite_recorded_t*)data;
    sr_3d_emit_sprites(NULL, NULL, backbuffer, recorded->z_buffer, &recorded->camera, &recorded->sprite, 1, recorded->fog);
}

// Draws sprites without sr_3d_draw_mesh_list: at once, or into a backbuffer that records, each
// recorded and placed again in each band its rows reach.
static void sr_3d_draw_sprites_as_is(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, uint32_t count, const sr_3d_fog_t* fog)
{
    if (!sr_backbuffer_is_recording(backbuffer))
    {
        sr_3d_emit_sprites(NULL, NULL, backbuffer, z_buffer, camera, sprites, count, fog);
        return;
    }
    if (sr_scissor_is_empty(backbuffer)) { return; }
    sr_3d_transform_t view;
    sr_3d_camera_view(&view, camera);
    const bool orthographic = sr_3d_camera_orthographic(camera);
    const sr_fixed_t scale_x = sr_3d_camera_scale_x(camera, orthographic);
    const sr_fixed_t scale_y = sr_3d_camera_scale_y(camera, orthographic);
    for (uint32_t i = 0; i < count; ++i)
    {
        sr_3d_sprite_placed_t placed;
        if (!(orthographic ? sr_3d_sprite_place_orthographic(&placed, &sprites[i], backbuffer, z_buffer, camera, &view, scale_x, scale_y, fog) :
            sr_3d_sprite_place(&placed, &sprites[i], backbuffer, z_buffer, camera, &view, scale_x, scale_y, fog))) { continue; }
        sr_3d_draw_sprite_recorded_t recorded;
        memset(&recorded, 0, sizeof(recorded));
        recorded.z_buffer = z_buffer;
        memcpy(&recorded.camera, camera, sizeof(*camera));
        memcpy(&recorded.sprite, &sprites[i], sizeof(sprites[i]));
        recorded.fog = fog;
        recorded.version = backbuffer->version;
        sr_draw_callback(backbuffer, placed.first_row, placed.last_row, &sr_3d_draw_sprite_recorded, &recorded, sizeof(recorded));
        sr_3d_z_buffer_note_recorded(z_buffer, backbuffer);
    }
}

// sr_3d_draw_mesh into a backbuffer that records: what it records.
typedef struct
{
    sr_3d_z_buffer_t* z_buffer;
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    const sr_3d_mesh_t* mesh;
    bool replaced;                      // Whether every submesh is drawn with material, or with its own.
    sr_3d_material_t material;          // Copied, as it may be one the draw call copies (sr_3d_draw_mesh_args_t::materials).
    const sr_3d_fog_t* fog;
    sr_fixed_t fade;
    uint32_t submeshes;
    sr_3d_pose_t pose;
    sr_3d_transform_t model;
    uint32_t version;                   // The recording's, which only grows, so that the bands it reaches are drawn every frame: nothing recorded tells whether the triangles changed.
} sr_3d_draw_mesh_recorded_t;

// Renders a recorded mesh in a band (an sr_draw_callback_t).
static void sr_3d_draw_mesh_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const sr_3d_draw_mesh_recorded_t* recorded = (const sr_3d_draw_mesh_recorded_t*)data;
    sr_3d_draw_mesh_to(backbuffer, recorded->z_buffer, &recorded->camera, &recorded->lighting, recorded->mesh, &recorded->pose, &recorded->model, recorded->replaced ? &recorded->material : NULL, recorded->fog, recorded->fade, recorded->submeshes);
}

static void sr_3d_prepare_meshes_run(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run);

// The triangle list sr_3d_draw_mesh prepares meshes into for a backbuffer that records, one
// segment each, so that the bands it is replayed in draw them without each doing the geometry
// stage again. Like the scratch, it is shared by every call, allocated through the first call's
// sr_3d_allocator, grown and kept. pending counts the segments recorded whose last row hasn't
// been drawn yet: the list is emptied once it is 0, when the last of them has been drawn or by
// the next call when none was recorded.
static sr_3d_triangle_list_t* sr_3d_draw_mesh_list;
static uint32_t sr_3d_draw_mesh_pending;
// The batches recorded into sr_3d_draw_mesh_pending_backbuffer's recording whose last row hasn't
// been drawn, which sr_3d_draw_mesh_pending counts too, and that backbuffer's presents then:
// once it has presented, its recording is discarded, and a batch whose bands were all skipped
// never ran to count itself done.
static uint32_t sr_3d_draw_mesh_recorded_batches;
static const sr_backbuffer_t* sr_3d_draw_mesh_pending_backbuffer;
static uint32_t sr_3d_draw_mesh_pending_presents;

// Lets go of the recorded batches, keeping the rest of sr_3d_draw_mesh_pending (the queue's hold
// on what it prepared).
static void sr_3d_draw_mesh_release(void)
{
    assert(sr_3d_draw_mesh_pending >= sr_3d_draw_mesh_recorded_batches);
    sr_3d_draw_mesh_pending -= sr_3d_draw_mesh_recorded_batches;
    sr_3d_draw_mesh_recorded_batches = 0;
    // Now, as the next batches may be postponed and hold it before anything is added to it.
    if (sr_3d_draw_mesh_pending == 0 && sr_3d_draw_mesh_list != NULL) { sr_3d_triangle_list_clear(sr_3d_draw_mesh_list); }
}

// Lets go of the batches of a recording that has since been presented. The backbuffer they were
// recorded into still exists: while they are held, sr_3d_draw_mesh_deferred stays deferred into
// it, so that destroying it lets go of them first (sr_3d_draw_mesh_hold).
static void sr_3d_draw_mesh_pending_check(void)
{
    if (sr_3d_draw_mesh_recorded_batches > 0 && sr_3d_draw_mesh_pending_backbuffer->display->presents != sr_3d_draw_mesh_pending_presents)
    {
        sr_3d_draw_mesh_release();
    }
}

// A mesh drawn with other materials for some of its submeshes (sr_3d_draw_mesh_args_t::materials):
// a copy of it whose submeshes, copied after it, point to them, so that everything that prepares
// and draws a mesh takes it as any other. If it is drawn after the call returns, the materials are
// copied after the submeshes.
typedef struct
{
    sr_3d_mesh_t mesh;                  // First, so that its address is the copy's.
    const sr_3d_mesh_t* source;         // The mesh it was copied from.
} sr_3d_draw_mesh_copy_t;

// What the copies are allocated in: blocks that never move, as what is queued and prepared points
// into them, each at least twice the size of the one before. Like the scratch, they are shared by
// every call, allocated through its sr_3d_allocator and kept. They empty together, once nothing
// queued or prepared is still to be drawn.
typedef struct sr_3d_draw_mesh_copies_t
{
    struct sr_3d_draw_mesh_copies_t* next;
    size_t size;                        // In bytes, this header included.
    size_t used;
} sr_3d_draw_mesh_copies_t;

static sr_3d_draw_mesh_copies_t* sr_3d_draw_mesh_copies;

#define SR_3D_DRAW_MESH_COPIES_START SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_draw_mesh_copies_t))

// Room for a copy of bytes, a multiple of 8, or NULL if the blocks can't grow.
static uint8_t* sr_3d_draw_mesh_copies_room(size_t bytes, sr_allocator_t allocator)
{
    if (sr_3d_draw_mesh_queue.count == 0)
    {
        sr_3d_draw_mesh_pending_check();
        if (sr_3d_draw_mesh_pending == 0)
        {
            for (sr_3d_draw_mesh_copies_t* block = sr_3d_draw_mesh_copies; block != NULL; block = block->next) { block->used = SR_3D_DRAW_MESH_COPIES_START; }
        }
    }
    size_t size = 1024;
    sr_3d_draw_mesh_copies_t** end = &sr_3d_draw_mesh_copies;
    for (; *end != NULL; end = &(*end)->next)
    {
        sr_3d_draw_mesh_copies_t* block = *end;
        if (block->size - block->used >= bytes)
        {
            uint8_t* room = (uint8_t*)block + block->used;
            block->used += bytes;
            return room;
        }
        size = block->size * 2;
    }
    if (allocator.allocate == NULL) { return NULL; }
    if (size < SR_3D_DRAW_MESH_COPIES_START + bytes) { size = SR_3D_DRAW_MESH_COPIES_START + bytes; }
    sr_3d_draw_mesh_copies_t* block = (sr_3d_draw_mesh_copies_t*)allocator.allocate(allocator.data, size);
    if (block == NULL) { return NULL; }
    block->next = NULL;
    block->size = size;
    block->used = SR_3D_DRAW_MESH_COPIES_START + bytes;
    *end = block;
    return (uint8_t*)block + SR_3D_DRAW_MESH_COPIES_START;
}

// The block that holds a mesh, or NULL if it isn't a copy.
static sr_3d_draw_mesh_copies_t* sr_3d_draw_mesh_copies_of(const sr_3d_mesh_t* mesh)
{
    for (sr_3d_draw_mesh_copies_t* block = sr_3d_draw_mesh_copies; block != NULL; block = block->next)
    {
        const uintptr_t start = (uintptr_t)block;
        if ((uintptr_t)mesh >= start && (uintptr_t)mesh < start + block->used) { return block; }
    }
    return NULL;
}

// The copy that a mesh is, or NULL if it isn't one.
static const sr_3d_draw_mesh_copy_t* sr_3d_draw_mesh_copy_of(const sr_3d_mesh_t* mesh)
{
    return sr_3d_draw_mesh_copies_of(mesh) != NULL ? (const sr_3d_draw_mesh_copy_t*)mesh : NULL;
}

// The material a copy's submesh has in place of its mesh's, or NULL if it has its mesh's.
static const sr_3d_material_t* sr_3d_draw_mesh_copy_material(const sr_3d_draw_mesh_copy_t* copy, uint32_t submesh)
{
    const sr_3d_material_t* material = copy->mesh.submeshes[submesh].material;
    return material != copy->source->submeshes[submesh].material ? material : NULL;
}

// Whether a mesh's submesh at index is drawn with one of materials
// (sr_3d_draw_mesh_args_t::materials) in place of its own.
static bool sr_3d_draw_mesh_replaces(const sr_3d_mesh_t* mesh, const sr_3d_material_t* const* materials, uint32_t submeshes, uint32_t index)
{
    return materials[index] != NULL && mesh->submeshes[index].material != NULL && sr_3d_submesh_drawn(submeshes, index);
}

// Copies a mesh with count of its submeshes' materials replaced (sr_3d_draw_mesh_replaces), and
// with keep the materials too. NULL if there is no room.
static const sr_3d_draw_mesh_copy_t* sr_3d_draw_mesh_copy(const sr_3d_mesh_t* mesh, const sr_3d_material_t* const* materials, uint32_t submeshes, uint32_t count, bool keep, sr_allocator_t allocator)
{
    // At most SR_3D_MESH_MAX_SUBMESHES of each, so the sizes fit.
    const size_t submeshes_offset = SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_draw_mesh_copy_t));
    const size_t materials_offset = submeshes_offset + SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_submesh_t) * mesh->submeshes_count);
    const size_t bytes = materials_offset + (keep ? SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_material_t) * count) : 0);
    uint8_t* room = sr_3d_draw_mesh_copies_room(bytes, allocator);
    if (room == NULL) { return NULL; }
    sr_3d_draw_mesh_copy_t* copy = (sr_3d_draw_mesh_copy_t*)room;
    sr_3d_submesh_t* copied_submeshes = (sr_3d_submesh_t*)(room + submeshes_offset);
    sr_3d_material_t* copied_materials = (sr_3d_material_t*)(room + materials_offset);
    memcpy(&copy->mesh, mesh, sizeof(*mesh));
    memcpy(copied_submeshes, mesh->submeshes, sizeof(sr_3d_submesh_t) * mesh->submeshes_count);
    copy->mesh.submeshes = copied_submeshes;
    copy->source = mesh;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        if (!sr_3d_draw_mesh_replaces(mesh, materials, submeshes, i)) { continue; }
        copied_submeshes[i].material = materials[i];
        if (keep)
        {
            memcpy(copied_materials, materials[i], sizeof(*copied_materials));
            copied_submeshes[i].material = copied_materials++;
        }
    }
    return copy;
}

// What sr_3d_draw_mesh_deferred does for what is recorded into a display's backbuffer: lets go of
// its batches, and of the backbuffer (sr_3d_recording_backbuffer), when its recording is discarded
// (resized or destroyed) or has been presented, and otherwise, to draw, stays deferred into it.
static void sr_3d_draw_mesh_hold(sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode)
{
    bool held = false;
    if (sr_3d_draw_mesh_recorded_batches > 0 && sr_3d_draw_mesh_pending_backbuffer == backbuffer)
    {
        if (mode == sr_deferred_mode_discard) { sr_3d_draw_mesh_release(); }
        else { sr_3d_draw_mesh_pending_check(); }
        held = sr_3d_draw_mesh_recorded_batches > 0;
    }
    if (sr_3d_recording_backbuffer == backbuffer)
    {
        if (mode == sr_deferred_mode_discard || backbuffer->display->presents != sr_3d_recording_presents) { sr_3d_recording_backbuffer = NULL; }
        else { held = true; }
    }
    if (held && mode == sr_deferred_mode_draw) { sr_backbuffer_defer(backbuffer, &sr_3d_draw_mesh_deferred); }
}

// A batch recorded into a display's backbuffer by way of sr_3d_draw_mesh_list: segments of the
// list, or while they are postponed the meshes to prepare into it, when the first band that they
// reach is drawn.
typedef struct
{
    uint32_t first_segment;             // Its segments, once prepared: from first_segment to before end_segment (more than one a mesh when it was split).
    uint32_t end_segment;
    sr_run_parallel_t run;              // The threads to prepare it and draw its bands on, or NULL.
    bool postponed;                     // Not prepared yet. The fields below are set only for a batch recorded so.
    bool as_is;                         // The list had no room for it: each band draws its meshes as they are.
    int16_t scissor_x0;                 // The backbuffer's scissor when they were drawn.
    int16_t scissor_y0;
    int16_t scissor_x1;
    int16_t scissor_y1;
    sr_backbuffer_t* backbuffer;
    sr_3d_z_buffer_t* z_buffer;
    uint32_t first_instance;            // Its meshes, in sr_3d_draw_mesh_batches' instances.
    uint32_t instance_count;
    uint32_t lighting;                  // The first's lights, in its lightings.
    sr_3d_camera_t camera;
} sr_3d_draw_mesh_batch_t;

// The batches recorded, in order, and copies of what the postponed ones are prepared from, as the
// queue is filled again before the frame is presented. The arrays are grown as the queue's are, and
// emptied once no recorded batch is still to be drawn.
typedef struct
{
    sr_3d_draw_mesh_batch_t* batches;
    uint32_t count;
    size_t capacity;                    // In bytes.
    sr_3d_mesh_instance_t* instances;
    uint32_t instance_count;
    size_t instance_capacity;           // In bytes.
    sr_3d_draw_mesh_lighting_t* lightings;
    uint32_t lighting_count;
    size_t lighting_capacity;           // In bytes.
} sr_3d_draw_mesh_batches_t;

static sr_3d_draw_mesh_batches_t sr_3d_draw_mesh_batches;

// What a batch records. The same bytes in two frames draw the same pixels.
typedef struct
{
    uint32_t batch;                     // Its place in sr_3d_draw_mesh_batches.
    int32_t last_row;                   // The last row it draws in.
    uint32_t stamp;                     // 0, or for a batch without a hash of its inputs the backbuffer's version, nonzero, which has its bands drawn every frame.
    uint32_t inputs[2];                 // A hash of all that it is prepared and drawn from (sr_3d_draw_mesh_claim), but for the depth its z-buffer was cleared to:
    uint32_t source_serial;             // that depth's serial and version, or 0.
    uint32_t source_version;
} sr_3d_draw_mesh_prepared_t;

// The batches recorded into a display's backbuffer this frame and the last, in order: what each
// was prepared from and the rows it was recorded in. A batch whose inputs are those of the last
// frame's in its place reaches the same rows, so it is recorded without being prepared. The first
// SR_3D_DRAW_MESH_FRAME_BATCHES batches a frame; any after them are always prepared.
#define SR_3D_DRAW_MESH_FRAME_BATCHES 16
typedef struct
{
    uint32_t inputs[2];
    int16_t first_row;                  // None if the last is before the first.
    int16_t last_row;
    bool rows_known;                    // Whether it was recorded.
#ifndef NDEBUG
    uint32_t arrays[2];                 // A hash of its meshes' arrays, to check that they change with their serials.
#endif
} sr_3d_draw_mesh_frame_batch_t;

typedef struct
{
    uint32_t display;                   // The serial of the display they were recorded into, as one created later may have its address. 0 before the first.
    uint32_t presents;                  // Its presents as this frame's were recorded.
    uint32_t count;                     // This frame's, so far.
    uint32_t last_count;                // The last frame's, or 0 if that wasn't the frame before.
    sr_3d_draw_mesh_frame_batch_t batches[SR_3D_DRAW_MESH_FRAME_BATCHES];
    sr_3d_draw_mesh_frame_batch_t last_batches[SR_3D_DRAW_MESH_FRAME_BATCHES];
} sr_3d_draw_mesh_frame_t;

static sr_3d_draw_mesh_frame_t sr_3d_draw_mesh_frame;

// This frame's next batch recorded for the display, with nothing known of it, or NULL if there are
// too many. *last is the last frame's in its place, or NULL.
static sr_3d_draw_mesh_frame_batch_t* sr_3d_draw_mesh_frame_next(const sr_display_t* display, const sr_3d_draw_mesh_frame_batch_t** last)
{
    sr_3d_draw_mesh_frame_t* frame = &sr_3d_draw_mesh_frame;
    if (frame->display != display->serial || frame->presents != display->presents)
    {
        const bool next = frame->display == display->serial && display->presents == frame->presents + 1u;
        frame->last_count = next ? frame->count : 0;
        if (next) { memcpy(frame->last_batches, frame->batches, sizeof(frame->batches[0]) * frame->count); }
        frame->display = display->serial;
        frame->presents = display->presents;
        frame->count = 0;
    }
    const uint32_t k = frame->count;
    *last = k < frame->last_count ? &frame->last_batches[k] : NULL;
    if (k >= SR_3D_DRAW_MESH_FRAME_BATCHES) { return NULL; }
    frame->count = k + 1u;
    memset(&frame->batches[k], 0, sizeof(frame->batches[k]));
    return &frame->batches[k];
}

// Notes the rows that a batch of this frame with those inputs is recorded in.
static void sr_3d_draw_mesh_frame_rows(const sr_display_t* display, const uint32_t* inputs, int32_t first_row, int32_t last_row)
{
    sr_3d_draw_mesh_frame_t* frame = &sr_3d_draw_mesh_frame;
    if (frame->display != display->serial || frame->presents != display->presents) { return; }
    for (uint32_t k = 0; k < frame->count; ++k)
    {
        sr_3d_draw_mesh_frame_batch_t* batch = &frame->batches[k];
        // Two with the same inputs reach the same rows.
        if (batch->inputs[0] != inputs[0] || batch->inputs[1] != inputs[1]) { continue; }
        batch->first_row = (int16_t)first_row;
        batch->last_row = (int16_t)last_row;
        batch->rows_known = true;
    }
}

// Points count meshes from first on at their lights, the first's at index lighting.
static void sr_3d_draw_mesh_light(sr_3d_mesh_instance_t* instances, uint32_t first, uint32_t count, const sr_3d_draw_mesh_lighting_t* lightings, uint32_t lighting, uint32_t lighting_count)
{
    for (uint32_t i = first; i < first + count; ++i)
    {
        while (lighting + 1 < lighting_count && lightings[lighting + 1].first_instance <= i) { ++lighting; }
        instances[i].lighting = &lightings[lighting].lighting;
    }
}

static sr_3d_triangle_list_t* sr_3d_draw_mesh_list_ready(sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer, sr_run_parallel_t run);

// Prepares a postponed batch, as its recording is replayed.
static SR_NOINLINE void sr_3d_draw_mesh_prepare_postponed(sr_3d_draw_mesh_batch_t* batch)
{
    sr_3d_draw_mesh_batches_t* kept = &sr_3d_draw_mesh_batches;
    batch->postponed = false;
    sr_3d_draw_mesh_light(kept->instances, batch->first_instance, batch->instance_count, kept->lightings, batch->lighting, kept->lighting_count);
    // The recording's own scissor isn't read while it is replayed.
    sr_backbuffer_t* backbuffer = batch->backbuffer;
    const int16_t x0 = backbuffer->scissor_x0;
    const int16_t y0 = backbuffer->scissor_y0;
    const int16_t x1 = backbuffer->scissor_x1;
    const int16_t y1 = backbuffer->scissor_y1;
    backbuffer->scissor_x0 = batch->scissor_x0;
    backbuffer->scissor_y0 = batch->scissor_y0;
    backbuffer->scissor_x1 = batch->scissor_x1;
    backbuffer->scissor_y1 = batch->scissor_y1;
    sr_3d_triangle_list_t* list = sr_3d_draw_mesh_list_ready(backbuffer, batch->z_buffer, batch->run);
    if (list != NULL)
    {
        const sr_3d_mesh_instance_t* instances = &kept->instances[batch->first_instance];
        batch->first_segment = list->segment_count;
        SR_PROBE_BEGIN(prepare_postponed_meshes);
        sr_3d_prepare_meshes_run(list, backbuffer, batch->z_buffer, &batch->camera, instances->lighting, instances, batch->instance_count, batch->run);
        SR_PROBE_END(prepare_postponed_meshes);
        batch->end_segment = list->segment_count;
    }
    batch->as_is = list == NULL || batch->end_segment == batch->first_segment;
    backbuffer->scissor_x0 = x0;
    backbuffer->scissor_y0 = y0;
    backbuffer->scissor_x1 = x1;
    backbuffer->scissor_y1 = y1;
}

// Draws a recorded batch in a band (an sr_draw_callback_t), prepared first if it was postponed,
// emptying the list after the last batch's last row: the band's scissor is the one the batch was
// drawn with, clipped to the band, so it reaches that row in the last band only.
static void sr_3d_draw_mesh_prepared(sr_backbuffer_t* backbuffer, const void* data)
{
    const sr_3d_draw_mesh_prepared_t* prepared = (const sr_3d_draw_mesh_prepared_t*)data;
    assert(prepared->batch < sr_3d_draw_mesh_batches.count && sr_3d_draw_mesh_pending > 0);
    sr_3d_draw_mesh_batch_t* batch = &sr_3d_draw_mesh_batches.batches[prepared->batch];
    if (batch->postponed) { sr_3d_draw_mesh_prepare_postponed(batch); }
    if (batch->as_is)
    {
        for (uint32_t i = 0; i < batch->instance_count; ++i)
        {
            const sr_3d_mesh_instance_t* instance = &sr_3d_draw_mesh_batches.instances[batch->first_instance + i];
            sr_3d_draw_mesh_to(backbuffer, batch->z_buffer, &batch->camera, instance->lighting, instance->mesh, &instance->pose, &instance->model, instance->material, instance->fog, instance->fade, instance->submeshes);
        }
    }
    else
    {
        assert(sr_3d_draw_mesh_list != NULL && batch->end_segment <= sr_3d_draw_mesh_list->segment_count);
        sr_3d_triangle_list_draw_rows(sr_3d_draw_mesh_list, backbuffer, batch->first_segment, batch->end_segment, batch->run);
    }
    if (backbuffer->scissor_y1 < prepared->last_row) { return; }
    assert(sr_3d_draw_mesh_recorded_batches > 0);
    --sr_3d_draw_mesh_recorded_batches;
    if (--sr_3d_draw_mesh_pending == 0 && sr_3d_draw_mesh_list != NULL) { sr_3d_triangle_list_clear(sr_3d_draw_mesh_list); }
}

// Whether sr_3d_draw_mesh prepares meshes into its list: not in the builds whose debug overlays
// sr_3d_draw_mesh_to draws, which draw each mesh as it is.
#define SR_3D_DRAW_MESH_LISTS (!(SR_3D_DEBUG_STRIPS || SR_3D_DEBUG_VERTICES || SR_3D_DEBUG_CLIP))

// sr_3d_draw_mesh_list, ready to add to for drawing into the backbuffer on run's threads (or the
// calling one, run NULL): made from sr_3d_allocator(), or emptied if nothing still to be drawn
// holds it. NULL if it can't be made, or holds what another banded display of another size has
// still to draw.
static sr_3d_triangle_list_t* sr_3d_draw_mesh_list_ready(sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer, sr_run_parallel_t run)
{
    if (sr_3d_draw_mesh_list == NULL)
    {
        const sr_allocator_t allocator = sr_3d_allocator(backbuffer, z_buffer);
        if (allocator.allocate == NULL) { return NULL; }
        sr_3d_draw_mesh_list = sr_3d_triangle_list_create(allocator, 1);
        if (sr_3d_draw_mesh_list == NULL) { return NULL; }
        sr_3d_draw_mesh_list->draw_mesh = true;
    }
    sr_3d_draw_mesh_pending_check();
    sr_3d_triangle_list_t* list = sr_3d_draw_mesh_list;
    // Nothing recorded is still to be drawn, so what the list holds is done with: segments of
    // meshes that drew nothing, or of earlier frames.
    if (sr_3d_draw_mesh_pending == 0) { sr_3d_triangle_list_clear(list); }
    // A list being started is banded for the threads it has, if any; a mesh drawn on other
    // threads after it draws in its bands all the same.
    if (list->segment_count == 0)
    {
        uint32_t threads = 1;
        if (run != NULL)
        {
            const sr_display_t* display = backbuffer->display;
            threads = display != NULL && display->run == run && display->run_threads > 0 ? display->run_threads : 2;
        }
        // No more than a region has rows: the rest would be empty, and regions of few rows are many.
        const uint32_t rows = (uint32_t)sr_backbuffer_band_rows(backbuffer);
        uint32_t bands = threads > 1 ? threads * SR_3D_DRAW_MESH_BANDS_PER_THREAD : 1;
        if (bands > rows) { bands = rows; }
        list->bands = (uint16_t)(bands > 0 ? bands : 1);
    }
    // The list is banded over the rows of the backbuffer it was started with. Another banded
    // display's of another size, while this one's are still to be drawn, records its meshes
    // as they are.
    if (list->segment_count > 0 && (list->band_rows != (int16_t)backbuffer->height || list->region_rows != (int16_t)sr_backbuffer_band_rows(backbuffer))) { return NULL; }
    return list;
}

static void* sr_3d_draw_mesh_queue_grow(void* items, size_t* capacity, size_t size, uint32_t used, uint32_t count, uint32_t minimum);

// Makes room for count more batches in sr_3d_draw_mesh_batches, emptying it first if nothing
// recorded is still to be drawn. Returns false if it can't.
static bool sr_3d_draw_mesh_batches_room(sr_backbuffer_t* backbuffer, uint32_t count)
{
    sr_3d_draw_mesh_batches_t* kept = &sr_3d_draw_mesh_batches;
    sr_3d_draw_mesh_pending_check();
    if (sr_3d_draw_mesh_recorded_batches == 0) { kept->count = kept->instance_count = kept->lighting_count = 0; }
    if (sr_3d_draw_mesh_queue.allocator.allocate == NULL) { sr_3d_draw_mesh_queue.allocator = backbuffer->display->allocator; }
    void* batches = sr_3d_draw_mesh_queue_grow(kept->batches, &kept->capacity, sizeof(*kept->batches), kept->count, count, 4);
    if (batches == NULL) { return false; }
    kept->batches = (sr_3d_draw_mesh_batch_t*)batches;
    return true;
}

// Prepares meshes into sr_3d_draw_mesh_list on run's threads (or the calling one, run NULL), in
// one sr_3d_prepare_meshes run, after what it holds: from segment *first_segment on. Returns
// false, having prepared nothing, if the list has no room for them.
static bool sr_3d_draw_mesh_add(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run, uint32_t* first_segment)
{
    if (sr_backbuffer_is_recording(backbuffer) && !sr_3d_draw_mesh_batches_room(backbuffer, 1)) { return false; }
    sr_3d_triangle_list_t* list = sr_3d_draw_mesh_list_ready(backbuffer, z_buffer, run);
    if (list == NULL) { return false; }
    // A segment for each instance, which a big mesh on threads splits into parts, each a segment
    // of its own.
    *first_segment = list->segment_count;
    SR_PROBE_BEGIN(prepare_meshes);
    sr_3d_prepare_meshes_run(list, backbuffer, z_buffer, camera, lighting, instances, count, run);
    SR_PROBE_END(prepare_meshes);
    return list->segment_count != *first_segment;
}

// The batch to fill in at the end of sr_3d_draw_mesh_batches, zeroed but not counted until
// sr_3d_draw_mesh_record, or NULL if there is no room.
static sr_3d_draw_mesh_batch_t* sr_3d_draw_mesh_batch_next(sr_backbuffer_t* backbuffer)
{
    if (!sr_3d_draw_mesh_batches_room(backbuffer, 1)) { return NULL; }
    sr_3d_draw_mesh_batch_t* batch = &sr_3d_draw_mesh_batches.batches[sr_3d_draw_mesh_batches.count];
    memset(batch, 0, sizeof(*batch));
    return batch;
}

// Records drawing the batch that sr_3d_draw_mesh_batch_next returned, now filled in, in the rows it
// reaches. first is the group that leads it, or NULL for none.
static void sr_3d_draw_mesh_record(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_draw_mesh_group_t* first, int32_t first_row, int32_t last_row)
{
    // Zeroed, padding and all, so that the same batch records the same bytes.
    sr_3d_draw_mesh_prepared_t prepared;
    memset(&prepared, 0, sizeof(prepared));
    prepared.batch = sr_3d_draw_mesh_batches.count;
    prepared.last_row = last_row;
    // Deferred into the backbuffer while it holds the batch, so that sr_3d_draw_mesh_hold hears
    // when its recording goes. Its bands may be skipped only if it can hear.
    const bool held = sr_backbuffer_defer(backbuffer, &sr_3d_draw_mesh_deferred);
    if (first != NULL && first->claimed && held)
    {
        prepared.inputs[0] = first->inputs[0];
        prepared.inputs[1] = first->inputs[1];
    }
    else { prepared.stamp = backbuffer->version != 0 ? backbuffer->version : 1u; }
    if (z_buffer != NULL && z_buffer->source != NULL && !z_buffer->source_covered)
    {
        prepared.source_serial = z_buffer->source->serial;
        prepared.source_version = z_buffer->source->version;
    }
    if (!sr_draw_callback(backbuffer, (int16_t)first_row, (int16_t)last_row, &sr_3d_draw_mesh_prepared, &prepared, sizeof(prepared))) { return; }
    ++sr_3d_draw_mesh_batches.count;
    ++sr_3d_draw_mesh_pending;
    ++sr_3d_draw_mesh_recorded_batches;
    sr_3d_draw_mesh_pending_backbuffer = backbuffer;
    sr_3d_draw_mesh_pending_presents = backbuffer->display->presents;
    sr_3d_z_buffer_note_recorded(z_buffer, backbuffer);
}

// Draws the segments of sr_3d_draw_mesh_list from first_segment to before end_segment on run's
// threads (or the calling one, run NULL), or into a backbuffer that records, records drawing
// them in the rows they reach. With a clear, clears the backbuffer within its scissor first:
// drawn now in bands that cover the scissor, each band clears its rows on its thread. z_buffer is
// the one they were prepared with, or NULL. first is the group that leads them, or NULL for none.
static void sr_3d_draw_mesh_segments(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, uint32_t first_segment, uint32_t end_segment, sr_run_parallel_t run, const sr_3d_clear_args_t* clear, const sr_3d_draw_mesh_group_t* first)
{
    sr_3d_triangle_list_t* list = sr_3d_draw_mesh_list;
    assert(list != NULL && end_segment <= list->segment_count);

    if (clear != NULL)
    {
        // Shared between the threads, and each band's rows still in the cache as its triangles
        // are drawn: on the T-Display-S3-AMOLED's two cores, sr_3d_clear added 138 us to a
        // whole frame of test_3d_scene rather than 387. A recording replays its clear band by
        // band already.
        const int32_t list_last_row = list->band_y0 + list->band_rows - 1;
        if (!sr_backbuffer_is_recording(backbuffer) && !sr_scissor_is_empty(backbuffer) &&
            list->band_y0 <= backbuffer->scissor_y0 && list_last_row >= backbuffer->scissor_y1 && sr_3d_triangle_list_sort(list))
        {
            sr_3d_triangle_list_draw_bands(list, backbuffer, sr_3d_triangle_list_band_of(list, backbuffer->scissor_y0), sr_3d_triangle_list_band_of(list, backbuffer->scissor_y1), first_segment, end_segment, run, clear);
            if (sr_3d_draw_mesh_pending == 0) { sr_3d_triangle_list_clear(list); }
            return;
        }
        sr_3d_clear_backbuffer(backbuffer, clear);
    }

    // The rows of the bands its triangles are in, within the scissor: none if it has none, every
    // one if a segment's aren't filed under bands (a list of one band) or it clears the z-buffer.
    bool drawn = false;
    bool every = false;
    uint32_t first_band = UINT32_MAX;
    uint32_t last_band = 0;
    for (uint32_t s = first_segment; s < end_segment; ++s)
    {
        const sr_3d_triangle_list_segment_t* segment = &list->segments[s];
        if (segment->clears != NULL) { drawn = every = true; }
        if (segment->size == 0) { continue; }
        drawn = true;
        if (segment->entry_count == 0) { every = true; }
        for (size_t i = 0; i < segment->entry_count; ++i)
        {
            if (segment->entries[i].first < first_band) { first_band = segment->entries[i].first; }
            if (segment->entries[i].last > last_band) { last_band = segment->entries[i].last; }
        }
    }
    int32_t top = drawn ? backbuffer->scissor_y0 : 0;
    int32_t bottom = drawn ? backbuffer->scissor_y1 : -1;
    if (drawn && !every)
    {
        const int32_t band_top = sr_3d_triangle_list_band_top(list, first_band);
        const int32_t band_bottom = sr_3d_triangle_list_band_top(list, last_band + 1u) - 1;
        if (band_top > top) { top = band_top; }
        if (band_bottom < bottom) { bottom = band_bottom; }
    }
    const bool recording = sr_backbuffer_is_recording(backbuffer);
    if (recording && first != NULL && first->claimed) { sr_3d_draw_mesh_frame_rows(backbuffer->display, first->inputs, top, bottom); }
    if (top > bottom) { return; }

    if (!recording)
    {
        // Drawn now, then let go of unless a recording, or the queue, still has some of the list
        // to draw.
        sr_3d_triangle_list_draw_rows(list, backbuffer, first_segment, end_segment, run);
        if (sr_3d_draw_mesh_pending == 0) { sr_3d_triangle_list_clear(list); }
        return;
    }
    sr_3d_draw_mesh_batch_t* batch = sr_3d_draw_mesh_batch_next(backbuffer);
    assert(batch != NULL);
    if (batch == NULL) { return; }
    batch->first_segment = first_segment;
    batch->end_segment = end_segment;
    batch->run = run;
    sr_3d_draw_mesh_record(backbuffer, z_buffer, first, top, bottom);
}

// Prepares meshes into sr_3d_draw_mesh_list, then draws them, or records drawing them. Returns
// false, having drawn and recorded nothing, if the list has no room for them: the meshes are
// then drawn as they are.
static bool sr_3d_draw_mesh_prepare(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run)
{
    uint32_t first_segment;
    if (!sr_3d_draw_mesh_add(backbuffer, z_buffer, camera, lighting, instances, count, run, &first_segment)) { return false; }
    sr_3d_draw_mesh_segments(backbuffer, z_buffer, first_segment, sr_3d_draw_mesh_list->segment_count, run, NULL, NULL);
    return true;
}

// Prepares sprites into a segment of sr_3d_draw_mesh_list of their own, after what it holds:
// segment *first_segment. Returns false, having prepared nothing, if the list has no room for
// them.
static bool sr_3d_draw_sprites_add(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, uint32_t count, const sr_3d_fog_t* fog, sr_run_parallel_t run, uint32_t* first_segment)
{
    if (sr_backbuffer_is_recording(backbuffer) && !sr_3d_draw_mesh_batches_room(backbuffer, 1)) { return false; }
    sr_3d_triangle_list_t* list = sr_3d_draw_mesh_list_ready(backbuffer, z_buffer, run);
    if (list == NULL) { return false; }
    *first_segment = list->segment_count;
    sr_3d_triangle_list_segment_t* segment = sr_3d_triangle_list_add_segments(list, backbuffer, z_buffer, 1);
    if (segment == NULL) { return false; }
    sr_3d_emit_sprites(list, segment, backbuffer, z_buffer, camera, sprites, count, fog);
    return true;
}

static void sr_3d_draw_mesh_parts_as_is(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* const* materials, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes);

// Draws a mesh as it is, without sr_3d_draw_mesh_list: at once, or into a backbuffer that
// records, recorded and transformed again in each band its bounding box reaches.
static void sr_3d_draw_mesh_as_is(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    if (sr_backbuffer_is_recording(backbuffer))
    {
        // A copy may be gone by the time the recording is drawn, so it is recorded as its mesh.
        const sr_3d_draw_mesh_copy_t* copy = sr_3d_draw_mesh_copy_of(mesh);
        if (copy != NULL)
        {
            const sr_3d_material_t* materials[SR_3D_MESH_MAX_SUBMESHES];
            for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { materials[i] = sr_3d_draw_mesh_copy_material(copy, i); }
            sr_3d_draw_mesh_parts_as_is(backbuffer, z_buffer, camera, lighting, copy->source, pose, model, materials, fog, fade, submeshes);
            return;
        }
        sr_3d_draw_mesh_recorded_t recorded;
        recorded.z_buffer = z_buffer;
        memcpy(&recorded.camera, camera, sizeof(*camera));
        sr_3d_lighting_copy(&recorded.lighting, lighting);
        recorded.mesh = mesh;
        recorded.replaced = material != NULL;
        memset(&recorded.material, 0, sizeof(recorded.material));
        if (material != NULL) { recorded.material = *material; }
        recorded.fog = fog;
        recorded.fade = fade;
        recorded.submeshes = submeshes;
        // A NULL pose is the first frame, as a zeroed one is.
        memset(&recorded.pose, 0, sizeof(recorded.pose));
        if (pose != NULL) { recorded.pose = *pose; }
        recorded.model = *model;
        recorded.version = backbuffer->version;
        // Only into the bands of the rows its bounding box can reach, if any.
        int32_t first_row;
        int32_t last_row;
        if (sr_scissor_is_empty(backbuffer) || !sr_3d_rows(mesh, camera, backbuffer, model, &first_row, &last_row)) { return; }
        sr_draw_callback(backbuffer, (int16_t)first_row, (int16_t)last_row, &sr_3d_draw_mesh_recorded, &recorded, sizeof(recorded));
        sr_3d_z_buffer_note_recorded(z_buffer, backbuffer);
        return;
    }
    sr_3d_draw_mesh_to(backbuffer, z_buffer, camera, lighting, mesh, pose, model, material, fog, fade, submeshes);
}

// Draws a mesh with materials for some of its submeshes (sr_3d_draw_mesh_args_t::materials) as it
// is, without copying it: in order, each of those submeshes in a draw of its own, and those
// between them together.
static void sr_3d_draw_mesh_parts_as_is(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* const* materials, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    uint32_t own = 0;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        if (mesh->submeshes[i].material == NULL || !sr_3d_submesh_drawn(submeshes, i)) { continue; }
        if (materials[i] == NULL)
        {
            own |= 1u << i;
            continue;
        }
        if (own != 0) { sr_3d_draw_mesh_as_is(backbuffer, z_buffer, camera, lighting, mesh, pose, model, NULL, fog, fade, own); }
        own = 0;
        sr_3d_draw_mesh_as_is(backbuffer, z_buffer, camera, lighting, mesh, pose, model, materials[i], fog, fade, 1u << i);
    }
    if (own != 0) { sr_3d_draw_mesh_as_is(backbuffer, z_buffer, camera, lighting, mesh, pose, model, NULL, fog, fade, own); }
}

// Swaps the backbuffer's scissor with the one the queue's meshes were drawn with: a second call
// swaps them back.
static void sr_3d_draw_mesh_swap_scissor(sr_backbuffer_t* backbuffer, sr_3d_draw_mesh_queue_t* queue)
{
    const int16_t x0 = backbuffer->scissor_x0;
    const int16_t y0 = backbuffer->scissor_y0;
    const int16_t x1 = backbuffer->scissor_x1;
    const int16_t y1 = backbuffer->scissor_y1;
    backbuffer->scissor_x0 = queue->scissor_x0;
    backbuffer->scissor_y0 = queue->scissor_y0;
    backbuffer->scissor_x1 = queue->scissor_x1;
    backbuffer->scissor_y1 = queue->scissor_y1;
    queue->scissor_x0 = x0;
    queue->scissor_y0 = y0;
    queue->scissor_x1 = x1;
    queue->scissor_y1 = y1;
}

// Points a group's meshes at their lights, now that the queue's lightings no longer move.
static void sr_3d_draw_mesh_light_group(const sr_3d_draw_mesh_queue_t* queue, const sr_3d_draw_mesh_group_t* group)
{
    sr_3d_draw_mesh_light(queue->instances, group->first, group->count, queue->lightings, group->lighting, queue->lighting_count);
}

// Prepares a group of what is queued into sr_3d_draw_mesh_list (sr_3d_draw_mesh_add or
// sr_3d_draw_sprites_add), from segment *first_segment on.
static bool sr_3d_draw_mesh_add_group(sr_backbuffer_t* backbuffer, const sr_3d_draw_mesh_queue_t* queue, const sr_3d_draw_mesh_group_t* group, uint32_t* first_segment)
{
    if (group->sprites)
    {
        return sr_3d_draw_sprites_add(backbuffer, queue->z_buffer, &group->camera, &queue->sprites[group->first], group->count, group->fog, queue->run, first_segment);
    }
    sr_3d_draw_mesh_light_group(queue, group);
    return sr_3d_draw_mesh_add(backbuffer, queue->z_buffer, &group->camera, &queue->lightings[group->lighting].lighting, &queue->instances[group->first], group->count, queue->run, first_segment);
}

// Whether two of the queue's groups have the same camera, ambient and directional lights.
static bool sr_3d_draw_mesh_groups_alike(const sr_3d_draw_mesh_queue_t* queue, const sr_3d_draw_mesh_group_t* a, const sr_3d_draw_mesh_group_t* b)
{
    if (memcmp(&a->camera, &b->camera, sizeof(a->camera)) != 0) { return false; }
    if (a->lighting == b->lighting) { return true; }
    return a->lighting != SR_3D_DRAW_MESH_UNLIT && b->lighting != SR_3D_DRAW_MESH_UNLIT &&
        sr_3d_lighting_alike(&queue->lightings[a->lighting].lighting, &queue->lightings[b->lighting].lighting, false);
}

// The end of the batch that starts with the queue's group at first, of the groups before end: those
// with its camera, ambient and directional lights, up to a clear of the z-buffer alone. A
// recording takes each as a batch of its own, so that one that moves doesn't have the bands that
// only the others reach drawn again.
static uint32_t sr_3d_draw_mesh_batch_end(const sr_3d_draw_mesh_queue_t* queue, uint32_t first, uint32_t end)
{
    uint32_t g = first + 1u;
    while (g < end && !queue->groups[g].clears_depth && sr_3d_draw_mesh_groups_alike(queue, &queue->groups[g - 1u], &queue->groups[g])) { ++g; }
    return g;
}

// Adds what a group of sprites is prepared and drawn from to a hash, field by field, as their
// structs can hold padding.
static void sr_3d_draw_mesh_hash_sprites(uint32_t* hash, const sr_3d_sprite_instance_t* sprites, uint32_t count, const sr_3d_fog_t* fog)
{
    sr_3d_hash_fog(hash, fog);
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_3d_sprite_t* sprite = sprites[i].sprite;
        const sr_sprite_sheet_t* sheet = sprite->sheet;
        const sr_backbuffer_t* image = sheet->image;
        // The frame drawn, whichever way its sheet lays it out: a grid, a table or the image's scissor.
        const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, sprites[i].frame);
        int16_t frame_w;
        int16_t frame_h;
        sr_sprite_sheet_frame_size(sheet, &frame_w, &frame_h);
        const uint32_t words[7] = {
            (uint32_t)sprites[i].flags | ((uint32_t)sprites[i].fade << 8),
            (uint32_t)sprite->anchor | ((uint32_t)sprite->compositing << 8),
            (uint32_t)sprite->color,
            (uint32_t)(uint16_t)frame_w | ((uint32_t)(uint16_t)frame_h << 16),
            (uint32_t)(uint16_t)rect.x | ((uint32_t)(uint16_t)rect.y << 16),
            (uint32_t)(uint16_t)rect.w | ((uint32_t)(uint16_t)rect.h << 16),
            (uint32_t)(uint16_t)rect.offset_x | ((uint32_t)(uint16_t)rect.offset_y << 16),
        };
        sr_3d_hash_words(hash, words, sizeof(words));
        sr_3d_hash_words(hash, sprites[i].position, sizeof(sprites[i].position));
        sr_3d_hash_words(hash, sprites[i].scale, sizeof(sprites[i].scale));
        sr_3d_hash_words(hash, sprite->size, sizeof(sprite->size));
        sr_3d_hash_words(hash, &sheet->image, sizeof(sheet->image));
        sr_3d_hash_image(hash, image);
    }
}

// Adds what a group's meshes, pointed at their lights, are prepared and drawn from to a hash.
static void sr_3d_draw_mesh_hash_meshes(uint32_t* hash, const sr_3d_mesh_instance_t* instances, uint32_t count)
{
    const sr_3d_lighting_t* lighting = NULL;
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_3d_mesh_instance_t* instance = &instances[i];
        // Meshes in a row mostly share their lights, and often their mesh and materials.
        const bool relit = instance->lighting != lighting;
        const bool repeats = i > 0 && instance->mesh == instance[-1].mesh && instance->material == instance[-1].material &&
            instance->submeshes == instance[-1].submeshes && instance->fog == instance[-1].fog;
        const uint32_t words[3] = { (uint32_t)relit | ((uint32_t)repeats << 1), (uint32_t)instance->fade, instance->submeshes };
        sr_3d_hash_words(hash, words, sizeof(words));
        sr_3d_hash_words(hash, &instance->model, sizeof(instance->model));
        sr_3d_hash_words(hash, &instance->pose, sizeof(instance->pose));
        if (relit) { sr_3d_hash_lighting(hash, instance->lighting); }
        lighting = instance->lighting;
        if (repeats) { continue; }
        sr_3d_hash_fog(hash, instance->fog);
        // One with materials of its own is its mesh and what they hold, wherever it was copied to.
        const sr_3d_draw_mesh_copy_t* copy = sr_3d_draw_mesh_copy_of(instance->mesh);
        sr_3d_hash_mesh(hash, copy != NULL ? copy->source : instance->mesh);
        if (instance->material != NULL)
        {
            sr_3d_hash_material(hash, instance->material);
            continue;
        }
        for (uint32_t m = 0; m < instance->mesh->submeshes_count; ++m)
        {
            if (sr_3d_submesh_drawn(instance->submeshes, m)) { sr_3d_hash_material(hash, instance->mesh->submeshes[m].material); }
        }
    }
}

// Hashes all that a batch of the queue's groups, from first to before end, is prepared and drawn
// from into its first, for a backbuffer that records, whose scissor is the queue's. If it is the
// last frame's batch in its place, and has no sprites, which cost little to prepare, it is
// postponed. Anything new that preparing or drawing a batch reads goes into the hash, or a
// changed band is skipped.
static void sr_3d_draw_mesh_claim(const sr_backbuffer_t* backbuffer, sr_3d_draw_mesh_queue_t* queue, uint32_t first, uint32_t end)
{
    sr_3d_draw_mesh_group_t* leader = &queue->groups[first];
    uint32_t inputs[2] = { 0x811c9dc5u, 0x9e3779b9u };
    const uint32_t target[3] = {
        (uint32_t)backbuffer->width | ((uint32_t)backbuffer->height << 16),
        (uint32_t)(uint16_t)backbuffer->scissor_x0 | ((uint32_t)(uint16_t)backbuffer->scissor_y0 << 16),
        (uint32_t)(uint16_t)backbuffer->scissor_x1 | ((uint32_t)(uint16_t)backbuffer->scissor_y1 << 16),
    };
    sr_3d_hash_words(inputs, target, sizeof(target));
    sr_3d_hash_words(inputs, &queue->z_buffer, sizeof(queue->z_buffer));
    sr_3d_hash_words(inputs, &queue->run, sizeof(queue->run));
    sr_3d_hash_words(inputs, &leader->camera, sizeof(leader->camera));
    bool sprites = false;
    for (uint32_t g = first; g < end; ++g)
    {
        const sr_3d_draw_mesh_group_t* group = &queue->groups[g];
        const uint32_t words[2] = { group->sprites, group->count };
        sr_3d_hash_words(inputs, words, sizeof(words));
        if (group->sprites)
        {
            sprites = true;
            sr_3d_draw_mesh_hash_sprites(inputs, &queue->sprites[group->first], group->count, group->fog);
            continue;
        }
        sr_3d_draw_mesh_light_group(queue, group);
        sr_3d_draw_mesh_hash_meshes(inputs, &queue->instances[group->first], group->count);
    }
    leader->claimed = true;
    leader->postponed = false;
    leader->inputs[0] = inputs[0];
    leader->inputs[1] = inputs[1];

    const sr_3d_draw_mesh_frame_batch_t* last;
    sr_3d_draw_mesh_frame_batch_t* batch = sr_3d_draw_mesh_frame_next(backbuffer->display, &last);
    if (batch == NULL) { return; }
    batch->inputs[0] = inputs[0];
    batch->inputs[1] = inputs[1];
    const bool still = last != NULL && last->inputs[0] == inputs[0] && last->inputs[1] == inputs[1];
#ifndef NDEBUG
    for (uint32_t g = first; g < end; ++g)
    {
        const sr_3d_draw_mesh_group_t* group = &queue->groups[g];
        for (uint32_t i = group->first; !group->sprites && i < group->first + group->count; ++i)
        {
            if (i == group->first || queue->instances[i].mesh != queue->instances[i - 1].mesh) { sr_3d_hash_mesh_arrays(batch->arrays, queue->instances[i].mesh); }
        }
    }
    // A mesh's arrays were changed without sr_3d_mesh_identify(), so its old pixels would stay.
    assert(!still || (last->arrays[0] == batch->arrays[0] && last->arrays[1] == batch->arrays[1]));
#endif
    if (!still || !last->rows_known || sprites) { return; }
    leader->postponed = true;
    leader->first_row = batch->first_row = last->first_row;
    leader->last_row = batch->last_row = last->last_row;
    batch->rows_known = true;
}

// Records drawing a postponed batch of the queue's groups, from first to before end, in the rows it
// was recorded in last frame, with copies of its meshes and lights to prepare it from. With a
// clear, clears the backbuffer first. Returns false, having done nothing, if there is no room.
static bool sr_3d_draw_mesh_postpone(sr_backbuffer_t* backbuffer, sr_3d_draw_mesh_queue_t* queue, uint32_t first, uint32_t end, const sr_3d_clear_args_t* clear)
{
    const sr_3d_draw_mesh_group_t* leader = &queue->groups[first];
    if (leader->first_row > leader->last_row)
    {
        if (clear != NULL) { sr_3d_clear_backbuffer(backbuffer, clear); }
        return true;
    }
    sr_3d_draw_mesh_batches_t* kept = &sr_3d_draw_mesh_batches;
    sr_3d_draw_mesh_batch_t* batch = sr_3d_draw_mesh_batch_next(backbuffer);
    if (batch == NULL) { return false; }
    // Groups of meshes in a row have their meshes in a row, and their lights.
    const uint32_t first_instance = leader->first;
    const uint32_t end_instance = queue->groups[end - 1u].first + queue->groups[end - 1u].count;
    uint32_t end_lighting = leader->lighting + 1u;
    while (end_lighting < queue->lighting_count && queue->lightings[end_lighting].first_instance < end_instance) { ++end_lighting; }
    const uint32_t instance_count = end_instance - first_instance;
    const uint32_t lighting_count = end_lighting - leader->lighting;
    void* instances = sr_3d_draw_mesh_queue_grow(kept->instances, &kept->instance_capacity, sizeof(*kept->instances), kept->instance_count, instance_count, 8);
    if (instances == NULL) { return false; }
    kept->instances = (sr_3d_mesh_instance_t*)instances;
    void* lightings = sr_3d_draw_mesh_queue_grow(kept->lightings, &kept->lighting_capacity, sizeof(*kept->lightings), kept->lighting_count, lighting_count, 2);
    if (lightings == NULL) { return false; }
    kept->lightings = (sr_3d_draw_mesh_lighting_t*)lightings;
    if (clear != NULL) { sr_3d_clear_backbuffer(backbuffer, clear); }

    batch->run = queue->run;
    batch->postponed = true;
    batch->scissor_x0 = backbuffer->scissor_x0;
    batch->scissor_y0 = backbuffer->scissor_y0;
    batch->scissor_x1 = backbuffer->scissor_x1;
    batch->scissor_y1 = backbuffer->scissor_y1;
    batch->backbuffer = backbuffer;
    batch->z_buffer = queue->z_buffer;
    batch->camera = leader->camera;
    batch->first_instance = kept->instance_count;
    batch->instance_count = instance_count;
    batch->lighting = kept->lighting_count;
    memcpy(&kept->instances[kept->instance_count], &queue->instances[first_instance], sizeof(*kept->instances) * instance_count);
    for (uint32_t i = 0; i < lighting_count; ++i)
    {
        sr_3d_draw_mesh_lighting_t* lighting = &kept->lightings[kept->lighting_count + i];
        *lighting = queue->lightings[leader->lighting + i];
        // The first may have lit meshes before the batch.
        const uint32_t from = lighting->first_instance > first_instance ? lighting->first_instance - first_instance : 0;
        lighting->first_instance = kept->instance_count + from;
    }
    kept->instance_count += instance_count;
    kept->lighting_count += lighting_count;
    sr_3d_draw_mesh_record(backbuffer, queue->z_buffer, leader, leader->first_row, leader->last_row);
    return true;
}

// Draws one of the queue's groups that isn't prepared, or records drawing it: prepared now, or as
// it is if the list has no room. With a clear, clears the backbuffer first.
static void sr_3d_draw_mesh_draw_group(sr_backbuffer_t* backbuffer, const sr_3d_draw_mesh_queue_t* queue, const sr_3d_draw_mesh_group_t* group, const sr_3d_clear_args_t* clear)
{
    uint32_t first_segment;
    if (SR_3D_DRAW_MESH_LISTS && sr_3d_draw_mesh_add_group(backbuffer, queue, group, &first_segment))
    {
        sr_3d_draw_mesh_segments(backbuffer, queue->z_buffer, first_segment, sr_3d_draw_mesh_list->segment_count, queue->run, clear, group);
        return;
    }
    if (clear != NULL) { sr_3d_clear_backbuffer(backbuffer, clear); }
    if (group->sprites)
    {
        sr_3d_draw_sprites_as_is(backbuffer, queue->z_buffer, &group->camera, &queue->sprites[group->first], group->count, group->fog);
        return;
    }
    sr_3d_draw_mesh_light_group(queue, group);
    for (uint32_t i = group->first; i < group->first + group->count; ++i)
    {
        const sr_3d_mesh_instance_t* instance = &queue->instances[i];
        sr_3d_draw_mesh_as_is(backbuffer, queue->z_buffer, &group->camera, instance->lighting, instance->mesh, &instance->pose, &instance->model, instance->material, instance->fog, instance->fade, instance->submeshes);
    }
}

// sr_3d_clear_depth into a backbuffer that records: what it records.
typedef struct
{
    sr_3d_z_buffer_t* z_buffer;
    const sr_3d_z_buffer_t* source;     // The depth it is cleared to, or NULL for far.
    uint32_t source_serial;             // The source's serial and version, so that the bands are drawn again when its depth has changed.
    uint32_t source_version;
} sr_3d_clear_depth_recorded_t;

// Clears the rows of a z-buffer in a band (an sr_draw_callback_t). To a source's depth, it copies
// what the source has cleared rather than start from it lazily: sr_3d_z_buffer_t::source is the
// whole z-buffer's, and the next band's first pass starts from that again.
static void sr_3d_clear_depth_recorded(sr_backbuffer_t* backbuffer, const void* data)
{
    const sr_3d_clear_depth_recorded_t* recorded = (const sr_3d_clear_depth_recorded_t*)data;
    sr_3d_z_buffer_t* z_buffer = recorded->z_buffer;
    const sr_3d_z_buffer_t* source = recorded->source;
    sr_3d_z_buffer_clear_rows(z_buffer, backbuffer->scissor_y0, backbuffer->scissor_y1);
    if (source == NULL) { return; }
    const int32_t last_row = backbuffer->scissor_y1 < z_buffer->height ? backbuffer->scissor_y1 : z_buffer->height - 1;
    for (int32_t y = backbuffer->scissor_y0; y <= last_row; ++y)
    {
        const size_t offset = (size_t)z_buffer->width * (size_t)y;
        sr_3d_z_buffer_fill_segments(z_buffer->depth + offset, source->depth + offset, z_buffer->width, z_buffer->segment_shift, source->cleared[y]);
        z_buffer->cleared[y] = source->cleared[y];
    }
}

// Clears the whole of a z-buffer, to far or to source's depth, between what has been drawn into
// the backbuffer and what is drawn next: at once, or if the backbuffer has recorded drawing with
// it, which is still to be done, recorded in every band.
static void sr_3d_clear_depth(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_z_buffer_t* source)
{
    assert(source == NULL || (source != z_buffer && source->source == NULL && source->width == z_buffer->width && source->height == z_buffer->height));
    if (!sr_3d_z_buffer_is_recorded(z_buffer, backbuffer))
    {
        sr_3d_z_buffer_restart(z_buffer, source);
        return;
    }
    const sr_3d_clear_depth_recorded_t recorded = { z_buffer, source, source != NULL ? source->serial : 0, source != NULL ? source->version : 0 };
    const int16_t x0 = backbuffer->scissor_x0;
    const int16_t y0 = backbuffer->scissor_y0;
    const int16_t x1 = backbuffer->scissor_x1;
    const int16_t y1 = backbuffer->scissor_y1;
    sr_scissor_reset(backbuffer);
    sr_draw_callback(backbuffer, 0, (int16_t)(backbuffer->height - 1), &sr_3d_clear_depth_recorded, &recorded, sizeof(recorded));
    backbuffer->scissor_x0 = x0;
    backbuffer->scissor_y0 = y0;
    backbuffer->scissor_x1 = x1;
    backbuffer->scissor_y1 = y1;
    z_buffer->source_covered = true;
    ++z_buffer->version;
}

// Has a group's first segment, prepared and about to be drawn now, clear the z-buffer's rows in
// each band before it: the scissor's. No band reaches the rows outside it, which nothing queued
// draws in, so they are cleared here.
static void sr_3d_draw_mesh_clear_in_bands(const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, uint32_t first_segment)
{
    sr_3d_draw_mesh_list->segments[first_segment].clears = z_buffer;
    sr_3d_z_buffer_clear_rows(z_buffer, 0, backbuffer->scissor_y0 - 1);
    sr_3d_z_buffer_clear_rows(z_buffer, backbuffer->scissor_y1 + 1, z_buffer->height - 1);
    z_buffer->source_covered = true;
}

// Draws what is deferred into sr_3d_draw_mesh_queue's backbuffer, with the scissor it was drawn
// with: the clear leading it, then the groups, those prepared already and then the rest, in
// order. Or forgets it, or prepares the groups and keeps them. The backbuffer calls it (an
// sr_deferred_draw_t) through sr_3d_draw_mesh_deferred, having forgotten it to draw or discard,
// as does sr_3d_draw_mesh_queued when they must be drawn sooner.
static void sr_3d_draw_mesh_run_queue(sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode)
{
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    assert(backbuffer == queue->backbuffer);
    if (mode == sr_deferred_mode_prepare)
    {
        // Once: groups queued after it are prepared as they are drawn. In order, as far as the
        // list has room.
        if (SR_3D_DRAW_MESH_LISTS && queue->prepared_groups == 0 && queue->group_count > 0)
        {
            sr_3d_draw_mesh_swap_scissor(backbuffer, queue);
            const bool recording = sr_backbuffer_is_recording(backbuffer);
            uint32_t prepared = 0;
            // Room to record each as a batch, or they are prepared as they are drawn.
            bool room = !recording || sr_3d_draw_mesh_batches_room(backbuffer, queue->group_count);
            while (prepared < queue->group_count && room)
            {
                sr_3d_draw_mesh_group_t* first = &queue->groups[prepared];
                const uint32_t end = recording ? sr_3d_draw_mesh_batch_end(queue, prepared, queue->group_count) : queue->group_count;
                if (recording) { sr_3d_draw_mesh_claim(backbuffer, queue, prepared, end); }
                if (first->postponed)
                {
                    prepared = end;
                    continue;
                }
                while (prepared < end && room)
                {
                    sr_3d_draw_mesh_group_t* group = &queue->groups[prepared];
                    room = sr_3d_draw_mesh_add_group(backbuffer, queue, group, &group->first_segment);
                    if (!room) { break; }
                    group->end_segment = sr_3d_draw_mesh_list->segment_count;
                    // Kept until they are drawn or discarded, which also keeps the next group's
                    // add from emptying the list. Not before the first add, which empties it.
                    if (!queue->holds_list) { ++sr_3d_draw_mesh_pending; }
                    queue->holds_list = true;
                    ++prepared;
                }
                // Part of the batch reaches fewer rows than all of it would.
                if (!room) { first->claimed = false; }
            }
            queue->prepared_groups = prepared;
            sr_3d_draw_mesh_swap_scissor(backbuffer, queue);
        }
        return;
    }

    // The arrays stay as they are while they are drawn: nothing is queued meanwhile.
    const uint32_t group_count = queue->group_count;
    const uint32_t prepared_groups = queue->prepared_groups;
    const bool holds_list = queue->holds_list;
    const bool clear = queue->clear;
    const bool clears_depth = queue->clears_depth;
    queue->backbuffer = NULL;
    queue->count = 0;
    queue->sprite_count = 0;
    queue->group_count = 0;
    queue->prepared_groups = 0;
    queue->holds_list = false;
    queue->clear = false;
    queue->clears_depth = false;
    if (mode == sr_deferred_mode_draw)
    {
        sr_3d_draw_mesh_swap_scissor(backbuffer, queue);
        // The clear goes with the first segments drawn, whose bands each clear their own rows,
        // or before the groups drawn as they are. The z-buffer's clear is lazy, or recorded,
        // so it can go first.
        const sr_3d_clear_args_t* clear_args = NULL;
        if (clear)
        {
            clear_args = &queue->clear_args;
            if (queue->z_buffer != NULL) { sr_3d_clear_depth(backbuffer, queue->z_buffer, clear_args->depth); }
        }
        // Those prepared, all at once. A recording takes each run of them with one camera and
        // light as a batch of its own, so that one that moves doesn't have the bands that only
        // the others reach drawn again. It also records a clear of the z-buffer alone between two
        // batches: one is replayed only in the bands it reaches, and the clear is for them all.
        const bool recording = sr_backbuffer_is_recording(backbuffer);
        for (uint32_t i = 0; i < prepared_groups && !recording; ++i)
        {
            if (queue->groups[i].clears_depth) { sr_3d_draw_mesh_clear_in_bands(backbuffer, queue->z_buffer, queue->groups[i].first_segment); }
        }
        uint32_t g = 0;
        while (g < prepared_groups)
        {
            if (recording && queue->groups[g].clears_depth) { sr_3d_clear_depth(backbuffer, queue->z_buffer, NULL); }
            const sr_3d_draw_mesh_group_t* first = &queue->groups[g];
            const uint32_t end = recording ? sr_3d_draw_mesh_batch_end(queue, g, prepared_groups) : prepared_groups;
            if (!first->postponed)
            {
                sr_3d_draw_mesh_segments(backbuffer, queue->z_buffer, first->first_segment, queue->groups[end - 1].end_segment, queue->run, clear_args, first);
            }
            else if (!sr_3d_draw_mesh_postpone(backbuffer, queue, g, end, clear_args))
            {
                for (uint32_t i = g; i < end; ++i)
                {
                    queue->groups[i].claimed = false;
                    sr_3d_draw_mesh_draw_group(backbuffer, queue, &queue->groups[i], i == g ? clear_args : NULL);
                }
            }
            clear_args = NULL;
            g = end;
        }
        for (; g < group_count; ++g)
        {
            sr_3d_draw_mesh_group_t* group = &queue->groups[g];
            // Those before it have been drawn, or recorded.
            if (group->clears_depth) { sr_3d_clear_depth(backbuffer, queue->z_buffer, NULL); }
            if (recording && SR_3D_DRAW_MESH_LISTS) { sr_3d_draw_mesh_claim(backbuffer, queue, g, g + 1u); }
            if (!group->postponed || !sr_3d_draw_mesh_postpone(backbuffer, queue, g, g + 1u, clear_args))
            {
                sr_3d_draw_mesh_draw_group(backbuffer, queue, group, clear_args);
            }
            clear_args = NULL;
        }
        // Nothing queued.
        if (clear_args != NULL) { sr_3d_clear_backbuffer(backbuffer, clear_args); }
        // Cleared after the last group.
        if (clears_depth) { sr_3d_clear_depth(backbuffer, queue->z_buffer, NULL); }
        sr_3d_draw_mesh_swap_scissor(backbuffer, queue);
    }
    // The groups prepared let go of the list, which empties unless a recording still has some of
    // it to draw.
    if (holds_list && --sr_3d_draw_mesh_pending == 0) { sr_3d_triangle_list_clear(sr_3d_draw_mesh_list); }
    // Only now, as preparing the groups points their meshes at the lights.
    queue->lighting_count = 0;
}

// What sr_3d.h defers into a display's backbuffer (an sr_deferred_draw_t): what is queued, and
// the batches its recording holds, for which it stays deferred with nothing queued.
static void sr_3d_draw_mesh_deferred(sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode)
{
    if (backbuffer == sr_3d_draw_mesh_queue.backbuffer) { sr_3d_draw_mesh_run_queue(backbuffer, mode); }
    sr_3d_draw_mesh_hold(backbuffer, mode);
}

// Draws what is deferred, or with discard forgets it, before the backbuffer would.
static void sr_3d_draw_mesh_queued(bool discard)
{
    sr_backbuffer_t* backbuffer = sr_3d_draw_mesh_queue.backbuffer;
    if (backbuffer == NULL) { return; }
    if (backbuffer->display->deferred == &sr_3d_draw_mesh_deferred) { backbuffer->display->deferred = NULL; }
    sr_3d_draw_mesh_run_queue(backbuffer, discard ? sr_deferred_mode_discard : sr_deferred_mode_draw);
    // The recording isn't discarded: it still holds its batches.
    sr_3d_draw_mesh_hold(backbuffer, sr_deferred_mode_draw);
}

// Starts deferring into a display's backbuffer in sr_3d_draw_mesh_queue, which must hold nothing,
// with its z-buffer and scissor. Returns false if the backbuffer has another library's drawing
// deferred.
static bool sr_3d_draw_mesh_start(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer)
{
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    assert(queue->backbuffer == NULL && queue->group_count == 0);
    if (!sr_backbuffer_defer(backbuffer, &sr_3d_draw_mesh_deferred)) { return false; }
    queue->backbuffer = backbuffer;
    queue->z_buffer = z_buffer;
    queue->scissor_x0 = backbuffer->scissor_x0;
    queue->scissor_y0 = backbuffer->scissor_y0;
    queue->scissor_x1 = backbuffer->scissor_x1;
    queue->scissor_y1 = backbuffer->scissor_y1;
    queue->clear = false;
    queue->clears_depth = false;
    return true;
}

// Whether what is drawn into the backbuffer with a z-buffer and its scissor can't be queued with
// what sr_3d_draw_mesh_queue holds.
static bool sr_3d_draw_mesh_queue_differs(const sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* z_buffer)
{
    const sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    return queue->backbuffer != NULL &&
        (queue->backbuffer != backbuffer || queue->z_buffer != z_buffer ||
         queue->scissor_x0 != backbuffer->scissor_x0 || queue->scissor_y0 != backbuffer->scissor_y0 ||
         queue->scissor_x1 != backbuffer->scissor_x1 || queue->scissor_y1 != backbuffer->scissor_y1);
}

// Grows one of the queue's arrays to hold count more items of size bytes after used of them, and
// minimum at least, as sr_3d_triangle_list_grow does: NULL, keeping the array, if it can't.
static void* sr_3d_draw_mesh_queue_grow(void* items, size_t* capacity, size_t size, uint32_t used, uint32_t count, uint32_t minimum)
{
    size_t total;
    size_t needed;
    if (!sr_3d_size_add(used, count, &total) || !sr_3d_size_mul(size, total, &needed)) { return NULL; }
    return sr_3d_triangle_list_grow(sr_3d_draw_mesh_queue.allocator, items, size * used, capacity, needed, size * minimum);
}

// Readies sr_3d_draw_mesh_queue for count meshes (lighting given) or sprites (lighting NULL) deferred
// into a display's backbuffer, drawing what is queued first if they can't be queued with it, and
// adds them to its last group, or a new one: the caller then writes them to the queue's instances
// or sprites from their count on. Returns false if it can't, into a backbuffer that isn't a
// display's or with no room for them, having drawn what was queued: draw them at once.
static bool sr_3d_draw_mesh_queue_add(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_fog_t* sprite_fog, sr_run_parallel_t run, uint32_t count)
{
    if (backbuffer->display == NULL) { return false; }
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    const bool sprites = lighting == NULL;
    if (sr_3d_draw_mesh_queue_differs(backbuffer, z_buffer) || (queue->group_count > 0 && queue->run != run))
    {
        sr_3d_draw_mesh_queued(false);
    }

    if (queue->allocator.allocate == NULL) { queue->allocator = backbuffer->display->allocator; }
    void* items = sprites ?
        sr_3d_draw_mesh_queue_grow(queue->sprites, &queue->sprite_capacity, sizeof(sr_3d_sprite_instance_t), queue->sprite_count, count, 32) :
        sr_3d_draw_mesh_queue_grow(queue->instances, &queue->capacity, sizeof(sr_3d_mesh_instance_t), queue->count, count, 32);
    if (items != NULL)
    {
        if (sprites) { queue->sprites = (sr_3d_sprite_instance_t*)items; }
        else { queue->instances = (sr_3d_mesh_instance_t*)items; }
    }
    sr_3d_draw_mesh_group_t* groups = (sr_3d_draw_mesh_group_t*)sr_3d_draw_mesh_queue_grow(queue->groups, &queue->group_capacity, sizeof(sr_3d_draw_mesh_group_t), queue->group_count, 1, 8);
    if (groups != NULL) { queue->groups = groups; }
    // Meshes in a row mostly have the same lights, which are then kept once.
    const bool relit = !sprites && (queue->lighting_count == 0 || !sr_3d_lighting_alike(&queue->lightings[queue->lighting_count - 1].lighting, lighting, true));
    bool lit = true;
    if (relit)
    {
        sr_3d_draw_mesh_lighting_t* lightings = (sr_3d_draw_mesh_lighting_t*)sr_3d_draw_mesh_queue_grow(queue->lightings, &queue->lighting_capacity, sizeof(sr_3d_draw_mesh_lighting_t), queue->lighting_count, 1, 2);
        if (lightings != NULL) { queue->lightings = lightings; }
        lit = lightings != NULL;
    }
    if (items == NULL || groups == NULL || !lit)
    {
        sr_3d_draw_mesh_queued(false);
        return false;
    }

    if (queue->backbuffer == NULL && !sr_3d_draw_mesh_start(backbuffer, z_buffer)) { return false; }
    if (queue->group_count == 0) { queue->run = run; }
    if (relit)
    {
        sr_3d_draw_mesh_lighting_t* added = &queue->lightings[queue->lighting_count++];
        sr_3d_lighting_copy(&added->lighting, lighting);
        added->first_instance = queue->count;
    }
    // The last group grows if it is drawn the same way, unless it is prepared already or the
    // z-buffer has been cleared since.
    sr_3d_draw_mesh_group_t* last = !queue->clears_depth && queue->group_count > queue->prepared_groups ? &queue->groups[queue->group_count - 1] : NULL;
    if (last != NULL && last->sprites == sprites && memcmp(&last->camera, camera, sizeof(*camera)) == 0 &&
        (sprites ? last->fog == sprite_fog : (!relit && last->lighting == queue->lighting_count - 1) || sr_3d_lighting_alike(&queue->lightings[last->lighting].lighting, lighting, false)))
    {
        last->count += count;
    }
    else
    {
        sr_3d_draw_mesh_group_t* group = &queue->groups[queue->group_count++];
        group->sprites = sprites;
        group->first = sprites ? queue->sprite_count : queue->count;
        group->count = count;
        group->fog = sprite_fog;
        group->camera = *camera;
        if (!sprites) { group->lighting = queue->lighting_count - 1; }
        else { group->lighting = group != queue->groups ? group[-1].lighting : SR_3D_DRAW_MESH_UNLIT; }
        group->clears_depth = queue->clears_depth;
        group->claimed = false;
        group->postponed = false;
        queue->clears_depth = false;
    }
    return true;
}

// Defers a mesh into a display's backbuffer, in sr_3d_draw_mesh_queue. Returns false if it can't,
// as sr_3d_draw_mesh_queue_add: draw it at once.
static bool sr_3d_draw_mesh_defer(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, sr_run_parallel_t run)
{
    if (backbuffer->display == NULL) { return false; }
    // Drawing nothing, it leaves what is queued as it is.
    if (sr_scissor_is_empty(backbuffer)) { return true; }
    if (!sr_3d_draw_mesh_queue_add(backbuffer, z_buffer, camera, lighting, NULL, run, 1)) { return false; }
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    sr_3d_mesh_instance_t* instance = &queue->instances[queue->count++];
    instance->mesh = mesh;
    instance->model = *model;
    instance->material = material;
    instance->fog = fog;
    instance->fade = fade;
    instance->submeshes = submeshes;
    instance->lighting = NULL;
    // A NULL pose is the first frame, as a zeroed one is.
    memset(&instance->pose, 0, sizeof(instance->pose));
    if (pose != NULL) { instance->pose = *pose; }
    return true;
}

// Defers sprites into a display's backbuffer, in sr_3d_draw_mesh_queue. Returns false if it
// can't, as sr_3d_draw_mesh_queue_add: draw them at once.
static bool sr_3d_draw_sprites_defer(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, uint32_t count, const sr_3d_fog_t* fog, sr_run_parallel_t run)
{
    if (backbuffer->display == NULL) { return false; }
    // Drawing nothing, it leaves what is queued as it is.
    if (sr_scissor_is_empty(backbuffer)) { return true; }
    if (!sr_3d_draw_mesh_queue_add(backbuffer, z_buffer, camera, NULL, fog, run, count)) { return false; }
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    memcpy(&queue->sprites[queue->sprite_count], sprites, sizeof(sr_3d_sprite_instance_t) * count);
    queue->sprite_count += count;
    return true;
}

// sr_3d_clear of the z-buffer alone: into a display's backbuffer, it leads the next group queued.
static void sr_3d_clear_z_buffer_only(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer)
{
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    ++z_buffer->version;
    if (backbuffer->display != NULL)
    {
        if (sr_3d_draw_mesh_queue_differs(backbuffer, z_buffer)) { sr_3d_draw_mesh_queued(false); }
        if (queue->backbuffer != NULL || sr_3d_draw_mesh_start(backbuffer, z_buffer))
        {
            queue->clears_depth = true;
            return;
        }
    }
    if (queue->backbuffer != NULL && queue->z_buffer == z_buffer) { sr_3d_draw_mesh_queued(false); }
    sr_3d_clear_depth(backbuffer, z_buffer, NULL);
}

void sr_3d_clear_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, sr_3d_clear_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(args.image == NULL || (args.image != backbuffer && (args.image->type & sr_backbuffer_type_bitmap) == 0));
    assert(args.depth == NULL || z_buffer != NULL);
    if (args.z_buffer_only)
    {
        assert(args.image == NULL && args.depth == NULL);
        if (z_buffer != NULL) { sr_3d_clear_z_buffer_only(backbuffer, z_buffer); }
        return;
    }
    // Into a display's backbuffer, it leads the meshes drawn after it.
    if (backbuffer->display != NULL)
    {
        sr_3d_draw_mesh_queued(false);
        if (sr_3d_draw_mesh_start(backbuffer, z_buffer))
        {
            sr_3d_draw_mesh_queue.clear = true;
            sr_3d_draw_mesh_queue.clear_args = args;
            return;
        }
    }
    sr_3d_clear_backbuffer(backbuffer, &args);
    if (z_buffer != NULL)
    {
        if (sr_3d_draw_mesh_queue.backbuffer != NULL && sr_3d_draw_mesh_queue.z_buffer == z_buffer) { sr_3d_draw_mesh_queued(false); }
        sr_3d_clear_depth(backbuffer, z_buffer, args.depth);
    }
}

// Draws a mesh, its arguments checked: deferred, prepared or as it is. run is the threads', or NULL.
static void sr_3d_draw_mesh_run(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, sr_run_parallel_t run)
{
    // Into a display's backbuffer, prepared with the meshes drawn after it, all at once.
    if (sr_3d_draw_mesh_defer(backbuffer, z_buffer, camera, lighting, mesh, pose, model, material, fog, fade, submeshes, run)) { return; }
    // Prepared once for every band, for several threads or for a depth offset (which only
    // prepared triangles take), unless the list has no room. The debug overlays are drawn by
    // sr_3d_draw_mesh_to, so their builds draw the mesh as it is, without an offset.
    if (SR_3D_DRAW_MESH_LISTS && (sr_backbuffer_is_recording(backbuffer) || run != NULL || sr_3d_offsets_depth(z_buffer, mesh, material)))
    {
        if (sr_scissor_is_empty(backbuffer)) { return; }
        sr_3d_mesh_instance_t instance;
        instance.mesh = mesh;
        instance.model = *model;
        instance.material = material;
        instance.fog = fog;
        instance.fade = fade;
        instance.submeshes = submeshes;
        instance.lighting = NULL;
        // A NULL pose is the first frame, as a zeroed one is.
        memset(&instance.pose, 0, sizeof(instance.pose));
        if (pose != NULL) { instance.pose = *pose; }
        if (sr_3d_draw_mesh_prepare(backbuffer, z_buffer, camera, lighting, &instance, 1, run)) { return; }
    }
    sr_3d_draw_mesh_as_is(backbuffer, z_buffer, camera, lighting, mesh, pose, model, material, fog, fade, submeshes);
}

// sr_3d_draw_mesh_run with materials for some of the submeshes (sr_3d_draw_mesh_args_t::materials).
// Out of line, so that other meshes don't pay for it.
static SR_NOINLINE void sr_3d_draw_mesh_replaced(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* const* materials, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, sr_run_parallel_t run)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { count += sr_3d_draw_mesh_replaces(mesh, materials, submeshes, i) ? 1u : 0u; }
    if (count == 0)
    {
        sr_3d_draw_mesh_run(backbuffer, z_buffer, camera, lighting, mesh, pose, model, NULL, fog, fade, submeshes, run);
        return;
    }
    if (sr_scissor_is_empty(backbuffer)) { return; }
    // Into a display's backbuffer, it may be drawn after the call returns.
    const bool keep = backbuffer->display != NULL;
    const sr_3d_draw_mesh_copy_t* copy = sr_3d_draw_mesh_copy(mesh, materials, submeshes, count, keep, sr_3d_allocator(backbuffer, z_buffer));
    if (copy == NULL)
    {
        // After what is queued, as nothing queued can point to the caller's materials.
        if (sr_3d_draw_mesh_queue.backbuffer == backbuffer) { sr_3d_draw_mesh_queued(false); }
        sr_3d_draw_mesh_parts_as_is(backbuffer, z_buffer, camera, lighting, mesh, pose, model, materials, fog, fade, submeshes);
        return;
    }
    sr_3d_draw_mesh_run(backbuffer, z_buffer, camera, lighting, &copy->mesh, pose, model, NULL, fog, fade, submeshes, run);
    if (!keep)
    {
        // Drawn, and the last in its block.
        sr_3d_draw_mesh_copies_t* block = sr_3d_draw_mesh_copies_of(&copy->mesh);
        block->used = (size_t)((const uint8_t*)copy - (const uint8_t*)block);
    }
}

// How a mesh is drawn. It goes to view space by the camera's view, the inverse of its transform (a
// transpose), times the model transform: the modelview, worked out on each call. That is a few dozen
// multiplies, next to nine for each position and normal, so there is nothing to gain from caching
// it. The light's direction goes to view space by the view. Normals are transformed by the inverse
// transpose of the modelview's linear part, so that they stay perpendicular to the surface under a
// non-uniform scale, then renormalised one by one. Under a rotation and a uniform scale, the light
// and the specular half vector go to model space instead, once, and the mesh's own normals are lit
// as they are. A flat triangle is lit in view space, from the face normal culling works out.
//
// The bounding box is rejected from its centre and the modelview alone. Triangles are clipped in
// view space before they are projected, against the near plane and a guard band 2^16 pixels from the
// viewport's origin, beyond which projected coordinates wouldn't fit (as libximage clips against the
// view frustum's planes). A new vertex is interpolated along the edge from the vertex inside to the
// one outside, whichever triangle the edge is in, so triangles that share an edge still share the
// clipped edge exactly. Inside the guard band, triangles are clipped to the scissor a row at a time
// as they are rasterised, which moves no vertex.
void sr_3d_draw_mesh_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_3d_draw_mesh_args_t args)
{
    backbuffer = sr_3d_target(backbuffer, z_buffer);
    lighting = sr_3d_lighting_or_none(lighting, backbuffer, z_buffer);
    assert(args.model != NULL);
    assert(mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES);
    // Faded out, it draws nothing.
    if (args.fade >= SR_FIXED_1) { return; }
    // Its threads draw into copies of the backbuffer, which leave its version as it was.
    ++backbuffer->version;
    const sr_fixed_t fade = args.fade < 0 ? 0 : args.fade;
    sr_run_parallel_t run = sr_3d_run(backbuffer, args.run);
#if SR_3D_PROFILE || SR_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif
    if (args.materials != NULL && args.material == NULL)
    {
        sr_3d_draw_mesh_replaced(backbuffer, z_buffer, camera, lighting, mesh, pose, args.model, args.materials, args.fog, fade, args.submeshes, run);
        return;
    }
    sr_3d_draw_mesh_run(backbuffer, z_buffer, camera, lighting, mesh, pose, args.model, args.material, args.fog, fade, args.submeshes, run);
}

// Sprites are drawn as sr_3d_draw_mesh draws meshes: deferred into a display's backbuffer, and
// prepared into sr_3d_draw_mesh_list for a backbuffer that records or for threads. Each is placed
// (sr_3d_sprite_place) as two triangles whose vertices are x, y, u and v, in a batch of its own
// whose context is its frame and depth (sr_3d_sprite_context_t).
void sr_3d_draw_sprites_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_draw_sprites_args_t args)
{
    backbuffer = sr_3d_target(backbuffer, z_buffer);
    assert((backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(camera != NULL);
    assert(sprites != NULL || args.count == 0);
    if (args.count == 0) { return; }
    // Depth alone has no colour to fog.
    if (sr_3d_depth_only(backbuffer, z_buffer)) { args.fog = NULL; }
    // Its threads draw into copies of the backbuffer, which leave its version as it was.
    ++backbuffer->version;
    sr_run_parallel_t run = sr_3d_run(backbuffer, args.run);
#if SR_3D_PROFILE || SR_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif
    if (sr_3d_draw_sprites_defer(backbuffer, z_buffer, camera, sprites, args.count, args.fog, run)) { return; }
    if (SR_3D_DRAW_MESH_LISTS && (sr_backbuffer_is_recording(backbuffer) || run != NULL))
    {
        if (sr_scissor_is_empty(backbuffer)) { return; }
        uint32_t first_segment;
        if (sr_3d_draw_sprites_add(backbuffer, z_buffer, camera, sprites, args.count, args.fog, run, &first_segment))
        {
            sr_3d_draw_mesh_segments(backbuffer, z_buffer, first_segment, sr_3d_draw_mesh_list->segment_count, run, NULL, NULL);
            return;
        }
    }
    sr_3d_draw_sprites_as_is(backbuffer, z_buffer, camera, sprites, args.count, args.fog);
}


// Emits a mesh's strips from start up to the one before end into a segment (sr_3d_emit): one
// copy of the triangle loop for every way of preparing a mesh, whole or a part at a time, so
// that a scene that does both doesn't run two of them through the instruction cache. A camera
// with an orthographic projection, or drawing depth alone (sr_3d_emits_apart), takes
// sr_3d_emit_apart instead.
static SR_NOINLINE void sr_3d_prepare_mesh_emit(const sr_3d_geometry_t* geometry, const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, sr_3d_strip_cursor_t start, sr_3d_strip_cursor_t end)
{
    sr_3d_emit(geometry, list, segment, backbuffer, z_buffer, camera, start, end, false, false, false, NULL, NULL);
}

// Moves the triangles of a segment's batches from the one at offset first on in depth, where
// their materials say (sr_3d_offset_depth). Run on what sr_3d_prepare_mesh_emit added, rather
// than in its triangle loop or after it in the same function, either of which changed the
// loop's registers on the ESP32 (see sr_3d_emit), and only for a mesh that sr_3d_offsets_depth
// finds has an offset, so that others don't read their batches back.
static void sr_3d_prepare_mesh_offset_depth(const sr_3d_triangle_list_segment_t* segment, size_t first)
{
    for (size_t offset = first; offset < segment->size; )
    {
        const sr_3d_triangle_list_batch_t* batch = (const sr_3d_triangle_list_batch_t*)(segment->data + offset);
        const size_t triangles = offset + SR_3D_TRIANGLE_LIST_ALIGN(sizeof(sr_3d_triangle_list_batch_t));
        const sr_3d_material_t* material = batch->context.mesh.material;
        if (batch->context.mesh.z_buffer != NULL && (material->depth_offset_factor | material->depth_offset_units) != 0)
        {
            sr_3d_offset_depth((sr_fixed_t*)(segment->data + triangles), batch->triangles, batch->vertex_size, material);
        }
        offset = SR_3D_TRIANGLE_LIST_ALIGN(triangles + SR_3D_TRIANGLE_LIST_TRIANGLE_BYTES(batch->vertex_size) * batch->triangles);
    }
}

// Prepares a whole mesh into a segment, as sr_3d_draw_mesh would draw it. orthographic is the
// camera's, a constant: a copy for each projection (sr_3d_prepare_mesh_to), as
// sr_3d_draw_mesh_with.
static SR_ALWAYS_INLINE void sr_3d_prepare_mesh_with(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes, bool orthographic)
{
    sr_3d_geometry_t geometry;
    if (!sr_3d_geometry(&geometry, list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, orthographic)) { return; }
    const size_t first = segment->size;
    // Each flag tested alone (see sr_3d_emit), though both take sr_3d_emit_apart.
    const bool apart = sr_3d_emits_apart(backbuffer, z_buffer, &geometry, 0);
    const bool some = submeshes != 0;
    if (SR_NEVER_TAKEN(some)) { sr_3d_emit_submeshes(&geometry, list, segment, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)); }
    else if (SR_NEVER_TAKEN(orthographic)) { sr_3d_emit_apart(&geometry, list, segment, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)); }
    else if (SR_NEVER_TAKEN(apart)) { sr_3d_emit_apart(&geometry, list, segment, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)); }
    else { sr_3d_prepare_mesh_emit(&geometry, list, segment, backbuffer, z_buffer, camera, sr_3d_strips_start, sr_3d_strips_end(mesh)); }
    if (sr_3d_offsets_depth(z_buffer, mesh, material)) { sr_3d_prepare_mesh_offset_depth(segment, first); }
}
static SR_NOINLINE void sr_3d_prepare_mesh_perspective(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    sr_3d_prepare_mesh_with(list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, false);
}
static SR_NOINLINE void sr_3d_prepare_mesh_orthographic(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    sr_3d_prepare_mesh_with(list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes, true);
}
static void sr_3d_prepare_mesh_to(const sr_3d_triangle_list_t* list, sr_3d_triangle_list_segment_t* segment, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_view_t* view, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model, const sr_3d_material_t* material, const sr_3d_fog_t* fog, sr_fixed_t fade, uint32_t submeshes)
{
    if (sr_3d_camera_orthographic(camera)) { sr_3d_prepare_mesh_orthographic(list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes); }
    else { sr_3d_prepare_mesh_perspective(list, segment, backbuffer, z_buffer, camera, view, mesh, pose, model, material, fog, fade, submeshes); }
}

// The backbuffer a list is prepared for: the one given, or for NULL the z-buffer's own
// (sr_3d_target), which the list keeps for sr_3d_draw_triangle_list to draw into. A list is
// prepared for one or the other, not both.
static sr_backbuffer_t* sr_3d_prepare_target(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer)
{
    if (z_buffer != NULL) { ++z_buffer->version; }
    if (list->segment_count == 0) { list->depth_target = NULL; }
    if (backbuffer != NULL)
    {
        assert(list->depth_target == NULL);
        return backbuffer;
    }
    assert(z_buffer != NULL);
    assert(list->segment_count == 0 || list->depth_target == &z_buffer->target);
    list->depth_target = &z_buffer->target;
    return &z_buffer->target;
}

void sr_3d_prepare_mesh(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model)
{
    assert(list != NULL);
    assert(mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES);
    backbuffer = sr_3d_prepare_target(list, backbuffer, z_buffer);
    lighting = sr_3d_lighting_or_none(lighting, backbuffer, z_buffer);
    if (sr_scissor_is_empty(backbuffer)) { return; }
    sr_3d_triangle_list_segment_t* segment = sr_3d_triangle_list_add_segments(list, backbuffer, z_buffer, 1);
    if (segment == NULL) { return; }
    sr_3d_view_t view;
    sr_3d_view_init(&view, camera, lighting);
    sr_3d_prepare_mesh_to(list, segment, backbuffer, z_buffer, camera, &view, mesh, pose, model, NULL, NULL, 0, 0);
}

#if SR_3D_SPLIT_PARTS < 2
#error SR_3D_SPLIT_PARTS must be at least 2 (set SR_3D_SPLIT_COST to 0 not to split meshes)
#endif

// A geometry that several of sr_3d_prepare_meshes' jobs use, those of a mesh it splits into parts
// or of instances that draw different submeshes of one mesh (sr_3d_prepare_meshes_share), worked
// out before any of them runs, in a run of jobs of its own. That transforms its positions (and
// normals): a range at a time, giving each range's bounds, or all of them in one job, which then
// starts the geometry too, as a scene can have many small ones.
typedef struct
{
    sr_3d_geometry_t geometry;
    uint32_t instance;                  // The instance it is worked out from, the first of those that share it,
    uint32_t segment;                   // and that one's first segment, which has its scratch.
    uint32_t parts;                     // How many jobs transform it.
    uint32_t needs;                     // What the instances that share it need of it (SR_3D_NEEDS_*), beside its own's materials.
    bool visible;                       // Whether its triangles can reach the scissor (after the first run).
    sr_3d_bounds_t bounds[SR_3D_SPLIT_PARTS]; // Each part's positions' bounds.
} sr_3d_prepare_meshes_geometry_t;

// An instance whose geometry is worked out apart, as a sr_3d_prepare_meshes_geometry_t: its
// strips are emitted in a second run of jobs, a range at a time, each into a segment of its own,
// in order, so that the triangles are drawn in the order they would be if it were prepared whole.
typedef struct
{
    uint32_t geometry;                  // Its geometry's index.
    const sr_3d_mesh_t* mesh;           // Its mesh, which may be a copy with other materials,
    uint32_t submeshes;                 // and the submeshes it draws: its geometry's other instances share neither.
    uint32_t segment;                   // Its first part's segment, from the first sr_3d_prepare_meshes added.
    sr_3d_strip_cursor_t cuts[SR_3D_SPLIT_PARTS + 1]; // Where each part's strips start, then the end.
} sr_3d_prepare_meshes_split_t;

typedef struct
{
    const sr_3d_triangle_list_t* list;
    sr_3d_triangle_list_segment_t* segments;
    sr_backbuffer_t* backbuffer;
    sr_3d_z_buffer_t* z_buffer;
    const sr_3d_camera_t* camera;
    const sr_3d_view_t* view;           // The camera's and lights', shared by every instance without lights of its own.
    const sr_3d_mesh_instance_t* instances;
    uint32_t count;                     // How many instances there are.
    const uint32_t* order;              // What each job prepares (see sr_3d_prepare_meshes_job), or NULL for job i, instance i.
    const uint32_t* segment_of;         // Each instance's (first) segment, or NULL for instance i, segment i.
    const uint32_t* transforms;         // What each transforming job transforms: geometry * SR_3D_SPLIT_PARTS + part.
    sr_3d_prepare_meshes_geometry_t* geometries;
    const sr_3d_prepare_meshes_split_t* splits;
} sr_3d_prepare_meshes_t;

// How many vertices the strips of a mesh's submesh that are drawn have: 0 if it isn't.
static inline uint32_t sr_3d_submesh_vertices(const sr_3d_mesh_t* mesh, uint32_t submeshes, uint32_t index)
{
    return sr_3d_submesh_drawn(submeshes, index) ? mesh->submeshes[index].strips_count : 0;
}

// Roughly how long an instance takes to prepare: its mesh's vertices and the vertices of the
// strips drawn.
static uint32_t sr_3d_prepare_meshes_cost(const sr_3d_mesh_instance_t* instance)
{
    const sr_3d_mesh_t* mesh = instance->mesh;
    const uint32_t submeshes = instance->submeshes;
    uint32_t cost = mesh->vertices_count;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { cost += sr_3d_submesh_vertices(mesh, submeshes, i); }
    return cost;
}

// How many parts sr_3d_prepare_meshes splits a mesh of the given cost into: one for every
// SR_3D_SPLIT_COST, up to SR_3D_SPLIT_PARTS, or 1 (not split) below twice that cost. A
// mesh that costs no more than the others prepared with it together was once left whole, as
// on two threads one could prepare it while the other prepared them; but then three equal
// meshes went to two threads whole, one taking two of them. On the ESP32, splitting each of
// test_3d_shading's three teapots made its prepare 11% faster on both cores (21.4 to 18.9 ms),
// while splitting test_3d_scene's character, about half that scene's cost, made its prepare 4%
// slower (5.9 to 6.1 ms), hidden behind the send.
static uint32_t sr_3d_prepare_meshes_parts(uint32_t cost)
{
    uint32_t parts = SR_3D_SPLIT_COST > 0 ? cost / SR_3D_SPLIT_COST : 1;
    if (parts > SR_3D_SPLIT_PARTS) { parts = SR_3D_SPLIT_PARTS; }
    return parts >= 2 ? parts : 1;
}

// Cuts a mesh's strips into parts of about the same number of vertices drawn, at strips' starts.
static void sr_3d_prepare_meshes_cut(const sr_3d_mesh_t* mesh, uint32_t submeshes, uint32_t parts, sr_3d_strip_cursor_t* cuts)
{
    uint32_t total = 0;
    for (uint32_t s = 0; s < mesh->submeshes_count; ++s) { total += sr_3d_submesh_vertices(mesh, submeshes, s); }
    cuts[0] = sr_3d_strips_start;
    uint32_t part = 1;
    uint32_t before = 0;                // Vertices drawn in the submeshes before this one.
    for (uint32_t s = 0; s < mesh->submeshes_count && part < parts; ++s)
    {
        if (!sr_3d_submesh_drawn(submeshes, s)) { continue; }
        const sr_3d_submesh_t* submesh = &mesh->submeshes[s];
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
    for (; part <= parts; ++part) { cuts[part] = sr_3d_strips_end(mesh); }
}

// sr_3d_begin for one of sr_3d_prepare_meshes' geometries, out of line: a copy for each projection.
static SR_NOINLINE bool sr_3d_prepare_meshes_begin_perspective(const sr_3d_prepare_meshes_t* prepare, sr_3d_prepare_meshes_geometry_t* shared, const sr_3d_view_t* view)
{
    const sr_3d_mesh_instance_t* instance = &prepare->instances[shared->instance];
    return sr_3d_begin(&shared->geometry, prepare->list, &prepare->segments[shared->segment], prepare->backbuffer, prepare->z_buffer, prepare->camera, view,
        instance->mesh, &instance->pose, &instance->model, instance->material, instance->fog, instance->fade, instance->submeshes, shared->needs, false);
}
static SR_NOINLINE bool sr_3d_prepare_meshes_begin_orthographic(const sr_3d_prepare_meshes_t* prepare, sr_3d_prepare_meshes_geometry_t* shared, const sr_3d_view_t* view)
{
    const sr_3d_mesh_instance_t* instance = &prepare->instances[shared->instance];
    return sr_3d_begin(&shared->geometry, prepare->list, &prepare->segments[shared->segment], prepare->backbuffer, prepare->z_buffer, prepare->camera, view,
        instance->mesh, &instance->pose, &instance->model, instance->material, instance->fog, instance->fade, instance->submeshes, shared->needs, true);
}
static bool sr_3d_prepare_meshes_begin(const sr_3d_prepare_meshes_t* prepare, sr_3d_prepare_meshes_geometry_t* shared)
{
    sr_3d_view_t own;
    const sr_3d_view_t* view = sr_3d_view_of(prepare->view, &prepare->instances[shared->instance], &own);
    return sr_3d_camera_orthographic(prepare->camera) ? sr_3d_prepare_meshes_begin_orthographic(prepare, shared, view) : sr_3d_prepare_meshes_begin_perspective(prepare, shared, view);
}

// Transforms one range of a geometry's positions and normals, or starts it and transforms them all
// (an sr_job_t, the first run).
static void sr_3d_prepare_meshes_transform_job(void* data, uint32_t job)
{
    SR_PROBE_BEGIN(transform_mesh_job);
    const sr_3d_prepare_meshes_t* prepare = (const sr_3d_prepare_meshes_t*)data;
    const uint32_t code = prepare->transforms[job];
    sr_3d_prepare_meshes_geometry_t* shared = &prepare->geometries[code / SR_3D_SPLIT_PARTS];
    const uint32_t part = code % SR_3D_SPLIT_PARTS;
    const sr_3d_geometry_t* geometry = &shared->geometry;
    const bool whole = shared->parts == 1;
    bool visible = !whole || sr_3d_prepare_meshes_begin(prepare, shared);
    if (visible)
    {
        const uint32_t positions = geometry->position_entries / SR_3D_POSITION_SIZE;
        const uint32_t first = positions * part / shared->parts * SR_3D_POSITION_SIZE;
        const uint32_t end = positions * (part + 1) / shared->parts * SR_3D_POSITION_SIZE;
        if (sr_3d_camera_orthographic(prepare->camera)) { sr_3d_transform_positions(geometry, prepare->camera, first, end, &shared->bounds[part], true); }
        else { sr_3d_transform_positions(geometry, prepare->camera, first, end, &shared->bounds[part], false); }
        if (whole) { visible = sr_3d_bound(&shared->geometry, prepare->backbuffer, &shared->bounds[0]); }
    }
    if (visible)
    {
        const uint32_t normals = geometry->normal_entries / SR_3D_NORMAL_SIZE;
        sr_3d_transform_normals(geometry, normals * part / shared->parts * SR_3D_NORMAL_SIZE, normals * (part + 1) / shared->parts * SR_3D_NORMAL_SIZE);
    }
    if (whole) { shared->visible = visible; }
    SR_PROBE_END(transform_mesh_job);
}

// Emits one part of an instance whose geometry was worked out apart, into the part's segment.
static void sr_3d_prepare_meshes_emit_part(const sr_3d_prepare_meshes_t* prepare, const sr_3d_prepare_meshes_split_t* split, uint32_t part)
{
    const sr_3d_prepare_meshes_geometry_t* shared = &prepare->geometries[split->geometry];
    if (!shared->visible) { return; }
    const sr_3d_geometry_t* geometry = &shared->geometry;
    sr_3d_triangle_list_segment_t* segment = &prepare->segments[split->segment + part];
    const size_t first = segment->size;
    if (split->submeshes != 0)
    {
        // A copy, as the instances that share the geometry each draw submeshes of their own, with
        // materials of their own.
        sr_3d_geometry_t own = *geometry;
        own.mesh = split->mesh;
        own.submeshes = split->submeshes;
        sr_3d_emit_submeshes(&own, prepare->list, segment, prepare->backbuffer, prepare->z_buffer, prepare->camera, split->cuts[part], split->cuts[part + 1]);
    }
    else if (sr_3d_camera_orthographic(prepare->camera) || sr_3d_emits_apart(prepare->backbuffer, prepare->z_buffer, geometry, 0))
    {
        sr_3d_emit_apart(geometry, prepare->list, segment, prepare->backbuffer, prepare->z_buffer, prepare->camera, split->cuts[part], split->cuts[part + 1]);
    }
    else
    {
        sr_3d_prepare_mesh_emit(geometry, prepare->list, segment, prepare->backbuffer, prepare->z_buffer, prepare->camera, split->cuts[part], split->cuts[part + 1]);
    }
    if (sr_3d_offsets_depth(prepare->z_buffer, split->mesh, geometry->material)) { sr_3d_prepare_mesh_offset_depth(segment, first); }
}

// Prepares an instance whole into its own segment, or one part of a split one into its part's
// (an sr_job_t, the second run): the job's code is the instance's index, or count +
// split * SR_3D_SPLIT_PARTS + part.
static void sr_3d_prepare_meshes_job(void* data, uint32_t job)
{
    SR_PROBE_BEGIN(prepare_mesh_job);
    const sr_3d_prepare_meshes_t* prepare = (const sr_3d_prepare_meshes_t*)data;
    const uint32_t code = prepare->order != NULL ? prepare->order[job] : job;
    if (code < prepare->count)
    {
        const sr_3d_mesh_instance_t* instance = &prepare->instances[code];
        sr_3d_triangle_list_segment_t* segment = &prepare->segments[prepare->segment_of != NULL ? prepare->segment_of[code] : code];
        sr_3d_view_t own;
        sr_3d_prepare_mesh_to(prepare->list, segment, prepare->backbuffer, prepare->z_buffer, prepare->camera, sr_3d_view_of(prepare->view, instance, &own), instance->mesh, &instance->pose, &instance->model, instance->material, instance->fog, instance->fade, instance->submeshes);
    }
    else
    {
        const uint32_t part = code - prepare->count;
        sr_3d_prepare_meshes_emit_part(prepare, &prepare->splits[part / SR_3D_SPLIT_PARTS], part % SR_3D_SPLIT_PARTS);
    }
    SR_PROBE_END(prepare_mesh_job);
}

// An instance in no group of sr_3d_prepare_meshes_share's.
#define SR_3D_UNSHARED UINT32_MAX

// The mesh whose vertices an instance has: its own, or for a copy with other materials
// (sr_3d_draw_mesh_copy_t) the one copied.
static const sr_3d_mesh_t* sr_3d_prepare_meshes_source(const sr_3d_mesh_instance_t* instance)
{
    const sr_3d_draw_mesh_copy_t* copy = sr_3d_draw_mesh_copy_of(instance->mesh);
    return copy != NULL ? copy->source : instance->mesh;
}

// What a mesh's own materials need of its geometry (SR_3D_NEEDS_*), whichever submeshes are drawn.
static uint32_t sr_3d_prepare_meshes_needs(const sr_3d_mesh_t* mesh)
{
    uint32_t needs = 0;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* material = mesh->submeshes[i].material;
        if (material == NULL) { continue; }
        needs |= (sr_3d_needs_specular(material) ? SR_3D_NEEDS_SPECULAR : 0u) | (sr_3d_needs_normals(material) ? SR_3D_NEEDS_NORMALS : 0u);
    }
    return needs;
}

// Whether two instances, each drawing some of a mesh's submeshes, have the same geometry: all but
// which submeshes they are, and which materials copies of the mesh have. lighting is the one of
// those without lights of their own.
static bool sr_3d_prepare_meshes_alike(const sr_3d_mesh_instance_t* a, const sr_3d_mesh_instance_t* b, const sr_3d_lighting_t* lighting)
{
    if (a->material != b->material || a->fog != b->fog || a->fade != b->fade) { return false; }
    if (memcmp(&a->model, &b->model, sizeof(a->model)) != 0) { return false; }
    if (a->mesh != b->mesh && sr_3d_prepare_meshes_source(a) != sr_3d_prepare_meshes_source(b)) { return false; }
    if (a->mesh->skin != NULL && (a->pose.frame != b->pose.frame || a->pose.next_frame != b->pose.next_frame || a->pose.blend != b->pose.blend)) { return false; }
    const sr_3d_lighting_t* lit_a = a->lighting != NULL ? a->lighting : lighting;
    const sr_3d_lighting_t* lit_b = b->lighting != NULL ? b->lighting : lighting;
    return lit_a == lit_b || (lit_a != NULL && lit_b != NULL && sr_3d_lighting_alike(lit_a, lit_b, true));
}

// Finds the instances that draw different submeshes of one mesh in one place, as a scene graph
// draws a mesh with an opaque and a blended part, so that its geometry is worked out once. Sets
// first_of for each instance to the first of its group's, itself for that one, or SR_3D_UNSHARED, and
// needs for the first of each group to what the others' materials need of the geometry
// (SR_3D_NEEDS_*). table is a hash table of slots, a power of two and at least twice the number of
// instances with submeshes set.
static void sr_3d_prepare_meshes_share(const sr_3d_mesh_instance_t* instances, uint32_t count, const sr_3d_lighting_t* lighting, uint32_t* first_of, uint32_t* needs, uint32_t* table, uint32_t slots)
{
    for (uint32_t i = 0; i < slots; ++i) { table[i] = SR_3D_UNSHARED; }
    for (uint32_t i = 0; i < count; ++i)
    {
        first_of[i] = SR_3D_UNSHARED;
        needs[i] = 0;
        const sr_3d_mesh_instance_t* instance = &instances[i];
        if (instance->submeshes == 0) { continue; }
        // The mesh and where it is tell most apart.
        uint32_t mixed = (uint32_t)((uintptr_t)sr_3d_prepare_meshes_source(instance) >> 2);
        for (uint32_t k = 0; k < 3; ++k)
        {
            mixed = (mixed ^ (uint32_t)instance->model.t[k]) * 0x9E3779B1u;
            mixed ^= mixed >> 15;
        }
        uint32_t slot = mixed & (slots - 1);
        while (table[slot] != SR_3D_UNSHARED && !sr_3d_prepare_meshes_alike(&instances[table[slot]], instance, lighting)) { slot = (slot + 1) & (slots - 1); }
        if (table[slot] == SR_3D_UNSHARED) { table[slot] = i; }
        else
        {
            const uint32_t first = table[slot];
            first_of[i] = first;
            first_of[first] = first;
            // The same mesh needs nothing more. Copies have materials of their own.
            if (instance->mesh != instances[first].mesh) { needs[first] |= sr_3d_prepare_meshes_needs(instance->mesh); }
        }
    }
}

// sr_3d_prepare_meshes on run's threads, or the calling thread's alone (run NULL), which works out
// the geometry of every instance, shared or not.
static void sr_3d_prepare_meshes_run(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, uint32_t count, sr_run_parallel_t run)
{
    assert(list != NULL);
    assert(instances != NULL || count == 0);
    if (count == 0 || sr_scissor_is_empty(backbuffer)) { return; }

#if SR_3D_PROFILE || SR_3D_PROFILE_COUNTERS
    // The profiler's counts aren't safe to update from several threads.
    run = NULL;
#endif

    // What the camera and lights give every instance, worked out once, and those of an instance with
    // lights of its own.
    sr_3d_view_t view;
    sr_3d_view_init(&view, camera, lighting);

    if (run == NULL)
    {
        sr_3d_view_t own;
        // One after another, each into its own segment, added before any of them is prepared
        // (so that adding them can't move the others), in the instances' order.
        sr_3d_triangle_list_segment_t* segments = sr_3d_triangle_list_add_segments(list, backbuffer, z_buffer, count);
        if (segments == NULL) { return; }
        for (uint32_t i = 0; i < count; ++i) { sr_3d_prepare_mesh_to(list, &segments[i], backbuffer, z_buffer, camera, sr_3d_view_of(&view, &instances[i], &own), instances[i].mesh, &instances[i].pose, &instances[i].model, instances[i].material, instances[i].fog, instances[i].fade, instances[i].submeshes); }
        return;
    }

    // Which meshes are split (the big ones, so that none keeps one thread busy while the others
    // run out of work) and into how many parts, each of which takes a segment and a job.
    // The parts and the jobs are counted in 64 bits, so that neither can wrap.
    uint32_t split_count = 0;
    uint64_t split_parts = 0;
    uint32_t some_count = 0;            // Those that draw some of their submeshes, which may share a geometry.
    for (uint32_t i = 0; i < count; ++i)
    {
        some_count += instances[i].submeshes != 0 ? 1u : 0u;
        const uint32_t mesh_cost = sr_3d_prepare_meshes_cost(&instances[i]);
        const uint32_t parts = sr_3d_prepare_meshes_parts(mesh_cost);
        if (parts > 1)
        {
            ++split_count;
            split_parts += parts;
        }
    }
    const uint64_t all_jobs = (uint64_t)count - split_count + split_parts;
    const uint32_t jobs = (uint32_t)all_jobs;
    // At most, as which share is only found once there is memory: a group has two instances or more.
    const bool shares = some_count >= 2 && some_count <= UINT32_MAX / 8;
    const uint32_t groups_most = shares ? some_count / 2 : 0;
    const uint64_t splits_most = (uint64_t)split_count + (shares ? some_count : 0);
    uint32_t slots = 0;
    if (shares) { for (slots = 4; slots < 2 * some_count; slots *= 2) {} }

    // The jobs' memory: their order and costs, each instance's segment, the transforming jobs,
    // which instances share a geometry and what they need of it, the geometries and the instances
    // that use them. None if there are more jobs than a uint32_t counts (then there are no more
    // split parts either) or their bytes don't fit a size_t.
    size_t words = 0;
    size_t order_bytes = 0;
    size_t geometry_bytes = 0;
    size_t split_bytes = 0;
    size_t bytes = 0;
    const bool sized = all_jobs <= UINT32_MAX && sr_3d_size_mul(jobs, 2, &words) && sr_3d_size_add(words, count, &words) &&
        sr_3d_size_add(words, (size_t)split_parts, &words) && sr_3d_size_add(words, groups_most, &words) &&
        (!shares || (sr_3d_size_add(words, count, &words) && sr_3d_size_add(words, count, &words) && sr_3d_size_add(words, slots, &words))) && sr_3d_size_mul(sizeof(uint32_t), words, &order_bytes) &&
        sr_3d_size_align(order_bytes, &order_bytes) && sr_3d_size_mul(sizeof(sr_3d_prepare_meshes_geometry_t), (size_t)split_count + groups_most, &geometry_bytes) &&
        sr_3d_size_align(geometry_bytes, &geometry_bytes) && count + splits_most * SR_3D_SPLIT_PARTS <= UINT32_MAX &&
        sr_3d_size_mul(sizeof(sr_3d_prepare_meshes_split_t), (size_t)splits_most, &split_bytes) &&
        sr_3d_size_add(order_bytes, geometry_bytes, &bytes) && sr_3d_size_add(bytes, split_bytes, &bytes);
    uint8_t* memory = sized ? (uint8_t*)sr_3d_triangle_list_grow(list->allocator, list->jobs, 0, &list->jobs_capacity, bytes, 512) : NULL;
    // Kept now: growing it freed the old block, and the list frees it even if nothing below
    // gets to use it.
    if (memory != NULL) { list->jobs = memory; }

    // A segment for each job, added before any of them is prepared (so that adding them can't
    // move the others), in the instances' order and each split instance's parts in order. With
    // no room to order or split them, the instances whole, in the order given.
    sr_3d_triangle_list_segment_t* segments = sr_3d_triangle_list_add_segments(list, backbuffer, z_buffer, memory != NULL ? jobs : count);
    if (segments == NULL) { return; }
    sr_3d_prepare_meshes_t prepare = { list, segments, backbuffer, z_buffer, camera, &view, instances, count, NULL, NULL, NULL, NULL, NULL };
    if (memory == NULL)
    {
        run(&sr_3d_prepare_meshes_job, &prepare, count);
        return;
    }
    uint32_t* order = (uint32_t*)memory;
    uint32_t* cost = order + jobs;
    uint32_t* segment_of = cost + jobs;
    uint32_t* transforms = segment_of + count;
    uint32_t* first_of = shares ? transforms + split_parts + groups_most : NULL;
    uint32_t* needs = shares ? first_of + count : NULL;
    sr_3d_prepare_meshes_geometry_t* geometries = (sr_3d_prepare_meshes_geometry_t*)(memory + order_bytes);
    sr_3d_prepare_meshes_split_t* splits = (sr_3d_prepare_meshes_split_t*)(memory + order_bytes + geometry_bytes);
    prepare.order = order;
    prepare.segment_of = segment_of;
    prepare.transforms = transforms;
    prepare.geometries = geometries;
    prepare.splits = splits;
    if (shares) { sr_3d_prepare_meshes_share(instances, count, lighting, first_of, needs, needs + count, slots); }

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
    uint32_t geometry_count = 0;
    uint32_t transform = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_3d_mesh_t* mesh = instances[i].mesh;
        const uint32_t mesh_cost = sr_3d_prepare_meshes_cost(&instances[i]);
        const uint32_t parts = sr_3d_prepare_meshes_parts(mesh_cost);
        segment_of[i] = segment;
        uint32_t codes[SR_3D_SPLIT_PARTS];
        uint32_t costs[SR_3D_SPLIT_PARTS];
        const uint32_t first = shares ? first_of[i] : SR_3D_UNSHARED;
        if (parts == 1 && first == SR_3D_UNSHARED)
        {
            codes[0] = i;
            costs[0] = mesh_cost;
        }
        else
        {
            sr_3d_prepare_meshes_split_t* split = &splits[split_index];
            const uint32_t submeshes = instances[i].submeshes;
            split->segment = segment;
            split->mesh = mesh;
            split->submeshes = submeshes;
            if (first != SR_3D_UNSHARED && first != i)
            {
                // Its group's first instance came before it, and left its geometry's index.
                split->geometry = first_of[first];
            }
            else
            {
                // A large mesh's geometry is started here, on this thread: its transforms, light
                // and scratch (in its first part's segment), for the jobs that transform it.
                sr_3d_prepare_meshes_geometry_t* shared = &geometries[geometry_count];
                shared->instance = i;
                shared->segment = segment;
                shared->parts = parts;
                shared->needs = first == i ? needs[i] : 0;
                shared->visible = parts == 1 || sr_3d_prepare_meshes_begin(&prepare, shared);
                for (uint32_t k = 0; shared->visible && k < parts; ++k) { transforms[transform++] = geometry_count * SR_3D_SPLIT_PARTS + k; }
                split->geometry = geometry_count;
                if (first == i) { first_of[i] = geometry_count; }
                ++geometry_count;
            }
            // Where its parts' strips start.
            sr_3d_prepare_meshes_cut(mesh, submeshes, parts, split->cuts);
            for (uint32_t k = 0; k < parts; ++k)
            {
                codes[k] = count + split_index * SR_3D_SPLIT_PARTS + k;
                // A part's cost: its strips' vertices, as its positions are transformed first.
                uint32_t part_cost = 0;
                for (uint32_t s = split->cuts[k].submesh; s <= split->cuts[k + 1].submesh && s < mesh->submeshes_count; ++s)
                {
                    const uint32_t first_vertex = s == split->cuts[k].submesh ? split->cuts[k].vertex : 0;
                    const uint32_t end = s == split->cuts[k + 1].submesh ? split->cuts[k + 1].vertex : mesh->submeshes[s].strips_count;
                    if (!sr_3d_submesh_drawn(submeshes, s)) { continue; }
                    part_cost += end > first_vertex ? end - first_vertex : 0;
                }
                costs[k] = part_cost;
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

    // The geometries' positions and normals, then from the bounds of those transformed in several
    // jobs whether each can reach the scissor, and how.
    if (transform > 0)
    {
        run(&sr_3d_prepare_meshes_transform_job, &prepare, transform);
        for (uint32_t g = 0; g < geometry_count; ++g)
        {
            sr_3d_prepare_meshes_geometry_t* shared = &geometries[g];
            if (!shared->visible || shared->parts == 1) { continue; }
            sr_3d_bounds_t bounds = shared->bounds[0];
            for (uint32_t k = 1; k < shared->parts; ++k)
            {
                const sr_3d_bounds_t* part = &shared->bounds[k];
                if (part->min_x < bounds.min_x) { bounds.min_x = part->min_x; }
                if (part->min_y < bounds.min_y) { bounds.min_y = part->min_y; }
                if (part->max_x > bounds.max_x) { bounds.max_x = part->max_x; }
                if (part->max_y > bounds.max_y) { bounds.max_y = part->max_y; }
                bounds.behind += part->behind;
            }
            shared->visible = sr_3d_bound(&shared->geometry, backbuffer, &bounds);
        }
    }

    run(&sr_3d_prepare_meshes_job, &prepare, jobs);
}

void sr_3d_prepare_meshes_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* instances, sr_3d_prepare_meshes_args_t args)
{
    assert(list != NULL);
    for (uint32_t i = 0; i < args.count; ++i) { assert(instances[i].mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES); }
    backbuffer = sr_3d_prepare_target(list, backbuffer, z_buffer);
    lighting = sr_3d_lighting_or_none(lighting, backbuffer, z_buffer);
    SR_PROBE_BEGIN(prepare_meshes);
    sr_3d_prepare_meshes_run(list, backbuffer, z_buffer, camera, lighting, instances, args.count, sr_3d_run(backbuffer, args.run));
    SR_PROBE_END(prepare_meshes);
}

void sr_3d_prepare_sprites_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_prepare_sprites_args_t args)
{
    assert(list != NULL && camera != NULL);
    assert(sprites != NULL || args.count == 0);
    backbuffer = sr_3d_prepare_target(list, backbuffer, z_buffer);
    if (args.count == 0 || sr_scissor_is_empty(backbuffer)) { return; }
    // Depth alone has no colour to fog.
    if (sr_3d_depth_only(backbuffer, z_buffer)) { args.fog = NULL; }
    sr_3d_triangle_list_segment_t* segment = sr_3d_triangle_list_add_segments(list, backbuffer, z_buffer, 1);
    if (segment == NULL) { return; }
    sr_3d_emit_sprites(list, segment, backbuffer, z_buffer, camera, sprites, args.count, args.fog);
}

// What a particle's sprite instance doesn't hold. The two are apart so that the instances are an
// array sr_3d_draw_sprites() takes.
typedef struct sr_3d_particle_motion_t
{
    sr_fixed_t velocity[3];
    // What the last step rounded off the position, in 1/4096ths of its smallest step: a slow
    // particle at a high frame rate would otherwise stand still.
    uint16_t remainders[3];
    uint16_t scale;                     // Its share of the emitter's scale, up to 2.
    sr_fixed_t age;
    sr_fixed_t lifetime;
} sr_3d_particle_motion_t;

// The longest life, 2^20 in sr_fixed_t's units. Products below stay in 32 bits by it, as 64-bit
// arithmetic is slow on the ESP32: a time up to it times a fraction (12 bits).
#define SR_3D_PARTICLES_MAX_LIFETIME SR_INT32_TO_FIXED(256)
// The fraction bits of a rate times a time.
#define SR_3D_PARTICLES_BIRTH_SHIFT (2 * SR_FIXED_SHIFT)

// The next random number, by splitmix: a counter whose bits are mixed, so that any seed will do and
// seeds next to each other have nothing in common.
static uint32_t sr_3d_particles_random(sr_3d_particles_t* particles)
{
    uint32_t n = particles->random += 0x9e3779b9u;
    n = (n ^ (n >> 16)) * 0x85ebca6bu;
    n = (n ^ (n >> 13)) * 0xc2b2ae35u;
    return n ^ (n >> 16);
}

// n * share, for a share from -2 to 2, rounded down: SR_FIXED_MUL() in 32 bits, n's whole and
// fraction parts multiplied apart.
static inline sr_fixed_t sr_3d_particles_share(sr_fixed_t n, int32_t share)
{
    return (n >> SR_FIXED_SHIFT) * share + (((n & SR_FIXED_FRAC_MASK) * share) >> SR_FIXED_SHIFT);
}

// speed * seconds, exactly, in 32 bits: what is rounded off goes to remainder, which is added to the
// next. Seconds is at most SR_3D_PARTICLES_MAX_LIFETIME.
static inline sr_fixed_t sr_3d_particles_travel(sr_fixed_t speed, sr_fixed_t seconds, uint16_t* remainder)
{
    const uint32_t fraction = (uint32_t)(speed & SR_FIXED_FRAC_MASK) * (uint32_t)seconds + *remainder;
    *remainder = (uint16_t)(fraction & (uint32_t)SR_FIXED_FRAC_MASK);
    return (speed >> SR_FIXED_SHIFT) * seconds + (sr_fixed_t)(fraction >> SR_FIXED_SHIFT);
}

// A random number from -variation to variation, one of 8192 steps.
static sr_fixed_t sr_3d_particles_vary(sr_3d_particles_t* particles, sr_fixed_t variation)
{
    return sr_3d_particles_share(variation, (int32_t)sr_3d_particles_random(particles) >> (31 - SR_FIXED_SHIFT));
}

// Moves a particle by a step in which its velocity changes by velocity_change, evenly: by the
// velocity halfway, which is exact, so that how time is divided into steps doesn't show.
static void sr_3d_particles_move(sr_3d_sprite_instance_t* sprite, sr_3d_particle_motion_t* motion, const sr_fixed_t* velocity_change, sr_fixed_t seconds)
{
    for (uint32_t i = 0; i < 3; ++i)
    {
        sprite->position[i] += sr_3d_particles_travel(motion->velocity[i] + velocity_change[i] / 2, seconds, &motion->remainders[i]);
        motion->velocity[i] += velocity_change[i];
    }
}

// Sets a particle's frame, fade and scale by its age.
static void sr_3d_particles_show(const sr_3d_particles_emitter_t* emitter, sr_3d_sprite_instance_t* sprite, const sr_3d_particle_motion_t* motion)
{
    // The share of its life gone, under 1.
    const int32_t share = (int32_t)(((uint32_t)motion->age << SR_FIXED_SHIFT) / (uint32_t)motion->lifetime);
    sprite->frame = (uint16_t)(((uint32_t)share * sprite->sprite->sheet->count) >> SR_FIXED_SHIFT);
    const int32_t fade_change = (int32_t)emitter->fade_death - emitter->fade_birth;
    sprite->fade = (uint8_t)(emitter->fade_birth + ((fade_change * share) >> SR_FIXED_SHIFT));
    sr_fixed_t scale = SR_FIXED_1;
    if ((emitter->scale_birth | emitter->scale_death) != 0)
    {
        scale = emitter->scale_birth + sr_3d_particles_share(emitter->scale_death - emitter->scale_birth, share);
    }
    scale = sr_3d_particles_share(scale, motion->scale);
    // An instance's scale of 0 means 1: a particle that has shrunk to nothing takes the smallest.
    if (scale <= 0) { scale = SR_FIXED_EPSILON; }
    sprite->scale[0] = scale;
    sprite->scale[1] = scale;
}

// Adds a particle born age ago, unless its life is already over. There must be room for it.
static void sr_3d_particles_add(sr_3d_particles_t* particles, sr_fixed_t age)
{
    assert(particles->count < particles->capacity);
    const sr_3d_particles_emitter_t* emitter = &particles->emitter;
    assert(emitter->sprite != NULL && emitter->sprite->sheet != NULL);
    assert(emitter->lifetime_variation >= 0 && emitter->lifetime > emitter->lifetime_variation);
    assert(emitter->lifetime < SR_3D_PARTICLES_MAX_LIFETIME - emitter->lifetime_variation);
    assert(emitter->scale_birth >= 0 && emitter->scale_death >= 0);
    assert(emitter->scale_variation >= 0 && emitter->scale_variation <= SR_FIXED_1);

    sr_3d_sprite_instance_t* sprite = &particles->sprites[particles->count];
    sr_3d_particle_motion_t* motion = &particles->motions[particles->count];
    memset(sprite, 0, sizeof(*sprite));
    memset(motion, 0, sizeof(*motion));
    sprite->sprite = emitter->sprite;
    sr_fixed_t position[3];
    sr_fixed_t velocity[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        position[i] = sr_3d_particles_vary(particles, emitter->position_variation[i]);
        velocity[i] = emitter->velocity[i] + sr_3d_particles_vary(particles, emitter->velocity_variation[i]);
    }
    sr_3d_transform_point(sprite->position, &particles->transform, position);
    sr_3d_transform_direction(motion->velocity, &particles->transform, velocity);
    motion->lifetime = emitter->lifetime + sr_3d_particles_vary(particles, emitter->lifetime_variation);
    motion->scale = (uint16_t)(SR_FIXED_1 + sr_3d_particles_vary(particles, emitter->scale_variation));
    if ((emitter->flags & SR_3D_PARTICLES_FLIP) != 0)
    {
        sprite->flags = (uint8_t)((sr_3d_particles_random(particles) >> 30) & (SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y));
    }
    if (age >= motion->lifetime) { return; }

    motion->age = age;
    if (age > 0)
    {
        sr_fixed_t velocity_change[3];
        for (uint32_t i = 0; i < 3; ++i)
        {
            uint16_t remainder = 0;
            velocity_change[i] = sr_3d_particles_travel(emitter->acceleration[i], age, &remainder);
        }
        sr_3d_particles_move(sprite, motion, velocity_change, age);
    }
    sr_3d_particles_show(emitter, sprite, motion);
    ++particles->count;
}

// How many whole particles are due in a time at a rate, with births, the fraction of one due before
// it, which is set to the fraction left. In 32 bits: the rate's whole part, under 4096, and its
// fraction are multiplied apart, by at most SR_3D_PARTICLES_MAX_LIFETIME.
static uint32_t sr_3d_particles_due(sr_fixed_t rate, sr_fixed_t seconds, uint32_t* births)
{
    assert(rate >= 0 && rate < SR_INT32_TO_FIXED(4096));
    const uint32_t fraction_mask = ((uint32_t)1 << SR_3D_PARTICLES_BIRTH_SHIFT) - 1;
    const uint32_t whole = (uint32_t)(rate >> SR_FIXED_SHIFT) * (uint32_t)seconds;
    const uint32_t part = (uint32_t)(rate & SR_FIXED_FRAC_MASK) * (uint32_t)seconds;
    const uint32_t fraction = *births + ((whole & (uint32_t)SR_FIXED_FRAC_MASK) << SR_FIXED_SHIFT) + (part & fraction_mask);
    *births = fraction & fraction_mask;
    return (whole >> SR_FIXED_SHIFT) + (part >> SR_3D_PARTICLES_BIRTH_SHIFT) + (fraction >> SR_3D_PARTICLES_BIRTH_SHIFT);
}

// How long ago a particle was born that count others and a fraction (births) were due after: their
// number over the rate. With many, the fraction and the rate give up bits to keep it in 32.
static sr_fixed_t sr_3d_particles_born_ago(sr_fixed_t rate, uint32_t count, uint32_t births)
{
    uint32_t shift = 0;
    while ((count >> (32 - SR_3D_PARTICLES_BIRTH_SHIFT + shift)) != 0) { shift += 4; }
    const uint32_t due = (count << (SR_3D_PARTICLES_BIRTH_SHIFT - shift)) | (births >> shift);
    return (sr_fixed_t)(due / (((uint32_t)rate >> shift) + (shift != 0 ? 1u : 0u)));
}

sr_3d_particles_t* sr_3d_particles_create(const sr_3d_particles_emitter_t* emitter, uint32_t capacity, uint32_t seed, sr_allocator_t allocator)
{
    assert(emitter != NULL);
    assert(allocator.allocate != NULL && allocator.free != NULL);
    const size_t particle_size = sizeof(sr_3d_sprite_instance_t) + sizeof(sr_3d_particle_motion_t);
    if (capacity == 0 || capacity > (INT32_MAX - sizeof(sr_3d_particles_t)) / particle_size) { return NULL; }

    // The system, then its sprites, then their motions, which need no more alignment than those
    // before them.
    sr_3d_particles_t* particles = (sr_3d_particles_t*)allocator.allocate(allocator.data, sizeof(sr_3d_particles_t) + particle_size * capacity);
    if (particles == NULL) { return NULL; }
    memset(particles, 0, sizeof(*particles));
    particles->emitter = *emitter;
    sr_3d_transform_identity(&particles->transform);
    particles->sprites = (sr_3d_sprite_instance_t*)(particles + 1);
    particles->motions = (sr_3d_particle_motion_t*)(particles->sprites + capacity);
    particles->capacity = capacity;
    particles->random = seed;
    particles->allocator = allocator;
    return particles;
}

void sr_3d_particles_destroy(sr_3d_particles_t* particles)
{
    if (particles != NULL)
    {
        const sr_allocator_t allocator = particles->allocator;
        allocator.free(allocator.data, particles);
    }
}

void sr_3d_particles_advance(sr_3d_particles_t* particles, sr_fixed_t seconds)
{
    assert(particles != NULL);
    assert(seconds >= 0);
    assert(particles->count <= particles->capacity);
    SR_PROBE_BEGIN(particles_advance);
    const sr_3d_particles_emitter_t* emitter = &particles->emitter;

    // Nothing lives longer, so a longer step does the same.
    if (seconds > SR_3D_PARTICLES_MAX_LIFETIME) { seconds = SR_3D_PARTICLES_MAX_LIFETIME; }

    // The change is the same for every particle, and so is what rounding it leaves for the next.
    sr_fixed_t velocity_change[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        velocity_change[i] = sr_3d_particles_travel(emitter->acceleration[i], seconds, &particles->remainders[i]);
    }

    // Those that live on move down over those that don't, which keeps them in order: alpha blended
    // particles would flicker if they changed places.
    uint32_t live = 0;
    for (uint32_t i = 0; i < particles->count; ++i)
    {
        if (particles->motions[i].age + seconds >= particles->motions[i].lifetime) { continue; }
        sr_3d_sprite_instance_t* sprite = &particles->sprites[live];
        sr_3d_particle_motion_t* motion = &particles->motions[live];
        if (live != i)
        {
            *sprite = particles->sprites[i];
            *motion = particles->motions[i];
        }
        motion->age += seconds;
        sr_3d_particles_move(sprite, motion, velocity_change, seconds);
        sr_3d_particles_show(emitter, sprite, motion);
        ++live;
    }
    particles->count = live;

    // Those born, the oldest first: each at the time in the step when a whole particle was due. Those
    // born longer ago than any particle lives are skipped.
    if (emitter->rate > 0)
    {
        uint32_t born = sr_3d_particles_due(emitter->rate, seconds, &particles->births);
        uint32_t unused = 0;
        const uint32_t most = sr_3d_particles_due(emitter->rate, emitter->lifetime + emitter->lifetime_variation, &unused) + 1;
        if (born > most) { born = most; }
        while (born > 0 && particles->count < particles->capacity)
        {
            --born;
            sr_3d_particles_add(particles, sr_3d_particles_born_ago(emitter->rate, born, particles->births));
        }
    }
    SR_PROBE_END(particles_advance);
}

void sr_3d_particles_burst(sr_3d_particles_t* particles, uint32_t count)
{
    assert(particles != NULL);
    const uint32_t room = particles->capacity - particles->count;
    if (count > room) { count = room; }
    for (uint32_t i = 0; i < count; ++i) { sr_3d_particles_add(particles, 0); }
}

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

#endif // SR_3D_IMPLEMENTATION

/*
    zlib License

    Copyright (c) 2023-2026 Michael Steliaros

    This software is provided 'as-is', without any express or implied
    warranty. In no event will the authors be held liable for any damages
    arising from the use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
       claim that you wrote the original software. If you use this software
       in a product, an acknowledgment in the product documentation would be
       appreciated but is not required.
    2. Altered source versions must be plainly marked as such, and must not be
       misrepresented as being the original software.
    3. This notice may not be removed or altered from any source distribution.
*/
