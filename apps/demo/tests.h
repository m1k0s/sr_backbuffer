#pragma once

#include "sr_backbuffer.h"
#include "sr_3d.h"

/*
 * 1 to draw the heavier variants of some scenes (100 triangles in test_tris, a grid of
 * texts, bitmaps and pixmaps in test_text, test_bitmap and test_pixmap), to load the
 * rasterizer more than the usual frame does.
 */
#ifndef TESTS_STRESS
#define TESTS_STRESS 0
#endif

#ifdef  __cplusplus
extern "C" {
#endif

void test_fixed(void);
void test_interpolation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool toggle);
void test_arcs(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy);
void test_aa_shapes(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy);
void test_thick_outlines(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy);
void test_aa_outlines(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_aa_polygons(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_tris(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_rect_multi_color(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_lines(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_shapes(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_text(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, const sr_font_t* const font);
void test_bitmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* bitmap);
void test_pixmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* pixmap);
void test_image_scaling(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_image_bilinear(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
// Alpha pixmaps (tests_alpha_pixmaps.c): blended at 1x, scaled, mirrored and clipped, over gradients.
void test_alpha_pixmaps(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_aa_lines(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_scissor_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_text_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_large_gradients(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_polygons(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// What the other scenes don't draw (tests_edge_cases.c): the calls none makes, shapes at
// their limits, lines the scissor clips, missing glyphs, and pixmap scaled to slivers.
void test_edge_cases(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* pixmap);

/*
 * Scenes that check the Nuklear renderer (tests_nuklear_backend.c), each with a Nuklear context
 * of its own. test_nuklear_strokes: every outline Nuklear draws at stroke thicknesses of 1 to 6
 * pixels, and rects with alpha 0 and 128 over them. test_nuklear_scissor: two windows that
 * overhang a box set as the scissor, which must cut them off and be left as it was.
 * test_nuklear_style sets the app's Nuklear colours on a context.
 */
struct nk_context;
void test_nuklear_strokes(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_nuklear_scissor(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_nuklear_style(struct nk_context* ctx);

/*
 * The performance suite (tests_perf.c): times the rasterizer's functions, the scenes above,
 * a whole frame and presenting it, and Nuklear's demo and test_nuklear_strokes, and writes
 * the results to platform_log(). Takes several seconds. On a banded display it times only
 * Nuklear. The bitmap and pixmap are the app's test images; their scissors are reset.
 */
void test_perf(sr_display_t* display, sr_backbuffer_t* bitmap, sr_backbuffer_t* pixmap);
void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_3d_scene(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// test_3d_scene in two halves: everything up to the pixels (it writes nothing to the
// backbuffer, so it can run while the last frame is still being sent), a mesh at a time, then
// the pixels, in bands of rows. run runs the meshes' and then the bands' jobs at the same
// time (NULL: the display's threads; sr_run_serial: in turn). test_3d_scene does both in one band on the calling thread.
void test_3d_scene_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
// Limits a pan (ox, oy, in pixels) to how far the scene pans its camera on a backbuffer this
// tall, so that panning back moves the view at once rather than first undoing what went past.
void test_3d_scene_limit_offset(uint16_t height, sr_fixed_t* ox, sr_fixed_t* oy);
void test_3d_scene_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run);
// test_3d_scene drawn a mesh at a time with sr_3d_draw_mesh on run's threads (NULL: the
// backbuffer's), as an app that builds no triangle list draws it. With clear, it starts with
// sr_3d_clear to black, which the scene covers, rather than clearing only the z-buffer. With
// prepass, the meshes that write depth are drawn first with a SR_3D_COLOR_WRITE_OFF material,
// which draws the same pixels.
void test_3d_scene_meshes(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_run_parallel_t run, bool clear, bool prepass);
// test_3d_scene from a fixed camera, overgrown with plants near and far: what doesn't move is
// drawn once (staged) into a pixmap and its z-buffer, and each frame is cleared to them
// (sr_3d_clear's .image and .depth) and only the character drawn, which spins by sina and cosa
// and can be dragged and crates selected as in test_3d_scene. Without staged, everything is
// drawn every frame: the same pixels. Before sr_display_wait: it draws through the display's
// queue, on run's threads (NULL: the display's).
void test_3d_scene_staged(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, bool staged, sr_run_parallel_t run);
// Picking (sr_3d_pick_mesh) in test_3d_scene as it was last prepared. A press at a point of the
// backbuffer selects the crate there, which is then drawn lit up, or grabs the character, and
// returns whether it grabbed it: a drag then moves the character along the floor, keeping the
// point grabbed under the point dragged to, until released. A press anywhere else deselects.
bool test_3d_scene_press(int32_t x, int32_t y);
void test_3d_scene_drag(int32_t x, int32_t y);
void test_3d_scene_release(void);
// test_3d_scene "ray-traced": a row of dots, size pixels square, spacing pixels apart from
// spacing / 2 on, centred on row y, each coloured by the instance the ray through its centre
// meets, shaded by the hit's normal; black where it meets none. Returns how many rays it cast.
// test_3d_scene_picking draws the scene and dots over it, every 8 pixels, to show they match.
uint32_t test_3d_scene_trace(sr_backbuffer_t* backbuffer, int32_t y, int32_t spacing, int32_t size);
void test_3d_scene_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// test_3d_scene ray-traced a few rays a frame, to show picking at interactive rates: an image
// half the scissor's size, a ray a pixel, traced row by row and over again, each frame
// rays more, then drawn scaled over the scissor. Pixels not yet traced since
// test_3d_scene_trace_start show the scene through. Call after test_3d_scene_draw.
void test_3d_scene_trace_start(sr_backbuffer_t* backbuffer);
void test_3d_scene_trace_step(sr_backbuffer_t* backbuffer, uint32_t rays);
// A dot for a ray traced as test_3d_scene_trace draws them: picked, an instance's index (-1 for
// none), coloured from a palette by it and shaded by the hit's normal towards the light.
void test_3d_pick_dot(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t size, int32_t picked, const sr_3d_hit_t* hit, const sr_fixed_t* towards_light);
// The Utah teapot, lit, over a gradient filling the scissor, rocking and turning at time ms,
// then turned by turn (a rotation in view space, or NULL for none), in a 480x320 viewport (or
// 240x160 with half) centred in the backbuffer: one big mesh. Comes in the same two halves as test_3d_scene;
// test_3d_teapot does both in one band on the calling thread.
void test_3d_teapot(sr_backbuffer_t* backbuffer, uint32_t ms, const sr_3d_quaternion_t* turn, bool half, sr_fixed_t ox, sr_fixed_t oy);
void test_3d_teapot_prepare(sr_backbuffer_t* backbuffer, uint32_t ms, const sr_3d_quaternion_t* turn, bool half, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
void test_3d_teapot_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run);
// Three Utah teapots, matte, glossy (a specular highlight) and flat (lit once per triangle),
// under a warm light, turning with the angle: the shading a material can have. Comes in the
// same two halves as test_3d_scene; the prepare takes which teapots to draw (bits of
// TEST_3D_SHADING_ALL: one alone is centred, to time each material on the same geometry).
// test_3d_shading draws all three, in one band on the calling thread.
#define TEST_3D_SHADING_MATTE 0x1
#define TEST_3D_SHADING_GLOSSY 0x2
#define TEST_3D_SHADING_FLAT 0x4
#define TEST_3D_SHADING_ALL (TEST_3D_SHADING_MATTE | TEST_3D_SHADING_GLOSSY | TEST_3D_SHADING_FLAT)
void test_3d_shading(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_3d_shading_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint32_t teapots, uint16_t band_count, sr_run_parallel_t run);
void test_3d_shading_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run);
// A cube for every scanline function a material can pick, in a grid: a column per kind
// (smooth, smooth textured, replace, flat, flat textured) and a row per depth mode, each between
// pieces that show what its depth mode does, turning with the angle with the near plane
// cutting their corners.
void test_3d_materials(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// Decals on turning walls (tests_3d_depth_offset.c): a column per depth offset, from none to one
// that hides the decal, in a near row and a far one.
void test_3d_depth_offset(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// Meshes under several lights (tests_3d_lights.c): an ambient, a directional and a spot light, and an
// omni one that goes round with the angle, on a floor, teapots, a cube and a character.
void test_3d_lights(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// An isometric view through an orthographic camera (tests_3d_orthographic.c), turning: a
// textured floor, cubes of each kind in fog, a pillar the near plane cuts, a decal and trees.
void test_3d_orthographic(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// test_3d_orthographic with dots over it every 8 pixels, as test_3d_scene_picking draws them:
// picking through an orthographic camera.
void test_3d_orthographic_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// Textures with mipmaps, near to far (tests_3d_mipmaps.c): a floor beside one without, keyed fences,
// alpha panes and affine crates.
void test_3d_mipmaps(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// Meshes the other 3D scenes don't draw (tests_3d_edge_cases.c): a repeated texture, cubes
// flattened by their transforms, a row of cubes through a triangle list, a cube far off to the
// side, and a floor clipped against the guard band.
void test_3d_edge_cases(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// A hand-built skinned mesh (tests_3d_skinning.c): the column on three bones, swaying with a
// cube on its top bone, twisting stretched, and blended from one clip into the other.
void test_3d_skinning(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// Assets (tests_3d_assets.c): meshes, a clip, materials sharing a texture, and sprites, drawn
// from their structs, or from_pack from an asset pack written of them, which draws the same.
void test_3d_assets(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool from_pack);
// A font as an asset pack gives it (tests_3d_assets.c), which draws as the font does: the
// first call for each font writes a pack of it and loads it, through the backbuffer's
// allocator, and later ones give the same font again. At most 16 fonts.
const sr_font_t* test_assets_font(sr_backbuffer_t* backbuffer, const sr_font_t* font);
// Sprites (tests_3d_sprites.c): a forest of keyed trees on a floor around a cube, an explosion
// animated by frame and labels at their own size, the camera circling with the angle; and a
// sprite sheet in 2D over the top left corner. Comes in the same two halves as test_3d_scene,
// the draw taking the pan again for the 2D; test_3d_sprites draws it whole, by sr_3d_draw_mesh and
// sr_3d_draw_sprites, which a display queues.
void test_3d_sprites(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy);
void test_3d_sprites_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
void test_3d_sprites_draw(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy, sr_run_parallel_t run);
// Picking test_3d_sprites as it was last drawn or prepared: a press at a point of the backbuffer
// selects the sprite drawn there, or deselects. test_3d_sprites_picking draws it with dots over
// it every 8 pixels, coloured by the mesh or sprite each point shows, as test_3d_scene_picking.
void test_3d_sprites_press(int32_t x, int32_t y);
void test_3d_sprites_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy);
// Blending (tests_3d_blending.c): alpha pixmaps' sprites, additive ones and faded ones around a
// cube on a floor, some beyond it in fog, the camera circling with the angle and fades and glows
// pulsing with the frame. Comes in the same two halves as test_3d_sprites; test_3d_blending
// draws it whole.
void test_3d_blending(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy);
void test_3d_blending_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
void test_3d_blending_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run);
// Particles (tests_3d_particles.c): a fire with smoke on a cube, a fountain, bursts and a comet that
// leaves a trail, the camera circling with the angle. Each frame is a thirtieth of a second.
void test_3d_particles(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy);
// Particles that a world's nodes hold (tests_3d_particles.c): fires with smoke, one of them small and
// faded, around a pane of glass, a comet that an animation moves and an explosion shown again and again.
void test_scene_particles(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy);
// A world of sr_3d_scene.h's (tests_scene_graph.c): a turning box and stars on a floor in fog, and
// two characters with swords on their arms' bones, one faded, seen from a boom that swings with
// the angle. test_scene_graph_by_hand draws the same pixels with sr_3d's own calls: directly, or
// with a band_count, through a triangle list of that many on run's threads, once a frame. With
// from_pack, the prefabs and the scene are from an asset pack, and the pixels are the same.
void test_scene_graph(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool from_pack);
void test_scene_graph_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
// Another world: a car whose windows show a tree and bushes from both sides, a fading crate and two
// other layers, from a camera that goes round as sina goes from -1 to 1.
void test_scene_order(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy);
void test_scene_order_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run);
// test_scene_order's world over a background image, then a 3D HUD over it: a world of its own with
// its own camera, over the car whatever its depth. A box turning with the angle, and stars.
void test_scene_over(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_scene_over_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
// A third world, animated: a door that opens, then shuts, and two characters with clips of their own,
// at a time that goes from 0 to 2 seconds as sina goes from -1 to 1.
void test_scene_animation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy);
void test_scene_animation_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy);
// A fourth world, of crates of one mesh whose nodes have materials of their own: two animated, one
// recoloured by the game and one as the mesh has them, at a time that goes as test_scene_animation's.
void test_scene_materials(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy);
void test_scene_materials_by_hand(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t ox, sr_fixed_t oy);
// What test_motion shows: a ball, where it is, and the motion sensors' readings
// (platform_motion_t's, along the backbuffer's axes).
typedef struct
{
    sr_fixed_t ball_x;              // -1 to 1: from the box's left wall to its right
    sr_fixed_t ball_y;              // -1 to 1: from its top to its bottom
    sr_fixed_t acceleration[3];     // x, y and z, in g
    sr_fixed_t rotation_rate[3];    // x, y and z, in degrees a second
    sr_fixed_t spin;                // the rotation rate about z, added up, in degrees: 0 to under 360
} test_motion_t;
// A ball in a box filling the scissor (tests_motion.c), with down as an arrow from the centre
// (green while the screen faces up, red while it faces down), a needle round a dial turned back
// by the spin, which keeps pointing one way as the screen turns, and a bar for each reading
// along the bottom: the acceleration's in cyan (2 g full), the rotation rate's in magenta (360
// degrees a second full).
void test_motion(sr_backbuffer_t* backbuffer, const test_motion_t* motion, sr_fixed_t ox, sr_fixed_t oy);

#ifdef  __cplusplus
}
#endif
