// The check driver, for coverage.sh and regression.sh: draws every scene the app can show, each
// on its own in frames of its own, at many angles, pans and scissors, on whole-frame, banded and
// resized displays, then the Nuklear demo with the mouse moved and clicked, and hashes what each
// frame sends to the display (64-bit FNV-1a over the rects, and over their pixels a word at a
// time).
//
//   check                 runs every frame, then the perf suite (coverage.sh: what code runs)
//   check --hashes        prints a line per setting and scene: its frames' hashes, folded
//   check --frames        prints a line per frame: setting, scene, index and hash
//   check --counters      prints a line per setting and scene that draws meshes: its frames
//                         and sr_3d.h's counters, summed (SR_3D_PROFILE_COUNTERS builds: the
//                         profile configuration; regression.sh --counters runs it)
//   check --dump DIR ID   writes frames, named setting/scene/index (as --frames prints them),
//                         to DIR as PPM files
//
// To debug a frame, temporary code in the library can test check_frame_selected, true while a
// frame --dump names draws, from its first draw call to the end of its present (a banded
// display draws inside present), and print check_frame_id, which names the frame then drawing:
//
//   extern bool check_frame_selected;
//   if (check_frame_selected) fprintf(stderr, ...);
//
// Only check defines them: such code builds into regression.sh's configurations, not the apps.
//
// It also checks what must hold whatever the golden hashes say: the 3D scene draws the same
// pixels with its list split into 1, 3 or 8 bands, and what draws no pixels (library_checks:
// the creation functions free what they took when an allocation fails, and so on). A run
// that finds otherwise exits with 1.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"
#include "sr_backbuffer.h"
#include "noto_sans_mono_regular_8pt_7b.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "noto_serif_regular_7pt_7b.h"
#include "font8x8_basic.h"
#include "minogram_6x10.h"
#include "cube.h"
#include "utah_teapot.h"
#include "meshes/test_character.h"
#include "noto_sans_regular_8pt_7b.h"
#include "noto_sans_regular_13pt_7b.h"
#include "noto_serif_regular_12pt_7b.h"
#include "proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "sr_3d.h"
#define SR_ASSETS_WRITER 1
#include "sr_assets.h"
#include "tests_nuklear.h"
#include "check_assets.h"
#include "check_scene.h"
#include "check_sprites.h"
#include "check_probes.h"

static void* allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void deallocate(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

// What a frame draws a scene with.
typedef struct
{
    sr_backbuffer_t* bb;
    sr_backbuffer_t* bitmap;
    sr_backbuffer_t* pixmap;
    int32_t degrees;
    sr_fixed_t s, c, ox, oy;
} frame_t;

typedef struct
{
    const char* name;
    void (*draw)(const frame_t* f);
    bool whole_frame_only;  // draws its 3D list more than once a frame, which a banded display can't
    const char* same_as;    // a scene before it that must draw the same pixels, or NULL
} scene_t;

static const sr_font_t* const fonts[] = { &noto_sans_mono_regular_8pt_7b, &noto_sans_mono_regular_13pt_7b, &noto_serif_regular_7pt_7b, &font8x8_basic, &minogram_6x10, &noto_sans_regular_8pt_7b, &proggy_clean_8pt_7b, &noto_sans_regular_13pt_7b, &noto_serif_regular_12pt_7b };

// test_motion with readings that turn with the frame's angle: down going round, the screen
// facing up and down by turns, and the ball round the walls.
static void draw_motion(const frame_t* f)
{
    test_motion_t motion;
    motion.ball_x = f->c;
    motion.ball_y = f->s;
    motion.acceleration[0] = f->s;
    motion.acceleration[1] = f->c * 3 / 2;
    motion.acceleration[2] = -f->s / 2;
    motion.rotation_rate[0] = f->c * 400;
    motion.rotation_rate[1] = -f->s * 200;
    motion.rotation_rate[2] = f->s * 90;
    motion.spin = SR_INT32_TO_FIXED(f->degrees % 360);
    if (motion.spin < 0) { motion.spin += SR_FIXED_360; }
    test_motion(f->bb, &motion, f->ox, f->oy);
}

static void draw_text(const frame_t* f)
{
    for (size_t i = 0; i < sizeof(fonts) / sizeof(*fonts); ++i)
    {
        test_text(f->bb, (i & 1) ? -f->s : f->s, (i & 2) ? -f->c : f->c, f->ox, f->oy, fonts[i]);
    }
}

// draw_text with each font from an asset pack.
static void draw_text_pack(const frame_t* f)
{
    for (size_t i = 0; i < sizeof(fonts) / sizeof(*fonts); ++i)
    {
        test_text(f->bb, (i & 1) ? -f->s : f->s, (i & 2) ? -f->c : f->c, f->ox, f->oy, test_assets_font(f->bb, fonts[i]));
    }
}

static void draw_3d_scene_bands(const frame_t* f, uint16_t bands)
{
    test_3d_scene_prepare(f->bb, f->s, f->c, f->ox, f->oy, bands, bands == 1 ? &sr_run_serial : &platform_run_parallel);
    test_3d_scene_draw(f->bb, bands == 1 ? &sr_run_serial : &platform_run_parallel);
}

static void draw_3d_sprites_bands(const frame_t* f, uint16_t bands)
{
    test_3d_sprites_prepare(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy, bands, bands == 1 ? &sr_run_serial : &platform_run_parallel);
    test_3d_sprites_draw(f->bb, f->ox, f->oy, bands == 1 ? &sr_run_serial : &platform_run_parallel);
}

static void draw_3d_blending_bands(const frame_t* f, uint16_t bands)
{
    test_3d_blending_prepare(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy, bands, bands == 1 ? &sr_run_serial : &platform_run_parallel);
    test_3d_blending_draw(f->bb, bands == 1 ? &sr_run_serial : &platform_run_parallel);
}

// The teapot on threads, which splits its prepare (see sr_3d_prepare_meshes), at either size.
static void draw_3d_teapot_threads(const frame_t* f)
{
    test_3d_teapot_prepare(f->bb, (uint32_t)f->degrees * 100u, NULL, ((f->degrees / 15) & 1) != 0, f->ox, f->oy, 2, &platform_run_parallel);
    test_3d_teapot_draw(f->bb, &platform_run_parallel);
}

// Turned on top of its animation (as the app turns it by dragging): by the frame's angle
// about the view's vertical.
static void draw_3d_teapot_turned(const frame_t* f)
{
    sr_3d_quaternion_t turn;
    sr_3d_quaternion_rotation(&turn, SR_INT32_TO_FIXED(f->degrees), 0, SR_FIXED_1, 0);
    test_3d_teapot(f->bb, (uint32_t)f->degrees * 100u, &turn, false, f->ox, f->oy);
}

// The other scenes, each a call.
static void draw_shapes(const frame_t* f) { test_shapes(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_bitmap(const frame_t* f) { test_bitmap(f->bb, f->s, f->c, f->ox, f->oy, f->bitmap); }
static void draw_pixmap(const frame_t* f) { test_pixmap(f->bb, f->s, f->c, f->ox, f->oy, f->pixmap); }
static void draw_tris(const frame_t* f) { test_tris(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_arcs(const frame_t* f) { test_arcs(f->bb, SR_INT32_TO_FIXED(f->degrees), f->ox, f->oy); }
static void draw_interpolation(const frame_t* f) { test_interpolation(f->bb, f->s, f->c, f->ox, f->oy, ((f->degrees / 15) & 1) != 0); }
static void draw_rect_multi_color(const frame_t* f) { test_rect_multi_color(f->bb, f->ox, f->oy); }
static void draw_lines(const frame_t* f) { test_lines(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d(const frame_t* f) { test_3d(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_shading(const frame_t* f) { test_3d_shading(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_materials(const frame_t* f) { test_3d_materials(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_lights(const frame_t* f) { test_3d_lights(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_depth_offset(const frame_t* f) { test_3d_depth_offset(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_mipmaps(const frame_t* f) { test_3d_mipmaps(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_orthographic(const frame_t* f) { test_3d_orthographic(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_orthographic_picking(const frame_t* f) { test_3d_orthographic_picking(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_scene_picking(const frame_t* f) { test_3d_scene_picking(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_image_scaling(const frame_t* f) { test_image_scaling(f->bb, f->ox, f->oy); }
static void draw_image_bilinear(const frame_t* f) { test_image_bilinear(f->bb, f->ox, f->oy); }
static void draw_alpha_pixmaps(const frame_t* f) { test_alpha_pixmaps(f->bb, f->ox, f->oy); }
static void draw_aa_lines(const frame_t* f) { test_aa_lines(f->bb, f->ox, f->oy); }
static void draw_aa_shapes(const frame_t* f) { test_aa_shapes(f->bb, SR_INT32_TO_FIXED(f->degrees), f->ox, f->oy); }
static void draw_aa_polygons(const frame_t* f) { test_aa_polygons(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_aa_outlines(const frame_t* f) { test_aa_outlines(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_thick_outlines(const frame_t* f) { test_thick_outlines(f->bb, SR_INT32_TO_FIXED(f->degrees), f->ox, f->oy); }
static void draw_scissor_overhang(const frame_t* f) { test_scissor_overhang(f->bb, f->ox, f->oy); }
static void draw_text_overhang(const frame_t* f) { test_text_overhang(f->bb, f->ox, f->oy); }
static void draw_large_gradients(const frame_t* f) { test_large_gradients(f->bb, f->ox, f->oy); }
static void draw_polygons(const frame_t* f) { test_polygons(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_edge_cases(const frame_t* f) { test_edge_cases(f->bb, f->s, f->c, f->ox, f->oy, f->pixmap); }
static void draw_3d_edge_cases(const frame_t* f) { test_3d_edge_cases(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_skinning(const frame_t* f) { test_3d_skinning(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_nuklear_strokes(const frame_t* f) { test_nuklear_strokes(f->bb, f->ox, f->oy); }
static void draw_nuklear_scissor(const frame_t* f) { test_nuklear_scissor(f->bb, f->ox, f->oy); }
static void draw_3d_scene_threads(const frame_t* f) { draw_3d_scene_bands(f, 2); }
static void draw_3d_scene(const frame_t* f) { test_3d_scene(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_3d_scene_bands1(const frame_t* f) { draw_3d_scene_bands(f, 1); }
static void draw_3d_scene_bands3(const frame_t* f) { draw_3d_scene_bands(f, 3); }
static void draw_3d_scene_bands8(const frame_t* f) { draw_3d_scene_bands(f, 8); }
static void draw_3d_scene_prepass(const frame_t* f) { test_3d_scene_meshes(f->bb, f->s, f->c, f->ox, f->oy, &sr_run_serial, false, true); }
static void draw_3d_scene_dense(const frame_t* f) { test_3d_scene_staged(f->bb, f->s, f->c, false, &sr_run_serial); }
static void draw_3d_scene_staged(const frame_t* f) { test_3d_scene_staged(f->bb, f->s, f->c, true, 0); }
static void draw_3d_sprites(const frame_t* f) { test_3d_sprites(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy); }
static void draw_3d_sprites_picking(const frame_t* f) { test_3d_sprites_picking(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy); }
static void draw_3d_sprites_bands1(const frame_t* f) { draw_3d_sprites_bands(f, 1); }
static void draw_3d_sprites_bands3(const frame_t* f) { draw_3d_sprites_bands(f, 3); }
static void draw_3d_sprites_bands8(const frame_t* f) { draw_3d_sprites_bands(f, 8); }
static void draw_scene_particles(const frame_t* f) { test_scene_particles(f->bb, f->s, f->c, (uint32_t)f->degrees / 5u, f->ox, f->oy); }
static void draw_3d_particles(const frame_t* f) { test_3d_particles(f->bb, f->s, f->c, (uint32_t)f->degrees / 5u, f->ox, f->oy); }
static void draw_3d_blending(const frame_t* f) { test_3d_blending(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy); }
static void draw_3d_blending_bands1(const frame_t* f) { draw_3d_blending_bands(f, 1); }
static void draw_3d_blending_bands3(const frame_t* f) { draw_3d_blending_bands(f, 3); }
static void draw_3d_blending_bands8(const frame_t* f) { draw_3d_blending_bands(f, 8); }
static void draw_scene_graph(const frame_t* f) { test_scene_graph(f->bb, f->s, f->c, f->ox, f->oy, false); }
static void draw_scene_graph_pack(const frame_t* f) { test_scene_graph(f->bb, f->s, f->c, f->ox, f->oy, true); }
static void draw_scene_graph_by_hand(const frame_t* f) { test_scene_graph_by_hand(f->bb, f->s, f->c, f->ox, f->oy, 0, 0); }
static void draw_scene_graph_bands1(const frame_t* f) { test_scene_graph_by_hand(f->bb, f->s, f->c, f->ox, f->oy, 1, &sr_run_serial); }
static void draw_scene_graph_bands3(const frame_t* f) { test_scene_graph_by_hand(f->bb, f->s, f->c, f->ox, f->oy, 3, &platform_run_parallel); }
static void draw_scene_graph_bands8(const frame_t* f) { test_scene_graph_by_hand(f->bb, f->s, f->c, f->ox, f->oy, 8, &platform_run_parallel); }
static void draw_scene_order(const frame_t* f) { test_scene_order(f->bb, f->s, f->ox, f->oy); }
static void draw_scene_order_by_hand(const frame_t* f) { test_scene_order_by_hand(f->bb, f->s, f->ox, f->oy, 0, 0); }
static void draw_scene_order_bands1(const frame_t* f) { test_scene_order_by_hand(f->bb, f->s, f->ox, f->oy, 1, &sr_run_serial); }
static void draw_scene_order_bands3(const frame_t* f) { test_scene_order_by_hand(f->bb, f->s, f->ox, f->oy, 3, &platform_run_parallel); }
static void draw_scene_order_bands8(const frame_t* f) { test_scene_order_by_hand(f->bb, f->s, f->ox, f->oy, 8, &platform_run_parallel); }
static void draw_scene_over(const frame_t* f) { test_scene_over(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_scene_over_by_hand(const frame_t* f) { test_scene_over_by_hand(f->bb, f->s, f->c, f->ox, f->oy); }
static void draw_scene_animation(const frame_t* f) { test_scene_animation(f->bb, f->s, f->ox, f->oy); }
static void draw_scene_animation_by_hand(const frame_t* f) { test_scene_animation_by_hand(f->bb, f->s, f->ox, f->oy); }
static void draw_scene_materials(const frame_t* f) { test_scene_materials(f->bb, f->s, f->ox, f->oy); }
static void draw_scene_materials_by_hand(const frame_t* f) { test_scene_materials_by_hand(f->bb, f->s, f->ox, f->oy); }
static void draw_3d_assets(const frame_t* f) { test_3d_assets(f->bb, f->s, f->c, f->ox, f->oy, false); }
static void draw_3d_assets_pack(const frame_t* f) { test_3d_assets(f->bb, f->s, f->c, f->ox, f->oy, true); }

static const scene_t scene_list[] =
{
    { "shapes", draw_shapes, false, NULL },
    { "bitmap", draw_bitmap, false, NULL },
    { "pixmap", draw_pixmap, false, NULL },
    { "text", draw_text, false, NULL },
    { "tris", draw_tris, false, NULL },
    { "arcs", draw_arcs, false, NULL },
    { "interpolation", draw_interpolation, false, NULL },
    { "rect_multi_color", draw_rect_multi_color, false, NULL },
    { "lines", draw_lines, false, NULL },
    { "3d", draw_3d, false, NULL },
    { "3d_shading", draw_3d_shading, false, NULL },
    { "3d_materials", draw_3d_materials, false, NULL },
    { "3d_depth_offset", draw_3d_depth_offset, false, NULL },
    { "3d_lights", draw_3d_lights, false, NULL },
    { "3d_orthographic", draw_3d_orthographic, false, NULL },
    { "3d_mipmaps", draw_3d_mipmaps, false, NULL },
    { "image_scaling", draw_image_scaling, false, NULL },
    { "image_bilinear", draw_image_bilinear, false, NULL },
    { "alpha_pixmaps", draw_alpha_pixmaps, false, NULL },
    { "aa_lines", draw_aa_lines, false, NULL },
    { "aa_shapes", draw_aa_shapes, false, NULL },
    { "aa_polygons", draw_aa_polygons, false, NULL },
    { "aa_outlines", draw_aa_outlines, false, NULL },
    { "thick_outlines", draw_thick_outlines, false, NULL },
    { "scissor_overhang", draw_scissor_overhang, false, NULL },
    { "text_overhang", draw_text_overhang, false, NULL },
    { "large_gradients", draw_large_gradients, false, NULL },
    { "polygons", draw_polygons, false, NULL },
    { "edge_cases", draw_edge_cases, false, NULL },
    { "3d_edge_cases", draw_3d_edge_cases, false, NULL },
    { "3d_skinning", draw_3d_skinning, false, NULL },
    { "motion", draw_motion, false, NULL },
    { "nuklear_strokes", draw_nuklear_strokes, false, NULL },
    { "nuklear_scissor", draw_nuklear_scissor, false, NULL },
    { "3d_teapot_threads", draw_3d_teapot_threads, false, NULL },
    { "3d_scene_threads", draw_3d_scene_threads, false, NULL },
    { "3d_teapot_turned", draw_3d_teapot_turned, true, NULL },
    { "3d_scene", draw_3d_scene, true, NULL },
    // Picking (sr_3d_pick_mesh): dots over the scenes, coloured by what each ray meets.
    { "3d_scene_picking", draw_3d_scene_picking, true, NULL },
    { "3d_orthographic_picking", draw_3d_orthographic_picking, false, NULL },
    // Same_as: must draw the same pixels (checked below), whatever the golden hashes say.
    { "3d_scene_bands1", draw_3d_scene_bands1, true, NULL },
    { "3d_scene_bands3", draw_3d_scene_bands3, true, "3d_scene_bands1" },
    { "3d_scene_bands8", draw_3d_scene_bands8, true, "3d_scene_bands1" },
    // A depth pre-pass (SR_3D_COLOR_WRITE_OFF through sr_3d_draw_mesh's material) changes no pixel.
    { "3d_scene_prepass", draw_3d_scene_prepass, true, "3d_scene_bands1" },
    // The scene from a fixed camera overgrown with plants: drawn whole every frame, and staged
    // once (sr_3d_clear's .image and .depth) with the character alone drawn over it.
    { "3d_scene_dense", draw_3d_scene_dense, false, NULL },
    { "3d_scene_staged", draw_3d_scene_staged, false, "3d_scene_dense" },
    // Sprites queued by a display with the meshes, and through a list of 1, 3 and 8 bands.
    { "3d_sprites", draw_3d_sprites, false, NULL },
    { "3d_sprites_bands1", draw_3d_sprites_bands1, true, "3d_sprites" },
    { "3d_sprites_bands3", draw_3d_sprites_bands3, true, "3d_sprites_bands1" },
    { "3d_sprites_bands8", draw_3d_sprites_bands8, true, "3d_sprites_bands1" },
    // Blended sprites: alpha pixmaps', additive and faded ones, some in fog.
    { "3d_blending", draw_3d_blending, false, NULL },
    { "3d_blending_bands1", draw_3d_blending_bands1, true, "3d_blending" },
    { "3d_blending_bands3", draw_3d_blending_bands3, true, "3d_blending_bands1" },
    { "3d_blending_bands8", draw_3d_blending_bands8, true, "3d_blending_bands1" },
    // Particles, which sr_3d_draw_sprites draws: a step a frame, each a thirtieth of a second.
    { "3d_particles", draw_3d_particles, false, NULL },
    // Picking sprites (sr_3d_pick_sprite) with the meshes: dots, as over the 3D scene.
    { "3d_sprites_picking", draw_3d_sprites_picking, false, NULL },
    // Assets from an asset pack draw as the structs it was written from do.
    { "3d_assets", draw_3d_assets, false, NULL },
    { "3d_assets_pack", draw_3d_assets_pack, false, "3d_assets" },
    { "text_pack", draw_text_pack, false, "text" },
    // A world (sr_3d_scene.h) draws as the same draws made by hand do, directly and through a list
    // of 1, 3 and 8 bands, and from an asset pack as from the structs it was written from.
    { "scene_graph", draw_scene_graph, false, NULL },
    { "scene_graph_pack", draw_scene_graph_pack, false, "scene_graph" },
    { "scene_graph_by_hand", draw_scene_graph_by_hand, false, "scene_graph" },
    { "scene_graph_bands1", draw_scene_graph_bands1, true, "scene_graph" },
    { "scene_graph_bands3", draw_scene_graph_bands3, true, "scene_graph" },
    { "scene_graph_bands8", draw_scene_graph_bands8, true, "scene_graph" },
    // So does one whose parts are out of order, sorted by layer, kind and distance.
    { "scene_order", draw_scene_order, false, NULL },
    { "scene_order_by_hand", draw_scene_order_by_hand, false, "scene_order" },
    { "scene_order_bands1", draw_scene_order_bands1, true, "scene_order" },
    { "scene_order_bands3", draw_scene_order_bands3, true, "scene_order" },
    { "scene_order_bands8", draw_scene_order_bands8, true, "scene_order" },
    // And one over an image, with another over it.
    { "scene_over", draw_scene_over, false, NULL },
    { "scene_over_by_hand", draw_scene_over_by_hand, false, "scene_over" },
    // Its animations at a time that the angle gives, against animators of its own.
    { "scene_animation", draw_scene_animation, false, NULL },
    { "scene_animation_by_hand", draw_scene_animation_by_hand, false, "scene_animation" },
    // Nodes' own materials, animated and the game's, against .materials.
    { "scene_materials", draw_scene_materials, false, NULL },
    { "scene_materials_by_hand", draw_scene_materials_by_hand, false, "scene_materials" },
    // Nodes' particles, a step a frame, as 3d_particles.
    { "scene_particles", draw_scene_particles, false, NULL },
};
enum { SCENE_COUNT = sizeof(scene_list) / sizeof(*scene_list) };

// The settings frames are drawn in, each a line of hashes per scene.
static const char* const setting_names[] = { "frame", "scissors", "banded32", "banded7", "resized", "resized_banded32", "nuklear" };
enum { SETTING_FRAME, SETTING_SCISSORS, SETTING_BANDED32, SETTING_BANDED7, SETTING_RESIZED, SETTING_RESIZED_BANDED32, SETTING_NUKLEAR, SETTING_COUNT };

static const uint64_t fnv_offset = 0xcbf29ce484222325ull;
static const uint64_t fnv_prime = 0x100000001b3ull;

static uint64_t fnv(uint64_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < size; ++i)
    {
        hash = (hash ^ bytes[i]) * fnv_prime;
    }
    return hash;
}

// FNV-1a over 64-bit words, in four lanes that take a word in turn (so that their multiplies
// overlap), the lanes then folded into hash, then the bytes left over: several times as fast
// as fnv over a frame's pixels. A word is read in the host's order: every host the driver
// runs on is little-endian.
static uint64_t fnv_words(uint64_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    uint64_t lanes[4] = { hash, hash ^ 1, hash ^ 2, hash ^ 3 };
    size_t i = 0;
    for (; i + sizeof(lanes) <= size; i += sizeof(lanes))
    {
        for (size_t k = 0; k < 4; ++k)
        {
            uint64_t word;
            memcpy(&word, bytes + i + k * sizeof(word), sizeof(word));
            lanes[k] = (lanes[k] ^ word) * fnv_prime;
        }
    }
    for (size_t k = 0; k < 4; ++k)
    {
        hash = (hash ^ lanes[k]) * fnv_prime;
    }
    return fnv(hash, bytes + i, size - i);
}

static struct
{
    bool print_frames;
    const char* dump_dir;
    char** dump_ids;
    int dump_count;

    uint64_t frame_hash;        // the frame on the screen
    uint32_t sends;             // how many rects have been sent
    uint8_t* capture;           // its RGB pixels, when it's to be dumped
    uint16_t capture_width;
    uint16_t capture_height;
    const char* pose;           // the scene's angle and pan, for --dump to print; "" for none

    uint64_t folded[SETTING_COUNT][SCENE_COUNT];
    uint32_t frames[SETTING_COUNT][SCENE_COUNT];
    bool used[SETTING_COUNT][SCENE_COUNT];
    bool failed;
#if SR_3D_PROFILE_COUNTERS
    sr_3d_profile_counters_t counters[SETTING_COUNT][SCENE_COUNT];  // summed over the frames
#endif
} check;

bool check_frame_selected;          // the frame drawing is one --dump names
const char* check_frame_id = "";    // setting/scene/index of the frame drawing

// Names the next frame a setting's scene draws, for check_frame_id, and says whether --dump
// names it; present() ends it.
static char frame_id[128];

static void begin_frame(uint32_t setting, uint32_t scene)
{
    snprintf(frame_id, sizeof(frame_id), "%s/%s/%u", setting_names[setting], setting == SETTING_NUKLEAR ? "demo" : scene_list[scene].name, (unsigned)check.frames[setting][scene]);
    check_frame_id = frame_id;
    check_frame_selected = false;
    for (int i = 0; i < check.dump_count; ++i)
    {
        check_frame_selected = check_frame_selected || strcmp(check.dump_ids[i], frame_id) == 0;
    }
}

#if SR_3D_PROFILE_COUNTERS
// The counters are all uint32_t: an array of size -1, which doesn't compile, if not.
typedef char counters_are_uint32_t[sizeof(sr_3d_profile_counters_t) % sizeof(uint32_t) == 0 ? 1 : -1];

// Adds sr_3d.h's counters, all uint32_t, to a scene's.
static void add_counters(sr_3d_profile_counters_t* sum)
{
    uint32_t* to = (uint32_t*)sum;
    const uint32_t* from = (const uint32_t*)&sr_3d_profile_counters;
    for (size_t i = 0; i < sizeof(sr_3d_profile_counters_t) / sizeof(uint32_t); ++i)
    {
        to[i] += from[i];
    }
}

// A line per setting and scene that drew a mesh: its frames and sr_3d.h's counters, summed.
static void print_scene_counters(void)
{
    for (uint32_t setting = 0; setting < SETTING_NUKLEAR; ++setting)
    {
        for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
        {
            const sr_3d_profile_counters_t* c = &check.counters[setting][scene];
            if (c->meshes == 0)
            {
                continue;
            }
            printf("%s %s frames %u meshes %u culled %u in_view %u triangles %u facing %u clipped %u clip_left %u clip_top %u clip_right %u clip_bottom %u clip_near %u small %u big %u vertices %u spans %u pixels %u textured %u untested %u untouched %u segments_cleared %u\n",
                setting_names[setting], scene_list[scene].name, (unsigned)check.frames[setting][scene], (unsigned)c->meshes, (unsigned)c->meshes_culled, (unsigned)c->meshes_in_view,
                (unsigned)c->triangles, (unsigned)c->facing, (unsigned)c->clipped, (unsigned)c->clipped_by_plane[0], (unsigned)c->clipped_by_plane[1], (unsigned)c->clipped_by_plane[2],
                (unsigned)c->clipped_by_plane[3], (unsigned)c->clipped_by_plane[4], (unsigned)c->small_triangles, (unsigned)c->big_triangles, (unsigned)c->vertices, (unsigned)c->spans,
                (unsigned)c->pixels, (unsigned)c->textured, (unsigned)c->untested, (unsigned)c->untouched, (unsigned)c->segments_cleared);
        }
    }
}
#endif

// The screen the displays send to (their largest size), which keeps what it was sent until
// it's sent something else, as a panel does: a banded display sends only the bands that changed.
enum { CAPTURE_MAX_WIDTH = 900, CAPTURE_MAX_HEIGHT = 500 };
static sr_pixel_t screen[CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT];

static void send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    assert(x >= 0 && y >= 0 && x + w <= CAPTURE_MAX_WIDTH && y + h <= CAPTURE_MAX_HEIGHT);
    ++check.sends;
    for (int32_t row = 0; row < h; ++row)
    {
        memcpy(&screen[(y + row) * CAPTURE_MAX_WIDTH + x], (const uint8_t*)pixels + row * pitch, w * sizeof(sr_pixel_t));
    }
}

static void ignore_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    SR_UNUSED(pixels);
    SR_UNUSED(pitch);
    SR_UNUSED(x);
    SR_UNUSED(y);
    SR_UNUSED(w);
    SR_UNUSED(h);
}

// Hashes a rect of the screen, as sending it did before displays skipped bands.
static void hash_screen(int32_t x, int32_t y, int32_t w, int32_t h)
{
    const int32_t rect[4] = { x, y, w, h };
    check.frame_hash = fnv(check.frame_hash, rect, sizeof(rect));
    for (int32_t row = 0; row < h; ++row)
    {
        const sr_pixel_t* line = &screen[(y + row) * CAPTURE_MAX_WIDTH + x];
        check.frame_hash = fnv_words(check.frame_hash, line, w * sizeof(sr_pixel_t));
        if (check.capture != NULL)
        {
            for (int32_t col = 0; col < w; ++col)
            {
                uint8_t* rgb = &check.capture[((y + row) * CAPTURE_MAX_WIDTH + x + col) * 3];
                sr_unpack_pixel(line[col], &rgb[0], &rgb[1], &rgb[2]);
            }
        }
    }
}

static void dump(const char* id, uint16_t width, uint16_t height)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", check.dump_dir, id);
    for (char* c = path + strlen(check.dump_dir) + 1; *c != '\0'; ++c)
    {
        if (*c == '/')
        {
            *c = '-';
        }
    }
    FILE* file = fopen(path, "wb");
    if (file == NULL)
    {
        fprintf(stderr, "can't write %s\n", path);
        check.failed = true;
        return;
    }
    fprintf(file, "P6\n%u %u\n255\n", (unsigned)width, (unsigned)height);
    for (uint32_t row = 0; row < height; ++row)
    {
        fwrite(&check.capture[row * CAPTURE_MAX_WIDTH * 3], 3, width, file);
    }
    fclose(file);
    printf("%s%s\n", path, check.pose);
}

// Presents a display: how many bands sending it took.
static uint32_t present_counting_sends(sr_display_t* display)
{
    const uint32_t sends = check.sends;
    sr_display_present(display);
    return check.sends - sends;
}

static void expect_sends(const char* what, uint32_t sends, uint32_t expected)
{
    if (sends == expected) { return; }
    fprintf(stderr, "band skipping, %s: %u bands sent, expected %u\n", what, (unsigned)sends, (unsigned)expected);
    check.failed = true;
}

// A rect in band 0 and an image in band 1 of 3: how many bands sending it took.
static uint32_t rect_and_image_frame(sr_display_t* display, sr_backbuffer_t* image, int16_t rect_y)
{
    sr_backbuffer_t* bb = display->backbuffer;
    sr_clear(bb, SR_PIXEL_BLACK);
    sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, 4, rect_y, 8, 4, SR_PIXEL_WHITE);
    sr_draw_image(bb, SR_CLIP_CHECKED_NONE, 20, 20, 8, 8, image, SR_PIXEL_WHITE);
    return present_counting_sends(display);
}

// An allocator that hands out a block's bytes in turn and takes none back: rewound (used = 0), it
// gives a display created as the last was the last one's addresses.
typedef struct
{
    uint64_t words[8192];
    size_t used;                            // How many words.
} rewound_t;

static void* rewound_allocate(sr_handle_t data, size_t size)
{
    rewound_t* rewound = (rewound_t*)data.ptr;
    const size_t words = (size + sizeof(uint64_t) - 1) / sizeof(uint64_t);
    if (words > sizeof(rewound->words) / sizeof(uint64_t) - rewound->used) { return NULL; }
    void* p = &rewound->words[rewound->used];
    rewound->used += words;
    return p;
}

static void rewound_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    SR_UNUSED(p);
}

// What check_band_skipping's meshes are drawn into and seen with.
typedef struct
{
    sr_display_t* display;
    sr_3d_z_buffer_t* z_buffer;
    const sr_3d_z_buffer_t* depth;          // What mesh_frame clears z_buffer to, or NULL for far.
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
} band_meshes_t;

// A cube in the top band, or with angle nonzero, turned (rows 4 to 12 or so either way), with
// the material given or its own; with a sprite, then the sprite and a second cube below, three
// groups prepared at the wait. How many bands sending it took.
static uint32_t mesh_frame(const band_meshes_t* m, int32_t angle, const sr_3d_material_t* material, const sr_3d_sprite_t* sprite)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.6f), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 } };
    sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30 + angle), 0, SR_FIXED_1, 0);
    sr_3d_transform_t model;
    sr_3d_transform_from_placement(&model, &place);
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK, .depth = m->depth);
    sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, &cube_mesh, NULL, &model, .material = material);
    if (sprite != NULL)
    {
        const sr_3d_sprite_instance_t instance = { sprite, { 0, 0, 0 }, 0, 0 };
        sr_3d_draw_sprites(bb, m->z_buffer, &m->camera, &instance, 1);
        place.position[1] = -SR_FLOAT_TO_FIXED(1.6f);
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, &cube_mesh, NULL, &model);
    }
    sr_display_wait(m->display);
    return present_counting_sends(m->display);
}

// A cube in the top band and one in the bottom one of 3, each with a camera and light of its own,
// prepared at one wait: how many bands sending it took.
static uint32_t two_cameras_frame(const band_meshes_t* m, const sr_3d_camera_t* cameras, const sr_3d_lighting_t* lightings)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK);
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.6f) * (1 - 2 * i), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_draw_mesh(bb, m->z_buffer, &cameras[i], &lightings[i], &cube_mesh, NULL, &model);
    }
    sr_display_wait(m->display);
    return present_counting_sends(m->display);
}

// A green image where a red one of its size, the only thing rewound holds, was destroyed, at the
// same address and version: only its pixels tell them apart to a caller.
static sr_backbuffer_t* replace_image(rewound_t* rewound, sr_allocator_t r, sr_backbuffer_t* image)
{
    const uint16_t width = image->width;
    const uint16_t height = image->height;
    const uint32_t version = image->version;
    sr_backbuffer_destroy(image);
    rewound->used = 0;
    sr_backbuffer_t* replacement = sr_pixmap_create(width, height, NULL, r, r);
    if (replacement != image)
    {
        fprintf(stderr, "an image where another was: not at its address\n");
        check.failed = true;
    }
    sr_clear(replacement, SR_PIXEL_GREEN);
    replacement->version = version;
    return replacement;
}

static void expect_any_sends(const char* what, uint32_t sends)
{
    if (sends != 0) { return; }
    fprintf(stderr, "band skipping, %s: no bands sent\n", what);
    check.failed = true;
}

// What is drawn by pointer, replaced by another at its address with its version, is drawn again: an
// image, a mesh's texture, a sprite's image, the depth a z-buffer is cleared to and an image in
// Nuklear's commands. m's meshes are drawn into its display.
static void check_replaced(sr_allocator_t a, band_meshes_t* m)
{
    static rewound_t rewound;
    const sr_allocator_t r = { { &rewound }, &rewound_allocate, &rewound_free };

    sr_display_t* display = sr_display_create(64, 48, 16, a, NULL, &send, NULL, a);
    rewound.used = 0;
    sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, r, r);
    sr_clear(image, SR_PIXEL_RED);
    rect_and_image_frame(display, image, 2);
    expect_sends("an image, the same frame", rect_and_image_frame(display, image, 2), 0);
    image = replace_image(&rewound, r, image);
    expect_sends("an image where another was", rect_and_image_frame(display, image, 2), 1);
    expect_sends("an image where another was, the same frame", rect_and_image_frame(display, image, 2), 0);
    sr_backbuffer_destroy(image);
    sr_display_destroy(display);

    rewound.used = 0;
    image = sr_pixmap_create(8, 8, NULL, r, r);
    sr_clear(image, SR_PIXEL_RED);
    sr_3d_material_t textured;
    memset(&textured, 0, sizeof(textured));
    textured.emissive.r = textured.emissive.g = textured.emissive.b = SR_FIXED_1;
    textured.diffuse_map = image;
    for (int32_t i = 0; i < 3; ++i) { mesh_frame(m, 0, &textured, NULL); }
    expect_sends("a texture, the same frame", mesh_frame(m, 0, &textured, NULL), 0);
    image = replace_image(&rewound, r, image);
    expect_any_sends("a texture where another was", mesh_frame(m, 0, &textured, NULL));
    sr_backbuffer_destroy(image);

    rewound.used = 0;
    image = sr_pixmap_create(4, 4, NULL, r, r);
    sr_clear(image, SR_PIXEL_RED);
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet };
    for (int32_t i = 0; i < 3; ++i) { mesh_frame(m, 0, NULL, &sprite); }
    expect_sends("a sprite's image, the same frame", mesh_frame(m, 0, NULL, &sprite), 0);
    image = replace_image(&rewound, r, image);
    expect_any_sends("a sprite's image where another was", mesh_frame(m, 0, NULL, &sprite));
    sr_backbuffer_destroy(image);

    // Far everywhere, then with a cube over the one drawn, nearer.
    rewound.used = 0;
    sr_3d_z_buffer_t* depth = sr_3d_z_buffer_create(64, 48, r);
    m->depth = depth;
    for (int32_t i = 0; i < 3; ++i) { mesh_frame(m, 0, NULL, NULL); }
    expect_sends("a staged depth, the same frame", mesh_frame(m, 0, NULL, NULL), 0);
    const uint32_t version = depth->version;
    sr_3d_z_buffer_destroy(depth);
    rewound.used = 0;
    sr_3d_z_buffer_t* nearer = sr_3d_z_buffer_create(64, 48, r);
    if (nearer != depth)
    {
        fprintf(stderr, "a z-buffer where another was: not at its address\n");
        check.failed = true;
    }
    const sr_3d_placement_t place = { { 0, SR_FIXED_1, SR_FIXED_1 }, { 0, 0, 0, SR_FIXED_1 }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
    sr_3d_transform_t model;
    sr_3d_transform_from_placement(&model, &place);
    sr_3d_draw_mesh(NULL, nearer, &m->camera, NULL, &cube_mesh, NULL, &model);
    nearer->version = version;
    m->depth = nearer;
    expect_any_sends("a staged depth where another was", mesh_frame(m, 0, NULL, NULL));
    m->depth = NULL;
    mesh_frame(m, 0, NULL, NULL);
    sr_3d_z_buffer_destroy(nearer);

    static struct nk_context context;
    struct nk_user_font font;
    struct nk_buffer last;
    nk_backbuffer_font(&font, &proggy_clean_8pt_7b);
    nk_init_default(&context, &font);
    nk_buffer_init_default(&last);
    rewound.used = 0;
    image = sr_pixmap_create(8, 8, NULL, r, r);
    sr_clear(image, SR_PIXEL_RED);
    for (int32_t frame = 0; frame < 5; ++frame)
    {
        if (frame == 4) { image = replace_image(&rewound, r, image); }
        if (nk_begin(&context, "image", nk_rect(0, 0, 60, 40), NK_WINDOW_NO_SCROLLBAR))
        {
            nk_layout_row_dynamic(&context, 16, 1);
            nk_image(&context, nk_image_ptr(image));
        }
        nk_end(&context);
        const bool changed = nk_backbuffer_changed(&context, &last);
        nk_clear(&context);
        if (frame == 3 && changed) { fprintf(stderr, "nk_backbuffer_changed: the same image changed what was drawn\n"); check.failed = true; }
        if (frame == 4 && !changed) { fprintf(stderr, "nk_backbuffer_changed: an image where another was didn't change\n"); check.failed = true; }
    }
    sr_backbuffer_destroy(image);
    nk_buffer_free(&last);
    nk_free(&context);
}

// An alpha pixmap of the caller's own, defined again in the same memory with other texels: drawn
// again once sr_backbuffer_identify has told it from the last, and then skipped.
static void check_replaced_own(const band_meshes_t* m)
{
    static sr_alpha_texel_t texels[8 * 8];
    static sr_backbuffer_t image;
    const sr_alpha_texel_t colors[2] = { sr_alpha_texel(255, 0, 0, 255), sr_alpha_texel(0, 255, 0, 255) };
    for (int32_t i = 0; i < 2; ++i)
    {
        for (int32_t k = 0; k < 8 * 8; ++k) { texels[k] = colors[i]; }
        image = (sr_backbuffer_t){ .buffer = (uint8_t*)texels, .width = 8, .height = 8, .pitch = 8 * sizeof(sr_alpha_texel_t),
            .scissor_x1 = 7, .scissor_y1 = 7,
            .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
        sr_backbuffer_identify(&image);
        const uint32_t sends = rect_and_image_frame(m->display, &image, 2);
        if (i == 1) { expect_sends("an image of the caller's own where another was", sends, 1); }
        expect_sends("an image of the caller's own, the same frame", rect_and_image_frame(m->display, &image, 2), 0);
    }
}

// Draws a frame with one of the assets of a pack of check_replaced_pack: its image, a mesh with its
// material or its sprite. How many bands sending it took.
static uint32_t pack_frame(const band_meshes_t* m, const sr_assets_t* assets, sr_assets_type_t type)
{
    const void* asset = sr_assets_get(assets, type, sr_assets_hash("asset"));
    if (type == SR_ASSETS_TYPE_TEXTURE) { return rect_and_image_frame(m->display, (sr_backbuffer_t*)asset, 2); }
    if (type == SR_ASSETS_TYPE_MATERIAL) { return mesh_frame(m, 0, (const sr_3d_material_t*)asset, NULL); }
    return mesh_frame(m, 0, NULL, (const sr_3d_sprite_t*)asset);
}

// What a pack's texture is drawn by, drawn again where the pack is replaced by another that differs
// in the texture's pixels alone, its bytes and its structs at the same addresses.
static void check_replaced_pack(sr_allocator_t a, const band_meshes_t* m)
{
    static rewound_t rewound;
    const sr_allocator_t r = { { &rewound }, &rewound_allocate, &rewound_free };
    static uint32_t bytes[1024];
    const sr_pixel_t colors[2] = { SR_PIXEL_RED, SR_PIXEL_GREEN };
    void* packs[2] = { NULL, NULL };
    uint32_t sizes[2] = { 0, 0 };
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, a, a);
        sr_clear(image, colors[i]);
        const sr_sprite_sheet_t sheet = { .image = image };
        const sr_3d_sprite_t sprite = { .sheet = &sheet };
        const sr_3d_material_t material = { .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .diffuse_map = image };
        const sr_assets_entry_t entries[] =
        {
            { SR_ASSETS_TYPE_TEXTURE, "asset", image },
            { SR_ASSETS_TYPE_SPRITE, "asset", &sprite },
            { SR_ASSETS_TYPE_MATERIAL, "asset", &material },
        };
        sr_assets_write(entries, sizeof(entries) / sizeof(*entries), a, &packs[i], &sizes[i]);
        sr_backbuffer_destroy(image);
    }

    if (packs[0] == NULL || packs[1] == NULL || sizes[0] != sizes[1] || sizes[0] > sizeof(bytes))
    {
        fprintf(stderr, "a pack where another was: not two packs of one size\n");
        check.failed = true;
    }
    else
    {
        static const struct
        {
            sr_assets_type_t type;
            const char* same;
            const char* replaced;
        } cases[] =
        {
            { SR_ASSETS_TYPE_TEXTURE, "a pack's image, the same frame", "a pack's image where another's was" },
            { SR_ASSETS_TYPE_MATERIAL, "a pack's texture, the same frame", "a pack's texture where another's was" },
            { SR_ASSETS_TYPE_SPRITE, "a pack's sprite, the same frame", "a pack's sprite where another's was" },
        };
        for (uint32_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        {
            memcpy(bytes, packs[0], sizes[0]);
            rewound.used = 0;
            sr_assets_t* first = sr_assets_load(bytes, sizes[0], r);
            // Enough of them for a display whose meshes' bands had all been changing to skip bands again.
            for (int32_t frame = 0; frame < 8; ++frame) { pack_frame(m, first, cases[i].type); }
            expect_sends(cases[i].same, pack_frame(m, first, cases[i].type), 0);
            sr_assets_unload(first);

            memcpy(bytes, packs[1], sizes[1]);
            rewound.used = 0;
            sr_assets_t* second = sr_assets_load(bytes, sizes[1], r);
            if (second == NULL || second != first)
            {
                fprintf(stderr, "a pack where another was: not at its address\n");
                check.failed = true;
            }
            expect_any_sends(cases[i].replaced, pack_frame(m, second, cases[i].type));
            sr_assets_unload(second);
        }
    }
    if (packs[0] != NULL) { a.free(a.data, packs[0]); }
    if (packs[1] != NULL) { a.free(a.data, packs[1]); }
}

// A quad facing the camera, two triangles, for the meshes that check_replaced_mesh changes.
static const uint16_t quad_strip[4] = { 0, 1, 2, 3 };
static const uint16_t quad_strip_length = 4;
static const sr_3d_material_t quad_material = { .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shading = SR_3D_SHADE_FLAT };
static const sr_3d_submesh_t quad_submesh = { .strips = quad_strip, .strips_count = 4, .strip_lengths = &quad_strip_length, .strip_lengths_count = 1, .material = &quad_material };

// Draws a frame with a mesh alone, at the origin: how many bands sending it took.
static uint32_t lone_mesh_frame(const band_meshes_t* m, const sr_3d_mesh_t* mesh)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK);
    sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, mesh, NULL, &model);
    sr_display_wait(m->display);
    return present_counting_sends(m->display);
}

// A mesh is drawn again when what it points to changes: the caller's own once
// sr_3d_mesh_identify or sr_3d_mesh_compute_extents has been called, another's fields in the same
// struct without a call, and a pack's where the pack is replaced by another that differs in the
// mesh's positions alone, its bytes and its structs at the same addresses.
static void check_replaced_mesh(sr_allocator_t a, const band_meshes_t* m)
{
    static int16_t positions[2][12];
    static uint8_t colors[2][4] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 } };
    static const uint8_t vertex_colors[4] = { 0, 0, 0, 0 };
    for (int32_t k = 0; k < 2; ++k)
    {
        const int16_t half = (int16_t)(8000 << k);
        const int16_t corners[12] = { (int16_t)-half, half, 0, (int16_t)-half, (int16_t)-half, 0, half, half, 0, half, (int16_t)-half, 0 };
        memcpy(positions[k], corners, sizeof(corners));
    }
    int16_t moving[12];
    uint8_t palette[4];
    memcpy(moving, positions[0], sizeof(moving));
    memcpy(palette, colors[0], sizeof(palette));
    sr_3d_mesh_t mesh = { .positions = moving, .vertices_count = 4, .colors = palette, .colors_count = 1, .vertex_colors = vertex_colors,
        .submeshes = &quad_submesh, .submeshes_count = 1 };
    for (int32_t frame = 0; frame < 8; ++frame) { lone_mesh_frame(m, &mesh); }
    expect_sends("a mesh of the caller's own, the same frame", lone_mesh_frame(m, &mesh), 0);
    memcpy(palette, colors[1], sizeof(palette));
    sr_3d_mesh_identify(&mesh);
    expect_any_sends("a mesh's colours changed", lone_mesh_frame(m, &mesh));
    expect_sends("a mesh's colours changed, the same frame", lone_mesh_frame(m, &mesh), 0);
    memcpy(moving, positions[1], sizeof(moving));
    sr_3d_mesh_compute_extents(&mesh);
    expect_any_sends("a mesh's positions changed", lone_mesh_frame(m, &mesh));
    expect_sends("a mesh's positions changed, the same frame", lone_mesh_frame(m, &mesh), 0);
    mesh.colors = colors[0];
    expect_any_sends("a mesh's fields changed", lone_mesh_frame(m, &mesh));
    expect_sends("a mesh's fields changed, the same frame", lone_mesh_frame(m, &mesh), 0);

    static rewound_t rewound;
    const sr_allocator_t r = { { &rewound }, &rewound_allocate, &rewound_free };
    static uint32_t bytes[1024];
    const void* meshes[2] = { NULL, NULL };
    for (int32_t k = 0; k < 2; ++k)
    {
        // Its box is the larger's in both.
        sr_3d_mesh_t packed = mesh;
        packed.positions = positions[k];
        const sr_assets_entry_t entry = { SR_ASSETS_TYPE_MESH, "mesh", &packed };
        void* pack = NULL;
        uint32_t size = 0;
        sr_assets_write(&entry, 1, a, &pack, &size);
        if (pack == NULL || size > sizeof(bytes))
        {
            fprintf(stderr, "a pack's mesh where another was: no pack\n");
            check.failed = true;
        }
        else
        {
            memcpy(bytes, pack, size);
            rewound.used = 0;
            sr_assets_t* assets = sr_assets_load(bytes, size, r);
            meshes[k] = sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("mesh"));
            const uint32_t sends = lone_mesh_frame(m, (const sr_3d_mesh_t*)meshes[k]);
            if (k == 1) { expect_any_sends("a pack's mesh where another's was", sends); }
            expect_sends("a pack's mesh, the same frame", lone_mesh_frame(m, (const sr_3d_mesh_t*)meshes[k]), 0);
            sr_assets_unload(assets);
        }
        if (pack != NULL) { a.free(a.data, pack); }
    }
    if (meshes[0] == NULL || meshes[0] != meshes[1])
    {
        fprintf(stderr, "a pack's mesh where another was: not at its address\n");
        check.failed = true;
    }
}

// Draws a frame with a quad in a material and fog, or with a sprite in the fog: how many bands
// sending it took.
static uint32_t inputs_frame(const band_meshes_t* m, const sr_3d_mesh_t* mesh, const sr_3d_material_t* material, const sr_3d_sprite_t* sprite, const sr_3d_fog_t* fog)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK);
    if (sprite != NULL)
    {
        const sr_3d_sprite_instance_t instance = { .sprite = sprite, .frame = 3 };
        sr_3d_draw_sprites(bb, m->z_buffer, &m->camera, &instance, 1, .fog = fog);
    }
    else { sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, mesh, NULL, &model, .material = material, .fog = fog); }
    sr_display_wait(m->display);
    return present_counting_sends(m->display);
}

// Draws a frame with a column of quads and sprites under one camera and light, a quad and a sprite in
// each band, one of them turned by degrees or moved: how many bands sending it took. turner is the
// quad's index, or 3 and the sprite's, or 6 for the last quad drawn once more after the sprites, or 7
// for every quad.
static uint32_t column_frame(const band_meshes_t* m, const sr_3d_mesh_t* mesh, const sr_3d_sprite_t* sprite, int32_t turner, int32_t degrees)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK);
    sr_3d_transform_t last;
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.92f) * (1 - i), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(i == turner || turner == 7 ? degrees : 0), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, mesh, NULL, &model);
        last = model;
    }
    sr_3d_sprite_instance_t sprites[3];
    memset(sprites, 0, sizeof(sprites));
    for (int32_t i = 0; i < 3; ++i)
    {
        sprites[i].sprite = sprite;
        sprites[i].position[0] = SR_INT32_TO_FIXED(2) + (i + 3 == turner ? degrees * (SR_FIXED_1 / 90) : 0);
        sprites[i].position[1] = SR_FLOAT_TO_FIXED(1.92f) * (1 - i);
    }
    sr_3d_draw_sprites(bb, m->z_buffer, &m->camera, sprites, 3);
    if (turner == 6) { sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, mesh, NULL, &last); }
    sr_display_wait(m->display);
    return present_counting_sends(m->display);
}

// A mesh that turns, or a sprite that moves, has its own band drawn again, not those of the still ones
// drawn with it.
static void check_still_beside_moving(sr_allocator_t a, const band_meshes_t* m)
{
    static const int16_t positions[12] = { -16000, 16000, 0, -16000, -16000, 0, 16000, 16000, 0, 16000, -16000, 0 };
    sr_3d_mesh_t mesh = { .positions = positions, .vertices_count = 4, .color = { 255, 255, 255, 255 }, .submeshes = &quad_submesh, .submeshes_count = 1 };
    // Without its bounding box, it can draw in every band.
    sr_3d_mesh_compute_extents(&mesh);
    sr_backbuffer_t* image = sr_pixmap_create(4, 4, NULL, a, a);
    sr_clear(image, SR_PIXEL_RED);
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet };
    column_frame(m, &mesh, &sprite, 0, 0);
    expect_sends("a column of meshes, the same frame", column_frame(m, &mesh, &sprite, 0, 0), 0);
    for (int32_t i = 0; i < 6; ++i)
    {
        for (int32_t k = 1; k < 4; ++k) { expect_sends("still meshes beside one that moves", column_frame(m, &mesh, &sprite, i, 20 * k), 1); }
        expect_sends("still meshes beside one that stops", column_frame(m, &mesh, &sprite, i, 60), 0);
        expect_sends("still meshes beside one that moves back", column_frame(m, &mesh, &sprite, i, 0), 1);
    }
    // One drawn after the sprites, so apart from the others, that comes and goes.
    expect_sends("still meshes beside one that comes", column_frame(m, &mesh, &sprite, 6, 0), 1);
    expect_sends("still meshes beside one that goes", column_frame(m, &mesh, &sprite, 0, 0), 1);
    // While every band keeps changing, which of them each mesh is in is only looked at now and then.
    // Once they stop, the bands are skipped again within 8 frames, and stay skipped.
    const uint32_t every = (uint32_t)((m->display->backbuffer->height + m->display->band_rows - 1) / m->display->band_rows);
    for (int32_t frames = 20; frames < 28; ++frames)
    {
        for (int32_t k = 1; k <= frames; ++k) { expect_sends("meshes that all move", column_frame(m, &mesh, &sprite, 7, k), every); }
        int32_t redundant = 0;
        while (redundant < 8 && column_frame(m, &mesh, &sprite, 7, frames) != 0) { ++redundant; }
        expect_sends("meshes that all stop", column_frame(m, &mesh, &sprite, 7, frames), 0);
        column_frame(m, &mesh, &sprite, 0, 0);
        expect_sends("still meshes beside one that moves, after all did", column_frame(m, &mesh, &sprite, 0, 20), 1);
    }
    sr_backbuffer_destroy(image);
}

// Draws a frame with a small quad alone, in a row of the column (-1 to 1, a band each) and turned by
// degrees, and a rect across the top of a band, or none for band -1: how many bands sending it took.
static uint32_t boxless_frame(const band_meshes_t* m, const sr_3d_mesh_t* mesh, int32_t row, int32_t degrees, int32_t band)
{
    sr_backbuffer_t* bb = m->display->backbuffer;
    sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.92f) * row, 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
    sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(degrees), 0, SR_FIXED_1, 0);
    sr_3d_transform_t model;
    sr_3d_transform_from_placement(&model, &place);
    sr_3d_clear(bb, m->z_buffer, SR_PIXEL_BLACK);
    sr_3d_draw_mesh(bb, m->z_buffer, &m->camera, &m->lighting, mesh, NULL, &model);
    sr_display_wait(m->display);
    if (band >= 0) { sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, 0, (int16_t)(band * m->display->band_rows), 4, 2, SR_PIXEL_GREEN); }
    return present_counting_sends(m->display);
}

// A mesh is recorded in every band that its bounding box reaches, every one without a box, but only
// those that its triangles are in, or were in, are drawn: also while the bands each mesh is in are
// not looked at, as they all change, and in a band that only something else changes.
static void check_boxless(const band_meshes_t* m)
{
    static const int16_t positions[12] = { -16000, 16000, 0, -16000, -16000, 0, 16000, 16000, 0, 16000, -16000, 0 };
    const sr_3d_mesh_t mesh = { .positions = positions, .vertices_count = 4, .color = { 255, 255, 255, 255 }, .submeshes = &quad_submesh, .submeshes_count = 1 };
    boxless_frame(m, &mesh, 1, 0, -1);
    for (int32_t k = 1; k <= 30; ++k) { expect_sends("a mesh without a box that turns", boxless_frame(m, &mesh, 1, k, -1), 1); }
    for (int32_t k = 0; k < 8; ++k) { boxless_frame(m, &mesh, 1, 30, -1); }
    expect_sends("a mesh without a box that stops", boxless_frame(m, &mesh, 1, 30, -1), 0);
    for (int32_t k = 1; k <= 30; ++k)
    {
        const int32_t row = k % 3 - 1;
        expect_sends("a mesh without a box that moves to another band", boxless_frame(m, &mesh, row, 30, -1), 2);
        expect_sends("a mesh without a box that turns in another band", boxless_frame(m, &mesh, row, 31, -1), 1);
    }
    expect_sends("a rect in a band that a turning mesh isn't in", boxless_frame(m, &mesh, -1, 32, 0), 2);
    expect_sends("the rect still there", boxless_frame(m, &mesh, -1, 33, 0), 1);
    expect_sends("the rect gone", boxless_frame(m, &mesh, -1, 34, -1), 2);
    sr_display_invalidate(m->display);
    expect_sends("every band, once invalidated", boxless_frame(m, &mesh, -1, 34, -1), 3);
}

// Everything that a draw reaches by pointer and reads as the frame is prepared or drawn, changed
// in place, has its bands drawn again, once: a still mesh isn't prepared, so what it was
// recorded with is all that tells. Each field of a material, of fog, of a sprite and of its sheet.
static void check_changed_inputs(sr_allocator_t a, const band_meshes_t* m)
{
    static const int16_t positions[12] = { -16000, 16000, 0, -16000, -16000, 0, 16000, 16000, 0, 16000, -16000, 0 };
    static const uint16_t texcoords[8] = { 0, 0, 0, 65535, 65535, 0, 65535, 65535 };
    const sr_3d_mesh_t mesh = { .positions = positions, .vertices_count = 4, .texcoords0 = texcoords, .color = { 255, 255, 255, 255 },
        .submeshes = &quad_submesh, .submeshes_count = 1 };
    sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, a, a, .mipmapped = true);
    sr_clear(image, SR_PIXEL_RED);
    sr_pixmap_update_mipmaps(image);
    sr_3d_material_t material = { .emissive = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 }, .shading = SR_3D_SHADE_FLAT };
    sr_3d_fog_t fog = { { 10, 20, 30 }, SR_FIXED_1, SR_INT32_TO_FIXED(20) };
    // Frame 3, at the bottom right.
    sr_sprite_sheet_t sheet = { .image = image, .w = 3, .h = 3, .columns = 2, .count = 4 };
    sr_sprite_frame_t sheet_frames[4] = { { 0, 0, 1, 1, 0, 0 }, { 0, 0, 1, 1, 0, 0 }, { 0, 0, 1, 1, 0, 0 }, { 3, 3, 1, 1, 1, 0 } };
    sr_3d_sprite_t sprite = { .sheet = &sheet };
    static const char* const names[] =
    {
        "emissive", "diffuse", "specular", "shininess", "transparency", "diffuse_map", "compositing", "texture_blend", "texture_wrap", "culling", "perspective",
        "depth_offset_factor", "depth_offset_units", "texcoord_scale", "texcoord_offset", "mipmaps_count", "mipmaps", "fog color", "fog near_distance", "fog far_distance",
        "sheet x", "sheet y", "sheet w", "sheet h", "sheet stride_x", "sheet stride_y", "sheet columns", "sheet frames", "a sheet's frame", "sprite size", "sprite anchor", "sprite compositing", "sprite fog",
    };
    const int32_t count = (int32_t)(sizeof(names) / sizeof(*names));
    const int32_t first_of_sprite = 20;
    for (int32_t i = 0; i < count; ++i)
    {
        const sr_3d_sprite_t* drawn = i >= first_of_sprite ? &sprite : NULL;
        inputs_frame(m, &mesh, &material, drawn, &fog);
        char what[80];
        snprintf(what, sizeof(what), "before %s changes, the same frame", names[i]);
        expect_sends(what, inputs_frame(m, &mesh, &material, drawn, &fog), 0);
        switch (i)
        {
            case 0: material.emissive.g = SR_FIXED_1; break;
            case 1: material.diffuse.b = SR_FIXED_1; break;
            case 2: material.specular.r = SR_FIXED_1; break;
            case 3: material.shininess = SR_INT32_TO_FIXED(8); break;
            case 4: material.transparency = SR_FIXED_1 / 2; break;
            case 5: material.diffuse_map = image; break;
            case 6: material.compositing = SR_3D_DEPTH_WRITE_OFF; break;
            case 7: material.texture_blend = SR_3D_TEXTURE_REPLACE; break;
            case 8: material.texture_wrap = SR_3D_TEXTURE_REPEAT_U; break;
            case 9: material.culling = SR_3D_CULL_NONE; break;
            case 10: material.perspective = SR_3D_PERSPECTIVE_AFFINE; break;
            case 11: material.depth_offset_factor = -SR_FIXED_1; break;
            case 12: material.depth_offset_units = -SR_FIXED_1; break;
            case 13: material.texcoord_scale[1] = SR_FIXED_1 / 2; break;
            case 14: material.texcoord_offset[0] = SR_FIXED_1 / 4; break;
            case 15: image->mipmaps_count = 1; break;
            case 16: sr_pixmap_update_mipmaps(image); break;
            case 17: fog.color[2] = 200; break;
            case 18: fog.near_distance = SR_FIXED_1 * 2; break;
            case 19: fog.far_distance = SR_INT32_TO_FIXED(10); break;
            case 20: sheet.x = 1; break;
            case 21: sheet.y = 1; break;
            case 22: sheet.w = 2; break;
            case 23: sheet.h = 2; break;
            case 24: sheet.stride_x = 3; break;
            case 25: sheet.stride_y = 3; break;
            case 26: sheet.columns = 3; break;
            case 27: sheet.frames = sheet_frames; break;
            case 28: sheet_frames[3].offset_y = 1; break;
            case 29: sprite.size[0] = sprite.size[1] = SR_FIXED_1; break;
            case 30: sprite.anchor = SR_3D_SPRITE_BOTTOM; break;
            case 31: sprite.compositing = SR_3D_DEPTH_WRITE_OFF; break;
            default: fog.color[0] = 200; break;
        }
        snprintf(what, sizeof(what), "%s changed", names[i]);
        expect_any_sends(what, inputs_frame(m, &mesh, &material, drawn, &fog));
    }
    sr_backbuffer_destroy(image);
}

#define BANDED_WIDTH 64
#define BANDED_HEIGHT 48

// Frame f of check_banded_meshes: still batches with lights that differ from mesh to mesh, materials
// of the draw's own, fog and a scissor, and what changes over and between them.
static void banded_frame(sr_backbuffer_t* bb, sr_3d_z_buffer_t* z_buffer, const band_meshes_t* m, int32_t f, bool late_wait)
{
    sr_3d_camera_t cameras[2] = { m->camera, m->camera };
    // Two frames still after each move.
    sr_3d_transform_translate(&cameras[1].transform, SR_FIXED_1 / 8 * (f / 3), 0, 0);
    sr_3d_lighting_t lit = m->lighting;
    lit.lights[1].type = SR_3D_LIGHT_OMNI;
    lit.lights[1].color.r = SR_FIXED_1;
    lit.lights[1].attenuation[0] = SR_FIXED_1;
    sr_3d_transform_identity(&lit.lights[1].transform);
    sr_3d_transform_translate(&lit.lights[1].transform, SR_FIXED_1, SR_FIXED_1, SR_INT32_TO_FIXED(3));
    // Read until the frame is presented.
    static sr_3d_fog_t fog;
    fog = (sr_3d_fog_t){ { 40, 80, 160 }, SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(f < 14 ? 9 : 7) };
    sr_3d_material_t own = { .emissive = { SR_FIXED_1 / 4, 0, 0 }, .diffuse = { SR_FIXED_1, SR_FIXED_1, 0 } };
    if (f >= 17) { own.emissive.b = SR_FIXED_1; }
    const sr_3d_material_t* materials[SR_3D_MESH_MAX_SUBMESHES] = { &own };
    sr_3d_transform_t models[4];
    for (int32_t i = 0; i < 4; ++i)
    {
        sr_3d_placement_t place = { { SR_FLOAT_TO_FIXED(0.9f) * (i * 2 - 3), SR_FLOAT_TO_FIXED(0.5f) * (i % 3 - 1), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30 * i), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&models[i], &place);
    }
    sr_display_t* display = bb->display;
    if (late_wait && display != NULL) { sr_display_wait(display); }
    sr_3d_clear(bb, z_buffer, SR_PIXEL_BLUE);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[0], &m->lighting, &cube_mesh, NULL, &models[0]);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[0], &lit, &utah_teapot_mesh, NULL, &models[1], .fog = &fog);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[0], &m->lighting, &cube_mesh, NULL, &models[2], .materials = materials);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[1], &lit, &cube_mesh, NULL, &models[3]);
    if (!late_wait && display != NULL) { sr_display_wait(display); }
    // Over the first batches, in a band that moves down.
    sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, 4, (int16_t)(f * 2), 50, 3, SR_PIXEL_GREEN);
    // Another queue in the same frame, after the first was recorded.
    sr_scissor(bb, 8, 6, 48, 30);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[0], &lit, &cube_mesh, NULL, &models[1]);
    sr_3d_draw_mesh(bb, z_buffer, &cameras[0], &m->lighting, &cube_mesh, NULL, &models[2], .fog = &fog);
    sr_scissor_reset(bb);
    sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, (int16_t)f, 40, 4, 4, SR_PIXEL_RED);
}

// Frame f of check_banded_meshes: a grid of meshes that overlap under one camera and light, where some
// turn for a few frames among others that stand still, one leaves the screen and comes back, and a
// rect passes over them all. Without their bounding boxes, they are recorded in every band.
#define GRID_COLUMNS 5
#define GRID_ROWS 4
static void grid_frame_with(sr_backbuffer_t* bb, sr_3d_z_buffer_t* z_buffer, const band_meshes_t* m, int32_t f, bool late_wait, bool boxes)
{
    // Read until the frame is presented.
    static sr_3d_mesh_t boxless[2];
    boxless[0] = cube_mesh;
    boxless[1] = utah_teapot_mesh;
    for (int32_t i = 0; i < 3; ++i) { boxless[0].positions_extents[i] = boxless[1].positions_extents[i] = 0; }
    const sr_3d_mesh_t* cube = boxes ? &cube_mesh : &boxless[0];
    const sr_3d_mesh_t* teapot = boxes ? &utah_teapot_mesh : &boxless[1];
    sr_display_t* display = bb->display;
    if (late_wait && display != NULL) { sr_display_wait(display); }
    sr_3d_clear(bb, z_buffer, SR_PIXEL_BLUE);
    for (int32_t i = 0; i < GRID_COLUMNS * GRID_ROWS; ++i)
    {
        int32_t turned = 0;
        if (i == 7) { turned = f < 3 ? 0 : f < 9 ? f : 9; }                     // alone
        if (i % 3 == 0) { turned = f < 6 ? 0 : f < 8 ? f : 8; }                 // with still ones between
        if (i >= 12) { turned = f < 10 ? turned : f < 12 ? f : 12; }            // side by side
        const sr_fixed_t away = i == 4 && f >= 13 && f < 16 ? SR_INT32_TO_FIXED(40) : 0;
        sr_3d_placement_t place = { { SR_FLOAT_TO_FIXED(1.4f) * (i % GRID_COLUMNS - 2) + away, SR_FLOAT_TO_FIXED(1.2f) * (i / GRID_COLUMNS) - SR_FLOAT_TO_FIXED(1.8f), 0 },
            { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(20 * i + 10 * turned), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_draw_mesh(bb, z_buffer, &m->camera, &m->lighting, i == 9 ? teapot : cube, NULL, &model);
    }
    if (!late_wait && display != NULL) { sr_display_wait(display); }
    if (f >= 17) { sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, 4, (int16_t)((f - 17) * 8), 50, 12, SR_PIXEL_GREEN); }
}
static void grid_frame(sr_backbuffer_t* bb, sr_3d_z_buffer_t* z_buffer, const band_meshes_t* m, int32_t f, bool late_wait)
{
    grid_frame_with(bb, z_buffer, m, f, late_wait, true);
}
static void boxless_grid_frame(sr_backbuffer_t* bb, sr_3d_z_buffer_t* z_buffer, const band_meshes_t* m, int32_t f, bool late_wait)
{
    grid_frame_with(bb, z_buffer, m, f, late_wait, false);
}

// Meshes on a banded display draw the pixels they do on a whole pixmap, waited for first or
// not, whatever changes over them, between them and in some of them.
static void check_banded_meshes(sr_allocator_t a, const band_meshes_t* m)
{
    sr_backbuffer_t* reference = sr_pixmap_create(BANDED_WIDTH, BANDED_HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* reference_depth = sr_3d_z_buffer_create(BANDED_WIDTH, BANDED_HEIGHT, a);
    static void (*const draws[])(sr_backbuffer_t*, sr_3d_z_buffer_t*, const band_meshes_t*, int32_t, bool) = { &banded_frame, &grid_frame, &boxless_grid_frame };
    static const char* const names[] = { "", "grid, ", "grid without boxes, " };
    for (int32_t grid = 0; grid < 3; ++grid)
    {
        for (int32_t late_wait = 0; late_wait < 2; ++late_wait)
        {
            for (int32_t threads = 0; threads < 2; ++threads)
            {
                sr_display_t* display = sr_display_create(BANDED_WIDTH, BANDED_HEIGHT, 8, a, NULL, &send, NULL, a);
                if (threads != 0) { display->run = &platform_run_parallel; display->run_threads = 4; }
                sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(BANDED_WIDTH, BANDED_HEIGHT, a);
                for (int32_t f = 0; f < 22; ++f)
                {
                    draws[grid](reference, reference_depth, m, f, false);
                    draws[grid](display->backbuffer, z_buffer, m, f, late_wait != 0);
                    // Every band, whatever changed.
                    if (f == 11) { sr_display_invalidate(display); }
                    sr_display_present(display);
                    for (int32_t y = 0; y < BANDED_HEIGHT; ++y)
                    {
                        if (memcmp(sr_backbuffer_row(reference, (int16_t)y), &screen[y * CAPTURE_MAX_WIDTH], sizeof(sr_pixel_t) * BANDED_WIDTH) == 0) { continue; }
                        fprintf(stderr, "banded meshes, %sframe %d%s%s: row %d isn't as on a whole pixmap\n", names[grid], (int)f, late_wait != 0 ? ", waited first" : "", threads != 0 ? ", on threads" : "", (int)y);
                        check.failed = true;
                        break;
                    }
                }
                sr_3d_z_buffer_destroy(z_buffer);
                sr_display_destroy(display);
            }
        }
    }
    sr_3d_z_buffer_destroy(reference_depth);
    sr_backbuffer_destroy(reference);
}

// How the glyphs of check_replaced_font's fonts are stored, and the text drawn in them, which is
// recorded as its glyphs or, past SR_RECORD_TEXT_GLYPHS of them, as its lines.
static const sr_font_data_format_t replaced_font_formats[] = { sr_font_pixmap, sr_font_concat_bitmaps };
static const char* const replaced_font_texts[] = { "short", "text of\nmore than\nthe glyphs\nrecorded\none by one" };

// Defines a font whose glyphs are all one 5 by 8 image, in the pixmap given or, if it is NULL, in
// the bits: fonts made so differ in their images alone.
static sr_font_t block_font(sr_glyph_t* glyphs, sr_backbuffer_t* image, uint8_t* bits)
{
    for (int32_t i = 0; i <= '~' - ' '; ++i)
    {
        glyphs[i] = (sr_glyph_t){ .width = 5, .height = 8, .x_advance = 6, .y_offset = -7 };
    }
    return (sr_font_t){ .data = image != NULL ? (void*)image : (void*)bits, .glyphs = glyphs, .first = ' ', .last = '~', .y_advance = 9, .baseline = 7,
        .format = image != NULL ? sr_font_pixmap : sr_font_concat_bitmaps };
}

// Draws a frame of text: how many bands sending it took.
static uint32_t text_frame(sr_display_t* display, const sr_font_t* font, const char* text)
{
    sr_clear(display->backbuffer, SR_PIXEL_BLACK);
    sr_draw_text(display->backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(text), text, 0, 7, 0, 0, font, SR_PIXEL_WHITE);
    return present_counting_sends(display);
}

// Builds a frame of a label in Nuklear: whether it draws anything other than the last.
static bool label_changed(struct nk_context* context, struct nk_buffer* last)
{
    if (nk_begin(context, "label", nk_rect(0, 0, 60, 40), NK_WINDOW_NO_SCROLLBAR))
    {
        nk_layout_row_dynamic(context, 16, 1);
        nk_label(context, "text", NK_TEXT_LEFT);
    }
    nk_end(context);
    const bool changed = nk_backbuffer_changed(context, last);
    nk_clear(context);
    return changed;
}

static void expect_label(const char* what, bool changed, bool expected)
{
    if (changed == expected) { return; }
    fprintf(stderr, "nk_backbuffer_changed, %s: %s\n", what, changed ? "changed" : "didn't change");
    check.failed = true;
}

// Text is drawn again when its font is replaced by another at its address that differs in its
// images alone: a pack's font, its bytes and its structs at the same addresses, and one of the
// caller's own; and in Nuklear's commands, also when its nk_user_font is given another font.
static void check_replaced_font(sr_allocator_t a, sr_display_t* display)
{
    static rewound_t rewound;
    const sr_allocator_t r = { { &rewound }, &rewound_allocate, &rewound_free };
    static uint32_t bytes[1024];
    static sr_glyph_t glyphs['~' - ' ' + 1];
    static uint8_t bits[2][5] = { { 0xff, 0xff, 0xff, 0xff, 0xff }, { 0xaa, 0xaa, 0xaa, 0xaa, 0xaa } };
    const sr_pixel_t colors[2] = { SR_PIXEL_RED, SR_PIXEL_GREEN };

    for (uint32_t f = 0; f < sizeof(replaced_font_formats) / sizeof(*replaced_font_formats); ++f)
    {
        void* packs[2] = { NULL, NULL };
        uint32_t sizes[2] = { 0, 0 };
        for (int32_t i = 0; i < 2; ++i)
        {
            sr_backbuffer_t* image = sr_pixmap_create(5, 8, NULL, a, a);
            sr_clear(image, colors[i]);
            const sr_font_t font = block_font(glyphs, replaced_font_formats[f] == sr_font_pixmap ? image : NULL, bits[i]);
            const sr_assets_entry_t entry = { SR_ASSETS_TYPE_FONT, "font", &font };
            sr_assets_write(&entry, 1, a, &packs[i], &sizes[i]);
            sr_backbuffer_destroy(image);
        }
        if (packs[0] == NULL || packs[1] == NULL || sizes[0] != sizes[1] || sizes[0] > sizeof(bytes))
        {
            fprintf(stderr, "a pack's font where another was: not two packs of one size\n");
            check.failed = true;
        }
        else
        {
            for (uint32_t t = 0; t < sizeof(replaced_font_texts) / sizeof(*replaced_font_texts); ++t)
            {
                const char* text = replaced_font_texts[t];
                const void* loaded[2] = { NULL, NULL };
                for (int32_t i = 0; i < 2; ++i)
                {
                    memcpy(bytes, packs[i], sizes[i]);
                    rewound.used = 0;
                    sr_assets_t* assets = sr_assets_load(bytes, sizes[i], r);
                    loaded[i] = sr_assets_get(assets, SR_ASSETS_TYPE_FONT, sr_assets_hash("font"));
                    const uint32_t sends = text_frame(display, (const sr_font_t*)loaded[i], text);
                    if (i == 1) { expect_any_sends("text in a pack's font where another's was", sends); }
                    expect_sends("text in a pack's font, the same frame", text_frame(display, (const sr_font_t*)loaded[i], text), 0);
                    sr_assets_unload(assets);
                }
                if (loaded[0] == NULL || loaded[0] != loaded[1])
                {
                    fprintf(stderr, "a pack's font where another was: not at its address\n");
                    check.failed = true;
                }
            }
        }
        if (packs[0] != NULL) { a.free(a.data, packs[0]); }
        if (packs[1] != NULL) { a.free(a.data, packs[1]); }
    }

    static struct nk_context context;
    struct nk_user_font user_font;
    struct nk_buffer last;
    static sr_font_t font;
    font = block_font(glyphs, NULL, bits[0]);
    nk_backbuffer_font(&user_font, &font);
    nk_init_default(&context, &user_font);
    nk_buffer_init_default(&last);
    for (int32_t i = 0; i < 2; ++i)
    {
        font = block_font(glyphs, NULL, bits[i]);
        sr_font_identify(&font);
        const uint32_t sends = text_frame(display, &font, replaced_font_texts[0]);
        if (i == 1) { expect_any_sends("text in a font of the caller's own where another was", sends); }
        expect_sends("text in a font of the caller's own, the same frame", text_frame(display, &font, replaced_font_texts[0]), 0);
        // Nuklear's first frames differ while its window is laid out.
        if (i == 0) { for (int32_t frame = 0; frame < 3; ++frame) { label_changed(&context, &last); } }
        else { expect_label("a font where another was", label_changed(&context, &last), true); }
        expect_label("the same font", label_changed(&context, &last), false);
    }
    // Neither has a serial, as generated fonts don't: their addresses differ.
    const sr_font_t constants[2] = { block_font(glyphs, NULL, bits[0]), block_font(glyphs, NULL, bits[1]) };
    for (int32_t i = 0; i < 2; ++i)
    {
        nk_backbuffer_font(&user_font, &constants[i]);
        expect_label("the nk_user_font given another font", label_changed(&context, &last), true);
        expect_label("the nk_user_font's font the same", label_changed(&context, &last), false);
    }
    nk_buffer_free(&last);
    nk_free(&context);
}

// A banded display sends only the bands whose calls changed: none for a frame the same as the
// last, all of them after sr_display_invalidate, and where an image whose version changed is.
static void check_band_skipping(sr_allocator_t a)
{
    sr_display_t* display = sr_display_create(64, 48, 16, a, NULL, &send, NULL, a);
    sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, a, a);
    sr_clear(image, SR_PIXEL_RED);
    expect_sends("the first frame", rect_and_image_frame(display, image, 2), 3);
    expect_sends("the same frame", rect_and_image_frame(display, image, 2), 0);
    expect_sends("the rect moved", rect_and_image_frame(display, image, 3), 1);
    sr_display_invalidate(display);
    expect_sends("after sr_display_invalidate", rect_and_image_frame(display, image, 3), 3);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 0, 0, 4, 4, SR_PIXEL_GREEN);
    expect_sends("the image drawn into", rect_and_image_frame(display, image, 3), 1);
    sr_backbuffer_row(image, 7)[0] ^= 1;
    ++image->version;
    expect_sends("the image's pixels changed and its version with them", rect_and_image_frame(display, image, 3), 1);
    expect_sends("the same frame again", rect_and_image_frame(display, image, 3), 0);
    sr_display_resize(display, 64, 40);
    expect_sends("after sr_display_resize", rect_and_image_frame(display, image, 3), 3);
    sr_backbuffer_destroy(image);
    sr_display_destroy(display);

    // A mesh that stands still: its bands are skipped once what it is drawn from is the last frame's.
    band_meshes_t m;
    m.depth = NULL;
    m.display = sr_display_create(64, 48, 16, a, NULL, &send, NULL, a);
    m.z_buffer = sr_3d_z_buffer_create(64, 48, a);
    m.camera.half_width = SR_INT32_TO_FIXED(32);
    m.camera.half_height = SR_INT32_TO_FIXED(24);
    sr_3d_perspective_init(&m.camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(m.camera.half_width, m.camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    sr_3d_transform_identity(&m.camera.transform);
    sr_3d_transform_translate(&m.camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    memset(&m.lighting, 0, sizeof(m.lighting));
    m.lighting.lights[0].color.r = m.lighting.lights[0].color.g = m.lighting.lights[0].color.b = SR_FIXED_1;
    sr_3d_transform_identity(&m.lighting.lights[0].transform);
    expect_sends("a mesh, the first frame", mesh_frame(&m, 0, NULL, NULL), 3);
    expect_sends("a mesh, the same frame", mesh_frame(&m, 0, NULL, NULL), 0);
    const uint32_t turned = mesh_frame(&m, 10, NULL, NULL);
    if (turned == 0)
    {
        fprintf(stderr, "band skipping, a mesh turned: no bands sent\n");
        check.failed = true;
    }
    expect_sends("a mesh, the same frame again", mesh_frame(&m, 10, NULL, NULL), 0);

    // A still mesh whose texture is drawn into: its bands are drawn again, as an image's are.
    sr_backbuffer_t* texture = sr_pixmap_create(8, 8, NULL, a, a);
    sr_clear(texture, SR_PIXEL_RED);
    sr_3d_material_t textured;
    memset(&textured, 0, sizeof(textured));
    textured.emissive.r = textured.emissive.g = textured.emissive.b = SR_FIXED_1;
    textured.diffuse_map = texture;
    mesh_frame(&m, 0, &textured, NULL);
    expect_sends("a textured mesh, the same frame", mesh_frame(&m, 0, &textured, NULL), 0);
    sr_fill_rect(texture, SR_CLIP_CHECKED_NONE, 0, 0, 8, 8, SR_PIXEL_GREEN);
    if (mesh_frame(&m, 0, &textured, NULL) == 0)
    {
        fprintf(stderr, "band skipping, a still mesh's texture drawn into: no bands sent\n");
        check.failed = true;
    }
    sr_backbuffer_destroy(texture);

    // Meshes and a sprite, three groups prepared at the wait, frame after frame: the list's
    // segments must outlive neither the frames whose bands were skipped nor those drawn whole.
    sr_backbuffer_t* sprite_image = sr_pixmap_create(4, 4, NULL, a, a);
    sr_clear(sprite_image, SR_PIXEL_WHITE);
    const sr_sprite_sheet_t sheet = { .image = sprite_image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet };
    const int32_t angles[] = { 0, 0, 0, 20, 20, 40, 40, 40 };
    for (size_t i = 0; i < sizeof(angles) / sizeof(*angles); ++i) { mesh_frame(&m, angles[i], NULL, &sprite); }
    expect_sends("meshes and a sprite, the same frame again", mesh_frame(&m, 40, NULL, &sprite), 0);
    sr_backbuffer_destroy(sprite_image);

    // Two cameras and lights: a frame whose only change is one mesh's camera, or its light,
    // sends that mesh's band and not the other's.
    sr_3d_camera_t cameras[2] = { m.camera, m.camera };
    sr_3d_lighting_t lightings[2] = { m.lighting, m.lighting };
    sr_3d_transform_translate(&cameras[1].transform, SR_FIXED_1 / 4, 0, 0);
    lightings[1].lights[0].color.g = SR_FIXED_1 / 2;
    for (int32_t i = 0; i < 4; ++i)
    {
        for (int32_t k = 0; k < 2; ++k) { two_cameras_frame(&m, cameras, lightings); }
        expect_sends("two cameras, the same frame", two_cameras_frame(&m, cameras, lightings), 0);
        if (i < 2) { sr_3d_transform_translate(&cameras[i].transform, SR_FIXED_1 / 4, 0, 0); }
        else { lightings[i - 2].lights[0].color.r = SR_FIXED_1 / 2; }
        expect_sends(i < 2 ? "two cameras, one moved" : "two lights, one changed", two_cameras_frame(&m, cameras, lightings), 1);
    }
    check_replaced(a, &m);
    check_replaced_own(&m);
    check_replaced_pack(a, &m);
    check_replaced_font(a, m.display);
    check_replaced_mesh(a, &m);
    check_changed_inputs(a, &m);
    check_still_beside_moving(a, &m);
    check_boxless(&m);
    check_banded_meshes(a, &m);
    sr_display_destroy(m.display);

    // A display created where one that presented a frame was destroyed: its second frame the same is
    // skipped as any display's, whatever the other drew.
    static rewound_t rewound;
    const sr_allocator_t r = { { &rewound }, &rewound_allocate, &rewound_free };
    m.display = sr_display_create(64, 48, 16, r, NULL, &send, NULL, r);
    const sr_backbuffer_t* const destroyed = m.display->backbuffer;
    mesh_frame(&m, 20, NULL, NULL);
    sr_display_destroy(m.display);
    rewound.used = 0;
    m.display = sr_display_create(64, 48, 16, r, NULL, &send, NULL, r);
    if (m.display->backbuffer != destroyed)
    {
        fprintf(stderr, "band skipping, a display where another was: not at its address\n");
        check.failed = true;
    }
    expect_sends("a display where another was, the first frame", mesh_frame(&m, 0, NULL, NULL), 3);
    expect_sends("a display where another was, the same frame", mesh_frame(&m, 0, NULL, NULL), 0);
    sr_display_destroy(m.display);
    sr_3d_z_buffer_destroy(m.z_buffer);
}

// Presents the frame begin_frame began for a setting's scene and adds its hash to theirs.
static uint64_t present(sr_display_t* display, uint32_t setting, uint32_t scene)
{
    check.frames[setting][scene]++;
    char id[128];
    snprintf(id, sizeof(id), "%s", frame_id);
    const bool capture = check_frame_selected;
    if (capture)
    {
        memset(check.capture, 0, CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT * 3);
    }
    uint8_t* const capture_buffer = check.capture;
    check.capture = capture ? capture_buffer : NULL;
    sr_display_present(display);
    check_frame_selected = false;
    check_frame_id = "";
    // The whole screen, in the rects of a display that sends every band.
    check.frame_hash = fnv_offset;
    const int32_t width = display->backbuffer->width;
    const int32_t height = display->backbuffer->height;
    const int32_t rows = display->band_rows == 0 ? height : display->band_rows;
    for (int32_t y = 0; y < height; y += rows)
    {
        hash_screen(0, y, width, y + rows <= height ? rows : height - y);
    }
    check.capture = capture_buffer;

    if (capture)
    {
        dump(id, display->backbuffer->width, display->backbuffer->height);
    }
    if (check.print_frames)
    {
        printf("%s %016llx\n", id, (unsigned long long)check.frame_hash);
    }
    if (!check.used[setting][scene])
    {
        check.used[setting][scene] = true;
        check.folded[setting][scene] = fnv_offset;
    }
    check.folded[setting][scene] = fnv(check.folded[setting][scene], &check.frame_hash, sizeof(check.frame_hash));
    return check.frame_hash;
}

// An allocator that fails its countdown'th allocation (0: the first) and no other, or with
// exhausted every one from then on, as a heap that has run out; it counts the blocks it has
// handed out and not had back, and the allocations it refused. Meshes are prepared on threads,
// which allocate and free at once: they change the counts through CHECK_ATOMIC_ADD32. The rest
// reads and sets them between platform_run_parallel's calls, which wait for their workers.
static struct
{
    int32_t countdown;
    int32_t live;
    bool exhausted;
    int32_t refused;
} failing;

// Adds value to an int32_t that threads change at once: what it held before.
#if defined(_MSC_VER) && !defined(__clang__)
#define CHECK_ATOMIC_ADD32(p, value) ((int32_t)_InterlockedExchangeAdd((volatile long*)(p), (long)(value)))
#else
#define CHECK_ATOMIC_ADD32(p, value) __atomic_fetch_add((p), (value), __ATOMIC_RELAXED)
#endif

static void* failing_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    const int32_t left = CHECK_ATOMIC_ADD32(&failing.countdown, -1);
    if (left == 0 || (left < 0 && failing.exhausted))
    {
        CHECK_ATOMIC_ADD32(&failing.refused, 1);
        return NULL;
    }
    CHECK_ATOMIC_ADD32(&failing.live, 1);
    return malloc(size);
}

static void failing_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    if (p != NULL)
    {
        CHECK_ATOMIC_ADD32(&failing.live, -1);
        free(p);
    }
}

static const sr_allocator_t failing_allocator = { { NULL }, &failing_allocate, &failing_free };

static void fail(const char* what, int32_t allocation)
{
    fprintf(stderr, "%s, failing allocation %d: %d blocks not freed\n", what, (int)allocation, (int)failing.live);
    check.failed = true;
}

// Whether the allocation set to fail was made.
static bool allocation_failed(void)
{
    return failing.countdown < 0;
}

// sr_3d_hit_texcoords: at one vertex's weight alone, that vertex's coordinates as drawing
// scales them (sr_3d_uv), then as a material given in place of the mesh's own scales and offsets
// them; over the cube, picked through a grid of pixels, between the hit triangle's vertices'; and
// 0 without coordinates.
static void check_hit_texcoords(void)
{
    sr_3d_mesh_t mesh = cube_mesh;
    mesh.texcoords0_scale = SR_FLOAT_TO_FIXED(2.5f);
    const sr_3d_material_t moved = { .texcoord_scale = { -2 * SR_FIXED_1, 0 }, .texcoord_offset = { SR_FIXED_1 / 4, -3 * SR_FIXED_1 } };
    bool right = true;
    for (uint16_t v = 0; v < 3 && v < mesh.vertices_count; ++v)
    {
        sr_3d_hit_t hit;
        memset(&hit, 0, sizeof(hit));
        hit.vertices[0] = hit.vertices[1] = hit.vertices[2] = v;
        hit.weights[1] = SR_FIXED_1;
        sr_fixed_t uv[2];
        sr_3d_hit_texcoords(&mesh, &hit, NULL, uv);
        for (int32_t i = 0; i < 2; ++i)
        {
            right = right && uv[i] == (sr_fixed_t)(((int64_t)mesh.texcoords0[v * 2 + i] * mesh.texcoords0_scale) >> 16);
        }
        sr_3d_hit_texcoords(&mesh, &hit, &moved, uv);
        right = right && uv[0] == (sr_fixed_t)(((int64_t)mesh.texcoords0[v * 2] * -2 * mesh.texcoords0_scale) >> 16) + SR_FIXED_1 / 4 &&
            uv[1] == (sr_fixed_t)(((int64_t)mesh.texcoords0[v * 2 + 1] * mesh.texcoords0_scale) >> 16) - 3 * SR_FIXED_1;
    }

    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    camera.half_width = SR_INT32_TO_FIXED(32);
    camera.half_height = SR_INT32_TO_FIXED(24);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.5f), SR_FLOAT_TO_FIXED(1.2f), SR_INT32_TO_FIXED(4) };
    const sr_fixed_t look[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, look, up);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    const sr_fixed_t scale = SR_FIXED_DIV(SR_FIXED_1, mesh.positions_extents[1]);
    sr_3d_transform_scale(&model, scale, scale, scale);
    uint32_t hits = 0;
    for (int32_t y = 0; y < 48; y += 3)
    {
        for (int32_t x = 0; x < 64; x += 3)
        {
            sr_3d_ray_t ray;
            sr_3d_camera_ray(&ray, &camera, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y));
            sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
            if (!sr_3d_pick_mesh(&ray, &mesh, NULL, &model, &hit)) { continue; }
            ++hits;
            sr_fixed_t uv[2];
            sr_3d_hit_texcoords(&mesh, &hit, NULL, uv);
            for (int32_t i = 0; i < 2; ++i)
            {
                sr_fixed_t least = SR_FIXED_MAX;
                sr_fixed_t most = -SR_FIXED_MAX;
                for (int32_t k = 0; k < 3; ++k)
                {
                    const sr_fixed_t c = (sr_fixed_t)(((int64_t)mesh.texcoords0[hit.vertices[k] * 2 + i] * mesh.texcoords0_scale) >> 16);
                    if (c < least) { least = c; }
                    if (c > most) { most = c; }
                }
                right = right && uv[i] >= least - 1 && uv[i] <= most + 1;
            }
        }
    }
    mesh.texcoords0 = NULL;
    sr_3d_hit_t hit;
    memset(&hit, 0, sizeof(hit));
    sr_fixed_t none[2] = { 1, 1 };
    sr_3d_hit_texcoords(&mesh, &hit, NULL, none);
    right = right && none[0] == 0 && none[1] == 0;
    if (!right || hits == 0)
    {
        fprintf(stderr, "sr_3d_hit_texcoords: texture coordinates other than the hit vertices' blended (%u hits)\n", (unsigned)hits);
        check.failed = true;
    }
}

// Whether a pack of check_asset_layers loads with these layers on its two sprites and its
// material; or, with layers NULL, doesn't load.
static bool asset_layers_are(const void* pack, uint32_t size, sr_allocator_t a, const int8_t* layers)
{
    sr_assets_t* assets = sr_assets_load(pack, size, a);
    if (assets == NULL || layers == NULL)
    {
        const bool refused = assets == NULL;
        sr_assets_unload(assets);
        return refused && layers == NULL;
    }
    const sr_3d_sprite_t* first = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("first"));
    const sr_3d_sprite_t* second = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("second"));
    const sr_3d_material_t* material = (const sr_3d_material_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MATERIAL, sr_assets_hash("material"));
    const bool right = first != NULL && second != NULL && material != NULL &&
        first->layer == layers[0] && second->layer == layers[1] && material->layer == layers[2] &&
        first->size[0] == SR_FIXED_1 && second->size[0] == 2 * SR_FIXED_1 && second->anchor == SR_3D_SPRITE_BOTTOM &&
        material->perspective == SR_3D_PERSPECTIVE_AFFINE;
    sr_assets_unload(assets);
    return right;
}

// Layers through an asset pack: kept as written, 0 from a pack made before records had them, and
// refused out of their range. The older pack is the new one's bytes changed to what was written
// then: sprites' records of 16 bytes rather than 20, and the material's layer a reserved 0.
static void check_asset_layers(sr_allocator_t a)
{
    static uint8_t bits[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };
    sr_backbuffer_t* image = sr_bitmap_create(8, 8, bits, a, a);
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_3d_sprite_t first = { .sheet = &sheet, .size = { SR_FIXED_1, SR_FIXED_1 }, .layer = -63 };
    const sr_3d_sprite_t second = { .sheet = &sheet, .size = { 2 * SR_FIXED_1, SR_FIXED_1 }, .anchor = SR_3D_SPRITE_BOTTOM, .layer = 63 };
    const sr_3d_material_t material = { .perspective = SR_3D_PERSPECTIVE_AFFINE, .layer = -5 };
    const sr_assets_entry_t entries[] =
    {
        { SR_ASSETS_TYPE_SPRITE, "first", &first },
        { SR_ASSETS_TYPE_SPRITE, "second", &second },
        { SR_ASSETS_TYPE_MATERIAL, "material", &material },
    };
    void* pack = NULL;
    uint32_t size = 0;
    bool right = sr_assets_write(entries, sizeof(entries) / sizeof(*entries), a, &pack, &size);
    if (right)
    {
        static const int8_t written[3] = { -63, 63, -5 };
        static const int8_t none[3] = { 0, 0, 0 };
        right = asset_layers_are(pack, size, a, written);

        // Where the header (at 16) puts the sections, 20 bytes a type: a section's record size is
        // at 2 and its records' offset at 8.
        uint8_t* bytes = (uint8_t*)pack;
        uint32_t sections;
        memcpy(&sections, bytes + 16, sizeof(sections));
        uint8_t* sprites_section = bytes + sections + 20 * SR_ASSETS_TYPE_SPRITE;
        uint32_t sprites;
        uint32_t materials;
        memcpy(&sprites, sprites_section + 8, sizeof(sprites));
        memcpy(&materials, bytes + sections + 20 * SR_ASSETS_TYPE_MATERIAL + 8, sizeof(materials));
        int8_t* sprite_layer = (int8_t*)bytes + sprites + 20 + 16;
        int8_t* material_layer = (int8_t*)bytes + materials + 62;

        *sprite_layer = 64;
        right = asset_layers_are(pack, size, a, NULL) && right;
        *sprite_layer = 63;
        *material_layer = -64;
        right = asset_layers_are(pack, size, a, NULL) && right;

        *material_layer = 0;
        const uint16_t record_size = 16;
        memcpy(sprites_section + 2, &record_size, sizeof(record_size));
        memmove(bytes + sprites + 16, bytes + sprites + 20, 16);
        // What follows the last record isn't its layer.
        memset(bytes + sprites + 32, 5, 8);
        right = asset_layers_are(pack, size, a, none) && right;
        a.free(a.data, pack);
    }
    sr_backbuffer_destroy(image);
    if (!right)
    {
        fprintf(stderr, "an asset pack: layers other than those written, than 0 from an older pack, or loaded out of range\n");
        check.failed = true;
    }
}

// Draws one sprite alone through a triangle list, as a display does, onto a backbuffer cleared to
// a colour.
static void draw_sprite_alone(sr_backbuffer_t* target, sr_allocator_t a, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprite, sr_pixel_t background)
{
    sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 1);
    sr_clear(target, background);
    sr_3d_prepare_sprites(list, target, NULL, camera, sprite, 1);
    sr_3d_draw_triangle_list(list, target, .run = &sr_run_serial);
    sr_3d_triangle_list_destroy(list);
}

// Whether two pixmaps of the same size hold the same pixels.
static bool pixmaps_equal(sr_backbuffer_t* a, sr_backbuffer_t* b)
{
    assert(a->width == b->width && a->height == b->height);
    for (int32_t y = 0; y < a->height; ++y)
    {
        if (memcmp(sr_backbuffer_row(a, y), sr_backbuffer_row(b, y), sizeof(sr_pixel_t) * a->width) != 0) { return false; }
    }
    return true;
}

// Whether a pack's materials "first" and "second" have these texture scales and offsets: u's and
// v's scale, then offset.
static bool asset_texcoords_are(const void* pack, uint32_t size, sr_allocator_t a, const sr_fixed_t* first, const sr_fixed_t* second)
{
    sr_assets_t* assets = sr_assets_load(pack, size, a);
    if (assets == NULL) { return false; }
    const sr_fixed_t* expected[2] = { first, second };
    bool right = true;
    for (uint32_t i = 0; i < 2; ++i)
    {
        const sr_3d_material_t* m = (const sr_3d_material_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MATERIAL, sr_assets_hash(i == 0 ? "first" : "second"));
        right = right && m != NULL && m->layer == (i == 0 ? 1 : 2) &&
            m->texcoord_scale[0] == expected[i][0] && m->texcoord_scale[1] == expected[i][1] &&
            m->texcoord_offset[0] == expected[i][2] && m->texcoord_offset[1] == expected[i][3];
    }
    sr_assets_unload(assets);
    return right;
}

// Materials' texture scales and offsets through an asset pack: kept as written, and 0 from a pack
// made before records had them, which is the new one's bytes with records of 64 bytes rather
// than 80.
static void check_asset_texcoords(sr_allocator_t a)
{
    static const sr_fixed_t written[2][4] = { { 2 * SR_FIXED_1, -SR_FIXED_1, 5, -6 }, { 0, SR_FIXED_1 / 2, 7 * SR_FIXED_1, 0 } };
    static const sr_fixed_t none[4] = { 0, 0, 0, 0 };
    sr_3d_material_t materials[2];
    memset(materials, 0, sizeof(materials));
    for (int32_t i = 0; i < 2; ++i)
    {
        materials[i].layer = (int8_t)(i + 1);
        for (int32_t k = 0; k < 2; ++k)
        {
            materials[i].texcoord_scale[k] = written[i][k];
            materials[i].texcoord_offset[k] = written[i][2 + k];
        }
    }
    const sr_assets_entry_t entries[] =
    {
        { SR_ASSETS_TYPE_MATERIAL, "first", &materials[0] },
        { SR_ASSETS_TYPE_MATERIAL, "second", &materials[1] },
    };
    void* pack = NULL;
    uint32_t size = 0;
    bool right = sr_assets_write(entries, sizeof(entries) / sizeof(*entries), a, &pack, &size);
    if (right)
    {
        right = asset_texcoords_are(pack, size, a, written[0], written[1]);
        // The sections and their fields are where check_asset_layers has them.
        uint8_t* bytes = (uint8_t*)pack;
        uint32_t sections;
        memcpy(&sections, bytes + 16, sizeof(sections));
        uint8_t* section = bytes + sections + 20 * SR_ASSETS_TYPE_MATERIAL;
        uint32_t records;
        memcpy(&records, section + 8, sizeof(records));
        const uint16_t record_size = 64;
        memcpy(section + 2, &record_size, sizeof(record_size));
        memmove(bytes + records + 64, bytes + records + 80, 64);
        // What follows the last record isn't its scale.
        memset(bytes + records + 128, 5, 32);
        right = asset_texcoords_are(pack, size, a, none, none) && right;
        a.free(a.data, pack);
    }
    if (!right)
    {
        fprintf(stderr, "an asset pack: texture scales and offsets other than those written, or than 0 from an older pack\n");
        check.failed = true;
    }
}

// Fills its span in white whatever the attributes, so that drawing shows only the pixels covered.
static void scanline_cover(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(n);
    SR_UNUSED(a);
    SR_UNUSED(a_step);
    SR_UNUSED(data);
    sr_pixel_t* row = (sr_pixel_t*)sr_backbuffer_row(backbuffer, y) + x;
    for (int32_t i = 0; i < width; ++i) { row[i] = SR_PIXEL_WHITE; }
}

// A triangle drawn by sr_interpolate_polygon covers the pixels sr_interpolate_triangle does, with
// and without attributes (which can differ in the last bit, so aren't compared), whole and
// clipped: random triangles of either winding on the subpixel grid, many reaching off the pixmap.
static void check_polygon_triangles(sr_allocator_t a)
{
    const int32_t width = 64;
    const int32_t height = 48;
    sr_backbuffer_t* targets[2] = { sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a), sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a) };
    uint32_t seed = 12345;
    for (uint32_t c = 0; c < 500; ++c)
    {
        // Three vertices of x, y and three attributes, x and y in sixteenths of a pixel.
        sr_fixed_t v[3][5];
        for (int32_t i = 0; i < 3; ++i)
        {
            for (int32_t j = 0; j < 5; ++j)
            {
                seed = seed * 1664525u + 1013904223u;
                const int32_t r = (int32_t)(seed >> 8);
                v[i][j] = j == 0 ? (r % ((width + 32) * 16) - 16 * 16) * (SR_FIXED_1 / 16)
                        : j == 1 ? (r % ((height + 24) * 16) - 12 * 16) * (SR_FIXED_1 / 16)
                        : SR_INT32_TO_FIXED(r % 256);
            }
        }
        const sr_fixed_t* const vertices[3] = { v[0], v[1], v[2] };
        for (uint16_t n = 2; n <= 5; n += 3)
        {
            for (int32_t clipped = 0; clipped < 2; ++clipped)
            {
                for (int32_t k = 0; k < 2; ++k)
                {
                    if (clipped != 0) { sr_scissor(targets[k], 5, 4, 50, 37); } else { sr_scissor_reset(targets[k]); }
                    sr_clear(targets[k], SR_PIXEL_BLACK);
                }
                sr_interpolate_triangle(targets[0], SR_CLIP_CHECKED_NONE, n, v[0], v[1], v[2], &scanline_cover, (sr_handle_t){ .ptr = NULL });
                sr_interpolate_polygon(targets[1], SR_CLIP_CHECKED_NONE, n, 3, vertices, &scanline_cover, (sr_handle_t){ .ptr = NULL });
                if (!pixmaps_equal(targets[0], targets[1]))
                {
                    fprintf(stderr, "a triangle, case %u, %u attributes%s: sr_interpolate_polygon covers other pixels than sr_interpolate_triangle\n", (unsigned)c, (unsigned)(n - 2), clipped != 0 ? ", clipped" : "");
                    check.failed = true;
                }
            }
        }
    }
    for (int32_t k = 0; k < 2; ++k)
    {
        sr_backbuffer_destroy(targets[k]);
    }
}

// Opaque pixmaps against keyed ones whose key no pixel has: each draws the same pixels, as an
// image or a sheet's frame drawn 1:1, clipped, mirrored, scaled to the nearest texel and blended,
// as text in a pixmap font and as a 3D sprite.
static void check_opaque_images(sr_allocator_t a)
{
    const int32_t width = 64;
    const int32_t height = 48;
    sr_backbuffer_t* targets[2] = { sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a), sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a) };
    // Its red is never 255, so no pixel is the key, SR_PIXEL_MAGENTA.
    sr_backbuffer_t* images[2] = { sr_pixmap_create(11, 7, NULL, a, a), sr_pixmap_create(11, 7, NULL, a, a) };
    for (int32_t k = 0; k < 2; ++k)
    {
        for (int32_t y = 0; y < 7; ++y)
        {
            for (int32_t x = 0; x < 11; ++x)
            {
                ((sr_pixel_t*)sr_backbuffer_row(images[k], y))[x] = sr_pack_pixel((uint8_t)(x * 23), (uint8_t)(y * 36), (uint8_t)(200 - x * 9));
            }
        }
    }
    images[1]->type = (sr_backbuffer_type_t)(images[1]->type | sr_backbuffer_type_keyed);

    typedef struct
    {
        int16_t x;
        int16_t y;
        int16_t w;
        int16_t h;
        uint16_t flags;
        uint32_t flip;
        bool frame;
    } opaque_case_t;
    static const opaque_case_t cases[] = {
        { 3, 2, 0, 0, 0, 0, false },
        { -4, -3, 0, 0, 0, 0, false },
        { 58, 44, 0, 0, 0, 0, false },
        { 3, 2, 0, 0, 0, SR_SPRITE_FLIP_X, false },
        { 3, 2, 0, 0, 0, SR_SPRITE_FLIP_Y, false },
        { -4, 44, 0, 0, 0, SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y, false },
        { 7, 5, 0, 0, 0, SR_SPRITE_FLIP_X, true },
        { 5, 4, 25, 17, 0, 0, false },
        { 5, 4, 25, 17, SR_DRAW_BILINEAR, 0, false },
        { -6, 20, 30, 9, SR_DRAW_BILINEAR, SR_SPRITE_FLIP_X, false },
        { 40, 30, 33, 21, SR_DRAW_BILINEAR, SR_SPRITE_FLIP_Y, true },
        { 5, 4, 25, 17, 0, SR_SPRITE_FLIP_Y, false },
    };
    for (uint32_t c = 0; c < sizeof(cases) / sizeof(*cases); ++c)
    {
        for (int32_t k = 0; k < 2; ++k)
        {
            const sr_sprite_sheet_t whole = { .image = images[k] };
            const sr_sprite_sheet_t sheet = { .image = images[k], .x = 1, .y = 1, .w = 4, .h = 3, .columns = 2, .count = 4 };
            sr_clear(targets[k], SR_PIXEL_BLACK);
            sr_draw_sprite(targets[k], SR_CLIP_CHECKED_NONE | cases[c].flags, cases[c].x, cases[c].y, cases[c].frame ? &sheet : &whole, cases[c].frame ? 3 : 0, .w = cases[c].w, .h = cases[c].h, .flags = cases[c].flip);
        }
        if (!pixmaps_equal(targets[0], targets[1]))
        {
            fprintf(stderr, "an opaque pixmap, case %u: drawn otherwise than keyed with a key it doesn't have\n", (unsigned)c);
            check.failed = true;
        }
    }

    // Text in a pixmap font: font8x8's, opaque and keyed by a colour it doesn't have.
    const sr_font_t* font = &font8x8_basic;
    sr_backbuffer_t font_images[2];
    sr_font_t font_copies[2];
    for (int32_t k = 0; k < 2; ++k)
    {
        memcpy(&font_images[k], font->data, sizeof(font_images[k]));
        memcpy(&font_copies[k], font, sizeof(font_copies[k]));
        font_copies[k].data = &font_images[k];
    }
    font_images[0].type = (sr_backbuffer_type_t)(font_images[0].type & ~sr_backbuffer_type_keyed);
    font_images[1].key = SR_PIXEL_MAGENTA;
    for (int32_t k = 0; k < 2; ++k)
    {
        sr_clear(targets[k], SR_PIXEL_BLACK);
        sr_draw_text(targets[k], SR_CLIP_CHECKED_NONE, 9, "Opaque 42", -3, 20, 0, 0, &font_copies[k], SR_PIXEL_WHITE);
    }
    if (!pixmaps_equal(targets[0], targets[1]))
    {
        fprintf(stderr, "an opaque pixmap font: drawn otherwise than keyed with a key it doesn't have\n");
        check.failed = true;
    }

    // A 3D sprite, scaled and mirrored, under a perspective camera.
    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    camera.half_width = SR_INT32_TO_FIXED(width / 2);
    camera.half_height = SR_INT32_TO_FIXED(height / 2);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(53), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(4.0f) };
    const sr_fixed_t look[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, look, up);
    for (int32_t flip = 0; flip < 2; ++flip)
    {
        for (int32_t k = 0; k < 2; ++k)
        {
            const sr_sprite_sheet_t sheet = { .image = images[k] };
            const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { SR_FLOAT_TO_FIXED(2.3f), SR_FLOAT_TO_FIXED(1.5f) } };
            const sr_3d_sprite_instance_t instance = { &sprite, { 0, 0, 0 }, 0, (uint8_t)(flip != 0 ? SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y : 0) };
            draw_sprite_alone(targets[k], a, &camera, &instance, SR_PIXEL_BLACK);
        }
        if (!pixmaps_equal(targets[0], targets[1]))
        {
            fprintf(stderr, "an opaque 3D sprite%s: drawn otherwise than keyed with a key it doesn't have\n", flip != 0 ? ", mirrored" : "");
            check.failed = true;
        }
    }
    for (int32_t k = 0; k < 2; ++k)
    {
        sr_backbuffer_destroy(images[k]);
        sr_backbuffer_destroy(targets[k]);
    }
}

// Images mirrored and magnified over 2048 times. Half a pixel is then under 1/4096 of a texel and
// rounds to 0, so the first pixel's U and V are those of the texel past the part drawn, and over 4096
// times, where the step rounds to 0 too, every pixel's are. The scanline functions keep them inside:
// the middle texel of 3 by 3, white and alone in its colour, fills the target from each format.
static void check_magnified_mirrored_images(sr_allocator_t a)
{
    const int32_t width = 64;
    const int32_t height = 48;
    const sr_pixel_t white = sr_pack_pixel(255, 255, 255);
    sr_backbuffer_t* targets[2] = { sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a), sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a) };
    sr_clear(targets[0], white);

    static sr_pixel_t pixels[3][3];
    static sr_alpha_texel_t texels[3][3];
    for (int32_t i = 0; i < 9; ++i)
    {
        const uint8_t gb = i == 4 ? 255 : 0;
        pixels[i / 3][i % 3] = sr_pack_pixel(255, gb, gb);
        texels[i / 3][i % 3] = sr_alpha_texel(255, gb, gb, 255);
    }
    static uint8_t lsb[3] = { 0, 1 << 1, 0 };           // A byte a row.
    static uint8_t msb[2] = { 0x80 >> 4, 0 };           // Packed: the middle is the fifth bit.
    static const struct
    {
        const char* name;
        void* buffer;
        uint16_t pitch;
        uint32_t type;
    } formats[] = {
        { "an opaque pixmap", pixels, sizeof(pixels[0]), sr_backbuffer_type_pixmap },
        { "a keyed pixmap", pixels, sizeof(pixels[0]), sr_backbuffer_type_pixmap | sr_backbuffer_type_keyed },
        { "an alpha pixmap", texels, sizeof(texels[0]), sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha },
        { "an LSB bitmap", lsb, 1, sr_backbuffer_type_bitmap },
        { "an MSB bitmap", msb, 3, sr_backbuffer_type_bitmap | sr_backbuffer_type_bitmap_msb },
    };
    static const int16_t sizes[] = { 2049, 5000 };
    for (uint32_t f = 0; f < sizeof(formats) / sizeof(*formats); ++f)
    {
        const sr_backbuffer_t image = { .buffer = (uint8_t*)formats[f].buffer, .width = 3, .height = 3, .pitch = formats[f].pitch, .scissor_x1 = 2, .scissor_y1 = 2,
            .type = (sr_backbuffer_type_t)(formats[f].type | sr_backbuffer_type_external), .key = SR_PIXEL_BLACK };
        const sr_sprite_sheet_t sheet = { .image = &image, .x = 1, .y = 1, .w = 1, .h = 1, .columns = 1, .count = 1 };
        for (uint32_t s = 0; s < sizeof(sizes) / sizeof(*sizes); ++s)
        {
            // From the target's corner, then its last column alone, a span of one pixel.
            sr_clear(targets[1], SR_PIXEL_BLACK);
            sr_draw_sprite(targets[1], SR_CLIP_CHECKED_NONE, 0, 0, &sheet, 0, .w = sizes[s], .h = sizes[s], .flags = SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y, .color = white);
            bool equal = pixmaps_equal(targets[0], targets[1]);
            sr_fill_rect(targets[1], SR_CLIP_CHECKED_NONE, (int16_t)(width - 1), 0, 1, (int16_t)height, SR_PIXEL_BLACK);
            sr_draw_sprite(targets[1], SR_CLIP_CHECKED_NONE, (int16_t)(width - 1), 0, &sheet, 0, .w = sizes[s], .h = sizes[s], .flags = SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y, .color = white);
            equal = equal && pixmaps_equal(targets[0], targets[1]);
            if (!equal)
            {
                fprintf(stderr, "%s, mirrored, a texel drawn %d pixels wide: drawn with texels beside it\n", formats[f].name, (int)sizes[s]);
                check.failed = true;
            }
        }
    }
    for (int32_t k = 0; k < 2; ++k)
    {
        sr_backbuffer_destroy(targets[k]);
    }
}

// Blended 3D sprites against the ways they must draw the same, scaled and mirrored under a
// perspective camera: an alpha pixmap whose texels are all of alpha 255 as the opaque pixmap of
// their colours; over black, an additive sprite as the same sprite blended, an alpha pixmap's
// and an opaque one's; a sprite faded to 255 draws nothing.
static void check_blended_sprites(sr_allocator_t a)
{
    const int32_t width = 64;
    const int32_t height = 48;
    sr_backbuffer_t* targets[2] = { sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a), sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a) };
    // 11 by 7 texels: an opaque pixmap, the same colours as alpha texels of alpha 255, and
    // graded ones of alpha 0 to 250, a seventh of them 0.
    sr_backbuffer_t* opaque = sr_pixmap_create(11, 7, NULL, a, a);
    static sr_alpha_texel_t solid_texels[7][11];
    static sr_alpha_texel_t graded_texels[7][11];
    for (int32_t y = 0; y < 7; ++y)
    {
        for (int32_t x = 0; x < 11; ++x)
        {
            const uint8_t r = (uint8_t)(x * 23);
            const uint8_t g = (uint8_t)(y * 36);
            const uint8_t b = (uint8_t)(200 - x * 9);
            ((sr_pixel_t*)sr_backbuffer_row(opaque, y))[x] = sr_pack_pixel(r, g, b);
            solid_texels[y][x] = sr_alpha_texel(r, g, b, 255);
            graded_texels[y][x] = sr_alpha_texel(r, g, b, (x + 3 * y) % 7 == 0 ? 0 : (uint8_t)(x * 20 + y * 6));
        }
    }
    const sr_backbuffer_t solid = { .buffer = (uint8_t*)solid_texels, .width = 11, .height = 7, .pitch = 11 * sizeof(sr_alpha_texel_t),
        .scissor_x1 = 10, .scissor_y1 = 6, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
    const sr_backbuffer_t graded = { .buffer = (uint8_t*)graded_texels, .width = 11, .height = 7, .pitch = 11 * sizeof(sr_alpha_texel_t),
        .scissor_x1 = 10, .scissor_y1 = 6, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };

    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    camera.half_width = SR_INT32_TO_FIXED(width / 2);
    camera.half_height = SR_INT32_TO_FIXED(height / 2);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(53), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(4.0f) };
    const sr_fixed_t look[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, look, up);

    // Each case: the two images, the two compositing flags and the two fades drawn, and the
    // background.
    typedef struct
    {
        const char* name;
        const sr_backbuffer_t* images[2];
        uint8_t compositing[2];
        uint8_t fade[2];
        sr_pixel_t background;
    } blended_case_t;
    const blended_case_t cases[] = {
        { "an alpha pixmap of alpha 255: drawn otherwise than the opaque pixmap", { &solid, opaque }, { 0, 0 }, { 0, 0 }, sr_pack_pixel(40, 90, 160) },
        { "an additive alpha pixmap over black: drawn otherwise than blended", { &graded, &graded }, { SR_3D_BLEND_ADD, 0 }, { 0, 0 }, SR_PIXEL_BLACK },
        { "an additive opaque pixmap over black: drawn otherwise than opaque", { opaque, opaque }, { SR_3D_BLEND_ADD, 0 }, { 0, 0 }, SR_PIXEL_BLACK },
        { "a sprite faded to 255: drawn", { opaque, NULL }, { 0, 0 }, { 255, 0 }, sr_pack_pixel(40, 90, 160) },
    };
    for (uint32_t c = 0; c < (uint32_t)(sizeof(cases) / sizeof(*cases)); ++c)
    {
        for (int32_t flip = 0; flip < 2; ++flip)
        {
            for (int32_t k = 0; k < 2; ++k)
            {
                if (cases[c].images[k] == NULL)
                {
                    sr_clear(targets[k], cases[c].background);
                    continue;
                }
                const sr_sprite_sheet_t sheet = { .image = (sr_backbuffer_t*)cases[c].images[k] };
                const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { SR_FLOAT_TO_FIXED(2.3f), SR_FLOAT_TO_FIXED(1.5f) }, .compositing = cases[c].compositing[k] };
                const sr_3d_sprite_instance_t instance = { &sprite, { 0, 0, 0 }, 0, (uint8_t)(flip != 0 ? SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y : 0), cases[c].fade[k] };
                draw_sprite_alone(targets[k], a, &camera, &instance, cases[c].background);
            }
            if (!pixmaps_equal(targets[0], targets[1]))
            {
                fprintf(stderr, "%s%s\n", cases[c].name, flip != 0 ? ", mirrored" : "");
                check.failed = true;
            }
        }
    }
    sr_backbuffer_destroy(opaque);
    for (int32_t k = 0; k < 2; ++k) { sr_backbuffer_destroy(targets[k]); }
}

// sr_3d_pick_sprite against drawing: through every pixel of the viewport, each sprite is hit
// exactly where drawing it alone draws a pixel, and a pixmap's hit texel is the colour drawn
// there, each of its texels a colour of its own. Scaled at sizes that aren't whole multiples of
// its frame, unscaled, flipped, from a sheet, both anchors and image formats, under perspective
// and orthographic cameras.
static void check_sprite_picking(sr_allocator_t a)
{
    const int32_t width = 96;
    const int32_t height = 72;
    sr_backbuffer_t* target = sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a);
    sr_backbuffer_t* black = sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a);

    // A pixmap of 13 by 11 texels, a colour each but a fifth keyed out, which a sheet of 2 by 2
    // frames of 6 by 5 shares; an 8 by 8 star as bitmaps with the first pixel in the lowest bit
    // and the highest.
    sr_backbuffer_t* pixmap = sr_pixmap_create(13, 11, NULL, a, a);
    pixmap->type = (sr_backbuffer_type_t)(pixmap->type | sr_backbuffer_type_keyed);
    for (int32_t y = 0; y < 11; ++y)
    {
        for (int32_t x = 0; x < 13; ++x)
        {
            const sr_pixel_t texel = (x * 7 + y * 3) % 5 == 0 ? pixmap->key : sr_pack_pixel((uint8_t)(x * 19), (uint8_t)(y * 23), 128);
            ((sr_pixel_t*)sr_backbuffer_row(pixmap, y))[x] = texel;
        }
    }
    static uint8_t star_lsb[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };
    static uint8_t star_msb[8];
    for (int32_t row = 0; row < 8; ++row)
    {
        uint32_t reversed = 0;
        for (int32_t bit = 0; bit < 8; ++bit) { reversed |= ((star_lsb[row] >> bit) & 1u) << (7 - bit); }
        star_msb[row] = (uint8_t)reversed;
    }
    sr_backbuffer_t* lsb = sr_bitmap_create(8, 8, star_lsb, a, a);
    sr_backbuffer_t* msb = sr_bitmap_create(8, 8, star_msb, a, a);
    msb->type = (sr_backbuffer_type_t)(msb->type | sr_backbuffer_type_bitmap_msb);
    msb->pitch = 8;

    // The same pixmap opaque, every texel drawn.
    sr_backbuffer_t opaque = *pixmap;
    opaque.type = (sr_backbuffer_type_t)(opaque.type & ~sr_backbuffer_type_keyed);
    // The pixmap's colours as alpha texels, those it keys out of alpha 0 and the rest of alpha 96
    // or more, so that every texel drawn changes black or white.
    static sr_alpha_texel_t alpha_texels[11][13];
    for (int32_t y = 0; y < 11; ++y)
    {
        for (int32_t x = 0; x < 13; ++x)
        {
            const uint8_t alpha = (x * 7 + y * 3) % 5 == 0 ? 0 : (uint8_t)(96 + x * 8 + y * 5);
            alpha_texels[y][x] = sr_alpha_texel((uint8_t)(x * 19), (uint8_t)(y * 23), 128, alpha);
        }
    }
    sr_backbuffer_t alpha = { .buffer = (uint8_t*)alpha_texels, .width = 13, .height = 11, .pitch = 13 * sizeof(sr_alpha_texel_t),
        .scissor_x1 = 12, .scissor_y1 = 10, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
    // Two frames of 9 by 8 whose rects are parts of the pixmap.
    const sr_sprite_frame_t frames[2] = { { 3, 2, 6, 5, 2, 1 }, { 7, 4, 5, 7, 4, 1 } };
    const sr_sprite_sheet_t sheets[7] = {
        { .image = pixmap },
        { .image = pixmap, .x = 1, .y = 0, .w = 6, .h = 5, .columns = 2, .count = 4 },
        { .image = lsb },
        { .image = msb },
        { .image = &opaque, .x = 1, .y = 0, .w = 6, .h = 5, .columns = 2, .count = 4 },
        { .image = &alpha, .x = 1, .y = 0, .w = 6, .h = 5, .columns = 2, .count = 4 },
        { .image = pixmap, .w = 9, .h = 8, .count = 2, .frames = frames },
    };
    const sr_3d_sprite_t sprites[9] = {
        { .sheet = &sheets[0], .size = { SR_FLOAT_TO_FIXED(1.7f), SR_FLOAT_TO_FIXED(1.3f) } },
        { .sheet = &sheets[0], .size = { SR_FLOAT_TO_FIXED(2.3f), SR_FLOAT_TO_FIXED(1.9f) }, .anchor = SR_3D_SPRITE_BOTTOM },
        { .sheet = &sheets[1] },
        { .sheet = &sheets[2], .color = SR_PIXEL_WHITE },
        { .sheet = &sheets[3], .size = { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(1.4f) }, .anchor = SR_3D_SPRITE_BOTTOM, .color = SR_PIXEL_YELLOW },
        { .sheet = &sheets[4], .size = { SR_FLOAT_TO_FIXED(1.9f), SR_FLOAT_TO_FIXED(1.3f) } },
        { .sheet = &sheets[5], .size = { SR_FLOAT_TO_FIXED(2.1f), SR_FLOAT_TO_FIXED(1.7f) } },
        { .sheet = &sheets[6], .size = { SR_FLOAT_TO_FIXED(2.7f), SR_FLOAT_TO_FIXED(2.2f) }, .anchor = SR_3D_SPRITE_BOTTOM },
        { .sheet = &sheets[6] },
    };
    const sr_3d_sprite_instance_t instances[] = {
        { &sprites[0], { SR_FLOAT_TO_FIXED(-0.7f), SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.3f) }, 0, 0 },
        { &sprites[0], { SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(-0.3f), SR_FLOAT_TO_FIXED(-1.9f) }, 0, SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y },
        { &sprites[1], { SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(-1.1f), SR_FLOAT_TO_FIXED(1.2f) }, 0, SR_SPRITE_FLIP_X },
        { &sprites[2], { SR_FLOAT_TO_FIXED(-1.3f), SR_FLOAT_TO_FIXED(-0.6f), SR_FLOAT_TO_FIXED(0.5f) }, 3, 0 },
        { &sprites[2], { SR_FLOAT_TO_FIXED(1.37f), SR_FLOAT_TO_FIXED(0.83f), SR_FLOAT_TO_FIXED(-0.4f) }, 1, SR_SPRITE_FLIP_Y },
        { &sprites[3], { SR_FLOAT_TO_FIXED(0.45f), SR_FLOAT_TO_FIXED(1.2f), 0 }, 0, SR_SPRITE_FLIP_X },
        { &sprites[4], { SR_FLOAT_TO_FIXED(-0.2f), SR_FLOAT_TO_FIXED(-0.2f), SR_FLOAT_TO_FIXED(-0.8f) }, 0, 0 },
        // Across the viewport's left edge.
        { &sprites[0], { SR_FLOAT_TO_FIXED(-2.6f), SR_FLOAT_TO_FIXED(0.1f), 0 }, 0, 0 },
        { &sprites[5], { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(0.7f) }, 2, SR_SPRITE_FLIP_X },
        { &sprites[6], { SR_FLOAT_TO_FIXED(-0.4f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.9f) }, 1, SR_SPRITE_FLIP_Y },
        // Scaled.
        { .sprite = &sprites[1], .position = { SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(-1.1f), SR_FLOAT_TO_FIXED(1.2f) }, .scale = { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(1.3f) } },
        { .sprite = &sprites[6], .position = { SR_FLOAT_TO_FIXED(-0.4f), SR_FLOAT_TO_FIXED(0.3f), 0 }, .scale = { SR_FLOAT_TO_FIXED(1.7f), SR_FLOAT_TO_FIXED(0.4f) } },
        // Parts of their frames.
        { &sprites[7], { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(-0.9f), SR_FLOAT_TO_FIXED(0.6f) }, 0, 0 },
        { &sprites[7], { SR_FLOAT_TO_FIXED(-0.6f), SR_FLOAT_TO_FIXED(-0.7f), SR_FLOAT_TO_FIXED(-1.1f) }, 1, SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y },
        { &sprites[8], { SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.2f), 0 }, 1, SR_SPRITE_FLIP_X },
    };
    const uint32_t count = (uint32_t)(sizeof(instances) / sizeof(*instances));

    for (int32_t projection = 0; projection < 2; ++projection)
    {
        sr_3d_camera_t camera;
        memset(&camera, 0, sizeof(camera));
        camera.half_width = SR_INT32_TO_FIXED(width / 2);
        camera.half_height = SR_INT32_TO_FIXED(height / 2);
        if (projection == 0) { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(53), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        else { sr_3d_orthographic_init(&camera.projection, SR_FLOAT_TO_FIXED(5.3f), SR_FLOAT_TO_FIXED(3.975f), 0, SR_INT32_TO_FIXED(50)); }
        const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(1.7f), SR_FLOAT_TO_FIXED(5.1f) };
        const sr_fixed_t look[3] = { SR_FLOAT_TO_FIXED(0.1f), SR_FLOAT_TO_FIXED(-0.2f), 0 };
        const sr_fixed_t up[3] = { SR_FLOAT_TO_FIXED(0.1f), SR_FIXED_1, 0 };
        sr_3d_transform_look_at(&camera.transform, eye, look, up);

        for (uint32_t s = 0; s < count; ++s)
        {
            // A pixel is drawn if it differs from either background.
            draw_sprite_alone(black, a, &camera, &instances[s], SR_PIXEL_BLACK);
            draw_sprite_alone(target, a, &camera, &instances[s], SR_PIXEL_WHITE);
            const sr_backbuffer_t* image = instances[s].sprite->sheet->image;
            const sr_sprite_frame_t frame = sr_sprite_sheet_frame(instances[s].sprite->sheet, instances[s].frame);
            // Where the whole frame's corner is in the image.
            const int32_t image_x = frame.x - frame.offset_x;
            const int32_t image_y = frame.y - frame.offset_y;
            uint32_t drawn_count = 0;
            uint32_t wrong = 0;
            for (int32_t y = 0; y < height; ++y)
            {
                for (int32_t x = 0; x < width; ++x)
                {
                    const sr_pixel_t on_black = ((const sr_pixel_t*)sr_backbuffer_row(black, y))[x];
                    const sr_pixel_t on_white = ((const sr_pixel_t*)sr_backbuffer_row(target, y))[x];
                    const bool drawn = on_black != SR_PIXEL_BLACK || on_white != SR_PIXEL_WHITE;
                    sr_3d_ray_t ray;
                    sr_3d_camera_ray(&ray, &camera, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y));
                    sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
                    const bool picked = sr_3d_pick_sprite(&ray, &camera, &instances[s], &hit);
                    bool right = picked == drawn;
                    if (right && picked)
                    {
                        right = hit.texel[0] >= frame.offset_x && hit.texel[0] < frame.offset_x + frame.w && hit.texel[1] >= frame.offset_y && hit.texel[1] < frame.offset_y + frame.h;
                        if (right && (image->type & sr_backbuffer_type_alpha) != 0)
                        {
                            // Over black an alpha texel draws its colour.
                            const sr_alpha_texel_t texel = ((const sr_alpha_texel_t*)sr_backbuffer_row(image, image_y + hit.texel[1]))[image_x + hit.texel[0]];
                            right = (sr_pixel_t)(texel & (((sr_alpha_texel_t)1 << SR_ALPHA_TEXEL_SHIFT) - 1u)) == on_black;
                        }
                        else if (right && (image->type & sr_backbuffer_type_pixmap) != 0)
                        {
                            right = ((const sr_pixel_t*)sr_backbuffer_row(image, image_y + hit.texel[1]))[image_x + hit.texel[0]] == on_black;
                        }
                        // Nearer than its depth, it isn't hit again.
                        sr_3d_hit_t nearer = { .t = hit.t };
                        right = right && !sr_3d_pick_sprite(&ray, &camera, &instances[s], &nearer);
                    }
                    drawn_count += drawn ? 1u : 0u;
                    wrong += right ? 0u : 1u;
                }
            }
            if (wrong != 0 || drawn_count == 0)
            {
                fprintf(stderr, "sr_3d_pick_sprite, %s camera, sprite %u: %u of %u pixels picked otherwise than drawn\n", projection == 0 ? "perspective" : "orthographic", (unsigned)s, (unsigned)wrong, (unsigned)drawn_count);
                check.failed = true;
            }
        }
    }
    sr_backbuffer_destroy(msb);
    sr_backbuffer_destroy(lsb);
    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(black);
    sr_backbuffer_destroy(target);
}

// What check_particles and create_particles emit: a sheet of four frames, whose image nothing reads.
static sr_backbuffer_t particles_check_image;
static const sr_sprite_sheet_t particles_check_sheet = { .image = &particles_check_image, .w = 1, .h = 1, .count = 4 };
static const sr_3d_sprite_t particles_check_sprite = { .sheet = &particles_check_sheet, .size = { SR_FIXED_1, SR_FIXED_1 } };
static const sr_3d_particles_emitter_t particles_check_emitter = { .sprite = &particles_check_sprite, .rate = 10 * SR_FIXED_1, .lifetime = SR_FIXED_1 };

static void expect_particles(const char* what, bool holds)
{
    if (!holds)
    {
        fprintf(stderr, "particles: %s\n", what);
        check.failed = true;
    }
}

static bool near_to(sr_fixed_t a, sr_fixed_t b, sr_fixed_t tolerance) { return a - b <= tolerance && b - a <= tolerance; }

// Particle systems (sr_3d_particles_t): how many are born and die, that how time is divided hardly
// changes where they go, and what they look like over their lives.
static void check_particles(sr_allocator_t a)
{
    expect_particles("a system with no capacity was made", sr_3d_particles_create(&particles_check_emitter, 0, 0, a) == NULL);
    expect_particles("a system too large was made", sr_3d_particles_create(&particles_check_emitter, UINT32_MAX, 0, a) == NULL);
    sr_3d_particles_destroy(NULL);

    // As many as the rate gives in a life, whatever the steps: thousandths of a second (4 of
    // 1/4096), sixtieths, a second, and one step of far more than a life. The rate is a whole number
    // a second, so between the births and the deaths in a step there may be one more or less.
    static const sr_fixed_t steps[] = { 4, SR_FIXED_1 / 60, SR_FIXED_1, 1000 * SR_FIXED_1 };
    for (uint32_t i = 0; i < sizeof(steps) / sizeof(*steps); ++i)
    {
        sr_3d_particles_t* particles = sr_3d_particles_create(&particles_check_emitter, 20, 7, a);
        for (sr_fixed_t time = 0; time < 3 * SR_FIXED_1; time += steps[i]) { sr_3d_particles_advance(particles, steps[i]); }
        expect_particles("not a life's births alive", particles->count >= 9 && particles->count <= 11);
        for (uint32_t k = 1; k < particles->count; ++k)
        {
            expect_particles("not from the oldest to the newest", particles->sprites[k - 1].frame >= particles->sprites[k].frame);
        }
        sr_3d_particles_destroy(particles);
    }

    // A rate so low that a step's share of a birth rounds to nothing still gives births.
    sr_3d_particles_emitter_t emitter = particles_check_emitter;
    emitter.rate = SR_FIXED_1 / 10;
    emitter.lifetime = 100 * SR_FIXED_1;
    sr_3d_particles_t* slow = sr_3d_particles_create(&emitter, 20, 0, a);
    for (uint32_t i = 0; i < 25 * 1024; ++i) { sr_3d_particles_advance(slow, 4); }
    expect_particles("a low rate rounded away", slow->count == 2);
    sr_3d_particles_destroy(slow);

    // A throw under gravity, against its formula, in long and short steps. Slowly sideways, less than
    // the smallest distance in each short step.
    emitter = particles_check_emitter;
    emitter.rate = 0;
    emitter.lifetime = 5 * SR_FIXED_1;
    emitter.velocity[0] = SR_FIXED_1 / 16;
    emitter.velocity[1] = 8 * SR_FIXED_1;
    emitter.velocity[2] = -SR_FIXED_1 / 16;
    emitter.acceleration[1] = -10 * SR_FIXED_1;
    static const sr_fixed_t throw_steps[] = { 4, 64, SR_FIXED_1 / 4, 2 * SR_FIXED_1 };
    for (uint32_t i = 0; i < sizeof(throw_steps) / sizeof(*throw_steps); ++i)
    {
        sr_3d_particles_t* particles = sr_3d_particles_create(&emitter, 1, 0, a);
        sr_3d_particles_burst(particles, 5);
        expect_particles("a burst past the capacity", particles->count == 1);
        for (sr_fixed_t time = 0; time < 2 * SR_FIXED_1; time += throw_steps[i]) { sr_3d_particles_advance(particles, throw_steps[i]); }
        // 8 * 2 - 10 * 2 * 2 / 2 = -4 up, and an eighth sideways.
        const sr_fixed_t* position = particles->sprites[0].position;
        expect_particles("a throw missed", particles->count == 1 && near_to(position[0], SR_FIXED_1 / 8, 2) && near_to(position[1], -4 * SR_FIXED_1, 16) && near_to(position[2], -SR_FIXED_1 / 8, 2));
        sr_3d_particles_destroy(particles);
    }

    // The transform places, turns and scales what is born, and leaves it there.
    sr_3d_particles_t* placed = sr_3d_particles_create(&emitter, 4, 0, a);
    placed->emitter.acceleration[1] = 0;
    sr_3d_transform_translate(&placed->transform, 3 * SR_FIXED_1, 0, 0);
    sr_3d_transform_rotate_z(&placed->transform, SR_FIXED_1, 0);
    sr_3d_transform_scale(&placed->transform, 2 * SR_FIXED_1, 2 * SR_FIXED_1, 2 * SR_FIXED_1);
    sr_3d_particles_burst(placed, 1);
    sr_3d_transform_identity(&placed->transform);
    sr_3d_particles_advance(placed, SR_FIXED_1);
    // Its up is -x: 3 - 8 * 2, and 2 / 16 up.
    expect_particles("not where its transform put it", near_to(placed->sprites[0].position[0], -13 * SR_FIXED_1, 2) && near_to(placed->sprites[0].position[1], SR_FIXED_1 / 8, 2));
    placed->count = 0;
    sr_3d_particles_advance(placed, SR_FIXED_1);
    expect_particles("not removed", placed->count == 0);
    sr_3d_particles_destroy(placed);

    // Over a life of 4 seconds: its frames in turn, its fade and its scale, from 0, which isn't an
    // instance's 0 for 1. Gone at its end.
    emitter = particles_check_emitter;
    emitter.rate = 0;
    emitter.lifetime = 4 * SR_FIXED_1;
    emitter.scale_death = 4 * SR_FIXED_1;
    emitter.fade_birth = 200;
    emitter.fade_death = 0;
    sr_3d_particles_t* aging = sr_3d_particles_create(&emitter, 1, 0, a);
    sr_3d_particles_burst(aging, 1);
    for (int32_t second = 0; second < 4; ++second)
    {
        const sr_3d_sprite_instance_t* sprite = aging->sprites;
        expect_particles("the wrong look for its age", aging->count == 1 && sprite->frame == second && sprite->fade == 200 - 50 * second &&
            sprite->scale[0] == (second == 0 ? 1 : second * SR_FIXED_1) && sprite->scale[1] == sprite->scale[0]);
        sr_3d_particles_advance(aging, SR_FIXED_1);
    }
    expect_particles("alive after its life", aging->count == 0);
    sr_3d_particles_destroy(aging);

    // Variations stay in range and reach most of it, on each axis apart. The same seed gives the same
    // particles, and another others.
    emitter = particles_check_emitter;
    emitter.position_variation[0] = SR_FIXED_1;
    emitter.position_variation[1] = 2 * SR_FIXED_1;
    emitter.scale_variation = SR_FIXED_1 / 2;
    emitter.lifetime_variation = SR_FIXED_1 / 2;
    emitter.flags = SR_3D_PARTICLES_FLIP;
    enum { MANY = 400 };
    sr_3d_particles_t* varied[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        varied[i] = sr_3d_particles_create(&emitter, MANY, i / 2, a);
        sr_3d_particles_burst(varied[i], MANY);
    }
    uint32_t flips[4] = { 0, 0, 0, 0 };
    uint32_t quadrants[4] = { 0, 0, 0, 0 };
    bool in_range = true;
    for (uint32_t i = 0; i < MANY; ++i)
    {
        const sr_3d_sprite_instance_t* sprite = &varied[0]->sprites[i];
        in_range = in_range && near_to(sprite->position[0], 0, SR_FIXED_1) && near_to(sprite->position[1], 0, 2 * SR_FIXED_1) && sprite->position[2] == 0 && near_to(sprite->scale[0], SR_FIXED_1, SR_FIXED_1 / 2);
        ++flips[sprite->flags & 3u];
        ++quadrants[(sprite->position[0] < 0 ? 1u : 0u) | (sprite->position[1] < 0 ? 2u : 0u)];
    }
    expect_particles("a variation out of its range", in_range);
    for (uint32_t i = 0; i < 4; ++i) { expect_particles("not spread at random", flips[i] > MANY / 8 && quadrants[i] > MANY / 8); }
    for (uint32_t i = 0; i < 2; ++i) { sr_3d_particles_advance(varied[i], SR_FIXED_1); }
    expect_particles("lives that don't vary", varied[0]->count > MANY / 4 && varied[0]->count < MANY * 3 / 4);
    expect_particles("a seed's particles differ", varied[0]->count == varied[1]->count && memcmp(varied[0]->sprites, varied[1]->sprites, sizeof(sr_3d_sprite_instance_t) * varied[0]->count) == 0);
    expect_particles("two seeds' particles are the same", varied[0]->sprites[0].position[0] != varied[2]->sprites[0].position[0]);
    for (uint32_t i = 0; i < 3; ++i) { sr_3d_particles_destroy(varied[i]); }
}

// A sprite instance's scale: the same as a sprite of the scaled size, or nothing drawn, and no
// change to one drawn at its frame's pixel size.
static void check_sprite_scale(sr_allocator_t a)
{
    enum { WIDTH = 64, HEIGHT = 48 };
    static uint8_t bits[8] = { 0xff, 0x81, 0xbd, 0xa5, 0xa1, 0xbd, 0x81, 0xff };
    sr_backbuffer_t* target = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_backbuffer_t* expected = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_backbuffer_t* image = sr_bitmap_create(8, 8, bits, a, a);
    const sr_sprite_sheet_t sheet = { .image = image };
    static const struct
    {
        sr_fixed_t size[2];
        sr_fixed_t scale[2];
        sr_fixed_t scaled[2];
        bool drawn;
    } cases[] = {
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { 0, 0 }, { 2 * SR_FIXED_1, SR_FIXED_1 }, true },
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { SR_FIXED_1, SR_FIXED_1 }, { 2 * SR_FIXED_1, SR_FIXED_1 }, true },
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { SR_FIXED_1 / 2, 3 * SR_FIXED_1 }, { SR_FIXED_1, 3 * SR_FIXED_1 }, true },
        { { 0, 0 }, { 3 * SR_FIXED_1, 3 * SR_FIXED_1 }, { 0, 0 }, true },
        { { 0, 0 }, { -SR_FIXED_1, 0 }, { 0, 0 }, true },
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { 2 * SR_FIXED_1, 0 }, { 0, 0 }, false },
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { SR_FIXED_1, -SR_FIXED_1 }, { 0, 0 }, false },
        { { -2 * SR_FIXED_1, -SR_FIXED_1 }, { -SR_FIXED_1, -SR_FIXED_1 }, { 0, 0 }, false },
        { { 2 * SR_FIXED_1, SR_FIXED_1 }, { 1, 1 }, { 0, 0 }, false },
        { { SR_FIXED_MAX, SR_FIXED_MAX }, { SR_FIXED_MAX, SR_FIXED_MAX }, { 0, 0 }, false },
    };
    for (uint32_t i = 0; i < 2 * sizeof(cases) / sizeof(*cases); ++i)
    {
        const uint32_t c = i / 2;
        sr_3d_camera_t camera;
        memset(&camera, 0, sizeof(camera));
        sr_3d_transform_identity(&camera.transform);
        camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
        camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
        if ((i & 1u) == 0) { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        else { sr_3d_orthographic_init(&camera.projection, SR_INT32_TO_FIXED(8), SR_INT32_TO_FIXED(6), 0, SR_INT32_TO_FIXED(50)); }
        const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { cases[c].size[0], cases[c].size[1] }, .color = SR_PIXEL_WHITE };
        const sr_3d_sprite_t sized = { .sheet = &sheet, .size = { cases[c].scaled[0], cases[c].scaled[1] }, .color = SR_PIXEL_WHITE };
        const sr_3d_sprite_instance_t instance = { .sprite = &sprite, .position = { 0, 0, -5 * SR_FIXED_1 }, .scale = { cases[c].scale[0], cases[c].scale[1] } };
        const sr_3d_sprite_instance_t reference = { .sprite = &sized, .position = { 0, 0, -5 * SR_FIXED_1 } };
        draw_sprite_alone(target, a, &camera, &instance, SR_PIXEL_BLACK);
        if (cases[c].drawn) { draw_sprite_alone(expected, a, &camera, &reference, SR_PIXEL_BLACK); }
        else { sr_clear(expected, SR_PIXEL_BLACK); }
        if (!pixmaps_equal(target, expected))
        {
            fprintf(stderr, "sr_3d_sprite_instance_t::scale, %s camera, case %u: other pixels than expected\n", (i & 1u) == 0 ? "perspective" : "orthographic", (unsigned)c);
            check.failed = true;
        }
    }
    sr_backbuffer_destroy(image);
    sr_backbuffer_destroy(expected);
    sr_backbuffer_destroy(target);
}

// Whether two z-buffers of the same size hold the same depth: the same segments cleared, and the
// same depths in them. Counts the segments cleared in *cleared.
static bool z_buffers_equal(const sr_3d_z_buffer_t* a, const sr_3d_z_buffer_t* b, uint32_t* cleared)
{
    assert(a->width == b->width && a->height == b->height && a->segment_shift == b->segment_shift);
    const int32_t segment = 1 << a->segment_shift;
    for (int32_t y = 0; y < a->height; ++y)
    {
        if (a->cleared[y] != b->cleared[y]) { return false; }
        for (int32_t s = 0; s < 32; ++s)
        {
            if ((a->cleared[y] & ((uint32_t)1 << s)) == 0) { continue; }
            ++*cleared;
            const int32_t x0 = s * segment;
            const int32_t x1 = x0 + segment < a->width ? x0 + segment : a->width;
            const size_t row = (size_t)a->width * (size_t)y;
            if (memcmp(a->depth + row + x0, b->depth + row + x0, sizeof(sr_3d_depth_t) * (size_t)(x1 - x0)) != 0) { return false; }
        }
    }
    return true;
}

// Draws the cube alone in a material, its texture coordinates scaled by the mesh too: at once, or
// through a list.
static void draw_cube_in(sr_backbuffer_t* target, sr_3d_z_buffer_t* z_buffer, sr_3d_triangle_list_t* list, const sr_3d_material_t* material, sr_fixed_t texcoords_scale)
{
    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    camera.half_width = SR_INT32_TO_FIXED(target->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(target->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.5f), SR_FLOAT_TO_FIXED(1.2f), SR_INT32_TO_FIXED(2) };
    const sr_fixed_t look[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, look, up);
    sr_3d_lighting_t lighting = { 0 };
    sr_3d_transform_identity(&lighting.lights[0].transform);
    lighting.lights[0].color.r = lighting.lights[0].color.g = lighting.lights[0].color.b = SR_FIXED_1;
    sr_3d_mesh_t mesh = cube_mesh;
    mesh.texcoords0_scale = texcoords_scale;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    const sr_fixed_t scale = SR_FIXED_DIV(SR_FIXED_1, mesh.positions_extents[1]);
    sr_3d_transform_scale(&model, scale, scale, scale);
    sr_3d_clear(target, z_buffer, SR_PIXEL_BLACK);
    if (list == NULL)
    {
        sr_3d_draw_mesh(target, z_buffer, &camera, &lighting, &mesh, NULL, &model, .material = material, .run = &sr_run_serial);
        return;
    }
    sr_3d_mesh_instance_t instance;
    memset(&instance, 0, sizeof(instance));
    instance.mesh = &mesh;
    instance.material = material;
    instance.model = model;
    sr_3d_prepare_meshes(list, target, z_buffer, &camera, &lighting, &instance, 1, .run = &sr_run_serial);
    sr_3d_draw_triangle_list(list, target, .run = &sr_run_serial);
}

// How many pixels of two pixmaps of the same size differ.
static uint32_t pixmaps_difference(sr_backbuffer_t* a, sr_backbuffer_t* b)
{
    uint32_t count = 0;
    for (int32_t y = 0; y < a->height; ++y)
    {
        const sr_pixel_t* row_a = (const sr_pixel_t*)sr_backbuffer_row(a, y);
        const sr_pixel_t* row_b = (const sr_pixel_t*)sr_backbuffer_row(b, y);
        for (int32_t x = 0; x < a->width; ++x) { count += row_a[x] != row_b[x] ? 1u : 0u; }
    }
    return count;
}

// A textured square of two triangles, tilted, seen from 500 units away takes the texels that it
// does 64 times smaller and nearer: 1/z, a few thousand units there, keeps enough precision that the
// triangles don't drift from their places, which showed as seams along their edges. Facing the camera
// too, 512 units away, where 1/z is a power of two at every pixel.
static void check_far_texture(sr_allocator_t a)
{
    enum { SIZE = 256, WIDTH = 480, HEIGHT = 360 };
    if (!SR_3D_PERSPECTIVE_CORRECTION) { return; }
    static const int16_t positions[] = { -16384, 16384, 0, -16384, -16384, 0, 16384, 16384, 0, 16384, -16384, 0 };
    static const uint16_t texcoords[] = { 0, 0, 0, 65535, 65535, 0, 65535, 65535 };
    static const uint16_t strip[] = { 0, 1, 2, 3 };
    static const uint16_t strip_length = 4;
    sr_backbuffer_t* texture = sr_pixmap_create(SIZE, SIZE, NULL, a, a);
    for (int32_t y = 0; y < SIZE; ++y)
    {
        // Squares 16 texels across, so that a drift of a texel moves only their edges.
        for (int32_t x = 0; x < SIZE; ++x) { ((sr_pixel_t*)sr_backbuffer_row(texture, y))[x] = (((x ^ y) >> 4) & 1) != 0 ? SR_PIXEL_WHITE : SR_PIXEL_BLACK; }
    }
    const sr_3d_material_t material = { .diffuse_map = texture, .texture_blend = SR_3D_TEXTURE_REPLACE, .culling = SR_3D_CULL_NONE };
    const sr_3d_submesh_t submesh = { .strips = strip, .strips_count = 4, .strip_lengths = &strip_length, .strip_lengths_count = 1, .material = &material };
    sr_backbuffer_t* drawn[2];
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    sr_3d_transform_identity(&camera.transform);
    camera.half_width = SR_INT32_TO_FIXED(WIDTH) / 2;
    camera.half_height = SR_INT32_TO_FIXED(HEIGHT) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1, SR_INT32_TO_FIXED(2000));
    const sr_3d_lighting_t lighting = { 0 };
    drawn[0] = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    drawn[1] = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    for (int32_t k = 0; k < 4; ++k)
    {
        const int32_t i = k & 1;
        const bool facing = k >= 2;
        // 256 units either side of its centre, or 4.
        const sr_3d_mesh_t mesh = { .positions = positions, .vertices_count = 4, .positions_range_log2 = (int8_t)(i == 0 ? 3 : 9), .texcoords0 = texcoords, .submeshes = &submesh, .submeshes_count = 1 };
        sr_3d_transform_t model;
        sr_3d_transform_identity(&model);
        sr_3d_transform_translate(&model, 0, 0, SR_INT32_TO_FIXED(facing ? -512 : -500) / (i == 0 ? 64 : 1));
        sr_fixed_t sina;
        sr_fixed_t cosa;
        sr_maths_trig(SR_INT32_TO_FIXED(facing ? 0 : 40), &sina, &cosa);
        sr_3d_transform_rotate_x(&model, sina, cosa);
        sr_3d_clear(drawn[i], z_buffer, SR_PIXEL_BLACK);
        sr_3d_draw_mesh(drawn[i], z_buffer, &camera, &lighting, &mesh, NULL, &model, .run = &sr_run_serial);
        if (i == 0) { continue; }
        const uint32_t different = pixmaps_difference(drawn[0], drawn[1]);
        const sr_pixel_t* centre = (const sr_pixel_t*)sr_backbuffer_row(drawn[1], HEIGHT / 2 + 4) + WIDTH / 2;
        uint32_t white = 0;
        for (int32_t x = -40; x < 40; ++x) { white += centre[x] == SR_PIXEL_WHITE ? 1u : 0u; }
        // Both near and far would lose a texture whose correction overflowed, so there must be squares.
        if (different > WIDTH * HEIGHT / 200 || white == 0 || white == 80)
        {
            fprintf(stderr, "sr_3d_draw_mesh: a texture %u units away is drawn out of place (%u pixels)\n", facing ? 512u : 500u, (unsigned)different);
            check.failed = true;
        }
    }
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(drawn[0]);
    sr_backbuffer_destroy(drawn[1]);
    sr_backbuffer_destroy(texture);
}

// Whether every pixel of two pixmaps of the same size is within level of the other's in each channel.
static bool pixmaps_within(sr_backbuffer_t* a, sr_backbuffer_t* b, int32_t level)
{
    for (int32_t y = 0; y < a->height; ++y)
    {
        const sr_pixel_t* row_a = (const sr_pixel_t*)sr_backbuffer_row(a, y);
        const sr_pixel_t* row_b = (const sr_pixel_t*)sr_backbuffer_row(b, y);
        for (int32_t x = 0; x < a->width; ++x)
        {
            uint8_t p[3], q[3];
            sr_unpack_pixel(row_a[x], &p[0], &p[1], &p[2]);
            sr_unpack_pixel(row_b[x], &q[0], &q[1], &q[2]);
            for (int32_t c = 0; c < 3; ++c)
            {
                if (abs((int32_t)p[c] - q[c]) > level) { return false; }
            }
        }
    }
    return true;
}

// A material's texcoord_scale and texcoord_offset, in every kind of textured material: a scale
// draws what the same one of the mesh's does, whole turns of an offset nothing else, part of a
// turn what the texture moved along by as much does, and an offset past a clamped texture its
// edge.
static void check_material_texcoords(sr_allocator_t a)
{
    enum { SIZE = 8, MOVE_X = 3, MOVE_Y = 5 };
    sr_backbuffer_t* expected = sr_pixmap_create(96, 72, NULL, a, a);
    sr_backbuffer_t* drawn = sr_pixmap_create(96, 72, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(96, 72, a);
    sr_3d_z_buffer_t* z_buffer_expected = sr_3d_z_buffer_create(96, 72, a);
    sr_3d_triangle_list_t* triangles = sr_3d_triangle_list_create(a, 3);
    // A texture whose texels all differ, that texture moved along, and its top right texel alone.
    sr_backbuffer_t* texture = sr_pixmap_create(SIZE, SIZE, NULL, a, a);
    sr_backbuffer_t* moved = sr_pixmap_create(SIZE, SIZE, NULL, a, a);
    sr_backbuffer_t* corner = sr_pixmap_create(SIZE, SIZE, NULL, a, a);
    for (int32_t y = 0; y < SIZE; ++y)
    {
        for (int32_t x = 0; x < SIZE; ++x)
        {
            const int32_t from_x = (x + MOVE_X) % SIZE;
            const int32_t from_y = (y + MOVE_Y) % SIZE;
            ((sr_pixel_t*)sr_backbuffer_row(texture, y))[x] = sr_pack_pixel((uint8_t)(x * 32), (uint8_t)(y * 32), 200);
            ((sr_pixel_t*)sr_backbuffer_row(moved, y))[x] = sr_pack_pixel((uint8_t)(from_x * 32), (uint8_t)(from_y * 32), 200);
            ((sr_pixel_t*)sr_backbuffer_row(corner, y))[x] = sr_pack_pixel((SIZE - 1) * 32, 0, 200);
        }
    }
    for (uint32_t kind = 0; kind < 16; ++kind)
    {
        sr_3d_triangle_list_t* list = (kind & 8) != 0 ? triangles : NULL;
        const bool affine = (kind & 4) != 0;
        const sr_fixed_t half = SR_FIXED_1 / 2;
        sr_3d_material_t plain = { .emissive = { half, half, half }, .diffuse = { half, half, half }, .diffuse_map = texture,
            .texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V, .perspective = affine ? SR_3D_PERSPECTIVE_AFFINE : SR_3D_PERSPECTIVE_CORRECT };
        switch (kind & 3)
        {
        case 1: plain.texture_blend = SR_3D_TEXTURE_REPLACE; break;
        case 2: plain.shading = SR_3D_SHADE_FLAT; break;
        case 3: plain.specular = (sr_3d_color_t){ half, half, half }; plain.shininess = SR_INT32_TO_FIXED(8); break;
        default: break;
        }
        const char* wrong = NULL;
        uint32_t different = 0;

        sr_3d_material_t material = plain;
        material.texcoord_scale[0] = material.texcoord_scale[1] = SR_INT32_TO_FIXED(3);
        draw_cube_in(expected, z_buffer, list, &plain, SR_INT32_TO_FIXED(6));
        draw_cube_in(drawn, z_buffer, list, &material, SR_INT32_TO_FIXED(2));
        if (!pixmaps_equal(expected, drawn)) { wrong = "a scale"; }

        material = plain;
        material.texcoord_offset[0] = SR_INT32_TO_FIXED(100000);
        material.texcoord_offset[1] = SR_INT32_TO_FIXED(-7);
        draw_cube_in(expected, z_buffer, list, &plain, 0);
        draw_cube_in(drawn, z_buffer, list, &material, 0);
        if (!pixmaps_equal(expected, drawn)) { wrong = "an offset of whole turns"; }

        // Exact where texels are interpolated; corrected for perspective, texels' edges round apart.
        material.texcoord_offset[0] = SR_INT32_TO_FIXED(-2) + MOVE_X * SR_FIXED_1 / SIZE;
        material.texcoord_offset[1] = MOVE_Y * SR_FIXED_1 / SIZE;
        plain.diffuse_map = moved;
        draw_cube_in(expected, z_buffer, list, &plain, 0);
        draw_cube_in(drawn, z_buffer, list, &material, 0);
        different = pixmaps_difference(expected, drawn);
        if (different > (affine ? 0u : 96u * 72u / 100u)) { wrong = "an offset of part of a turn"; }

        material.texture_wrap = 0;
        material.texcoord_offset[0] = SR_FIXED_1;
        material.texcoord_offset[1] = -SR_FIXED_1;
        plain.diffuse_map = corner;
        draw_cube_in(expected, z_buffer, list, &plain, 0);
        draw_cube_in(drawn, z_buffer, list, &material, 0);
        // Corrected for perspective, a triangle's colours are scaled with its texture coordinates
        // (sr_3d_emit_triangle_perspective), so they can round to the next level: 9 at most in
        // RGB565. A texel along would be 16 away, after the lighting's half.
        if (!pixmaps_within(expected, drawn, affine ? 0 : sizeof(sr_pixel_t) == 2 ? 9 : 1)) { wrong = "an offset past a clamped texture"; }

        if (wrong != NULL)
        {
            fprintf(stderr, "sr_3d_material_t: %s draws other texels, kind %u (%u pixels differ by part of a turn)\n", wrong, (unsigned)kind, (unsigned)different);
            check.failed = true;
        }
    }

    // A keyed map's depth alone, which cuts out its key's texels wherever they are moved to.
    texture->type = (sr_backbuffer_type_t)(texture->type | sr_backbuffer_type_keyed);
    moved->type = (sr_backbuffer_type_t)(moved->type | sr_backbuffer_type_keyed);
    for (int32_t i = 0; i < SIZE; ++i)
    {
        ((sr_pixel_t*)sr_backbuffer_row(texture, i))[MOVE_X] = texture->key;
        ((sr_pixel_t*)sr_backbuffer_row(moved, i))[0] = moved->key;
    }
    for (uint32_t way = 0; way < 2; ++way)
    {
        const uint8_t wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        const sr_3d_material_t plain = { .diffuse_map = moved, .compositing = SR_3D_COLOR_WRITE_OFF, .texture_wrap = wrap, .perspective = SR_3D_PERSPECTIVE_AFFINE };
        sr_3d_material_t material = plain;
        material.diffuse_map = texture;
        material.texcoord_offset[0] = MOVE_X * SR_FIXED_1 / SIZE;
        draw_cube_in(expected, z_buffer_expected, way == 0 ? NULL : triangles, &plain, 0);
        draw_cube_in(drawn, z_buffer, way == 0 ? NULL : triangles, &material, 0);
        uint32_t cleared = 0;
        if (!z_buffers_equal(z_buffer_expected, z_buffer, &cleared) || cleared == 0)
        {
            fprintf(stderr, "sr_3d_material_t: an offset draws other depths of a keyed texture (%u segments)\n", (unsigned)cleared);
            check.failed = true;
        }
    }
    sr_3d_triangle_list_destroy(triangles);
    sr_3d_z_buffer_destroy(z_buffer_expected);
    sr_backbuffer_destroy(corner);
    sr_backbuffer_destroy(moved);
    sr_backbuffer_destroy(texture);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(drawn);
    sr_backbuffer_destroy(expected);
}

// Drawing into a z-buffer alone (a NULL backbuffer): the depth is what drawing the same meshes
// and sprites into a pixmap with that z-buffer leaves, with no light, through sr_3d_draw_mesh and
// through a triangle list in bands, with culling, a depth offset, keyed sprite texels, a faded
// sprite and an alpha one's texels of alpha 0, under perspective and orthographic cameras. Each
// is compared with drawing the same way.
static void check_depth_only(sr_allocator_t a)
{
    const int32_t width = 120;
    const int32_t height = 90;
    sr_backbuffer_t* pixmap = sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, a, a);
    sr_3d_z_buffer_t* references[2] = { sr_3d_z_buffer_create((uint16_t)width, (uint16_t)height, a), sr_3d_z_buffer_create((uint16_t)width, (uint16_t)height, a) };
    sr_3d_z_buffer_t* depth = sr_3d_z_buffer_create((uint16_t)width, (uint16_t)height, a);
    sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 3);

    // A 9 by 7 sprite image, a third of its texels keyed out.
    sr_backbuffer_t* image = sr_pixmap_create(9, 7, NULL, a, a);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    for (int32_t y = 0; y < 7; ++y)
    {
        for (int32_t x = 0; x < 9; ++x)
        {
            ((sr_pixel_t*)sr_backbuffer_row(image, y))[x] = (x + 2 * y) % 3 == 0 ? image->key : sr_pack_pixel((uint8_t)(x * 28), (uint8_t)(y * 36), 90);
        }
    }
    // An alpha pixmap of the same size, a quarter of its texels of alpha 0 and the rest graded.
    static sr_alpha_texel_t alpha_texels[7][9];
    for (int32_t y = 0; y < 7; ++y)
    {
        for (int32_t x = 0; x < 9; ++x)
        {
            alpha_texels[y][x] = sr_alpha_texel((uint8_t)(x * 28), 200, (uint8_t)(y * 36), (x + y) % 4 == 0 ? 0 : (uint8_t)(x * 30 + y * 5));
        }
    }
    sr_backbuffer_t alpha = { .buffer = (uint8_t*)alpha_texels, .width = 9, .height = 7, .pitch = 9 * sizeof(sr_alpha_texel_t),
        .scissor_x1 = 8, .scissor_y1 = 6, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_sprite_sheet_t alpha_sheet = { .image = &alpha };
    const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { SR_FLOAT_TO_FIXED(1.6f), SR_FLOAT_TO_FIXED(1.2f) } };
    const sr_3d_sprite_t alpha_sprite = { .sheet = &alpha_sheet, .size = { SR_FLOAT_TO_FIXED(1.4f), SR_FLOAT_TO_FIXED(1.1f) } };
    // A keyed sprite, the second faded, and an alpha one: each writes depth where it draws.
    const sr_3d_sprite_instance_t sprites[3] = {
        { &sprite, { SR_FLOAT_TO_FIXED(-0.4f), SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.6f) }, 0, 0, 0 },
        { &sprite, { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(-0.3f) }, 0, SR_SPRITE_FLIP_X, 120 },
        { &alpha_sprite, { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(-0.9f), SR_FLOAT_TO_FIXED(1.0f) }, 0, SR_SPRITE_FLIP_Y, 0 },
    };

    // Drawn on both sides, and pulled in front by a depth offset.
    sr_3d_material_t both = { .culling = SR_3D_CULL_NONE };
    sr_3d_material_t pulled = { .depth_offset_factor = -SR_FIXED_1, .depth_offset_units = -SR_FIXED_1 };
    sr_3d_mesh_instance_t meshes[4];
    memset(meshes, 0, sizeof(meshes));
    const sr_3d_mesh_t* sources[4] = { &cube_mesh, &utah_teapot_mesh, &cube_mesh, &utah_teapot_mesh };
    const sr_3d_material_t* materials[4] = { NULL, NULL, &both, &pulled };
    // Each mesh's place (x, y, z) and height.
    const sr_fixed_t places[4][4] = {
        { SR_FLOAT_TO_FIXED(-1.0f), SR_FLOAT_TO_FIXED(0.3f), 0, SR_FLOAT_TO_FIXED(1.2f) },
        { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-0.2f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(1.6f) },
        { SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.9f) },
        { SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-0.2f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(1.6f) },
    };
    for (int32_t i = 0; i < 4; ++i)
    {
        meshes[i].mesh = sources[i];
        meshes[i].material = materials[i];
        sr_3d_transform_identity(&meshes[i].model);
        sr_3d_transform_translate(&meshes[i].model, places[i][0], places[i][1], places[i][2]);
        sr_3d_transform_rotate_y(&meshes[i].model, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.8f));
        const sr_fixed_t scale = SR_FIXED_DIV(places[i][3], sources[i]->positions_extents[1]);
        sr_3d_transform_scale(&meshes[i].model, scale, scale, scale);
    }
    sr_3d_lighting_t lighting = { 0 };
    sr_3d_transform_identity(&lighting.lights[0].transform);
    lighting.lights[0].color.r = lighting.lights[0].color.g = lighting.lights[0].color.b = SR_FIXED_1;

    for (int32_t projection = 0; projection < 2; ++projection)
    {
        sr_3d_camera_t camera;
        memset(&camera, 0, sizeof(camera));
        camera.half_width = SR_INT32_TO_FIXED(width / 2);
        camera.half_height = SR_INT32_TO_FIXED(height / 2);
        if (projection == 0) { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(55), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(40)); }
        else { sr_3d_orthographic_init(&camera.projection, SR_FLOAT_TO_FIXED(5.0f), SR_FLOAT_TO_FIXED(3.75f), 0, SR_INT32_TO_FIXED(40)); }
        const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(1.9f), SR_FLOAT_TO_FIXED(4.6f) };
        const sr_fixed_t look[3] = { 0, 0, 0 };
        const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
        sr_3d_transform_look_at(&camera.transform, eye, look, up);

        sr_3d_clear(pixmap, references[0], SR_PIXEL_BLACK);
        for (int32_t i = 0; i < 4; ++i)
        {
            sr_3d_draw_mesh(pixmap, references[0], &camera, &lighting, meshes[i].mesh, NULL, &meshes[i].model, .material = meshes[i].material, .run = &sr_run_serial);
        }
        sr_3d_draw_sprites(pixmap, references[0], &camera, sprites, 3, .run = &sr_run_serial);
        sr_3d_clear(pixmap, references[1], SR_PIXEL_BLACK);
        sr_3d_prepare_meshes(list, pixmap, references[1], &camera, &lighting, meshes, 4, .run = &sr_run_serial);
        sr_3d_prepare_sprites(list, pixmap, references[1], &camera, sprites, 3);
        sr_3d_draw_triangle_list(list, pixmap, .run = &sr_run_serial);

        for (int32_t way = 0; way < 2; ++way)
        {
            sr_3d_z_buffer_clear(depth);
            if (way == 0)
            {
                for (int32_t i = 0; i < 4; ++i)
                {
                    sr_3d_draw_mesh(NULL, depth, &camera, NULL, meshes[i].mesh, NULL, &meshes[i].model, .material = meshes[i].material);
                }
                sr_3d_draw_sprites(NULL, depth, &camera, sprites, 3);
            }
            else
            {
                sr_3d_prepare_meshes(list, NULL, depth, &camera, NULL, meshes, 4, .run = &sr_run_serial);
                sr_3d_prepare_sprites(list, NULL, depth, &camera, sprites, 3);
                sr_3d_draw_triangle_list(list, NULL, .run = &sr_run_serial);
            }
            uint32_t cleared = 0;
            if (!z_buffers_equal(references[way], depth, &cleared) || cleared == 0)
            {
                fprintf(stderr, "depth alone, %s camera, %s: not the depth drawing with a backbuffer leaves (%u segments)\n", projection == 0 ? "perspective" : "orthographic", way == 0 ? "sr_3d_draw_mesh" : "a triangle list", (unsigned)cleared);
                check.failed = true;
            }
        }
    }
    sr_backbuffer_destroy(image);
    sr_3d_triangle_list_destroy(list);
    sr_3d_z_buffer_destroy(depth);
    sr_3d_z_buffer_destroy(references[1]);
    sr_3d_z_buffer_destroy(references[0]);
    sr_backbuffer_destroy(pixmap);
}

// What check_staged_clear draws: still meshes and sprites staged once, and what moves.
typedef struct
{
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    sr_3d_mesh_instance_t still[3];
    sr_3d_sprite_instance_t still_sprites[2];
    sr_3d_mesh_instance_t moving[2];        // A cube, and a teapot that tests depth without writing it.
    sr_3d_sprite_instance_t moving_sprite;  // A sprite that tests depth without writing it.
    sr_3d_mesh_instance_t hidden;           // A cube written into the staged depth alone, later on.
} staged_scene_t;

// Places a mesh at x, y, z, turned and height high.
static void place_mesh(sr_3d_mesh_instance_t* instance, const sr_3d_mesh_t* mesh, const sr_3d_material_t* material, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z, sr_fixed_t height)
{
    instance->mesh = mesh;
    instance->material = material;
    sr_3d_transform_identity(&instance->model);
    sr_3d_transform_translate(&instance->model, x, y, z);
    sr_3d_transform_rotate_y(&instance->model, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.8f));
    const sr_fixed_t scale = SR_FIXED_DIV(height, mesh->positions_extents[1]);
    sr_3d_transform_scale(&instance->model, scale, scale, scale);
}

// Whether sr_3d_z_buffer_read gives a z-buffer's depths as expected, all of them and in rectangles
// that start and end within segments and at their edges, and writes nothing past a rectangle's.
static bool z_buffer_reads_as(sr_3d_z_buffer_t* z_buffer, const sr_3d_depth_t* expected, sr_3d_depth_t* depths)
{
    const int32_t width = z_buffer->width;
    const int32_t height = z_buffer->height;
    const int32_t rectangles[][4] = {
        { 0, 0, width, height }, { 0, 7, width, 1 }, { 32, 3, 64, 20 }, { 31, 5, 34, 21 }, { 45, 10, 7, 9 },
        { width - 41, height - 11, 41, 11 }, { width / 2, height / 2, 1, 1 }, { width, 0, 0, height }, { 0, height, width, 0 },
    };
    for (size_t r = 0; r < sizeof(rectangles) / sizeof(rectangles[0]); ++r)
    {
        const int32_t* rectangle = rectangles[r];
        const size_t count = (size_t)rectangle[2] * (size_t)rectangle[3];
        memset(depths, 0xA5, sizeof(sr_3d_depth_t) * (count + 1));
        sr_3d_z_buffer_read(z_buffer, rectangle[0], rectangle[1], rectangle[2], rectangle[3], depths);
        if (depths[count] != 0xA5A5) { return false; }
        for (size_t i = 0; i < count; ++i)
        {
            const size_t row = (size_t)rectangle[1] + i / (size_t)rectangle[2];
            const size_t column = (size_t)rectangle[0] + i % (size_t)rectangle[2];
            if (depths[i] != expected[row * (size_t)width + column]) { return false; }
        }
    }
    return true;
}

// sr_3d_z_buffer_read: a z-buffer cleared, drawn into, cleared to another's depth, drawn over that
// and cleared to far within a display's frame reads as one whose every pixel was cleared
// beforehand holds. What the memory held before shows nowhere. In rows of 32-pixel segments and of
// wider ones.
static void check_z_buffer_read(sr_allocator_t a)
{
    enum { HEIGHT = 48, STEPS = 5 };
    const uint16_t widths[2] = { 120, 1100 };
    const char* const steps[STEPS] = { "cleared", "drawn into", "cleared to a depth", "drawn over a depth", "cleared to far in a frame" };
    for (int32_t w = 0; w < 2; ++w)
    {
        const uint16_t width = widths[w];
        const size_t count = (size_t)width * HEIGHT;
        const size_t bytes = sizeof(sr_3d_depth_t) * count;
        sr_backbuffer_t* pixmap = sr_pixmap_create(width, HEIGHT, NULL, a, a);
        sr_3d_z_buffer_t* source = sr_3d_z_buffer_create(width, HEIGHT, a);
        sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(width, HEIGHT, a);
        sr_3d_z_buffer_t* reference = sr_3d_z_buffer_create(width, HEIGHT, a);
        sr_3d_depth_t* depths = (sr_3d_depth_t*)malloc(bytes + sizeof(sr_3d_depth_t));
        sr_display_t* display = sr_display_create(width, HEIGHT, 0, a, NULL, &ignore_send, NULL, a);
        memset(source->depth, 0x5A, bytes);
        memset(z_buffer->depth, 0x5A, bytes);
        memset(reference->depth, 0, bytes);
        memset(reference->cleared, 0xFF, sizeof(uint32_t) * HEIGHT);

        sr_3d_camera_t camera;
        memset(&camera, 0, sizeof(camera));
        sr_3d_transform_identity(&camera.transform);
        camera.half_width = SR_INT32_TO_FIXED(width / 2);
        camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
        sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(55), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(40));
        const sr_3d_lighting_t lighting = { 0 };
        // The second overlaps the first and reaches segments that it doesn't.
        sr_3d_mesh_instance_t first;
        sr_3d_mesh_instance_t second;
        memset(&first, 0, sizeof(first));
        memset(&second, 0, sizeof(second));
        place_mesh(&first, &utah_teapot_mesh, NULL, 0, 0, SR_INT32_TO_FIXED(-6), SR_INT32_TO_FIXED(3));
        place_mesh(&second, &cube_mesh, NULL, SR_INT32_TO_FIXED(-3), SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(-5), SR_FLOAT_TO_FIXED(1.5f));
        sr_3d_draw_mesh(NULL, source, &camera, NULL, first.mesh, NULL, &first.model);

        for (int32_t step = 0; step < STEPS; ++step)
        {
            if (step == 1)
            {
                sr_3d_draw_mesh(NULL, z_buffer, &camera, NULL, first.mesh, NULL, &first.model);
                sr_3d_draw_mesh(NULL, reference, &camera, NULL, first.mesh, NULL, &first.model);
            }
            else if (step == 2) { sr_3d_clear(pixmap, z_buffer, SR_PIXEL_BLACK, .depth = source); }
            else if (step == 3)
            {
                sr_3d_draw_mesh(pixmap, z_buffer, &camera, &lighting, second.mesh, NULL, &second.model);
                sr_3d_draw_mesh(NULL, reference, &camera, NULL, second.mesh, NULL, &second.model);
            }
            else if (step == 4)
            {
                sr_backbuffer_t* backbuffer = display->backbuffer;
                sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK, .depth = source);
                sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, first.mesh, NULL, &first.model);
                sr_3d_clear(backbuffer, z_buffer, 0, .z_buffer_only = true);
                sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, second.mesh, NULL, &second.model);
                sr_display_present(display);
                memset(reference->depth, 0, bytes);
                sr_3d_draw_mesh(NULL, reference, &camera, NULL, second.mesh, NULL, &second.model);
            }
            // Something is drawn and something isn't, once anything is.
            size_t covered = 0;
            for (size_t i = 0; i < count; ++i) { covered += reference->depth[i] != 0; }
            if ((covered == 0) != (step == 0) || covered == count || !z_buffer_reads_as(z_buffer, reference->depth, depths))
            {
                fprintf(stderr, "sr_3d_z_buffer_read, %d wide, %s: other depths than expected\n", (int)width, steps[step]);
                check.failed = true;
            }
        }
        sr_display_destroy(display);
        free(depths);
        sr_3d_z_buffer_destroy(reference);
        sr_3d_z_buffer_destroy(z_buffer);
        sr_3d_z_buffer_destroy(source);
        sr_backbuffer_destroy(pixmap);
    }
}

// Meshes and sprites, through a list if there is one, as a display draws them, or with
// sr_3d_draw_mesh and sr_3d_draw_sprites.
static void draw_staged_part(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const staged_scene_t* s, const sr_3d_lighting_t* lighting, const sr_3d_mesh_instance_t* meshes, uint32_t mesh_count, const sr_3d_sprite_instance_t* sprites, uint32_t sprite_count, sr_run_parallel_t run)
{
    if (list != NULL)
    {
        sr_3d_prepare_meshes(list, backbuffer, z_buffer, &s->camera, lighting, meshes, mesh_count, .run = run);
        sr_3d_prepare_sprites(list, backbuffer, z_buffer, &s->camera, sprites, sprite_count);
        sr_3d_draw_triangle_list(list, backbuffer, .run = run);
        return;
    }
    for (uint32_t i = 0; i < mesh_count; ++i)
    {
        sr_3d_draw_mesh(backbuffer, z_buffer, &s->camera, lighting, meshes[i].mesh, NULL, &meshes[i].model, .material = meshes[i].material, .run = run);
    }
    sr_3d_draw_sprites(backbuffer, z_buffer, &s->camera, sprites, sprite_count, .run = run);
}

// The moving meshes and sprite of frame f, drawn after the still ones or the staged clear.
static void draw_moving(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, staged_scene_t* s, int32_t f, sr_run_parallel_t run)
{
    // Still for frames 1 to 3 and 4 to 8, so that a banded display skips bands.
    static const float xs[9] = { -1.6f, -0.4f, -0.4f, -0.4f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    const sr_fixed_t x = SR_FLOAT_TO_FIXED(xs[f]);
    sr_3d_transform_t* model = &s->moving[0].model;
    sr_3d_transform_identity(model);
    sr_3d_transform_translate(model, x, SR_FLOAT_TO_FIXED(-0.3f), SR_FLOAT_TO_FIXED(0.4f));
    const sr_fixed_t scale = SR_FIXED_DIV(SR_FLOAT_TO_FIXED(0.8f), s->moving[0].mesh->positions_extents[1]);
    sr_3d_transform_scale(model, scale, scale, scale);
    sr_3d_transform_identity(&s->moving[1].model);
    sr_3d_transform_translate(&s->moving[1].model, -x, SR_FLOAT_TO_FIXED(0.1f), SR_FLOAT_TO_FIXED(-0.9f));
    const sr_fixed_t teapot_scale = SR_FIXED_DIV(SR_FLOAT_TO_FIXED(1.3f), s->moving[1].mesh->positions_extents[1]);
    sr_3d_transform_scale(&s->moving[1].model, teapot_scale, teapot_scale, teapot_scale);
    s->moving_sprite.position[0] = x / 2;
    draw_staged_part(list, backbuffer, z_buffer, s, &s->lighting, s->moving, 2, &s->moving_sprite, 1, run);
}

// The still meshes and sprites, through a list; from frame 7, with the hidden cube's depth
// alone.
static void draw_still(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const staged_scene_t* s, int32_t f)
{
    draw_staged_part(list, backbuffer, z_buffer, s, &s->lighting, s->still, 3, s->still_sprites, 2, &sr_run_serial);
    if (f >= 7) { draw_staged_part(list, NULL, z_buffer, s, NULL, &s->hidden, 1, NULL, 0, &sr_run_serial); }
}

// sr_3d_clear to a staged image and depth: a frame cleared to still meshes and sprites drawn
// once, then the moving ones drawn over it, is the frame drawing all of them every time gives,
// with a mesh and a sprite that only test depth, which take the staged depth too. On a pixmap,
// and into a display whole-frame, on threads and banded, where bands are skipped while nothing
// moves and drawn again when the staged depth changes alone. Everything within a scissor inset
// from the edges, as an app's border insets it, the stage's too. What isn't drawn into a display
// goes through a list, as a display draws it.
static void check_staged_clear(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64, FRAMES = 9, LEFT = 5, TOP = 4, SCISSOR_WIDTH = WIDTH - 11, SCISSOR_HEIGHT = HEIGHT - 9 };
    const sr_pixel_t background_color = sr_pack_pixel(30, 34, 46);
    sr_backbuffer_t* reference = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* reference_depth = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_backbuffer_t* staged = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* staged_depth = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 3);
    sr_pixel_t* expected = (sr_pixel_t*)calloc(WIDTH * HEIGHT * FRAMES, sizeof(sr_pixel_t));
    sr_scissor(reference, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);
    sr_scissor(staged, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);
    sr_scissor(pixmap, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);

    staged_scene_t s;
    memset(&s, 0, sizeof(s));
    s.camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    s.camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_perspective_init(&s.camera.projection, SR_INT32_TO_FIXED(55), SR_FIXED_DIV(s.camera.half_width, s.camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(40));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(1.9f), SR_FLOAT_TO_FIXED(4.6f) };
    const sr_fixed_t look[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&s.camera.transform, eye, look, up);
    memset(&s.lighting, 0, sizeof(s.lighting));
    sr_3d_transform_identity(&s.lighting.lights[0].transform);
    s.lighting.lights[0].color.r = s.lighting.lights[0].color.g = s.lighting.lights[0].color.b = SR_FIXED_1;

    const sr_3d_material_t both = { .culling = SR_3D_CULL_NONE };
    const sr_3d_material_t test_only = { .emissive = { SR_FIXED_1 / 2, SR_FIXED_1 / 4, 0 }, .compositing = SR_3D_DEPTH_WRITE_OFF };
    place_mesh(&s.still[0], &cube_mesh, NULL, SR_FLOAT_TO_FIXED(-1.0f), SR_FLOAT_TO_FIXED(0.3f), 0, SR_FLOAT_TO_FIXED(1.2f));
    place_mesh(&s.still[1], &utah_teapot_mesh, NULL, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-0.2f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(1.6f));
    place_mesh(&s.still[2], &cube_mesh, &both, SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.9f), SR_FLOAT_TO_FIXED(0.8f), SR_FLOAT_TO_FIXED(0.9f));
    place_mesh(&s.hidden, &cube_mesh, NULL, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(-0.4f), SR_FLOAT_TO_FIXED(1.4f), SR_FLOAT_TO_FIXED(0.5f));
    s.moving[0].mesh = &cube_mesh;
    s.moving[1].mesh = &utah_teapot_mesh;
    s.moving[1].material = &test_only;

    // A 9 by 7 sprite image, a third of its texels keyed out.
    sr_backbuffer_t* image = sr_pixmap_create(9, 7, NULL, a, a);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    for (int32_t y = 0; y < 7; ++y)
    {
        for (int32_t x = 0; x < 9; ++x)
        {
            ((sr_pixel_t*)sr_backbuffer_row(image, y))[x] = (x + 2 * y) % 3 == 0 ? image->key : sr_pack_pixel((uint8_t)(x * 28), (uint8_t)(y * 36), 90);
        }
    }
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { SR_FLOAT_TO_FIXED(1.6f), SR_FLOAT_TO_FIXED(1.2f) } };
    const sr_3d_sprite_t sprite_test_only = { .sheet = &sheet, .size = { SR_FLOAT_TO_FIXED(1.2f), SR_FLOAT_TO_FIXED(0.9f) }, .compositing = SR_3D_DEPTH_WRITE_OFF };
    const sr_3d_sprite_instance_t still_sprites[2] = {
        { &sprite, { SR_FLOAT_TO_FIXED(-0.4f), SR_FLOAT_TO_FIXED(0.2f), SR_FLOAT_TO_FIXED(0.6f) }, 0, 0 },
        { &sprite, { SR_FLOAT_TO_FIXED(1.1f), SR_FLOAT_TO_FIXED(-0.5f), SR_FLOAT_TO_FIXED(-0.3f) }, 0, SR_SPRITE_FLIP_X },
    };
    memcpy(s.still_sprites, still_sprites, sizeof(still_sprites));
    s.moving_sprite = (sr_3d_sprite_instance_t){ &sprite_test_only, { 0, SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(-0.2f) }, 0, 0 };

    // The frames drawn whole, every mesh every time.
    for (int32_t f = 0; f < FRAMES; ++f)
    {
        sr_3d_clear(reference, reference_depth, background_color);
        draw_still(list, reference, reference_depth, &s, f);
        draw_moving(list, reference, reference_depth, &s, f, &sr_run_serial);
        for (int32_t row = TOP; row < TOP + SCISSOR_HEIGHT; ++row) { memcpy(expected + (f * HEIGHT + row) * WIDTH + LEFT, (const sr_pixel_t*)sr_backbuffer_row(reference, row) + LEFT, sizeof(sr_pixel_t) * SCISSOR_WIDTH); }
    }
    // The hidden cube, in the staged depth alone, must hide part of what moves.
    if (memcmp(expected + 6 * HEIGHT * WIDTH, expected + 7 * HEIGHT * WIDTH, sizeof(sr_pixel_t) * WIDTH * HEIGHT) == 0)
    {
        fprintf(stderr, "staged clear: the hidden cube hides nothing\n");
        check.failed = true;
    }

    const uint16_t band_rows[4] = { 0, 0, 0, 16 };
    for (int32_t way = 0; way < 4; ++way)
    {
        const char* what = way == 0 ? "a pixmap" : way == 1 ? "a display on one thread" : way == 2 ? "a display on threads" : "a banded display";
        sr_display_t* display = way == 0 ? NULL : sr_display_create(WIDTH, HEIGHT, band_rows[way], a, NULL, &send, NULL, a);
        // As if on 12 threads: meshes are split into bands for as many, whatever runs them.
        if (way == 2) { display->run = &platform_run_parallel; display->run_threads = 12; }
        sr_backbuffer_t* backbuffer = way == 0 ? pixmap : display->backbuffer;
        sr_scissor(backbuffer, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);
        uint32_t still_sends[2] = { 0, 0 };
        for (int32_t f = 0; f < FRAMES; ++f)
        {
            // Staged at the start; the hidden cube joins its depth alone, leaving its pixels as
            // they are.
            if (f == 0)
            {
                sr_3d_clear(staged, staged_depth, background_color);
                draw_still(list, staged, staged_depth, &s, 0);
            }
            if (f == 7) { draw_staged_part(list, NULL, staged_depth, &s, NULL, &s.hidden, 1, NULL, 0, &sr_run_serial); }
            sr_3d_clear(backbuffer, z_buffer, background_color, .image = staged, .depth = staged_depth);
            draw_moving(way == 0 ? list : NULL, backbuffer, z_buffer, &s, f, way == 0 ? &sr_run_serial : 0);
            bool same = true;
            if (display == NULL)
            {
                for (int32_t row = TOP; row < TOP + SCISSOR_HEIGHT; ++row) { same = same && memcmp((const sr_pixel_t*)sr_backbuffer_row(pixmap, row) + LEFT, expected + (f * HEIGHT + row) * WIDTH + LEFT, sizeof(sr_pixel_t) * SCISSOR_WIDTH) == 0; }
            }
            else
            {
                const uint32_t sends = present_counting_sends(display);
                if (f == 3 || f == 6) { still_sends[f == 6] = sends; }
                for (int32_t row = TOP; row < TOP + SCISSOR_HEIGHT; ++row) { same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH + LEFT], expected + (f * HEIGHT + row) * WIDTH + LEFT, sizeof(sr_pixel_t) * SCISSOR_WIDTH) == 0; }
            }
            if (!same)
            {
                fprintf(stderr, "staged clear, %s, frame %d: other pixels than drawing every mesh\n", what, (int)f);
                check.failed = true;
            }
        }
        // Its triangles are hashed once they are the last frame's, so the third of frames 1 to 3
        // and of 4 to 6 skip every band; the seventh is drawn again, as the staged depth changed.
        if (way == 3)
        {
            expect_sends("staged clear, the same frame again", still_sends[0], 0);
            expect_sends("staged clear, the same frame again before the depth changes", still_sends[1], 0);
        }
        if (display != NULL) { sr_display_destroy(display); }
    }
    free(expected);
    sr_3d_triangle_list_destroy(list);
    sr_backbuffer_destroy(image);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);
    sr_3d_z_buffer_destroy(staged_depth);
    sr_backbuffer_destroy(staged);
    sr_3d_z_buffer_destroy(reference_depth);
    sr_backbuffer_destroy(reference);
}

// The teapot's strips shared between as many submeshes as a mesh can have, smooth, specular, flat
// and drawn on both sides in turn.
enum { PARTED_SUBMESHES = SR_3D_MESH_MAX_SUBMESHES };
static const sr_3d_material_t parted_materials[4] = {
    { .emissive = { SR_FIXED_1 / 8, SR_FIXED_1 / 8, SR_FIXED_1 / 8 }, .diffuse = { SR_FIXED_1, SR_FIXED_1 / 2, SR_FIXED_1 / 4 } },
    { .diffuse = { SR_FIXED_1 / 4, SR_FIXED_1, SR_FIXED_1 / 2 }, .specular = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shininess = SR_INT32_TO_FIXED(20) },
    { .emissive = { 0, 0, SR_FIXED_1 / 4 }, .diffuse = { SR_FIXED_1 / 2, SR_FIXED_1 / 4, SR_FIXED_1 }, .shading = SR_3D_SHADE_FLAT },
    { .emissive = { SR_FIXED_1 / 4, 0, 0 }, .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 / 4 }, .culling = SR_3D_CULL_NONE },
};

static void part_mesh(sr_3d_mesh_t* mesh, sr_3d_submesh_t* submeshes)
{
    *mesh = utah_teapot_mesh;
    const sr_3d_submesh_t* whole = &mesh->submeshes[0];
    assert(mesh->submeshes_count == 1 && whole->triangle_colors == NULL && whole->strip_lengths_count >= PARTED_SUBMESHES);
    uint32_t vertex = 0;
    for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i)
    {
        const uint32_t first = whole->strip_lengths_count * i / PARTED_SUBMESHES;
        const uint32_t end = whole->strip_lengths_count * (i + 1) / PARTED_SUBMESHES;
        sr_3d_submesh_t* submesh = &submeshes[i];
        *submesh = *whole;
        submesh->strips = whole->strips + vertex;
        submesh->strip_lengths = whole->strip_lengths + first;
        submesh->strip_lengths_count = (uint16_t)(end - first);
        const uint32_t first_vertex = vertex;
        for (uint32_t strip = first; strip < end; ++strip) { vertex += whole->strip_lengths[strip]; }
        submesh->strips_count = (uint16_t)(vertex - first_vertex);
        submesh->material = &parted_materials[i % 4];
    }
    mesh->submeshes = submeshes;
    mesh->submeshes_count = PARTED_SUBMESHES;
}

// What check_submeshes draws, with what, and into what.
typedef struct
{
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    sr_3d_z_buffer_t* z_buffer;
    sr_3d_mesh_instance_t parts[2];         // The mesh, in one draw or two.
    uint32_t count;
    bool depth_alone;                       // Draws them into the z-buffer alone, then a cube.
    sr_3d_mesh_instance_t cube;
} parted_t;

static void draw_parted(const parted_t* p, sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    sr_3d_clear(backbuffer, p->z_buffer, SR_PIXEL_BLACK);
    sr_backbuffer_t* target = p->depth_alone ? NULL : backbuffer;
    if (list != NULL)
    {
        sr_3d_prepare_meshes(list, target, p->z_buffer, &p->camera, &p->lighting, p->parts, p->count, .run = run);
        sr_3d_draw_triangle_list(list, target, .run = run);
    }
    else
    {
        for (uint32_t i = 0; i < p->count; ++i)
        {
            const sr_3d_mesh_instance_t* part = &p->parts[i];
            sr_3d_draw_mesh(target, p->z_buffer, &p->camera, &p->lighting, part->mesh, NULL, &part->model, .run = run, .material = part->material, .fade = part->fade, .submeshes = part->submeshes);
        }
    }
    if (p->depth_alone) { sr_3d_draw_mesh(backbuffer, p->z_buffer, &p->camera, &p->lighting, p->cube.mesh, NULL, &p->cube.model, .run = run); }
}

// Some of a mesh's submeshes (sr_3d_draw_mesh_args_t::submeshes) draw what the mesh does with the
// rest having no material, and all of them in two draws what one does: straight into a pixmap, on
// threads, which split it, through triangle lists of 1, 3 and 8 bands, and into displays whole and
// of 3 and 8 bands, prepared once or, where another display has the list, as they are. A banded
// display draws its bands again when the submeshes change alone.
static void check_submeshes(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64 };
    static sr_3d_submesh_t submeshes[PARTED_SUBMESHES];
    static sr_3d_submesh_t some_submeshes[PARTED_SUBMESHES];
    static sr_pixel_t expected[HEIGHT][WIDTH];
    static sr_pixel_t first_expected[HEIGHT][WIDTH];
    sr_3d_mesh_t mesh;
    part_mesh(&mesh, submeshes);
    sr_3d_mesh_t some_mesh = mesh;
    some_mesh.submeshes = some_submeshes;
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);

    parted_t p;
    memset(&p, 0, sizeof(p));
    p.z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    p.camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    p.camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_transform_identity(&p.camera.transform);
    sr_3d_transform_translate(&p.camera.transform, 0, 0, SR_INT32_TO_FIXED(4));
    memset(&p.lighting, 0, sizeof(p.lighting));
    sr_3d_transform_identity(&p.lighting.lights[0].transform);
    p.lighting.lights[0].color.r = p.lighting.lights[0].color.g = p.lighting.lights[0].color.b = SR_FIXED_1;
    place_mesh(&p.cube, &cube_mesh, NULL, 0, 0, 0, SR_FLOAT_TO_FIXED(1.0f));

    const sr_3d_material_t pulled = { .emissive = { SR_FIXED_1 / 2, 0, SR_FIXED_1 / 2 }, .depth_offset_units = -SR_FIXED_1 };
    const struct
    {
        const char* what;
        uint32_t count;
        uint32_t masks[2];
        uint16_t submeshes_count;           // The mesh's: its first submeshes.
        const sr_3d_material_t* material;
        sr_fixed_t fade;
        bool depth_alone;
    } cases[] = {
        { "in two draws", 2, { 0x0001ffffu, 0xfffe0000u }, PARTED_SUBMESHES, NULL, 0, false },
        { "one in two", 1, { 0xa5a5a5a5u }, PARTED_SUBMESHES, NULL, 0, false },
        { "the last two", 1, { 0xc0000000u }, PARTED_SUBMESHES, NULL, 0, false },
        { "one past the last", 1, { 0x80000000u }, PARTED_SUBMESHES - 1, NULL, 0, false },
        { "in one material", 1, { 0x07fff800u }, PARTED_SUBMESHES, &pulled, 0, false },
        { "faded", 1, { 0x07fff800u }, PARTED_SUBMESHES, NULL, SR_FIXED_1 / 2, false },
        { "depth alone", 1, { 0x1e1e1e1eu }, PARTED_SUBMESHES, NULL, 0, true },
    };
    const struct
    {
        const char* what;
        uint16_t list_bands;                // A triangle list's, or 0 for sr_3d_draw_mesh.
        bool display;
        uint16_t band_rows;                 // The display's.
        bool threads;
        bool as_is;                         // Another display has the list that meshes are prepared into.
    } ways[] = {
        { "a pixmap", 0, false, 0, false, false },
        { "a pixmap on threads", 0, false, 0, true, false },
        { "a list of 1 band", 1, false, 0, false, false },
        { "a list of 3 bands", 3, false, 0, false, false },
        { "a list of 8 bands", 8, false, 0, false, false },
        { "a list of 1 band on threads", 1, false, 0, true, false },
        { "a list of 3 bands on threads", 3, false, 0, true, false },
        { "a list of 8 bands on threads", 8, false, 0, true, false },
        { "a display", 0, true, 0, false, false },
        { "a display on threads", 0, true, 0, true, false },
        { "a display of 3 bands", 0, true, 22, false, false },
        { "a display of 3 bands on threads", 0, true, 22, true, false },
        { "a display of 8 bands", 0, true, 8, false, false },
        { "a display of 8 bands on threads", 0, true, 8, true, false },
        { "a display of 8 bands, as they are", 0, true, 8, false, true },
    };
    for (int32_t orthographic = 0; orthographic < 2; ++orthographic)
    {
        const sr_fixed_t aspect = SR_FIXED_DIV(p.camera.half_width, p.camera.half_height);
        if (orthographic != 0) { sr_3d_orthographic_init(&p.camera.projection, SR_FIXED_MUL(SR_INT32_TO_FIXED(3), aspect), SR_INT32_TO_FIXED(3), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(20)); }
        else { sr_3d_perspective_init(&p.camera.projection, SR_INT32_TO_FIXED(45), aspect, SR_FIXED_1 / 2, SR_INT32_TO_FIXED(20)); }
        for (size_t c = 0; c < sizeof(cases) / sizeof(*cases); ++c)
        {
            // Expected: the mesh whole, the submeshes not drawn having no material.
            const uint32_t drawn = cases[c].masks[0] | cases[c].masks[1];
            for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i)
            {
                some_submeshes[i] = submeshes[i];
                if (((drawn >> i) & 1u) == 0) { some_submeshes[i].material = NULL; }
            }
            mesh.submeshes_count = some_mesh.submeshes_count = cases[c].submeshes_count;
            p.depth_alone = cases[c].depth_alone;
            p.count = 1;
            place_mesh(&p.parts[0], &some_mesh, cases[c].material, 0, SR_FLOAT_TO_FIXED(-0.6f), 0, SR_FLOAT_TO_FIXED(1.3f));
            p.parts[0].fade = cases[c].fade;
            p.parts[0].submeshes = 0;
            draw_parted(&p, NULL, pixmap, &sr_run_serial);
            for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(expected[row], sr_backbuffer_row(pixmap, row), sizeof(expected[row])); }
            if (c == 0) { memcpy(first_expected, expected, sizeof(expected)); }
            else if (memcmp(first_expected, expected, sizeof(expected)) == 0)
            {
                fprintf(stderr, "submeshes, %s: the pixels of the whole mesh\n", cases[c].what);
                check.failed = true;
            }

            p.count = cases[c].count;
            for (uint32_t k = 0; k < p.count; ++k)
            {
                p.parts[k] = p.parts[0];
                p.parts[k].mesh = &mesh;
                p.parts[k].submeshes = cases[c].masks[k];
            }
            for (size_t w = 0; w < sizeof(ways) / sizeof(*ways); ++w)
            {
                // Depth alone is drawn at once, so not into a z-buffer whose clear a display defers.
                if (ways[w].display && p.depth_alone) { continue; }
                bool same = true;
                if (ways[w].display)
                {
                    sr_display_t* display = sr_display_create(WIDTH, HEIGHT, ways[w].band_rows, a, NULL, &send, NULL, a);
                    // Bands for more threads than there are rows.
                    if (ways[w].threads) { display->run = &platform_run_parallel; display->run_threads = 100; }
                    sr_display_t* other = NULL;
                    sr_3d_z_buffer_t* other_depth = NULL;
                    if (ways[w].as_is)
                    {
                        // Its meshes recorded, by drawing 2D after them, and not yet drawn.
                        other = sr_display_create(WIDTH, HEIGHT / 2, 8, a, NULL, &send, NULL, a);
                        other_depth = sr_3d_z_buffer_create(WIDTH, HEIGHT / 2, a);
                        sr_3d_draw_mesh(other->backbuffer, other_depth, &p.camera, &p.lighting, p.cube.mesh, NULL, &p.cube.model);
                        sr_fill_rect(other->backbuffer, SR_CLIP_CHECKED_NONE, 0, 0, 1, 1, SR_PIXEL_WHITE);
                    }
                    draw_parted(&p, NULL, display->backbuffer, 0);
                    sr_display_present(display);
                    for (int32_t row = 0; row < HEIGHT; ++row) { same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected[row], sizeof(expected[row])) == 0; }
                    if (other != NULL)
                    {
                        sr_display_present(other);
                        sr_3d_z_buffer_destroy(other_depth);
                        sr_display_destroy(other);
                    }
                    sr_display_destroy(display);
                }
                else
                {
                    sr_3d_triangle_list_t* list = ways[w].list_bands != 0 ? sr_3d_triangle_list_create(a, ways[w].list_bands) : NULL;
                    draw_parted(&p, list, pixmap, ways[w].threads ? &platform_run_parallel : &sr_run_serial);
                    for (int32_t row = 0; row < HEIGHT; ++row) { same = same && memcmp(sr_backbuffer_row(pixmap, row), expected[row], sizeof(expected[row])) == 0; }
                    if (list != NULL) { sr_3d_triangle_list_destroy(list); }
                }
                if (!same)
                {
                    fprintf(stderr, "submeshes, %s, %s%s: not the pixels expected\n", cases[c].what, ways[w].what, orthographic != 0 ? ", orthographic" : "");
                    check.failed = true;
                }
            }
        }
    }

    // Each mask three frames into a banded display, the third of which skips every band, then the
    // next, whose first frame must not.
    const uint32_t masks[4] = { 0xffffu, 0xff00ffu, 0xff00ff00u, 0 };
    sr_display_t* display = sr_display_create(WIDTH, HEIGHT, 8, a, NULL, &send, NULL, a);
    p.depth_alone = false;
    p.count = 1;
    p.parts[0].material = NULL;
    p.parts[0].fade = 0;
    for (int32_t f = 0; f < 12; ++f)
    {
        p.parts[0].submeshes = masks[f / 3];
        draw_parted(&p, NULL, pixmap, &sr_run_serial);
        draw_parted(&p, NULL, display->backbuffer, 0);
        const uint32_t sends = present_counting_sends(display);
        bool same = true;
        for (int32_t row = 0; row < HEIGHT; ++row) { same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], sr_backbuffer_row(pixmap, row), WIDTH * sizeof(sr_pixel_t)) == 0; }
        if (!same || (f % 3 == 0 && sends == 0))
        {
            fprintf(stderr, "submeshes, a banded display, frame %d: %u bands sent%s\n", (int)f, (unsigned)sends, same ? "" : ", not the pixels expected");
            check.failed = true;
        }
        if (f % 3 == 2) { expect_sends("the same submeshes again", sends, 0); }
    }
    sr_display_destroy(display);
    sr_3d_z_buffer_destroy(p.z_buffer);
    sr_backbuffer_destroy(pixmap);
}

// Instances that draw submeshes of the same meshes, small, split across threads and skinned, many
// of them parts of one mesh in one place, whose geometry sr_3d_prepare_meshes works out once on
// threads, and many alike but for one thing: its transform, material, fade, fog, pose or lights.
// They draw what they do prepared one by one, in a perspective and an orthographic projection,
// and when allocations fail nothing leaks.
static void check_shared_geometry(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64, INSTANCES = 40, FRAMES = 48 };
    static sr_3d_submesh_t teapot_submeshes[PARTED_SUBMESHES];
    static sr_3d_mesh_instance_t instances[INSTANCES];
    static sr_pixel_t expected[HEIGHT][WIDTH];
    sr_3d_mesh_t teapot;
    part_mesh(&teapot, teapot_submeshes);
    // The cube's faces, three to a submesh.
    sr_3d_submesh_t cube_submeshes[2] = { cube_mesh.submeshes[0], cube_mesh.submeshes[0] };
    for (uint32_t i = 0; i < 2; ++i)
    {
        cube_submeshes[i].strips += i * 12;
        cube_submeshes[i].strips_count = 12;
        cube_submeshes[i].strip_lengths += i * 3;
        cube_submeshes[i].strip_lengths_count = 3;
    }
    cube_submeshes[1].material = &parted_materials[1];
    sr_3d_mesh_t cube = cube_mesh;
    cube.submeshes = cube_submeshes;
    cube.submeshes_count = 2;
    const sr_3d_mesh_t* const meshes[4] = { &cube, &cube, &teapot, &test_character_mesh };

    sr_3d_lighting_t lightings[3];
    memset(lightings, 0, sizeof(lightings));
    for (uint32_t i = 0; i < 3; ++i)
    {
        sr_3d_transform_identity(&lightings[i].lights[0].transform);
        lightings[i].lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    }
    // The second lights as the first does, and the third is a lamp.
    lightings[2].lights[0].type = SR_3D_LIGHT_OMNI;
    sr_3d_transform_translate(&lightings[2].lights[0].transform, SR_FIXED_1, SR_FIXED_1, SR_FIXED_1);
    const sr_3d_fog_t fog = { .color = { 80, 90, 100 }, .near_distance = SR_FIXED_1, .far_distance = SR_INT32_TO_FIXED(9) };

    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 3);
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    const sr_fixed_t aspect = SR_FIXED_DIV(camera.half_width, camera.half_height);

    uint32_t seed = 366;
#define SHARED_RANDOM(n) ((seed = seed * 1664525u + 1013904223u) >> 16) % (n)
    for (uint32_t f = 0; f < FRAMES; ++f)
    {
        if ((f & 1) != 0) { sr_3d_orthographic_init(&camera.projection, SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(4), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        else { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(50), aspect, SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        const uint32_t count = 1 + SHARED_RANDOM(INSTANCES);
        for (uint32_t i = 0; i < count; ++i)
        {
            sr_3d_mesh_instance_t* instance = &instances[i];
            const uint32_t like = i > 0 ? SHARED_RANDOM(4) : 0;
            if (like != 0)
            {
                // Another part of a mesh before it, or, a third of the time, not quite.
                const uint32_t other = SHARED_RANDOM(i);
                *instance = instances[other];
                if (like == 3)
                {
                    const uint32_t change = SHARED_RANDOM(6);
                    if (change == 0) { instance->model.t[1] += SR_FIXED_1 / 4; }
                    else if (change == 1) { instance->material = instance->material == NULL ? &parted_materials[0] : NULL; }
                    else if (change == 2) { instance->fade = instance->fade == 0 ? SR_FIXED_1 / 2 : 0; }
                    else if (change == 3) { instance->fog = instance->fog == NULL ? &fog : NULL; }
                    else if (change == 4) { instance->pose.frame = instance->pose.next_frame = (uint16_t)(instance->pose.frame ^ 5); }
                    else { instance->lighting = &lightings[SHARED_RANDOM(3)]; }
                }
            }
            else
            {
                memset(instance, 0, sizeof(*instance));
                const uint32_t mesh = SHARED_RANDOM(4);
                const int32_t x = (int32_t)SHARED_RANDOM(9) - 4;
                const int32_t y = (int32_t)SHARED_RANDOM(7) - 3;
                const int32_t z = (int32_t)SHARED_RANDOM(9) - 4;
                place_mesh(instance, meshes[mesh], NULL, SR_FIXED_1 / 2 * x, SR_FIXED_1 / 2 * y, SR_FIXED_1 / 2 * z, SR_FIXED_1 / 2);
                const uint32_t lights = SHARED_RANDOM(4);
                instance->lighting = lights == 3 ? NULL : &lightings[lights];
            }
            const uint32_t submeshes = SHARED_RANDOM(0xffff);
            // Every one of the mesh's now and then.
            instance->submeshes = instance->mesh == &teapot ? submeshes * 0x10001u : instance->mesh == &cube ? submeshes % 4 : submeshes % 2;
        }
        for (uint32_t way = 0; way < 2; ++way)
        {
            const sr_run_parallel_t run = way == 0 ? &sr_run_serial : &platform_run_parallel;
            sr_3d_clear(pixmap, z_buffer, SR_PIXEL_BLACK);
            sr_3d_triangle_list_clear(list);
            sr_3d_prepare_meshes(list, pixmap, z_buffer, &camera, &lightings[0], instances, count, .run = run);
            sr_3d_draw_triangle_list(list, pixmap, .run = &sr_run_serial);
            for (int32_t row = 0; row < HEIGHT; ++row)
            {
                if (way == 0) { memcpy(expected[row], sr_backbuffer_row(pixmap, row), sizeof(expected[row])); }
                else if (memcmp(expected[row], sr_backbuffer_row(pixmap, row), sizeof(expected[row])) != 0)
                {
                    fprintf(stderr, "shared geometry, frame %u: other pixels than prepared one by one\n", (unsigned)f);
                    check.failed = true;
                    break;
                }
            }
        }
    }
#undef SHARED_RANDOM
    // The last frame's again, with each allocation failing in turn.
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = INT32_MAX;
        failing.live = 0;
        sr_3d_triangle_list_t* short_list = sr_3d_triangle_list_create(failing_allocator, 2);
        failing.countdown = allocation;
        sr_3d_prepare_meshes(short_list, pixmap, z_buffer, &camera, &lightings[0], instances, 6, .run = &platform_run_parallel);
        sr_3d_draw_triangle_list(short_list, pixmap, .run = &sr_run_serial);
        const bool failed = allocation_failed();
        sr_3d_triangle_list_destroy(short_list);
        if (failing.live != 0) { fail("sr_3d_prepare_meshes of parts", allocation); }
        if (!failed) { break; }
    }
    failing.countdown = INT32_MAX;
    sr_3d_triangle_list_destroy(list);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);
}

// What check_materials gives some of the submeshes: scrolled, blended, offset in depth, flat with
// a highlight, and drawn from behind.
enum { REPLACEMENTS = 5 };

// Draws a mesh with materials for some of its submeshes, over a cube, and overwrites the array and
// the materials before anything deferred is drawn.
static void draw_replaced(const parted_t* p, sr_backbuffer_t* backbuffer, const sr_3d_material_t* replacements, const sr_3d_material_t* material, sr_run_parallel_t run)
{
    sr_3d_material_t used[REPLACEMENTS];
    const sr_3d_material_t* materials[PARTED_SUBMESHES] = { NULL };
    memcpy(used, replacements, sizeof(used));
    for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i) { materials[i] = i % 3 == 0 ? NULL : &used[i % REPLACEMENTS]; }
    sr_3d_clear(backbuffer, p->z_buffer, SR_PIXEL_BLACK);
    sr_3d_draw_mesh(backbuffer, p->z_buffer, &p->camera, &p->lighting, p->cube.mesh, NULL, &p->cube.model, .run = run);
    sr_3d_draw_mesh(backbuffer, p->z_buffer, &p->camera, &p->lighting, p->parts[0].mesh, NULL, &p->parts[0].model, .run = run,
        .material = material, .materials = materials, .fade = p->parts[0].fade, .submeshes = p->parts[0].submeshes);
    memset(used, 0x5a, sizeof(used));
    for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i) { materials[i] = NULL; }
}

// Whether a display's screen, or a pixmap, has the pixels expected.
static bool same_pixels(const sr_backbuffer_t* pixmap, const sr_pixel_t* expected, int32_t width, int32_t height)
{
    bool same = true;
    for (int32_t row = 0; row < height; ++row)
    {
        const void* pixels = pixmap != NULL ? (const void*)sr_backbuffer_row(pixmap, row) : (const void*)&screen[row * CAPTURE_MAX_WIDTH];
        same = same && memcmp(pixels, expected + row * width, sizeof(sr_pixel_t) * (size_t)width) == 0;
    }
    return same;
}

// Parts of meshes drawn with materials of their own (sr_3d_draw_mesh_args_t::materials) share a
// geometry on threads, and draw what each does alone. The meshes' own materials are flat and
// without highlights, so that the parts need more of the geometry than those do, and each something
// else: normals, highlights, both or neither.
static void check_shared_materials(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64, DRAWS = 24, FRAMES = 48, MATERIALS = 8 };
    static const sr_3d_material_t flat = { .diffuse = { SR_FIXED_1, SR_FIXED_1 / 2, SR_FIXED_1 / 4 }, .shading = SR_3D_SHADE_FLAT };
    static const sr_3d_material_t materials[MATERIALS] = {
        { .diffuse = { SR_FIXED_1 / 4, SR_FIXED_1, SR_FIXED_1 / 2 } },
        { .diffuse = { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 }, .specular = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shininess = SR_INT32_TO_FIXED(9) },
        { .diffuse = { SR_FIXED_1, 0, 0 }, .specular = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shininess = SR_INT32_TO_FIXED(5), .shading = SR_3D_SHADE_FLAT },
        { .diffuse = { SR_FIXED_1, SR_FIXED_1, 0 }, .transparency = SR_FIXED_1 / 2 },
        { .diffuse = { 0, SR_FIXED_1, SR_FIXED_1 }, .shading = SR_3D_SHADE_FLAT, .depth_offset_units = SR_INT32_TO_FIXED(-400) },
        { .diffuse = { SR_FIXED_1, 0, SR_FIXED_1 }, .culling = SR_3D_CULL_NONE },
        { .compositing = SR_3D_COLOR_WRITE_OFF },
        { .diffuse = { SR_FIXED_1 / 2, SR_FIXED_1, 0 }, .shading = SR_3D_SHADE_FLAT },
    };
    typedef struct
    {
        sr_3d_mesh_instance_t instance;
        const sr_3d_material_t* materials[PARTED_SUBMESHES];
    } draw_t;
    static draw_t draws[DRAWS];
    static sr_pixel_t expected[HEIGHT * WIDTH];

    static sr_3d_submesh_t teapot_submeshes[PARTED_SUBMESHES];
    sr_3d_mesh_t teapot;
    part_mesh(&teapot, teapot_submeshes);
    for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i) { teapot_submeshes[i].material = &flat; }
    sr_3d_submesh_t character_submesh = test_character_mesh.submeshes[0];
    assert(test_character_mesh.submeshes_count == 1);
    character_submesh.material = &flat;
    sr_3d_mesh_t character = test_character_mesh;
    character.submeshes = &character_submesh;
    // The cube's faces, three to a submesh.
    sr_3d_submesh_t cube_submeshes[2] = { cube_mesh.submeshes[0], cube_mesh.submeshes[0] };
    for (uint32_t i = 0; i < 2; ++i)
    {
        cube_submeshes[i].strips += i * 12;
        cube_submeshes[i].strips_count = 12;
        cube_submeshes[i].strip_lengths += i * 3;
        cube_submeshes[i].strip_lengths_count = 3;
        cube_submeshes[i].material = &flat;
    }
    sr_3d_mesh_t cube = cube_mesh;
    cube.submeshes = cube_submeshes;
    cube.submeshes_count = 2;
    const sr_3d_mesh_t* const meshes[3] = { &cube, &teapot, &character };

    // One directional light, then a lamp.
    sr_3d_lighting_t lightings[2];
    memset(lightings, 0, sizeof(lightings));
    for (uint32_t i = 0; i < 2; ++i)
    {
        sr_3d_transform_identity(&lightings[i].lights[0].transform);
        lightings[i].lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    }
    lightings[1].lights[0].type = SR_3D_LIGHT_OMNI;
    sr_3d_transform_translate(&lightings[1].lights[0].transform, SR_FIXED_1, SR_FIXED_1, SR_INT32_TO_FIXED(3));

    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_display_t* displays[2];
    for (uint32_t i = 0; i < 2; ++i)
    {
        displays[i] = sr_display_create(WIDTH, HEIGHT, i == 0 ? 0 : 8, a, NULL, &send, NULL, a);
        displays[i]->run = &platform_run_parallel;
    }
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(5));

    uint32_t seed = 419;
#define SHARED_RANDOM(n) ((seed = seed * 1664525u + 1013904223u) >> 16) % (n)
    for (uint32_t f = 0; f < FRAMES; ++f)
    {
        if ((f & 1) != 0) { sr_3d_orthographic_init(&camera.projection, SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(4), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        else { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(50), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50)); }
        const uint32_t count = 2 + SHARED_RANDOM(DRAWS - 1);
        for (uint32_t i = 0; i < count; ++i)
        {
            draw_t* draw = &draws[i];
            sr_3d_mesh_instance_t* instance = &draw->instance;
            // Two in three are parts of a mesh drawn before.
            const uint32_t like = i > 0 ? SHARED_RANDOM(3) : 0;
            if (like != 0)
            {
                const uint32_t other = SHARED_RANDOM(i);
                *instance = draws[other].instance;
            }
            else
            {
                memset(instance, 0, sizeof(*instance));
                const uint32_t mesh = SHARED_RANDOM(3);
                const int32_t x = (int32_t)SHARED_RANDOM(9) - 4;
                const int32_t y = (int32_t)SHARED_RANDOM(7) - 3;
                const int32_t z = (int32_t)SHARED_RANDOM(5);
                place_mesh(instance, meshes[mesh], NULL, SR_FIXED_1 / 2 * x, SR_FIXED_1 / 2 * y, SR_FIXED_1 / 2 * z, SR_FIXED_1);
                const uint32_t lights = SHARED_RANDOM(2);
                instance->lighting = &lightings[lights];
            }
            const uint32_t submeshes = SHARED_RANDOM(0xffff);
            instance->submeshes = instance->mesh == &teapot ? submeshes * 0x10001u : instance->mesh == &cube ? 1 + submeshes % 3 : 1;
            // One material for the part, or the mesh's own for some or all of it.
            const uint32_t material = SHARED_RANDOM(MATERIALS + 1);
            const uint32_t every = 1 + SHARED_RANDOM(2);
            for (uint32_t s = 0; s < PARTED_SUBMESHES; ++s) { draw->materials[s] = material < MATERIALS && s % every == 0 ? &materials[material] : NULL; }
        }
        for (uint32_t way = 0; way < 3; ++way)
        {
            sr_backbuffer_t* backbuffer = way == 0 ? pixmap : displays[way - 1]->backbuffer;
            sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK);
            for (uint32_t i = 0; i < count; ++i)
            {
                const sr_3d_mesh_instance_t* instance = &draws[i].instance;
                sr_3d_draw_mesh(backbuffer, z_buffer, &camera, instance->lighting, instance->mesh, &instance->pose, &instance->model, .run = way == 0 ? &sr_run_serial : 0,
                    .materials = draws[i].materials, .submeshes = instance->submeshes);
            }
            if (way == 0)
            {
                for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(expected + row * WIDTH, sr_backbuffer_row(pixmap, row), sizeof(sr_pixel_t) * WIDTH); }
                continue;
            }
            sr_display_present(displays[way - 1]);
            if (!same_pixels(NULL, expected, WIDTH, HEIGHT))
            {
                fprintf(stderr, "shared geometry with materials, frame %u, %s: other pixels than drawn one by one\n", (unsigned)f, way == 1 ? "a display" : "a display of 8 bands");
                check.failed = true;
            }
        }
    }
#undef SHARED_RANDOM
    for (uint32_t i = 0; i < 2; ++i) { sr_display_destroy(displays[i]); }
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);
}

// sr_3d_draw_mesh_args_t::materials draws what a mesh whose submeshes have those materials does,
// however it is drawn, and the materials can change once the call returns. A submesh without a
// material stays undrawn, and .material wins. A banded display skips its bands while what they
// hold stays the same, wherever they were copied to, and draws them again when it changes. With
// the copies' memory refused, the pixels are the same.
static void check_materials(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64 };
    static sr_3d_submesh_t submeshes[PARTED_SUBMESHES];
    static sr_3d_submesh_t replaced_submeshes[PARTED_SUBMESHES];
    static sr_pixel_t expected[HEIGHT * WIDTH];
    static sr_pixel_t plain[HEIGHT * WIDTH];
    sr_3d_mesh_t mesh;
    part_mesh(&mesh, submeshes);
    submeshes[7].material = NULL;
    static uint16_t texcoords[UINT16_MAX * 2];
    for (uint32_t i = 0; i < mesh.vertices_count; ++i)
    {
        texcoords[i * 2] = (uint16_t)((i * 977u) & 0x3fffu);
        texcoords[i * 2 + 1] = (uint16_t)((i * 613u) & 0x3fffu);
    }
    mesh.texcoords0 = texcoords;
    sr_3d_mesh_t replaced_mesh = mesh;
    replaced_mesh.submeshes = replaced_submeshes;

    sr_backbuffer_t* texture = sr_pixmap_create(16, 16, NULL, a, a);
    for (int32_t y = 0; y < 16; ++y)
    {
        for (int32_t x = 0; x < 16; ++x) { ((sr_pixel_t*)sr_backbuffer_row(texture, y))[x] = sr_pack_pixel((uint8_t)(x * 16), (uint8_t)(y * 16), (uint8_t)((x ^ y) * 16)); }
    }
    sr_3d_material_t replacements[REPLACEMENTS] = {
        { .emissive = { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 }, .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .diffuse_map = texture, .texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V, .texcoord_offset = { SR_FIXED_1 / 3, SR_FIXED_1 / 5 } },
        { .emissive = { 0, SR_FIXED_1, SR_FIXED_1 }, .transparency = SR_FIXED_1 / 2 },
        { .emissive = { SR_FIXED_1, 0, SR_FIXED_1 }, .depth_offset_units = -SR_FIXED_1 },
        { .diffuse = { SR_FIXED_1, 0, 0 }, .specular = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shininess = SR_INT32_TO_FIXED(9), .shading = SR_3D_SHADE_FLAT },
        { .emissive = { SR_FIXED_1, SR_FIXED_1, 0 }, .culling = SR_3D_CULL_FRONT },
    };
    const sr_3d_material_t over = { .emissive = { SR_FIXED_1 / 2, SR_FIXED_1 / 3, 0 } };

    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    parted_t p;
    memset(&p, 0, sizeof(p));
    p.z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    p.camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    p.camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_perspective_init(&p.camera.projection, SR_INT32_TO_FIXED(45), SR_FIXED_DIV(p.camera.half_width, p.camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(20));
    sr_3d_transform_identity(&p.camera.transform);
    sr_3d_transform_translate(&p.camera.transform, 0, 0, SR_INT32_TO_FIXED(4));
    memset(&p.lighting, 0, sizeof(p.lighting));
    sr_3d_transform_identity(&p.lighting.lights[0].transform);
    p.lighting.lights[0].color.r = p.lighting.lights[0].color.g = p.lighting.lights[0].color.b = SR_FIXED_1;
    place_mesh(&p.cube, &cube_mesh, NULL, SR_FLOAT_TO_FIXED(0.5f), 0, SR_FLOAT_TO_FIXED(-1.0f), SR_FLOAT_TO_FIXED(1.6f));
    place_mesh(&p.parts[0], &mesh, NULL, 0, SR_FLOAT_TO_FIXED(-0.6f), 0, SR_FLOAT_TO_FIXED(1.3f));

    const struct
    {
        const char* what;
        uint32_t submeshes;
        sr_fixed_t fade;
        const sr_3d_material_t* material;
    } cases[] = {
        { "all", 0, 0, NULL },
        { "some submeshes", 0x3a5c96f1u, 0, NULL },
        { "faded", 0, SR_FIXED_1 / 3, NULL },
        { "one material over them", 0, 0, &over },
    };
    const struct
    {
        const char* what;
        bool display;
        uint16_t band_rows;
        bool threads;
        bool as_is;                         // Another display has the list that meshes are prepared into.
    } ways[] = {
        { "a pixmap", false, 0, false, false },
        { "a pixmap on threads", false, 0, true, false },
        { "a display", true, 0, false, false },
        { "a display on threads", true, 0, true, false },
        { "a display of 8 bands", true, 8, false, false },
        { "a display of 8 bands on threads", true, 8, true, false },
        { "a display of 8 bands, as they are", true, 8, false, true },
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(*cases); ++c)
    {
        for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i)
        {
            replaced_submeshes[i] = submeshes[i];
            if (submeshes[i].material != NULL && i % 3 != 0) { replaced_submeshes[i].material = &replacements[i % REPLACEMENTS]; }
        }
        p.parts[0].fade = cases[c].fade;
        p.parts[0].submeshes = cases[c].submeshes;
        for (int32_t k = 0; k < 2; ++k)
        {
            // The mesh as it is, then with the materials its own.
            sr_3d_clear(pixmap, p.z_buffer, SR_PIXEL_BLACK);
            sr_3d_draw_mesh(pixmap, p.z_buffer, &p.camera, &p.lighting, p.cube.mesh, NULL, &p.cube.model, .run = &sr_run_serial);
            sr_3d_draw_mesh(pixmap, p.z_buffer, &p.camera, &p.lighting, k == 0 ? &mesh : &replaced_mesh, NULL, &p.parts[0].model, .run = &sr_run_serial,
                .material = cases[c].material, .fade = cases[c].fade, .submeshes = cases[c].submeshes);
            sr_pixel_t* pixels = k == 0 ? plain : expected;
            for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(pixels + row * WIDTH, sr_backbuffer_row(pixmap, row), sizeof(sr_pixel_t) * WIDTH); }
        }
        if ((memcmp(plain, expected, sizeof(expected)) == 0) != (cases[c].material != NULL))
        {
            fprintf(stderr, "materials, %s: the mesh's own materials' pixels, or not with one over them\n", cases[c].what);
            check.failed = true;
        }
        for (size_t w = 0; w < sizeof(ways) / sizeof(*ways); ++w)
        {
            bool same;
            if (ways[w].display)
            {
                sr_display_t* display = sr_display_create(WIDTH, HEIGHT, ways[w].band_rows, a, NULL, &send, NULL, a);
                if (ways[w].threads) { display->run = &platform_run_parallel; }
                sr_display_t* other = NULL;
                sr_3d_z_buffer_t* other_depth = NULL;
                if (ways[w].as_is)
                {
                    other = sr_display_create(WIDTH, HEIGHT / 2, 8, a, NULL, &send, NULL, a);
                    other_depth = sr_3d_z_buffer_create(WIDTH, HEIGHT / 2, a);
                    sr_3d_draw_mesh(other->backbuffer, other_depth, &p.camera, &p.lighting, p.cube.mesh, NULL, &p.cube.model);
                    sr_fill_rect(other->backbuffer, SR_CLIP_CHECKED_NONE, 0, 0, 1, 1, SR_PIXEL_WHITE);
                }
                draw_replaced(&p, display->backbuffer, replacements, cases[c].material, 0);
                sr_display_present(display);
                same = ways[w].as_is || same_pixels(NULL, expected, WIDTH, HEIGHT);
                if (ways[w].as_is)
                {
                    // Drawn as they are, meshes take no depth offset: against the mesh that has the materials.
                    static sr_pixel_t drawn[HEIGHT * WIDTH];
                    for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(drawn + row * WIDTH, &screen[row * CAPTURE_MAX_WIDTH], sizeof(sr_pixel_t) * WIDTH); }
                    sr_3d_clear(display->backbuffer, p.z_buffer, SR_PIXEL_BLACK);
                    sr_3d_draw_mesh(display->backbuffer, p.z_buffer, &p.camera, &p.lighting, p.cube.mesh, NULL, &p.cube.model);
                    sr_3d_draw_mesh(display->backbuffer, p.z_buffer, &p.camera, &p.lighting, &replaced_mesh, NULL, &p.parts[0].model,
                        .material = cases[c].material, .fade = cases[c].fade, .submeshes = cases[c].submeshes);
                    sr_display_present(display);
                    same = same_pixels(NULL, drawn, WIDTH, HEIGHT);
                    sr_display_present(other);
                    sr_3d_z_buffer_destroy(other_depth);
                    sr_display_destroy(other);
                }
                sr_display_destroy(display);
            }
            else
            {
                draw_replaced(&p, pixmap, replacements, cases[c].material, ways[w].threads ? &platform_run_parallel : &sr_run_serial);
                same = same_pixels(pixmap, expected, WIDTH, HEIGHT);
            }
            if (!same)
            {
                fprintf(stderr, "materials, %s, %s: not the pixels expected\n", cases[c].what, ways[w].what);
                check.failed = true;
            }
        }
    }

    // Into a banded display, each of the materials' values three frames, the third of which skips
    // every band.
    p.parts[0].fade = 0;
    p.parts[0].submeshes = 0;
    sr_display_t* display = sr_display_create(WIDTH, HEIGHT, 8, a, NULL, &send, NULL, a);
    for (int32_t f = 0; f < 12; ++f)
    {
        if (f == 3) { replacements[0].texcoord_offset[0] += SR_FIXED_1 / 2; }
        if (f == 6) { replacements[1].transparency = SR_FIXED_1 / 4; }
        if (f == 9) { replacements[2].emissive.r = SR_FIXED_1 / 4; }
        draw_replaced(&p, pixmap, replacements, NULL, &sr_run_serial);
        for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(expected + row * WIDTH, sr_backbuffer_row(pixmap, row), sizeof(sr_pixel_t) * WIDTH); }
        draw_replaced(&p, display->backbuffer, replacements, NULL, 0);
        const uint32_t sends = present_counting_sends(display);
        if (!same_pixels(NULL, expected, WIDTH, HEIGHT) || (f % 3 == 0 && sends == 0))
        {
            fprintf(stderr, "materials, a banded display, frame %d: %u bands sent, or not the pixels expected\n", (int)f, (unsigned)sends);
            check.failed = true;
        }
        if (f % 3 == 2) { expect_sends("the same materials again", sends, 0); }
    }

    // The mesh small in the bottom bands, lit another way and so a batch of its own, drawn first:
    // from the fifth frame on, with materials in every other one, so that the larger one's copy
    // moves, and only the small one's bands are drawn again.
    sr_3d_lighting_t dim = p.lighting;
    dim.lights[0].color.r = SR_FIXED_1 / 2;
    sr_3d_mesh_instance_t small;
    memset(&small, 0, sizeof(small));
    place_mesh(&small, &mesh, NULL, SR_FLOAT_TO_FIXED(-1.9f), SR_FLOAT_TO_FIXED(-1.4f), 0, SR_FLOAT_TO_FIXED(0.15f));
    const sr_3d_material_t* mesh_materials[PARTED_SUBMESHES] = { NULL };
    for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i) { mesh_materials[i] = i % 3 == 0 ? NULL : &replacements[i % REPLACEMENTS]; }
    for (int32_t f = 0; f < 10; ++f)
    {
        const sr_3d_material_t* small_materials[PARTED_SUBMESHES] = { NULL };
        small_materials[1] = f >= 4 && f % 2 == 0 ? &over : NULL;
        for (int32_t k = 0; k < 2; ++k)
        {
            sr_backbuffer_t* backbuffer = k == 0 ? pixmap : display->backbuffer;
            sr_3d_clear(backbuffer, p.z_buffer, SR_PIXEL_BLACK);
            sr_3d_draw_mesh(backbuffer, p.z_buffer, &p.camera, &dim, small.mesh, NULL, &small.model, .materials = small_materials);
            sr_3d_draw_mesh(backbuffer, p.z_buffer, &p.camera, &p.lighting, &mesh, NULL, &p.parts[0].model, .materials = mesh_materials);
        }
        const uint32_t sends = present_counting_sends(display);
        for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(expected + row * WIDTH, sr_backbuffer_row(pixmap, row), sizeof(sr_pixel_t) * WIDTH); }
        if (!same_pixels(NULL, expected, WIDTH, HEIGHT) || (f >= 4 && (sends == 0 || sends > 2)))
        {
            fprintf(stderr, "materials, copies that move, frame %d: %u bands sent, or not the pixels expected\n", (int)f, (unsigned)sends);
            check.failed = true;
        }
    }
    sr_display_destroy(display);

    // More copies in a frame than there is memory for: the rest are drawn without. Opaque ones,
    // so that drawing them again changes nothing, and without the depth offset that only
    // prepared meshes take.
    replacements[1].transparency = 0;
    replacements[2].depth_offset_units = 0;
    draw_replaced(&p, pixmap, replacements, NULL, &sr_run_serial);
    for (int32_t row = 0; row < HEIGHT; ++row) { memcpy(expected + row * WIDTH, sr_backbuffer_row(pixmap, row), sizeof(sr_pixel_t) * WIDTH); }
    for (uint16_t band_rows = 0; band_rows <= 8; band_rows = (uint16_t)(band_rows + 8))
    {
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        display = sr_display_create(WIDTH, HEIGHT, band_rows, failing_allocator, NULL, &send, NULL, failing_allocator);
        const sr_3d_material_t* materials[PARTED_SUBMESHES] = { NULL };
        for (uint32_t i = 0; i < PARTED_SUBMESHES; ++i) { materials[i] = i % 3 == 0 ? NULL : &replacements[i % REPLACEMENTS]; }
        sr_3d_clear(display->backbuffer, p.z_buffer, SR_PIXEL_BLACK);
        sr_3d_draw_mesh(display->backbuffer, p.z_buffer, &p.camera, &p.lighting, p.cube.mesh, NULL, &p.cube.model);
        const int32_t refused = failing.refused;
        for (int32_t i = 0; i < 24; ++i)
        {
            // The first allocation of each draw, the copy's if it needs one; whole-frame, every one.
            failing.countdown = 0;
            failing.exhausted = band_rows == 0;
            sr_3d_draw_mesh(display->backbuffer, p.z_buffer, &p.camera, &p.lighting, &mesh, NULL, &p.parts[0].model, .materials = materials);
        }
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        sr_display_present(display);
        if (failing.refused == refused || !same_pixels(NULL, expected, WIDTH, HEIGHT))
        {
            fprintf(stderr, "materials, copies refused, bands of %d rows: %d allocations refused, or not the pixels expected\n", (int)band_rows, (int)(failing.refused - refused));
            check.failed = true;
        }
        sr_display_destroy(display);
    }
    sr_3d_z_buffer_destroy(p.z_buffer);
    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(texture);
}

// An asset pack's mesh of as many submeshes as one can have loads, and one of more doesn't. The
// writer asserts it, so the mesh of more is made from the pack's bytes: the first submesh's record
// repeated after everything else, the pack's size (at 8) raised, and the mesh's record changed to
// count them (at 50) and point to them (at 60).
static void check_asset_submeshes(sr_allocator_t a)
{
    enum { RECORD_SIZE = 20, REPEATS = SR_3D_MESH_MAX_SUBMESHES + 1 };
    static sr_3d_submesh_t submeshes[PARTED_SUBMESHES];
    sr_3d_mesh_t mesh;
    part_mesh(&mesh, submeshes);
    const sr_assets_entry_t entry = { SR_ASSETS_TYPE_MESH, "mesh", &mesh };
    void* pack = NULL;
    uint32_t size = 0;
    bool right = sr_assets_write(&entry, 1, a, &pack, &size);
    if (right)
    {
        const uint32_t records = (size + 3u) & ~3u;
        const uint32_t longer_size = records + REPEATS * RECORD_SIZE;
        uint8_t* bytes = (uint8_t*)a.allocate(a.data, longer_size);
        memset(bytes, 0, longer_size);
        memcpy(bytes, pack, size);
        uint32_t sections;
        uint32_t record;
        uint32_t first;
        uint32_t header_size;
        memcpy(&header_size, bytes + 8, sizeof(header_size));
        memcpy(&sections, bytes + 16, sizeof(sections));
        memcpy(&record, bytes + sections + 20 * SR_ASSETS_TYPE_MESH + 8, sizeof(record));
        memcpy(&first, bytes + record + 60, sizeof(first));
        right = header_size == size;
        memcpy(bytes + 8, &longer_size, sizeof(longer_size));
        for (uint32_t i = 0; i < REPEATS; ++i) { memcpy(bytes + records + i * RECORD_SIZE, bytes + first, RECORD_SIZE); }
        memcpy(bytes + record + 60, &records, sizeof(records));
        for (uint16_t count = SR_3D_MESH_MAX_SUBMESHES; count <= REPEATS; ++count)
        {
            memcpy(bytes + record + 50, &count, sizeof(count));
            sr_assets_t* assets = sr_assets_load(bytes, longer_size, a);
            right = right && (assets != NULL) == (count <= SR_3D_MESH_MAX_SUBMESHES);
            sr_assets_unload(assets);
        }
        a.free(a.data, bytes);
        a.free(a.data, pack);
    }
    if (!right)
    {
        fprintf(stderr, "an asset pack: a mesh of %d submeshes didn't load, or one of more did\n", SR_3D_MESH_MAX_SUBMESHES);
        check.failed = true;
    }
}

static void expect_mipmaps(bool right, const char* what)
{
    if (right) { return; }
    fprintf(stderr, "mipmaps: %s\n", what);
    check.failed = true;
}

// A mipmapped pixmap's levels are where they are documented to be, and sr_pixmap_update_mipmaps
// averages into them, whatever the image is.
static void check_mipmaps(sr_allocator_t a)
{
    // 8 by 2, then 4 by 1, 2 by 1 and 1 by 1, on the caller's pixels, with one more to see past them.
    sr_pixel_t pixels[16 + 4 + 2 + 1 + 1];
    for (uint32_t i = 0; i < 24; ++i) { pixels[i] = SR_PIXEL_BLACK; }
    pixels[23] = SR_PIXEL_RED;
    // Of each 4 texels, white: 4, 2, 0 and 1.
    static const uint8_t white[] = { 0, 1, 8, 9, 2, 11, 6 };
    for (uint32_t i = 0; i < sizeof(white); ++i) { pixels[white[i]] = SR_PIXEL_WHITE; }
    sr_backbuffer_t* image = sr_pixmap_create(8, 2, (uint8_t*)pixels, a, a, .mipmapped = true);
    const uint32_t version = image->version;
    sr_pixmap_update_mipmaps(image);
    expect_mipmaps(image->mipmaps_count == 3, "8 by 2 doesn't have 3 levels");
    expect_mipmaps(image->version != version, "updating them doesn't change the version");
    expect_mipmaps(pixels[23] == SR_PIXEL_RED, "updating them writes past the last");
    static const uint16_t sizes[4][2] = { { 8, 2 }, { 4, 1 }, { 2, 1 }, { 1, 1 } };
    static const uint32_t offsets[4] = { 0, 16, 20, 22 };
    for (uint8_t i = 0; i < 4; ++i)
    {
        const sr_backbuffer_t level = sr_pixmap_mipmap(image, i);
        expect_mipmaps(level.width == sizes[i][0] && level.height == sizes[i][1] && level.buffer == (uint8_t*)(pixels + offsets[i]) && level.pitch == level.width * sizeof(sr_pixel_t) &&
            level.scissor_x1 == level.width - 1 && level.scissor_y1 == level.height - 1 && level.mipmaps_count == 0, "a level isn't the size it should be, or where it should be");
    }
    // In each channel's own steps: 31 and 63, or 255. Halves go to the even step.
    const uint32_t full[3] = { (1u << sr_pixel_size_r) - 1u, (1u << sr_pixel_size_g) - 1u, (1u << sr_pixel_size_b) - 1u };
    static const uint32_t quarters[4] = { 4, 2, 0, 1 };
    for (uint32_t i = 0; i < 4; ++i)
    {
        const uint32_t color = (uint32_t)SR_PIXEL_FIX_BYTE_ORDER(pixels[16 + i]);
        const uint32_t got[3] = { (color & sr_pixel_mask_r) >> sr_pixel_shift_r, (color & sr_pixel_mask_g) >> sr_pixel_shift_g, (color & sr_pixel_mask_b) >> sr_pixel_shift_b };
        for (uint32_t k = 0; k < 3; ++k)
        {
            const uint32_t sum = full[k] * quarters[i];
            const uint32_t half_even = (sum >> 2) + ((sum & 3u) == 3u || ((sum & 3u) == 2u && ((sum >> 2) & 1u) != 0) ? 1u : 0u);
            expect_mipmaps(got[k] == half_even, "a texel isn't the average of the 4 that it covers");
        }
    }
    sr_backbuffer_destroy(image);

    // One colour stays that colour at every level, in a square image and in a row and a column.
    static const uint16_t shapes[4][2] = { { 16, 16 }, { 16, 1 }, { 1, 16 }, { 1, 1 } };
    for (uint32_t i = 0; i < 4; ++i)
    {
        image = sr_pixmap_create(shapes[i][0], shapes[i][1], NULL, a, a, .mipmapped = true);
        const sr_pixel_t color = sr_pack_pixel(200, 100, 48);
        sr_clear(image, color);
        sr_pixmap_update_mipmaps(image);
        expect_mipmaps(image->mipmaps_count == (i < 3 ? 4 : 0), "a row's, a column's or a pixel's levels are miscounted");
        const sr_backbuffer_t last = sr_pixmap_mipmap(image, image->mipmaps_count);
        expect_mipmaps(last.width == 1 && last.height == 1 && *(const sr_pixel_t*)last.buffer == color, "one colour's average is another");
        sr_backbuffer_destroy(image);
    }

    // Keyed: 1, 2, 3 and 4 keys of 4 texels. The first two leave the others' average.
    image = sr_pixmap_create(8, 2, NULL, a, a, .mipmapped = true);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    sr_clear(image, SR_PIXEL_GREEN);
    sr_pixel_t* rows[2] = { (sr_pixel_t*)sr_backbuffer_row(image, 0), (sr_pixel_t*)sr_backbuffer_row(image, 1) };
    rows[0][0] = rows[0][2] = rows[1][3] = rows[0][4] = rows[0][5] = rows[1][4] = image->key;
    rows[0][6] = rows[0][7] = rows[1][6] = rows[1][7] = image->key;
    sr_pixmap_update_mipmaps(image);
    const sr_backbuffer_t keyed = sr_pixmap_mipmap(image, 1);
    const sr_pixel_t* texels = (const sr_pixel_t*)keyed.buffer;
    expect_mipmaps(texels[0] == SR_PIXEL_GREEN && texels[1] == SR_PIXEL_GREEN && texels[2] == image->key && texels[3] == image->key, "a keyed image's texels aren't cut out where most of those they cover are");
    // Red and blue average to half magenta: with that as the key, nothing is cut out.
    image->key = SR_PIXEL_GREEN;
    for (uint32_t i = 0; i < 8; ++i) { rows[0][i] = SR_PIXEL_RED; rows[1][i] = SR_PIXEL_BLUE; }
    sr_pixmap_update_mipmaps(image);
    image->key = texels[0];
    sr_pixmap_update_mipmaps(image);
    expect_mipmaps(texels[0] != image->key, "an average that is the key is cut out");
    sr_backbuffer_destroy(image);

    // Alpha: premultiplied, so a clear texel darkens nothing. 2 by 2 and its 1 by 1.
    sr_alpha_texel_t alpha_texels[5] = { sr_alpha_texel(248, 0, 0, 255), sr_alpha_texel(248, 0, 0, 255), 0, 0, 0 };
    sr_backbuffer_t alpha = { .buffer = (uint8_t*)alpha_texels, .width = 2, .height = 2, .pitch = 2 * sizeof(sr_alpha_texel_t),
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external), .mipmaps_count = 1 };
    sr_pixmap_update_mipmaps(&alpha);
    uint8_t r, g, b;
    sr_unpack_pixel((sr_pixel_t)alpha_texels[4], &r, &g, &b);
    expect_mipmaps(SR_ALPHA_TEXEL_ALPHA(alpha_texels[4]) == 128 && r >= 120 && r <= 128 && g == 0 && b == 0, "an alpha texel's average is wrong");
}

// Draws a square that fills a 64 by 64 target, its texture (each level one colour) repeated as given,
// and checks which level its pixels show: the one whose texels are the nearest to a pixel's size.
// Through each projection, with and without perspective correction, at once and through a display's
// list, for each kind of texture.
static void check_mipmap_levels(sr_allocator_t a)
{
    static const int16_t positions[12] = { -16384, 16384, 0, -16384, -16384, 0, 16384, 16384, 0, 16384, -16384, 0 };
    static const uint16_t texcoords[8] = { 0, 0, 0, 65535, 65535, 0, 65535, 65535 };
    const sr_3d_mesh_t mesh = { .positions = positions, .vertices_count = 4, .positions_range_log2 = 3, .texcoords0 = texcoords, .color = { 255, 255, 255, 255 },
        .submeshes = &quad_submesh, .submeshes_count = 1 };
    // Texels a pixel along each axis of a 64 by 64 texture, and the level: log2 of their product's
    // square root, to the nearest.
    static const struct { sr_fixed_t u; sr_fixed_t v; uint8_t level; } cases[] =
    {
        { SR_FIXED_1 / 2, SR_FIXED_1 / 2, 0 }, { SR_FIXED_1, SR_FIXED_1, 0 }, { SR_FLOAT_TO_FIXED(1.35f), SR_FLOAT_TO_FIXED(1.35f), 0 },
        { SR_FLOAT_TO_FIXED(1.48f), SR_FLOAT_TO_FIXED(1.48f), 1 }, { SR_FIXED_1 * 2, SR_FIXED_1 * 2, 1 }, { SR_FIXED_1 * 4, SR_FIXED_1, 1 }, { -SR_FIXED_1 * 4, SR_FIXED_1 * 4, 2 },
        { SR_FIXED_1 * 8, SR_FIXED_1 * 8, 3 }, { SR_FIXED_1 * 32, SR_FIXED_1 * 32, 5 }, { SR_FIXED_1 * 64, SR_FIXED_1 * 64, 6 }, { SR_FIXED_1 * 200, SR_FIXED_1 * 200, 6 },
    };
    const sr_pixel_t colors[7] = { SR_PIXEL_RED, SR_PIXEL_GREEN, SR_PIXEL_BLUE, SR_PIXEL_YELLOW, SR_PIXEL_CYAN, SR_PIXEL_WHITE, sr_pack_pixel(128, 128, 0) };
    // A texture twice as wide, repeated half as often across, has the same texels.
    sr_backbuffer_t* images[2] = { sr_pixmap_create(64, 64, NULL, a, a, .mipmapped = true), sr_pixmap_create(128, 64, NULL, a, a, .mipmapped = true) };
    static sr_alpha_texel_t alpha_texels[64 * 64 + 32 * 32 + 16 * 16 + 8 * 8 + 4 * 4 + 2 * 2 + 1];
    sr_backbuffer_t alpha = { .buffer = (uint8_t*)alpha_texels, .width = 64, .height = 64, .pitch = 64 * sizeof(sr_alpha_texel_t),
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external), .mipmaps_count = 6 };
    sr_backbuffer_identify(&alpha);
    for (uint8_t i = 0; i <= 6; ++i)
    {
        for (uint32_t k = 0; k < 2; ++k)
        {
            sr_backbuffer_t level = sr_pixmap_mipmap(images[k], i);
            sr_clear(&level, colors[i]);
        }
        const sr_backbuffer_t level = sr_pixmap_mipmap(&alpha, i);
        for (uint32_t t = 0; t < (uint32_t)level.width * level.height; ++t) { ((sr_alpha_texel_t*)(void*)level.buffer)[t] = colors[i] | (sr_alpha_texel_t)255 << SR_ALPHA_TEXEL_SHIFT; }
    }
    sr_backbuffer_t last = sr_pixmap_mipmap(images[1], 7);
    sr_clear(&last, colors[6]);

    sr_backbuffer_t* target = sr_pixmap_create(64, 64, NULL, a, a);
    sr_display_t* display = sr_display_create(64, 64, 16, a, NULL, &send, NULL, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(64, 64, a);
    sr_3d_lighting_t lighting;
    memset(&lighting, 0, sizeof(lighting));
    for (uint32_t k = 0; k < 64; ++k)
    {
        const bool orthographic = (k & 1) != 0;
        const bool listed = (k & 2) != 0;
        const bool affine = (k & 4) != 0;
        const uint32_t kind = k >> 3;       // 0 to 3 as below, then the same not lit (SR_3D_TEXTURE_REPLACE).
        const uint32_t image = kind & 3u;
        // The square is 8 units wide, as is the view at its distance, 4.
        sr_3d_camera_t camera = { .half_width = SR_INT32_TO_FIXED(32), .half_height = SR_INT32_TO_FIXED(32) };
        if (orthographic) { sr_3d_orthographic_init(&camera.projection, SR_INT32_TO_FIXED(8), SR_INT32_TO_FIXED(8), SR_FIXED_1, SR_INT32_TO_FIXED(20)); }
        else { sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(90), SR_FIXED_1, SR_FIXED_1, SR_INT32_TO_FIXED(20)); }
        sr_3d_transform_identity(&camera.transform);
        sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(4));
        sr_3d_transform_t model;
        sr_3d_transform_identity(&model);
        for (uint32_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        {
            // An opaque texture, one twice as wide, keyed (by a colour that isn't there) and alpha.
            images[0]->type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | (image == 2 ? sr_backbuffer_type_keyed : 0));
            const sr_3d_material_t material = { .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shading = (kind & 1) != 0 ? SR_3D_SHADE_FLAT : SR_3D_SHADE_SMOOTH,
                .texture_blend = kind >= 4 ? SR_3D_TEXTURE_REPLACE : SR_3D_TEXTURE_MODULATE, .texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V,
                .perspective = affine ? SR_3D_PERSPECTIVE_AFFINE : SR_3D_PERSPECTIVE_CORRECT, .culling = SR_3D_CULL_NONE,
                .diffuse_map = image == 3 ? &alpha : image == 1 ? images[1] : images[0],
                .texcoord_scale = { image == 1 ? cases[i].u / 2 : cases[i].u, cases[i].v } };
            sr_backbuffer_t* bb = listed ? display->backbuffer : target;
            sr_clear(bb, SR_PIXEL_BLACK);
            sr_3d_z_buffer_clear(z_buffer);
            static const int8_t normals[12] = { 0, 0, 127, 0, 0, 127, 0, 0, 127, 0, 0, 127 };
            sr_3d_mesh_t lit = mesh;
            lit.normals = normals;
            sr_3d_draw_mesh(bb, z_buffer, &camera, &lighting, &lit, NULL, &model, .material = &material);
            if (listed) { sr_display_present(display); }
            uint32_t wrong = 0;
            for (int32_t y = 4; y < 60; ++y)
            {
                for (int32_t x = 4; x < 60; ++x)
                {
                    const sr_pixel_t pixel = listed ? screen[y * CAPTURE_MAX_WIDTH + x] : ((const sr_pixel_t*)sr_backbuffer_row(target, y))[x];
                    // To the channel's top bits: lit and dithered, a colour comes out a step off.
                    uint8_t p[3], q[3];
                    sr_unpack_pixel(pixel, &p[0], &p[1], &p[2]);
                    sr_unpack_pixel(colors[cases[i].level], &q[0], &q[1], &q[2]);
                    for (uint32_t c = 0; c < 3; ++c) { if (abs((int)p[c] - (int)q[c]) > 24) { ++wrong; break; } }
                }
            }
            if (wrong != 0)
            {
                fprintf(stderr, "mipmaps: %s, %s, %s, texture %u%s, case %u: %u pixels aren't from level %u\n", orthographic ? "orthographic" : "perspective", listed ? "banded" : "at once",
                    affine ? "affine" : "corrected", (unsigned)image, kind >= 4 ? " unlit" : "", (unsigned)i, (unsigned)wrong, (unsigned)cases[i].level);
                check.failed = true;
            }
        }
    }
    sr_3d_z_buffer_destroy(z_buffer);
    sr_display_destroy(display);
    sr_backbuffer_destroy(target);
    sr_backbuffer_destroy(images[0]);
    sr_backbuffer_destroy(images[1]);
}

// sr_3d_material_blends: a transparency, an additive material and an alpha pixmap do, a keyed map
// and one that writes no colour don't.
static void check_material_blends(void)
{
    const sr_backbuffer_t alpha_map = { .type = sr_backbuffer_type_alpha };
    const sr_backbuffer_t keyed_map = { .type = sr_backbuffer_type_keyed };
    const struct
    {
        const char* what;
        sr_3d_material_t material;
        bool blends;
    } cases[] = {
        { "opaque", { .compositing = SR_3D_DEPTH_WRITE_OFF }, false },
        { "a transparency", { .transparency = 1 }, true },
        { "additive", { .compositing = SR_3D_BLEND_ADD }, true },
        { "an alpha pixmap", { .diffuse_map = &alpha_map }, true },
        { "a keyed map", { .diffuse_map = &keyed_map }, false },
        { "no colour written", { .transparency = SR_FIXED_1 / 2, .diffuse_map = &alpha_map, .compositing = SR_3D_COLOR_WRITE_OFF | SR_3D_BLEND_ADD }, false },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        if (sr_3d_material_blends(&cases[i].material) == cases[i].blends) { continue; }
        fprintf(stderr, "sr_3d_material_blends, %s: expected %s\n", cases[i].what, cases[i].blends ? "true" : "false");
        check.failed = true;
    }
}

// A frame of check_clear_image: cleared to an image and the staged depth, then a cube drawn over
// it, or with no cube, the clear alone. With reference, the image is drawn by sr_draw_image after
// a plain clear.
static void draw_clear_image(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const staged_scene_t* s, sr_backbuffer_t* image, const sr_3d_z_buffer_t* depth, bool cube, bool reference)
{
    const sr_pixel_t color = sr_pack_pixel(30, 34, 46);
    if (reference)
    {
        sr_3d_clear(backbuffer, z_buffer, color, .depth = depth);
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, 0, 0, (int16_t)backbuffer->width, (int16_t)backbuffer->height, image, 0);
    }
    else
    {
        sr_3d_clear(backbuffer, z_buffer, color, .image = image, .depth = depth);
    }
    if (cube) { draw_staged_part(list, backbuffer, z_buffer, s, &s->lighting, s->still, 1, NULL, 0, list != NULL ? &sr_run_serial : 0); }
}

// sr_3d_clear to an image of another size than the backbuffer's gives the pixels of
// sr_draw_image after a plain clear, smaller and larger than the backbuffer, opaque, keyed and
// alpha, whole and from within its own scissor, with a staged depth of the z-buffer's size. On a
// pixmap, and into a display whole-frame, on threads and banded, where bands are skipped while
// the image is the same and drawn again when its pixels change or another takes its place. It
// stays deferred past sr_display_wait.
static void check_clear_image(sr_allocator_t a)
{
    enum { WIDTH = 96, HEIGHT = 64, FRAMES = 6, SIZES = 5, KINDS = 3, LEFT = 5, TOP = 4, SCISSOR_WIDTH = WIDTH - 11, SCISSOR_HEIGHT = HEIGHT - 9 };
    static const uint16_t sizes[SIZES][2] = { { 13, 9 }, { 211, 149 }, { 31, 150 }, { WIDTH, 20 }, { 120, HEIGHT } };
    static const char* const kinds[KINDS] = { "opaque", "keyed", "alpha" };
    sr_backbuffer_t* reference = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_3d_z_buffer_t* depth = sr_3d_z_buffer_create(WIDTH, HEIGHT, a);
    sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 3);
    sr_scissor(reference, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);
    sr_scissor(pixmap, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);

    staged_scene_t s;
    memset(&s, 0, sizeof(s));
    s.camera.half_width = SR_INT32_TO_FIXED(WIDTH / 2);
    s.camera.half_height = SR_INT32_TO_FIXED(HEIGHT / 2);
    sr_3d_perspective_init(&s.camera.projection, SR_INT32_TO_FIXED(55), SR_FIXED_DIV(s.camera.half_width, s.camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(40));
    sr_3d_transform_identity(&s.camera.transform);
    sr_3d_transform_translate(&s.camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    memset(&s.lighting, 0, sizeof(s.lighting));
    sr_3d_transform_identity(&s.lighting.lights[0].transform);
    s.lighting.lights[0].color.r = s.lighting.lights[0].color.g = s.lighting.lights[0].color.b = SR_FIXED_1;
    place_mesh(&s.still[0], &cube_mesh, NULL, 0, 0, 0, SR_INT32_TO_FIXED(1));
    // In the staged depth alone, before part of the cube.
    place_mesh(&s.hidden, &cube_mesh, NULL, SR_FIXED_1 / 2, 0, SR_INT32_TO_FIXED(1), SR_FIXED_1 / 2);
    sr_3d_z_buffer_clear(depth);
    draw_staged_part(list, NULL, depth, &s, NULL, &s.hidden, 1, NULL, 0, &sr_run_serial);

    const uint16_t band_rows[4] = { 0, 0, 0, 16 };
    for (int32_t test = 0; test < SIZES * KINDS * 2; ++test)
    {
        const int32_t kind = test / 2 % KINDS;
        const uint16_t* size = sizes[test / 2 / KINDS];
        const int32_t width = size[0];
        const int32_t height = size[1];
        // Two images, the second taking the first's place in the fourth frame.
        sr_backbuffer_t* images[2];
        sr_alpha_texel_t* texels = (sr_alpha_texel_t*)calloc((size_t)(width * height), sizeof(sr_alpha_texel_t));
        sr_backbuffer_t alpha_image = { .buffer = (uint8_t*)texels, .width = size[0], .height = size[1], .pitch = (int32_t)(width * (int32_t)sizeof(sr_alpha_texel_t)),
            .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
        for (int32_t i = 0; i < 2; ++i)
        {
            images[i] = sr_pixmap_create(size[0], size[1], NULL, a, a);
            if (kind == 1) { images[i]->type = (sr_backbuffer_type_t)(images[i]->type | sr_backbuffer_type_keyed); }
            for (int32_t y = 0; y < height; ++y)
            {
                for (int32_t x = 0; x < width; ++x)
                {
                    const uint8_t r = (uint8_t)(x * 37 + i * 90);
                    const uint8_t g = (uint8_t)(y * 29);
                    ((sr_pixel_t*)sr_backbuffer_row(images[i], y))[x] = kind == 1 && (x + 2 * y) % 3 == 0 ? images[i]->key : sr_pack_pixel(r, g, 90);
                    texels[y * width + x] = sr_alpha_texel(r, g, 90, (uint8_t)(x * 20 + y * 6));
                }
            }
        }
        sr_backbuffer_t* first = kind == 2 ? &alpha_image : images[0];
        sr_scissor_reset(first);
        if (test % 2 != 0) { sr_scissor(first, 2, 1, (int16_t)(width - 5), (int16_t)(height - 3)); }

        for (int32_t way = 0; way < 4; ++way)
        {
            sr_display_t* display = way == 0 ? NULL : sr_display_create(WIDTH, HEIGHT, band_rows[way], a, NULL, &send, NULL, a);
            if (way == 2) { display->run = &platform_run_parallel; }
            sr_backbuffer_t* backbuffer = way == 0 ? pixmap : display->backbuffer;
            sr_scissor(backbuffer, LEFT, TOP, SCISSOR_WIDTH, SCISSOR_HEIGHT);
            for (int32_t f = 0; f < FRAMES; ++f)
            {
                sr_backbuffer_t* image = f < 4 ? first : images[1];
                // Its pixels change before the fourth frame; the last is the clear alone.
                if (f == 3)
                {
                    if (kind == 2) { texels[width * (height / 2) + width / 2] ^= (sr_alpha_texel_t)0xffffffu; ++image->version; }
                    else { sr_fill_rect(image, SR_CLIP_CHECKED_NONE, (int16_t)(width / 2), (int16_t)(height / 2 - way), 3, 1, SR_PIXEL_WHITE); }
                }
                const bool cube = f != FRAMES - 1;
                draw_clear_image(list, reference, z_buffer, &s, image, depth, cube, true);
                draw_clear_image(way == 0 ? list : NULL, backbuffer, z_buffer, &s, image, depth, cube, false);
                uint32_t sends = 0;
                if (display != NULL)
                {
                    sr_display_wait(display);
                    if (display->deferred == NULL)
                    {
                        fprintf(stderr, "clear image: drawn before the frame was\n");
                        check.failed = true;
                    }
                    sends = present_counting_sends(display);
                }
                bool same = true;
                for (int32_t row = TOP; row < TOP + SCISSOR_HEIGHT; ++row)
                {
                    const sr_pixel_t* drawn = display == NULL ? (const sr_pixel_t*)sr_backbuffer_row(pixmap, row) + LEFT : &screen[row * CAPTURE_MAX_WIDTH + LEFT];
                    same = same && memcmp(drawn, (const sr_pixel_t*)sr_backbuffer_row(reference, row) + LEFT, sizeof(sr_pixel_t) * SCISSOR_WIDTH) == 0;
                }
                if (!same)
                {
                    fprintf(stderr, "clear image, %s, %d by %d, scissor %d, way %d, frame %d: other pixels than sr_draw_image\n", kinds[kind], (int)width, (int)height, (int)(test % 2), (int)way, (int)f);
                    check.failed = true;
                }
                // The triangles are hashed once they are the last frame's, so the third frame
                // skips every band. A changed image, or another, covers all of them.
                if (way == 3 && f == 2) { expect_sends("clear image, the same frame again", sends, 0); }
                if (way == 3 && (f == 3 || f == 4)) { expect_sends(f == 3 ? "clear image, its pixels changed" : "clear image, another image", sends, HEIGHT / 16); }
            }
            if (display != NULL) { sr_display_destroy(display); }
        }
        sr_backbuffer_destroy(images[1]);
        sr_backbuffer_destroy(images[0]);
        free(texels);
    }
    sr_3d_triangle_list_destroy(list);
    sr_3d_z_buffer_destroy(depth);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(reference);
}

// Makes an object with each of its allocations failing in turn, until one is made with none
// failing: it comes back NULL having freed what it took, or made, and destroying it frees the
// rest. Create makes it from failing_allocator.
static void check_allocation_failures(const char* what, void* (*create)(void), void (*destroy)(void* object))
{
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = allocation;
        failing.live = 0;
        void* object = create();
        const bool failed = allocation_failed();
        if (object != NULL) { destroy(object); }
        if (failing.live != 0) { fail(what, allocation); }
        if (!failed) { return; }
    }
}

// An allocator that counts its blocks, for its usage: used is the blocks not yet freed, peak
// every block it has allocated.
typedef struct
{
    int32_t allocations;
    int32_t live;
} counted_t;

static void* counted_allocate(sr_handle_t data, size_t size)
{
    counted_t* counted = (counted_t*)data.ptr;
    ++counted->allocations;
    ++counted->live;
    return malloc(size);
}

static void counted_free(sr_handle_t data, void* p)
{
    if (p == NULL) { return; }
    --((counted_t*)data.ptr)->live;
    free(p);
}

static bool counted_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    const counted_t* counted = (const counted_t*)data.ptr;
    usage->size = 0;
    usage->used = (size_t)counted->live;
    usage->largest = 0;
    usage->peak = (size_t)counted->allocations;
    return true;
}

static int32_t waits;

static void count_wait(sr_display_t* display)
{
    SR_UNUSED(display);
    ++waits;
}

// What check_allocation_failures makes and destroys.
static void* create_bitmap(void) { return sr_bitmap_create(40, 30, NULL, failing_allocator, failing_allocator); }
static void* create_pixmap(void) { return sr_pixmap_create(40, 30, NULL, failing_allocator, failing_allocator); }
static void* create_mipmapped_pixmap(void) { return sr_pixmap_create(32, 8, NULL, failing_allocator, failing_allocator, .mipmapped = true); }
static void* create_display(void) { return sr_display_create(64, 48, 0, failing_allocator, NULL, &ignore_send, NULL, failing_allocator); }
static void* create_banded_display(void) { return sr_display_create(64, 48, 16, failing_allocator, NULL, &ignore_send, NULL, failing_allocator); }
static void* create_z_buffer(void) { return sr_3d_z_buffer_create(64, 48, failing_allocator); }
static void* create_particles(void) { return sr_3d_particles_create(&particles_check_emitter, 20, 0, failing_allocator); }
static void* create_triangle_list(void) { return sr_3d_triangle_list_create(failing_allocator, 2); }
static void destroy_backbuffer(void* backbuffer) { sr_backbuffer_destroy((sr_backbuffer_t*)backbuffer); }
static void destroy_display(void* display) { sr_display_destroy((sr_display_t*)display); }
static void destroy_z_buffer(void* z_buffer) { sr_3d_z_buffer_destroy((sr_3d_z_buffer_t*)z_buffer); }
static void destroy_particles(void* particles) { sr_3d_particles_destroy((sr_3d_particles_t*)particles); }
static void destroy_triangle_list(void* list) { sr_3d_triangle_list_destroy((sr_3d_triangle_list_t*)list); }

// Whether an animator's pose is the one expected, as frames and a blend in 1/4096ths.
static void expect_pose(const char* what, const sr_3d_animator_t* animator, uint32_t frame, uint32_t next_frame, sr_fixed_t blend)
{
    sr_3d_pose_t pose;
    sr_3d_animator_pose(animator, &pose);
    if (pose.frame != frame || pose.next_frame != next_frame || pose.blend != blend)
    {
        fprintf(stderr, "sr_3d_animator, %s: frames %u to %u, blend %d; expected %u to %u, %d\n", what,
                (unsigned)pose.frame, (unsigned)pose.next_frame, (int)pose.blend, (unsigned)frame, (unsigned)next_frame, (int)blend);
        check.failed = true;
    }
}

// Whether an animator's step reported what was expected.
static void expect_events(const char* what, uint32_t events, uint32_t expected)
{
    if (events != expected)
    {
        fprintf(stderr, "sr_3d_animator, %s: events %u, expected %u\n", what, (unsigned)events, (unsigned)expected);
        check.failed = true;
    }
}

// Whether an animator's last step passed each of times, as expected (a string of 0s and 1s).
static void expect_passed(const char* what, const sr_3d_animator_t* animator, const sr_fixed_t* times, uint32_t count, const char* expected)
{
    for (uint32_t i = 0; i < count; ++i)
    {
        if (sr_3d_animator_passed(animator, times[i]) != (expected[i] == '1'))
        {
            fprintf(stderr, "sr_3d_animator_passed, %s: time %d, expected %c\n", what, (int)times[i], expected[i]);
            check.failed = true;
        }
    }
}

// Advances an animator a second, in steps of 125 us turned into its units as the apps turn
// them: 0 or 1 a step, the rest carried.
static void second_at_8000_fps(sr_3d_animator_t* animator)
{
    uint32_t left = 0;
    for (uint32_t frame = 0; frame < 8000; ++frame)
    {
        const uint32_t steps = 125u * (uint32_t)SR_FIXED_1 + left;
        left = steps % 1000000u;
        sr_3d_animator_advance(animator, (sr_fixed_t)(steps / 1000000u));
    }
}

// An animator through its cases, on three clips whose times are exact in fixed point: walk, 4 key
// frames at 2 a second, looping (frames 0 to 3); run, 8 at 4 a second, looping (4 to 11); jump,
// at 0, 0.25 and 1 s, not looping (12 to 14). The animator needs only the clips.
static void animator_checks(void)
{
    static const sr_fixed_t jump_times[] = { 0, SR_FIXED_1 / 4, SR_FIXED_1 };
    static const sr_3d_animation_clip_t clips[] = {
        { NULL, SR_INT32_TO_FIXED(2), 0, 4, true },
        { NULL, SR_INT32_TO_FIXED(4), 4, 8, true },
        { jump_times, 0, 12, 3, false },
    };
    enum { WALK, RUN, JUMP };
    const sr_fixed_t half = SR_FIXED_1 / 2;
    const sr_fixed_t quarter = SR_FIXED_1 / 4;
    const sr_fixed_t eighth = SR_FIXED_1 / 8;
    const sr_fixed_t sixteenth = SR_FIXED_1 / 16;

    sr_3d_animator_t a;
    sr_3d_animator_init(&a, clips, 3, WALK);
    expect_pose("init", &a, 0, 1, 0);
    sr_3d_animator_advance(&a, 3 * quarter);
    expect_pose("walk at 0.75 s", &a, 1, 2, half);

    // Synced: walk is nearest its frame 2 of 4, so run starts at its frame 4 of 8, 1 s in, and
    // the blend holds walk's frame 2 meanwhile.
    sr_3d_animator_play(&a, RUN, quarter, SR_3D_PLAY_SYNCED);
    expect_pose("blend into run, start", &a, 2, 8, 0);
    expect_events("blend into run, half way", sr_3d_animator_advance(&a, eighth), 0);
    expect_pose("blend into run, half way", &a, 2, 8, half);
    expect_events("blend into run, end", sr_3d_animator_advance(&a, 3 * sixteenth), SR_3D_ANIMATOR_BLENDED);
    expect_pose("run after the blend, with the step's rest", &a, 8, 9, quarter);
    a.paused = true;
    expect_events("paused", sr_3d_animator_advance(&a, SR_FIXED_1), 0);
    expect_pose("paused", &a, 8, 9, quarter);
    a.paused = false;
    a.speed = half;
    sr_3d_animator_advance(&a, eighth);
    expect_pose("half speed", &a, 8, 9, half);
    // Steps under 1/4096 s add up. A second at 8000 frames a second, 125 us each, turned into
    // seconds as the apps do (0 or 1 unit a frame, the rest carried), is a quarter second at a
    // quarter speed: to 1.375 s, and as long backwards comes back to 1.125 s.
    a.speed = quarter;
    second_at_8000_fps(&a);
    expect_pose("8000 fps at a quarter speed", &a, 9, 10, half);
    a.speed = -quarter;
    second_at_8000_fps(&a);
    expect_pose("8000 fps backwards at a quarter speed", &a, 8, 9, half);
    a.speed = SR_FIXED_1;

    // Once, from the start: jump plays to its last frame and holds it.
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_ONCE);
    expect_pose("jump, start", &a, 12, 13, 0);
    sr_3d_animator_advance(&a, eighth);
    expect_pose("jump at 0.125 s", &a, 12, 13, half);
    if (sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump finished early\n"); check.failed = true; }
    expect_events("jump to its end", sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2)), SR_3D_ANIMATOR_FINISHED);
    expect_pose("jump held at its end", &a, 14, 14, 0);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump didn't finish\n"); check.failed = true; }
    expect_events("jump held", sr_3d_animator_advance(&a, eighth), 0);

    // A looping clip played once ends back on its first frame; played normally, it wraps.
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_ONCE);
    sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2) + half);
    expect_pose("walk once, held at its end", &a, 0, 1, 0);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: walk played once didn't finish\n"); check.failed = true; }
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_FROM_START);
    expect_events("walk wrapping", sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2) + half), SR_3D_ANIMATOR_LOOPED);
    expect_pose("walk wrapped", &a, 1, 2, 0);
    if (a.previous_time != 0 || a.time != half) { fprintf(stderr, "sr_3d_animator: walk's times across its wrap\n"); check.failed = true; }
    expect_events("walk within its cycle", sr_3d_animator_advance(&a, quarter), 0);
    {
        // 0.5 to 0.75 s: after its start, up to and including its end.
        const sr_fixed_t times[] = { 0, half, half + sixteenth, 3 * quarter, 3 * quarter + sixteenth };
        expect_passed("walk 0.5 to 0.75 s", &a, times, 5, "00110");
    }
    sr_3d_animator_seek(&a, SR_FIXED_1 + 3 * quarter);
    expect_events("walk round its end", sr_3d_animator_advance(&a, half), SR_3D_ANIMATOR_LOOPED);
    {
        // 1.75 s round to 0.25 s.
        const sr_fixed_t times[] = { SR_FIXED_1, SR_FIXED_1 + 3 * quarter, SR_FIXED_1 + 7 * eighth, 0, quarter, half };
        expect_passed("walk 1.75 round to 0.25 s", &a, times, 6, "001110");
    }
    a.paused = true;
    sr_3d_animator_advance(&a, quarter);
    {
        const sr_fixed_t times[] = { 0, quarter, half };
        expect_passed("walk paused", &a, times, 3, "000");
    }
    a.paused = false;
    if (sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: a looping walk finished\n"); check.failed = true; }
    sr_3d_animator_seek(&a, -half);
    expect_pose("walk sought to -0.5 s", &a, 3, 0, 0);

    // Backwards, a clip that doesn't loop finishes at its start.
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_FROM_START);
    sr_3d_animator_seek(&a, half);
    a.speed = -SR_FIXED_1;
    sr_3d_animator_advance(&a, quarter);
    expect_pose("jump backwards to 0.25 s", &a, 13, 14, 0);
    {
        // 0.5 back to 0.25 s.
        const sr_fixed_t times[] = { half + sixteenth, half, 3 * eighth, quarter, eighth };
        expect_passed("jump 0.5 back to 0.25 s", &a, times, 5, "00110");
    }
    sr_3d_animator_advance(&a, SR_FIXED_1);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump backwards didn't finish at its start\n"); check.failed = true; }

    // Backwards from the start: from the end, which a looping clip comes round to a cycle later.
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_FROM_START);
    expect_pose("walk backwards, start", &a, 0, 1, 0);
    expect_events("walk backwards to 1.75 s", sr_3d_animator_advance(&a, quarter), 0);
    expect_pose("walk backwards at 1.75 s", &a, 3, 0, half);
    expect_events("walk backwards round its start", sr_3d_animator_advance(&a, SR_FIXED_1 + 3 * quarter), SR_3D_ANIMATOR_LOOPED);
    expect_pose("walk backwards round its start", &a, 0, 1, 0);
    {
        // From 1.75 s, not included, back round its start to 2 s.
        const sr_fixed_t times[] = { SR_FIXED_1 + 7 * eighth, SR_FIXED_1 + 3 * quarter, half, 0, SR_FIXED_1 * 2 };
        expect_passed("walk 1.75 s back round to 2 s", &a, times, 5, "00111");
    }
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_FROM_START);
    expect_pose("jump backwards, start", &a, 14, 14, 0);
    expect_events("jump backwards to 0.25 s", sr_3d_animator_advance(&a, 3 * quarter), 0);
    expect_pose("jump backwards at 0.25 s", &a, 13, 14, 0);
    expect_events("jump backwards to its start", sr_3d_animator_advance(&a, SR_FIXED_1), SR_3D_ANIMATOR_FINISHED);
    expect_pose("jump backwards at its start", &a, 12, 13, 0);
    a.speed = SR_FIXED_1;
}

// Whether blended values are the ones expected, exactly.
static void expect_values(const char* what, const sr_fixed_t* values, const sr_fixed_t* expected, uint32_t count)
{
    if (memcmp(values, expected, count * sizeof(sr_fixed_t)) != 0)
    {
        fprintf(stderr, "sr_3d_linear_interpolate, %s: not the values expected\n", what);
        check.failed = true;
    }
}

// sr_3d_linear_interpolate at its ends, half way, in place, for one value, far apart and for none.
static void blend_checks(void)
{
    const sr_fixed_t a[3] = { 0, SR_FIXED_1, SR_INT32_TO_FIXED(-3) };
    const sr_fixed_t b[3] = { SR_INT32_TO_FIXED(4), -SR_FIXED_1, SR_INT32_TO_FIXED(5) };
    const sr_fixed_t half[3] = { SR_INT32_TO_FIXED(2), 0, SR_FIXED_1 };
    sr_fixed_t result[3];
    sr_3d_linear_interpolate(result, a, b, 0, 3);
    expect_values("at 0", result, a, 3);
    sr_3d_linear_interpolate(result, a, b, SR_FIXED_1, 3);
    expect_values("at 1", result, b, 3);
    sr_3d_linear_interpolate(result, a, b, SR_FIXED_1 / 2, 3);
    expect_values("half way", result, half, 3);

    sr_fixed_t in_place[3] = { a[0], a[1], a[2] };
    sr_3d_linear_interpolate(in_place, in_place, b, SR_FIXED_1 / 2, 3);
    expect_values("in place", in_place, half, 3);

    const sr_fixed_t one_a = SR_FIXED_1, one_b = SR_INT32_TO_FIXED(2), one_quarter = SR_FIXED_1 + SR_FIXED_1 / 4;
    sr_fixed_t one;
    sr_3d_linear_interpolate(&one, &one_a, &one_b, SR_FIXED_1 / 4, 1);
    expect_values("one value", &one, &one_quarter, 1);

    // Further apart than sr_fixed_t holds: half way is the middle.
    const sr_fixed_t far_a = SR_INT32_TO_FIXED(-400000), far_b = SR_INT32_TO_FIXED(400000), middle = 0;
    sr_fixed_t far;
    sr_3d_linear_interpolate(&far, &far_a, &far_b, SR_FIXED_1 / 2, 1);
    expect_values("far apart", &far, &middle, 1);

    sr_fixed_t untouched = one_a;
    sr_3d_linear_interpolate(&untouched, &one_b, &one_b, SR_FIXED_1, 0);
    expect_values("none", &untouched, &one_a, 1);
}

// Copies of a mesh's submeshes and materials, the materials turning depth testing and writing
// off, and the mesh drawing them.
enum { UNDEPTHED_MAX_SUBMESHES = 4 };
typedef struct
{
    sr_3d_mesh_t mesh;
    sr_3d_submesh_t submeshes[UNDEPTHED_MAX_SUBMESHES];
    sr_3d_material_t materials[UNDEPTHED_MAX_SUBMESHES];
} undepthed_t;

static void undepth(undepthed_t* copy, const sr_3d_mesh_t* mesh)
{
    assert(mesh->submeshes_count <= UNDEPTHED_MAX_SUBMESHES);
    copy->mesh = *mesh;
    memcpy(copy->submeshes, mesh->submeshes, mesh->submeshes_count * sizeof(*copy->submeshes));
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        if (mesh->submeshes[i].material == NULL) { continue; }
        copy->materials[i] = *mesh->submeshes[i].material;
        copy->materials[i].compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF;
        copy->submeshes[i].material = &copy->materials[i];
    }
    copy->mesh.submeshes = copy->submeshes;
}

// What mesh_checks draws, with what, and into what.
typedef struct
{
    sr_backbuffer_t* target;                // a pixmap
    sr_run_parallel_t target_run;           // what the calls into target run on
    sr_3d_z_buffer_t* z_buffer;
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    sr_3d_mesh_instance_t instances[3];     // cubes in a row
    sr_3d_mesh_instance_t teapots[2];
    sr_3d_mesh_instance_t unbuffered[4];    // the first teapot, then the cubes
    undepthed_t undepthed_teapot;
    undepthed_t undepthed_cube;
    sr_3d_triangle_list_t* pass_lists[2];   // check_depth_clears': a pass each
} meshes_t;

// What the calls into a backbuffer run on: target's, or none for a display's, which has its own.
static sr_run_parallel_t run_for(const meshes_t* m, const sr_backbuffer_t* backbuffer)
{
    return backbuffer == m->target ? m->target_run : (sr_run_parallel_t)NULL;
}

// The two teapots, into target through a list.
static void draw_teapots(const meshes_t* m, sr_3d_triangle_list_t* list)
{
    sr_clear(m->target, SR_PIXEL_BLACK);
    sr_3d_z_buffer_clear(m->z_buffer);
    sr_3d_prepare_meshes(list, m->target, m->z_buffer, &m->camera, &m->lighting, m->teapots, 2, .run = m->target_run);
    sr_3d_draw_triangle_list(list, m->target, .run = m->target_run);
}

// The teapots with 2D between them, then a cube after the z-buffer is cleared.
static void draw_deferred(const meshes_t* m, sr_backbuffer_t* backbuffer)
{
    sr_clear(backbuffer, SR_PIXEL_BLACK);
    sr_3d_z_buffer_clear(m->z_buffer);
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots[0].mesh, &m->teapots[0].pose, &m->teapots[0].model, .run = run_for(m, backbuffer));
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 20, 10, 24, 12, SR_PIXEL_RED);
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots[1].mesh, &m->teapots[1].pose, &m->teapots[1].model, .run = run_for(m, backbuffer));
    sr_3d_z_buffer_clear(m->z_buffer);
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->instances[1].mesh, NULL, &m->instances[1].model, .run = run_for(m, backbuffer));
}

// sr_3d_clear, a teapot and a cube, a display's wait, the other teapot and 2D over them.
static void draw_cleared(const meshes_t* m, sr_backbuffer_t* backbuffer, sr_display_t* display)
{
    sr_3d_clear(backbuffer, m->z_buffer, sr_pack_pixel(30, 34, 46));
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots[0].mesh, &m->teapots[0].pose, &m->teapots[0].model, .run = run_for(m, backbuffer));
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->instances[1].mesh, NULL, &m->instances[1].model, .run = run_for(m, backbuffer));
    if (display != NULL) { sr_display_wait(display); }
    sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots[1].mesh, &m->teapots[1].pose, &m->teapots[1].model, .run = run_for(m, backbuffer));
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 20, 10, 24, 12, SR_PIXEL_RED);
}

// sr_3d_clear, then cubes in fog seen by two cameras, one perspective and one orthographic, and
// lit by two lights, changing from call to call, with a sprite among them. Fog leaves a textured
// material alone, so the cubes are drawn with a plain one.
static void draw_two_cameras(const meshes_t* m, sr_backbuffer_t* backbuffer, const sr_3d_fog_t* fog, const sr_3d_sprite_t* sprite)
{
    sr_3d_camera_t cameras[2] = { m->camera, m->camera };
    sr_3d_orthographic_init(&cameras[1].projection, SR_INT32_TO_FIXED(8), SR_INT32_TO_FIXED(6), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(20));
    sr_3d_transform_translate(&cameras[1].transform, SR_FIXED_1 / 2, SR_FIXED_1, 0);
    sr_3d_lighting_t lightings[2] = { m->lighting, m->lighting };
    lightings[1].lights[0].color.g = SR_FIXED_1 / 4;
    static const sr_3d_material_t material = { .emissive = { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 }, .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
    sr_3d_clear(backbuffer, m->z_buffer, sr_pack_pixel(30, 34, 46));
    for (int32_t i = 0; i < 12; ++i)
    {
        sr_3d_transform_t model = m->instances[i % 3].model;
        sr_3d_transform_translate(&model, 0, SR_INT32_TO_FIXED(i / 3 - 1), 0);
        sr_3d_draw_mesh(backbuffer, m->z_buffer, &cameras[i & 1], &lightings[(i >> 1) & 1], m->instances[i % 3].mesh, NULL, &model, .run = run_for(m, backbuffer), .material = &material, .fog = fog);
        if (i == 6)
        {
            const sr_3d_sprite_instance_t instance = { sprite, { 0, 0, SR_INT32_TO_FIXED(2) }, 0, 0 };
            sr_3d_draw_sprites(backbuffer, m->z_buffer, &cameras[1], &instance, 1, .run = run_for(m, backbuffer));
        }
    }
}

// The unbuffered meshes, or their undepthed copies, with the z-buffer given or none.
static void draw_unbuffered(const meshes_t* m, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* depth, bool undepthed)
{
    sr_3d_clear(backbuffer, depth, sr_pack_pixel(30, 34, 46));
    for (int32_t i = 0; i < 4; ++i)
    {
        const sr_3d_mesh_t* mesh = !undepthed ? m->unbuffered[i].mesh : i == 0 ? &m->undepthed_teapot.mesh : &m->undepthed_cube.mesh;
        sr_3d_draw_mesh(backbuffer, depth, &m->camera, &m->lighting, mesh, &m->unbuffered[i].pose, &m->unbuffered[i].model, .run = run_for(m, backbuffer));
    }
}

// Frames of two passes or more with the z-buffer cleared between them, each later pass behind
// what the one before it drew, so that it shows only if the clear came between them.
enum
{
    PASSES_PLAIN,           // two cameras, where the others have one
    PASSES_LISTS,           // each pass in a triangle list of the caller's
    PASSES_FULL,            // a full clear, in a scissor, and of the whole z-buffer
    PASSES_FULL_TO_STAGED,  // the same, to a staged depth
    PASSES_FULL_FROM_STAGED,// the same, to far where the first starts from a staged depth
    PASSES_STAGED,          // the first starts from a staged depth, which the second mustn't; it tests without writing too
    PASSES_BACKGROUND,      // the clear leads, over 2D and the depth the frame before left
    PASSES_WAITED,          // the clear and a third pass after the wait, then one after a last clear and 2D
    PASSES_SCISSOR,         // the clear, in a scissor, is of the whole z-buffer
    PASSES_COUNT
};

typedef enum { pass_clear_none, pass_clear_z_buffer, pass_clear_deferred } pass_clear_t;

// A full clear in a scissor, or with pass_clear_none of the pixels alone.
static void clear_pass_fully(const meshes_t* m, sr_backbuffer_t* backbuffer, const sr_3d_z_buffer_t* staged, pass_clear_t clear)
{
    const sr_pixel_t color = sr_pack_pixel(90, 40, 20);
    sr_scissor(backbuffer, 4, 6, 34, 36);
    if (clear == pass_clear_none) { sr_clear(backbuffer, color); }
    else { sr_3d_clear(backbuffer, m->z_buffer, color, .depth = staged); }
}

static void clear_between_passes(const meshes_t* m, sr_backbuffer_t* backbuffer, pass_clear_t clear)
{
    if (clear == pass_clear_z_buffer) { sr_3d_z_buffer_clear(m->z_buffer); }
    else if (clear == pass_clear_deferred) { sr_3d_clear(backbuffer, m->z_buffer, 0, .z_buffer_only = true); }
}

// Three cubes in a row across the teapots, pushed back (z under 0) behind what is drawn or not,
// seen from aside of the teapots' camera.
static void draw_cube_pass(const meshes_t* m, sr_backbuffer_t* backbuffer, sr_fixed_t aside, sr_fixed_t y, sr_fixed_t z, const sr_3d_material_t* material)
{
    sr_3d_camera_t camera = m->camera;
    sr_3d_transform_translate(&camera.transform, aside, 0, 0);
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_3d_transform_t model = m->instances[i].model;
        model.t[1] += y;
        model.t[2] += z;
        sr_3d_draw_mesh(backbuffer, m->z_buffer, &camera, &m->lighting, m->instances[i].mesh, NULL, &model, .run = run_for(m, backbuffer), .material = material);
    }
}

static void draw_passes(const meshes_t* m, sr_backbuffer_t* backbuffer, sr_display_t* display, int32_t passes, const sr_3d_z_buffer_t* staged, pass_clear_t clear)
{
    static const sr_3d_material_t unwritten = { .emissive = { SR_FIXED_1, SR_FIXED_1 / 4, 0 }, .compositing = SR_3D_DEPTH_WRITE_OFF };
    static const sr_3d_material_t unseen = { .compositing = SR_3D_COLOR_WRITE_OFF };
    const sr_fixed_t behind = -SR_INT32_TO_FIXED(2);
    if (passes == PASSES_BACKGROUND)
    {
        sr_clear(backbuffer, SR_PIXEL_BLUE);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 8, 8, 40, 30, SR_PIXEL_GREEN);
        clear_between_passes(m, backbuffer, clear);
        draw_cube_pass(m, backbuffer, 0, 0, behind, NULL);
        // Depth nearer than theirs, for the next frame to clear.
        draw_cube_pass(m, backbuffer, 0, 0, 0, &unseen);
        if (display != NULL) { sr_display_wait(display); }
        return;
    }
    if (passes == PASSES_LISTS)
    {
        const sr_run_parallel_t run = run_for(m, backbuffer);
        sr_clear(backbuffer, SR_PIXEL_BLACK);
        sr_3d_z_buffer_clear(m->z_buffer);
        sr_3d_prepare_meshes(m->pass_lists[0], backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots, 2, .run = run);
        sr_3d_draw_triangle_list(m->pass_lists[0], backbuffer, .run = run);
        clear_between_passes(m, backbuffer, clear);
        sr_3d_mesh_instance_t cubes[3];
        for (int32_t i = 0; i < 3; ++i)
        {
            cubes[i] = m->instances[i];
            cubes[i].model.t[2] += behind;
        }
        sr_3d_prepare_meshes(m->pass_lists[1], backbuffer, m->z_buffer, &m->camera, &m->lighting, cubes, 3, .run = run);
        sr_3d_draw_triangle_list(m->pass_lists[1], backbuffer, .run = run);
        return;
    }
    const bool full = passes == PASSES_FULL || passes == PASSES_FULL_TO_STAGED || passes == PASSES_FULL_FROM_STAGED;
    sr_3d_clear(backbuffer, m->z_buffer, sr_pack_pixel(30, 34, 46), .depth = passes == PASSES_STAGED || passes == PASSES_FULL_FROM_STAGED ? staged : NULL);
    if (passes == PASSES_SCISSOR)
    {
        draw_cube_pass(m, backbuffer, 0, 0, 0, NULL);
        sr_scissor(backbuffer, 20, 22, 30, 4);
    }
    for (int32_t i = 0; i < 2; ++i)
    {
        sr_3d_draw_mesh(backbuffer, m->z_buffer, &m->camera, &m->lighting, m->teapots[i].mesh, &m->teapots[i].pose, &m->teapots[i].model, .run = run_for(m, backbuffer));
    }
    if (passes == PASSES_WAITED && display != NULL) { sr_display_wait(display); }
    if (full)
    {
        clear_pass_fully(m, backbuffer, passes == PASSES_FULL_TO_STAGED ? staged : NULL, clear);
        draw_cube_pass(m, backbuffer, 0, 0, behind, NULL);
        if (display != NULL) { sr_display_wait(display); }
        sr_scissor_reset(backbuffer);
        draw_cube_pass(m, backbuffer, 0, SR_FIXED_1 / 2, behind, NULL);
        return;
    }
    clear_between_passes(m, backbuffer, clear);
    draw_cube_pass(m, backbuffer, passes == PASSES_PLAIN ? SR_FIXED_1 / 8 : 0, 0, behind, passes == PASSES_STAGED ? &unwritten : NULL);
    if (passes == PASSES_STAGED) { draw_cube_pass(m, backbuffer, 0, SR_FIXED_1 / 2, behind, NULL); }
    if (passes == PASSES_WAITED)
    {
        clear_between_passes(m, backbuffer, clear);
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 28, 20, 8, 8, SR_PIXEL_RED);
        draw_cube_pass(m, backbuffer, 0, SR_FIXED_1 / 2, 2 * behind, NULL);
    }
    if (passes == PASSES_SCISSOR)
    {
        // The clear is prepared with what is in the scissor.
        if (display != NULL) { sr_display_wait(display); }
        sr_scissor_reset(backbuffer);
        draw_cube_pass(m, backbuffer, 0, SR_FIXED_1 / 4, behind, NULL);
    }
    if ((passes == PASSES_PLAIN || passes == PASSES_STAGED) && display != NULL) { sr_display_wait(display); }
}

// Clearing the z-buffer between passes, with sr_3d_z_buffer_clear, sr_3d_clear's .z_buffer_only or
// a full sr_3d_clear, gives the pixels of the same passes into a pixmap: into a pixmap, and into a
// display whole-frame and banded, on one thread and on several, where a frame like the last sends
// no bands.
static void check_depth_clears(const meshes_t* meshes, sr_allocator_t a)
{
    meshes_t with_lists = *meshes;
    for (int32_t i = 0; i < 2; ++i) { with_lists.pass_lists[i] = sr_3d_triangle_list_create(a, 1); }
    const meshes_t* m = &with_lists;
    sr_backbuffer_t* target = m->target;
    const size_t target_bytes = (size_t)target->pitch * target->height;
    uint8_t* expected = (uint8_t*)malloc(target_bytes * PASSES_COUNT);
    // Nearer than all that is drawn over the middle.
    sr_3d_z_buffer_t* near_depth = sr_3d_z_buffer_create(64, 48, a);
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_3d_transform_t model = m->instances[i].model;
        model.t[2] += SR_INT32_TO_FIXED(2);
        sr_3d_draw_mesh(NULL, near_depth, &m->camera, NULL, m->instances[i].mesh, NULL, &model);
    }
    for (int32_t passes = 0; passes < PASSES_COUNT; ++passes)
    {
        uint8_t* pixels = expected + target_bytes * (size_t)passes;
        draw_passes(m, target, NULL, passes, near_depth, pass_clear_z_buffer);
        memcpy(pixels, target->buffer, target_bytes);
        draw_passes(m, target, NULL, passes, near_depth, pass_clear_deferred);
        if (memcmp(target->buffer, pixels, target_bytes) != 0)
        {
            fprintf(stderr, "sr_3d_clear of the z-buffer alone, passes %d: other pixels than sr_3d_z_buffer_clear's\n", (int)passes);
            check.failed = true;
        }
        draw_passes(m, target, NULL, passes, near_depth, pass_clear_none);
        if (memcmp(target->buffer, pixels, target_bytes) == 0)
        {
            fprintf(stderr, "sr_3d_clear of the z-buffer alone, passes %d: the passes don't overlap\n", (int)passes);
            check.failed = true;
        }
    }
    for (int32_t i = 0; i < 4; ++i)
    {
        const bool banded = i >= 2;
        sr_display_t* display = sr_display_create(64, 48, banded ? 16 : 0, a, NULL, &send, &count_wait, a);
        // How many threads isn't known, then one.
        if ((i & 1) != 0) { display->run = &platform_run_parallel; display->run_threads = i == 3 ? 1 : 0; }
        // A staged depth only has to last until its frames are presented: the background's, after
        // them, clear to far without it.
        sr_3d_z_buffer_t* staged = sr_3d_z_buffer_create(64, 48, a);
        memcpy(staged->cleared, near_depth->cleared, sizeof(uint32_t) * 48);
        memcpy(staged->depth, near_depth->depth, sizeof(sr_3d_depth_t) * 64 * 48);
        for (int32_t passes = 0; passes < PASSES_COUNT; ++passes)
        {
            // A frame is skipped from the one after its triangles are first hashed, which can be
            // the third for a display made where the last one was. A caller's lists are drawn every
            // frame.
            for (int32_t n = 0; n < 8; ++n)
            {
                const int32_t frame = n & 3;
                const pass_clear_t clear = n < 4 ? pass_clear_deferred : pass_clear_z_buffer;
                draw_passes(m, display->backbuffer, display, passes, staged, clear);
                const uint32_t sends = present_counting_sends(display);
                bool same = true;
                for (int32_t row = 0; row < 48; ++row)
                {
                    same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + target_bytes * (size_t)passes + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
                }
                if (!same || (banded && frame == 3 && sends != 0 && passes != PASSES_LISTS))
                {
                    fprintf(stderr, "%s between passes, passes %d into a display, %s, %s, frame %d: %s\n", clear == pass_clear_deferred ? "sr_3d_clear" : "sr_3d_z_buffer_clear", (int)passes, banded ? "banded" : "whole", (i & 1) != 0 ? "on threads" : "on one thread", (int)frame, same ? "bands sent that were the last frame's" : "other pixels than a pixmap's");
                    check.failed = true;
                }
            }
            if (passes == PASSES_STAGED)
            {
                sr_3d_z_buffer_destroy(staged);
                staged = NULL;
            }
        }
        // A frame thrown away, by a resize and then with its display, leaves nothing to clear it in.
        draw_passes(m, display->backbuffer, display, PASSES_PLAIN, NULL, pass_clear_z_buffer);
        sr_display_resize(display, 64, 48);
        sr_3d_z_buffer_clear(m->z_buffer);
        draw_passes(m, display->backbuffer, display, PASSES_PLAIN, NULL, pass_clear_z_buffer);
        sr_display_destroy(display);
        sr_3d_z_buffer_clear(m->z_buffer);
    }
    sr_3d_z_buffer_destroy(near_depth);
    for (int32_t i = 0; i < 2; ++i) { sr_3d_triangle_list_destroy(with_lists.pass_lists[i]); }
    free(expected);
}

// Preparing and drawing meshes when allocations fail, a display deferring them, sr_3d_clear
// before a display's wait, and meshes drawn without a z-buffer.
static void mesh_checks(sr_allocator_t a)
{
    const sr_allocator_t f = failing_allocator;
    meshes_t m;
    // sr_3d_prepare_meshes and drawing the list with each of their allocations failing in turn:
    // they draw what fits, and destroying the list frees everything.
    m.target = sr_pixmap_create(64, 48, NULL, a, a);
    m.z_buffer = sr_3d_z_buffer_create(64, 48, a);
    m.camera.half_width = SR_INT32_TO_FIXED(32);
    m.camera.half_height = SR_INT32_TO_FIXED(24);
    sr_3d_perspective_init(&m.camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(m.camera.half_width, m.camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    sr_3d_transform_identity(&m.camera.transform);
    sr_3d_transform_translate(&m.camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    memset(&m.lighting, 0, sizeof(m.lighting));
    m.lighting.lights[0].color.r = m.lighting.lights[0].color.g = m.lighting.lights[0].color.b = SR_FIXED_1;
    sr_3d_transform_identity(&m.lighting.lights[0].transform);
    for (int32_t i = 0; i < 3; ++i)
    {
        m.instances[i].mesh = &cube_mesh;
        m.instances[i].material = NULL;
        m.instances[i].fog = NULL;
        m.instances[i].fade = 0;
        m.instances[i].submeshes = 0;
        m.instances[i].lighting = NULL;
        sr_3d_placement_t place = { { SR_INT32_TO_FIXED(i - 1), 0, 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&m.instances[i].model, &place);
    }
    // On threads, which the calls into the target name: a pixmap that isn't a display's has none.
    m.target_run = &platform_run_parallel;
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = INT32_MAX;
        failing.live = 0;
        sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(f, 2);
        failing.countdown = allocation;
        sr_3d_z_buffer_clear(m.z_buffer);
        sr_3d_prepare_meshes(list, m.target, m.z_buffer, &m.camera, &m.lighting, m.instances, 3, .run = m.target_run);
        sr_3d_draw_triangle_list(list, m.target, .run = m.target_run);
        const bool failed = allocation_failed();
        sr_3d_triangle_list_destroy(list);
        if (failing.live != 0) { fail("sr_3d_prepare_meshes", allocation); }
        if (!failed) { break; }
    }

    // A list running out, as a heap does: every allocation fails from the allocation'th on,
    // with two teapots big enough that the list's blocks grow while they are prepared, each
    // split across the threads. The prepare draws what fits without asking the allocator
    // again for every triangle, and the next frame, with memory again, draws what a new list
    // does: nothing a failed grow left behind is used.
    for (int32_t i = 0; i < 2; ++i)
    {
        m.teapots[i].mesh = &utah_teapot_mesh;
        m.teapots[i].material = NULL;
        m.teapots[i].fog = NULL;
        m.teapots[i].fade = 0;
        m.teapots[i].submeshes = 0;
        m.teapots[i].lighting = NULL;
        memset(&m.teapots[i].pose, 0, sizeof(m.teapots[i].pose));
        sr_3d_placement_t place = { { SR_INT32_TO_FIXED(i * 2 - 1) * 6 / 5, -SR_FIXED_1 * 4 / 5, 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(40 + 50 * i), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&m.teapots[i].model, &place);
    }
    sr_backbuffer_t* target = m.target;
    const size_t target_bytes = (size_t)target->pitch * target->height;
    uint8_t* expected = (uint8_t*)malloc(target_bytes);
    failing.countdown = INT32_MAX;
    failing.exhausted = false;
    failing.live = 0;
    sr_3d_triangle_list_t* reference = sr_3d_triangle_list_create(f, 2);
    draw_teapots(&m, reference);
    sr_3d_triangle_list_destroy(reference);
    memcpy(expected, target->buffer, target_bytes);
    // What a prepare and draw may ask for after a refusal: the bands' rows, the segments, the
    // jobs, and once for each block of each segment (a teapot's parts each take one).
    const int32_t most_refused = 3 + 5 * 2 * SR_3D_SPLIT_PARTS;
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        failing.live = 0;
        sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(f, 2);
        failing.countdown = allocation;
        failing.exhausted = true;
        failing.refused = 0;
        draw_teapots(&m, list);
        const bool failed = allocation_failed();
        const int32_t refused = failing.refused;
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        if (refused > most_refused)
        {
            fprintf(stderr, "sr_3d_prepare_meshes, out of memory from allocation %d: %d allocations refused, more than the %d a frame can ask for\n", (int)allocation, (int)refused, (int)most_refused);
            check.failed = true;
        }
        draw_teapots(&m, list);
        if (memcmp(target->buffer, expected, target_bytes) != 0)
        {
            fprintf(stderr, "sr_3d_prepare_meshes, out of memory from allocation %d: the next frame draws other pixels than a new list\n", (int)allocation);
            check.failed = true;
        }
        sr_3d_triangle_list_destroy(list);
        if (failing.live != 0) { fail("sr_3d_prepare_meshes, out of memory", allocation); }
        if (!failed) { break; }
    }

    // sr_3d_draw_mesh into a display's backbuffer on threads defers its meshes: with 2D drawn
    // between them and the z-buffer cleared, it draws what a pixmap, which draws them at once,
    // does. Meshes still deferred when the display is resized or destroyed are dropped.
    draw_deferred(&m, target);
    memcpy(expected, target->buffer, target_bytes);
    sr_display_t* deferring = sr_display_create(64, 48, 0, a, NULL, &ignore_send, NULL, a);
    deferring->run = &platform_run_parallel;
    draw_deferred(&m, deferring->backbuffer);
    sr_display_present(deferring);
    if (memcmp(deferring->backbuffer->buffer, expected, target_bytes) != 0)
    {
        fprintf(stderr, "sr_3d_draw_mesh into a display: the meshes it defers draw other pixels than a pixmap's\n");
        check.failed = true;
    }
    sr_3d_draw_mesh(deferring->backbuffer, m.z_buffer, &m.camera, &m.lighting, m.instances[0].mesh, NULL, &m.instances[0].model);
    sr_display_resize(deferring, 80, 60);
    sr_display_resize(deferring, 64, 48);
    sr_3d_draw_mesh(deferring->backbuffer, m.z_buffer, &m.camera, &m.lighting, m.instances[0].mesh, NULL, &m.instances[0].model);
    sr_display_destroy(deferring);
    draw_deferred(&m, target);

    // sr_3d_clear and sr_3d_draw_mesh into a display's backbuffer write no pixels until they are
    // drawn, so they can come before sr_display_wait, which prepares the meshes: a mesh drawn
    // after the wait and 2D over them all come out as a pixmap draws them, whole-frame on one
    // thread and on several, and banded.
    draw_cleared(&m, target, NULL);
    memcpy(expected, target->buffer, target_bytes);
    const uint16_t cleared_band_rows[3] = { 0, 0, 16 };
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_display_t* display = sr_display_create(64, 48, cleared_band_rows[i], a, NULL, &send, &count_wait, a);
        sr_backbuffer_t* bb = display->backbuffer;
        if (i == 1) { display->run = &platform_run_parallel; }
        const char* what = i == 0 ? "on one thread" : i == 1 ? "on threads" : "banded";
        if (bb->buffer != NULL)
        {
            memset(bb->buffer, 0x5a, target_bytes);
            sr_3d_clear(bb, m.z_buffer, SR_PIXEL_BLACK);
            sr_3d_draw_mesh(bb, m.z_buffer, &m.camera, &m.lighting, m.teapots[0].mesh, &m.teapots[0].pose, &m.teapots[0].model);
            bool untouched = true;
            for (size_t b = 0; b < target_bytes; ++b) { untouched = untouched && bb->buffer[b] == 0x5a; }
            if (!untouched)
            {
                fprintf(stderr, "sr_3d_clear and sr_3d_draw_mesh into a display, %s: pixels written before sr_display_wait\n", what);
                check.failed = true;
            }
            sr_display_wait(display);
        }
        draw_cleared(&m, bb, display);
        sr_display_present(display);
        bool same = true;
        for (int32_t row = 0; row < 48; ++row)
        {
            same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
        }
        if (!same)
        {
            fprintf(stderr, "sr_3d_clear and sr_3d_draw_mesh into a display, %s: other pixels than a pixmap's\n", what);
            check.failed = true;
        }
        sr_display_destroy(display);
    }

    // Two cameras and two lights in one frame: the pixels of a pixmap, which draws each call at
    // once. A call with another camera or light draws nothing queued before it, and one wait
    // prepares them all, but for a banded display's: the fog, which preparing reads and drawing
    // doesn't, changes after it.
    const sr_3d_fog_t near_fog = { { 40, 120, 200 }, SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(8) };
    sr_backbuffer_t* sprite_image = sr_pixmap_create(6, 6, NULL, a, a);
    sr_clear(sprite_image, SR_PIXEL_WHITE);
    const sr_sprite_sheet_t sheet = { .image = sprite_image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet };
    draw_two_cameras(&m, target, &near_fog, &sprite);
    memcpy(expected, target->buffer, target_bytes);
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_display_t* display = sr_display_create(64, 48, cleared_band_rows[i], a, NULL, &send, &count_wait, a);
        sr_backbuffer_t* bb = display->backbuffer;
        if (i == 1) { display->run = &platform_run_parallel; }
        const char* what = i == 0 ? "on one thread" : i == 1 ? "on threads" : "banded";
        if (bb->buffer != NULL) { memset(bb->buffer, 0x5a, target_bytes); }
        sr_3d_fog_t fog = near_fog;
        draw_two_cameras(&m, bb, &fog, &sprite);
        sr_display_wait(display);
        bool untouched = true;
        for (size_t b = 0; bb->buffer != NULL && b < target_bytes; ++b) { untouched = untouched && bb->buffer[b] == 0x5a; }
        if (!untouched)
        {
            fprintf(stderr, "two cameras into a display, %s: pixels written before anything else was drawn\n", what);
            check.failed = true;
        }
        if (display->band_rows == 0)
        {
            fog.color[0] = 255;
            fog.near_distance = 0;
        }
        sr_display_present(display);
        bool same = true;
        for (int32_t row = 0; row < 48; ++row)
        {
            same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
        }
        if (!same)
        {
            fprintf(stderr, "two cameras into a display, %s: other pixels than a pixmap's\n", what);
            check.failed = true;
        }
        sr_display_destroy(display);
    }
    sr_backbuffer_destroy(sprite_image);

    check_depth_clears(&m, a);

    // Without a z-buffer, meshes draw as if every material turned depth testing and writing off:
    // as copies of them that do, drawn with one. On a pixmap at once, on threads and through a
    // triangle list, and into a display whole-frame, on threads and banded, after sr_3d_clear.
    // The cubes overlap the teapot, so the order they are drawn in shows.
    undepth(&m.undepthed_teapot, m.teapots[0].mesh);
    undepth(&m.undepthed_cube, m.instances[0].mesh);
    m.unbuffered[0] = m.teapots[0];
    for (int32_t i = 1; i < 4; ++i)
    {
        m.unbuffered[i] = m.instances[i - 1];
        memset(&m.unbuffered[i].pose, 0, sizeof(m.unbuffered[i].pose));
    }
    // Drawn at once, a mesh may take another rasteriser than one drawn through a list, which the
    // rest are: each is compared with the copies drawn the same way.
    for (int32_t i = 0; i < 3; ++i)
    {
        m.target_run = i == 0 ? NULL : &platform_run_parallel;
        if (i < 2)
        {
            draw_unbuffered(&m, target, m.z_buffer, false);
            memcpy(expected, target->buffer, target_bytes);
            draw_unbuffered(&m, target, m.z_buffer, true);
            if (memcmp(target->buffer, expected, target_bytes) == 0)
            {
                fprintf(stderr, "sr_3d_draw_mesh without a z-buffer: the meshes checked don't overlap\n");
                check.failed = true;
            }
            memcpy(expected, target->buffer, target_bytes);
        }
        if (i < 2)
        {
            // Without a z-buffer or a display, sr_3d has no allocator: the draws above grew the
            // memory it shares to what these need.
            draw_unbuffered(&m, target, NULL, false);
        }
        else
        {
            sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 2);
            sr_clear(target, sr_pack_pixel(30, 34, 46));
            sr_3d_prepare_meshes(list, target, NULL, &m.camera, &m.lighting, m.unbuffered, 4, .run = m.target_run);
            sr_3d_draw_triangle_list(list, target, .run = m.target_run);
            sr_3d_triangle_list_destroy(list);
        }
        if (memcmp(target->buffer, expected, target_bytes) != 0)
        {
            fprintf(stderr, "%s without a z-buffer: other pixels than materials without depth\n", i == 0 ? "sr_3d_draw_mesh" : i == 1 ? "sr_3d_draw_mesh on threads" : "sr_3d_prepare_meshes");
            check.failed = true;
        }
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_display_t* display = sr_display_create(64, 48, cleared_band_rows[i], a, NULL, &send, NULL, a);
        sr_backbuffer_t* bb = display->backbuffer;
        if (i == 1) { display->run = &platform_run_parallel; }
        draw_unbuffered(&m, bb, NULL, false);
        sr_display_present(display);
        bool same = true;
        for (int32_t row = 0; row < 48; ++row)
        {
            same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
        }
        if (!same)
        {
            fprintf(stderr, "sr_3d_draw_mesh without a z-buffer into a display, %s: other pixels than materials without depth\n", i == 0 ? "on one thread" : i == 1 ? "on threads" : "banded");
            check.failed = true;
        }
        sr_display_destroy(display);
    }
    free(expected);
    sr_3d_z_buffer_destroy(m.z_buffer);
    sr_backbuffer_destroy(target);
}

// What draws no pixels: the attribute steppers, packing ARGB, the creation functions when
// allocations fail, a display resized when they do, the display's wait and a pixmap on the
// caller's pixels; then mesh_checks.
static void library_checks(void)
{
    // Each stepper against stepping one value at a time.
    for (uint16_t n = 1; n <= 8; ++n)
    {
        void (*const steppers[])(uint32_t, sr_fixed_t*, const sr_fixed_t*) = { sr_attributes_step1, sr_attributes_step2, sr_attributes_step3, sr_attributes_step4, sr_attributes_step5, sr_attributes_step6, sr_attributes_step7, sr_attributes_step8 };
        sr_fixed_t a[8], b[8], expected[8], step[8];
        for (uint32_t i = 0; i < n; ++i)
        {
            a[i] = b[i] = (sr_fixed_t)(i * 1000 - 3000);
            step[i] = (sr_fixed_t)(i * 37 - 100);
            expected[i] = a[i] + step[i];
        }
        steppers[n - 1](n, a, step);
        sr_attributes_step(n, b, step);
        if (memcmp(a, expected, n * sizeof(sr_fixed_t)) != 0 || memcmp(b, expected, n * sizeof(sr_fixed_t)) != 0)
        {
            fprintf(stderr, "sr_attributes_step%u or sr_attributes_step(%u) steps wrongly\n", (unsigned)n, (unsigned)n);
            check.failed = true;
        }
    }
    for (uint16_t n = 9; n <= SR_ATTRIBUTES_MAX_SIZE; n = (uint16_t)(n + 7))
    {
        sr_fixed_t a[SR_ATTRIBUTES_MAX_SIZE], step[SR_ATTRIBUTES_MAX_SIZE];
        for (uint32_t i = 0; i < n; ++i) { a[i] = (sr_fixed_t)i; step[i] = (sr_fixed_t)(2 * i + 1); }
        sr_attributes_step(n, a, step);
        for (uint32_t i = 0; i < n; ++i)
        {
            if (a[i] != (sr_fixed_t)(3 * i + 1))
            {
                fprintf(stderr, "sr_attributes_step(%u) steps wrongly\n", (unsigned)n);
                check.failed = true;
                break;
            }
        }
    }

    uint8_t r, g, b, alpha;
    sr_unpack_pixel_argb(sr_pack_pixel_argb(1, 2, 3, 4), &r, &g, &b, &alpha);
    if (r != 1 || g != 2 || b != 3 || alpha != 4)
    {
        fprintf(stderr, "sr_pack_pixel_argb and sr_unpack_pixel_argb don't round-trip\n");
        check.failed = true;
    }

    const sr_allocator_t f = failing_allocator;
    check_allocation_failures("sr_bitmap_create", &create_bitmap, &destroy_backbuffer);
    check_allocation_failures("sr_pixmap_create", &create_pixmap, &destroy_backbuffer);
    check_allocation_failures("sr_pixmap_create, mipmapped", &create_mipmapped_pixmap, &destroy_backbuffer);
    check_allocation_failures("sr_display_create", &create_display, &destroy_display);
    check_allocation_failures("sr_display_create, banded", &create_banded_display, &destroy_display);
    check_allocation_failures("sr_3d_z_buffer_create", &create_z_buffer, &destroy_z_buffer);
    check_allocation_failures("sr_3d_triangle_list_create", &create_triangle_list, &destroy_triangle_list);
    check_allocation_failures("sr_3d_particles_create", &create_particles, &destroy_particles);

    // Sizes the library can't hold: a pixmap or display too wide for its pitch comes back NULL
    // (or isn't resized) with nothing left allocated, and the widest it can hold is made.
    const uint16_t widest = (uint16_t)(INT16_MAX / sizeof(sr_pixel_t));
    failing.countdown = INT32_MAX;
    failing.live = 0;
    sr_backbuffer_t* too_wide = sr_pixmap_create((uint16_t)(widest + 1), 2, NULL, f, f);
    sr_backbuffer_t* wide = sr_pixmap_create(widest, 2, NULL, f, f);
    sr_display_t* too_wide_display = sr_display_create((uint16_t)(widest + 1), 2, 0, f, NULL, &ignore_send, NULL, f);
    sr_display_t* resized_display = sr_display_create(64, 48, 16, f, NULL, &ignore_send, NULL, f);
    const bool resized_too_wide = sr_display_resize(resized_display, (uint16_t)(widest + 1), 48);
    if (too_wide != NULL || wide == NULL || too_wide_display != NULL || resized_too_wide || resized_display->backbuffer->width != 64)
    {
        fprintf(stderr, "sr_pixmap_create, sr_display_create or sr_display_resize: a width of %u at most %u wasn't refused, or %u was\n", (unsigned)(widest + 1), (unsigned)widest, (unsigned)widest);
        check.failed = true;
    }
    if (wide != NULL) { sr_backbuffer_destroy(wide); }
    sr_display_destroy(resized_display);
    if (failing.live != 0) { fail("too wide a pixmap or display", -1); }

    // The same for a z-buffer, and one with no pixels.
    const uint16_t widest_depths = (uint16_t)(INT16_MAX / sizeof(sr_3d_depth_t));
    sr_3d_z_buffer_t* too_wide_depths = sr_3d_z_buffer_create((uint16_t)(widest_depths + 1), 2, f);
    sr_3d_z_buffer_t* no_depths = sr_3d_z_buffer_create(0, 2, f);
    sr_3d_z_buffer_t* wide_depths = sr_3d_z_buffer_create(widest_depths, 2, f);
    if (too_wide_depths != NULL || no_depths != NULL || wide_depths == NULL)
    {
        fprintf(stderr, "sr_3d_z_buffer_create: a width of 0 or %u wasn't refused, or %u was\n", (unsigned)(widest_depths + 1), (unsigned)widest_depths);
        check.failed = true;
    }
    if (wide_depths != NULL) { sr_3d_z_buffer_destroy(wide_depths); }
    if (failing.live != 0) { fail("too wide a z-buffer", -1); }

    // Displays grown with each of the resize's allocations failing in turn: each failure
    // leaves the display as it was, still drawing and presenting.
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        failing.countdown = INT32_MAX;
        failing.live = 0;
        sr_display_t* display = sr_display_create(64, 48, band_rows, f, NULL, &ignore_send, NULL, f);
        for (int32_t allocation = 0;; ++allocation)
        {
            failing.countdown = allocation;
            const bool resized = sr_display_resize(display, 200, 150);
            const bool failed = allocation_failed();
            failing.countdown = INT32_MAX;
            if (!resized && (display->backbuffer->width != 64 || display->backbuffer->height != 48))
            {
                fprintf(stderr, "sr_display_resize, failing allocation %d, %s: the display changed size\n", (int)allocation, band_rows != 0 ? "banded" : "whole-frame");
                check.failed = true;
            }
            sr_clear(display->backbuffer, SR_PIXEL_BLUE);
            sr_fill_rect(display->backbuffer, SR_CLIP_CHECKED_NONE, 10, 10, 300, 300, SR_PIXEL_RED);
            sr_display_present(display);
            if (!failed) { break; }
        }
        sr_display_destroy(display);
        if (failing.live != 0) { fail("sr_display_resize", -1); }
    }

    // The display's wait: for a whole-frame display, by sr_display_wait and before each
    // present; for a banded one (whose send waits for itself) only when it is destroyed.
    sr_allocator_t a = { { NULL }, &allocate, &deallocate };
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        waits = 0;
        sr_display_t* display = sr_display_create(64, 48, band_rows, a, NULL, &ignore_send, &count_wait, a);
        sr_display_present(display);
        sr_display_wait(display);
        sr_display_destroy(display);
        if (waits != (band_rows == 0 ? 3 : 1))
        {
            fprintf(stderr, "sr_display_wait, %s: %d waits for a present, a wait and a destroy\n", band_rows != 0 ? "banded" : "whole-frame", (int)waits);
            check.failed = true;
        }
    }

    // A display keeps the pixel allocator it was given, whose usage tells what it holds, and
    // grows its pixels through it; an allocator without a usage function can't tell.
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        counted_t counted = { 0, 0 };
        const sr_allocator_t c = { { &counted }, &counted_allocate, &counted_free, &counted_usage };
        sr_display_t* display = sr_display_create(64, 48, band_rows, c, NULL, &ignore_send, NULL, a);
        const size_t pixmaps = band_rows != 0 ? 2 : 1;
        sr_allocator_usage_t created = { 0, 0, 0, 0 };
        sr_allocator_usage_t resized = { 0, 0, 0, 0 };
        sr_allocator_usage_t other = { 1, 2, 3, 4 };
        const bool told = sr_allocator_usage(&display->pixel_allocator, &created);
        const bool grew = sr_display_resize(display, 200, 150);
        const bool told_resized = sr_allocator_usage(&display->pixel_allocator, &resized);
        const bool other_told = sr_allocator_usage(&display->allocator, &other);
        sr_display_destroy(display);
        if (!told || created.used != pixmaps || created.peak != pixmaps || !grew || !told_resized || resized.used != pixmaps || resized.peak != 2 * pixmaps ||
            other_told || other.size != 1 || other.peak != 4 || counted.live != 0)
        {
            fprintf(stderr, "sr_allocator_usage, %s: the display's pixel allocator isn't the one it was given, or usage is wrong\n", band_rows != 0 ? "banded" : "whole-frame");
            check.failed = true;
        }
    }

    // A pixmap drawing into the caller's pixels, which destroying it leaves alone.
    sr_pixel_t pixels[8 * 4];
    memset(pixels, 0, sizeof(pixels));
    sr_backbuffer_t* external = sr_pixmap_create(8, 4, (uint8_t*)pixels, a, a);
    sr_fill_rect(external, SR_CLIP_CHECKED_NONE, 2, 1, 3, 2, SR_PIXEL_RED);
    sr_backbuffer_destroy(external);
    if (pixels[1 * 8 + 2] != SR_PIXEL_RED || pixels[1 * 8 + 1] != 0)
    {
        fprintf(stderr, "sr_pixmap_create: a pixmap on the caller's pixels doesn't draw into them\n");
        check.failed = true;
    }

    mesh_checks(a);
}

static const sr_pixel_t background = SR_PIXEL_BLACK;

// Draws each scene the display can show in a frame of its own, in the scissor given (cleared
// outside it first, so that no frame keeps another's pixels).
static void scenes(sr_display_t* display, uint32_t setting, sr_backbuffer_t* bitmap, sr_backbuffer_t* pixmap, int32_t degrees, sr_fixed_t ox, sr_fixed_t oy, const int16_t* scissor, bool banded)
{
    sr_backbuffer_t* bb = display->backbuffer;
    frame_t f = { bb, bitmap, pixmap, degrees, 0, 0, ox, oy };
    sr_maths_trig(SR_INT32_TO_FIXED(degrees), &f.s, &f.c);
    char pose[64];
    snprintf(pose, sizeof(pose), ": %d degrees, pan (%d, %d)", (int)degrees, (int)SR_FIXED_TO_INT32(ox), (int)SR_FIXED_TO_INT32(oy));
    check.pose = pose;
    uint64_t hashes[SCENE_COUNT] = { 0 };
    for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
    {
        if (banded && scene_list[scene].whole_frame_only)
        {
            continue;
        }
        begin_frame(setting, scene);
        sr_scissor_reset(bb);
        sr_clear(bb, background);
        sr_scissor(bb, scissor[0], scissor[1], scissor[2], scissor[3]);
        sr_clear(bb, sr_pack_pixel(20, 24, 24));
#if SR_3D_PROFILE_COUNTERS
        sr_3d_profile_counters_reset();
#endif
        scene_list[scene].draw(&f);
        const uint64_t hash = present(display, setting, scene);
#if SR_3D_PROFILE_COUNTERS
        // After present: a banded display draws its meshes as it replays the bands.
        add_counters(&check.counters[setting][scene]);
#endif
        hashes[scene] = hash;
        const char* same_as = scene_list[scene].same_as;
        if (same_as != NULL)
        {
            uint32_t other = 0;
            while (strcmp(scene_list[other].name, same_as) != 0)
            {
                ++other;
            }
            assert(other < scene);
            if (hash != hashes[other])
            {
                fprintf(stderr, "%s: %s at %d degrees, pan (%d, %d), differs from %s\n", setting_names[setting], scene_list[scene].name, (int)degrees, (int)SR_FIXED_TO_INT32(ox), (int)SR_FIXED_TO_INT32(oy), same_as);
                check.failed = true;
            }
        }
    }
    check.pose = "";
}

// A file opened as written: its size and bytes, from as many blocks of the allocator as given
// (1 for one read, 0 for one mapped), which closing frees.
static void expect_file(const char* what, platform_files_t where, const char* name, const uint8_t* expected, uint32_t expected_size, int32_t expected_blocks)
{
    counted_t counted = { 0, 0 };
    const sr_allocator_t c = { { &counted }, &counted_allocate, &counted_free, &counted_usage };
    platform_file_t file;
    const bool opened = platform_file_open(where, name, c, &file);
    if (!opened || file.data == NULL || file.size != expected_size || memcmp(file.data, expected, expected_size) != 0 || counted.allocations != expected_blocks)
    {
        fprintf(stderr, "platform_file_open: %s opens wrongly (%u bytes, %d blocks)\n", what, (unsigned)file.size, (int)counted.allocations);
        check.failed = true;
    }
    platform_file_close(&file);
    if (file.data != NULL || file.size != 0 || counted.live != 0)
    {
        fprintf(stderr, "platform_file_close: %s closes wrongly (%d blocks not freed)\n", what, (int)counted.live);
        check.failed = true;
    }
    platform_file_close(&file);
}

// A file that can't be opened: false, with no data, and nothing for closing to do.
static void expect_no_file(const char* what, platform_files_t where, const char* name, sr_allocator_t a)
{
    platform_file_t file;
    if (platform_file_open(where, name, a, &file) || file.data != NULL || file.size != 0)
    {
        fprintf(stderr, "platform_file_open opened %s\n", what);
        check.failed = true;
    }
    platform_file_close(&file);
}

// What desktop_convert makes of a pixel, a channel at a time.
static uint32_t converted_pixel(sr_pixel_t pixel, uint32_t alpha, bool swap)
{
#if defined(SR_PIXEL_XRGB8888)
    const uint32_t r = (pixel >> 16) & 0xff;
    const uint32_t g = (pixel >> 8) & 0xff;
    const uint32_t b = pixel & 0xff;
#else
    const uint32_t p = SR_PIXEL_FIX_BYTE_ORDER(pixel);
    const uint32_t r = (p >> 11) * 8 + (p >> 11) / 4;
    const uint32_t g = ((p >> 5) & 63) * 4 + ((p >> 5) & 63) / 16;
    const uint32_t b = (p & 31) * 8 + (p & 31) / 4;
#endif
    return swap ? b << 24 | g << 16 | r << 8 | alpha : alpha << 24 | r << 16 | g << 8 | b;
}

// desktop_convert (platforms/desktop/platform_convert.c): every value of a 16-bit pixel, in a frame
// large enough to be streamed (CONVERT_STREAM_PIXELS) and shared among its most threads, whose rows
// start at each pixel of 16 bytes, then rows of every width up to CONVERT_WIDTH_MAX that start at
// any pixel, as a row's last pixels are converted apart from those before them. What is around the
// rows must stay.
#define CONVERT_WIDTH_MAX 67
static void convert_checks(void)
{
    enum { side = 2048, rows = 1024, pixels = side * rows, untouched = 0x5aa55aa5 };
    sr_pixel_t* in = (sr_pixel_t*)malloc(pixels * sizeof(*in));
    uint32_t* out = (uint32_t*)malloc(pixels * sizeof(*out));
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < pixels; ++i)
    {
        // In 32 bits, the top 8 set to what the conversion must drop.
#if defined(SR_PIXEL_XRGB8888)
        in[i] = (i * 0x01010101u) ^ (i << 13);
#else
        in[i] = (sr_pixel_t)i;
#endif
    }
    for (uint32_t kind = 0; kind < 4; ++kind)
    {
        const uint32_t alpha = (kind & 1) != 0 ? 0xff : 0;
        const bool swap = (kind & 2) != 0;
        for (uint32_t first = 0; first < 4; ++first)
        {
            for (uint32_t i = 0; i < pixels; ++i) { out[i] = untouched; }
            desktop_convert((uint8_t*)&out[first], side * sizeof(*out), in, side * (int32_t)sizeof(*in), side - first, rows, alpha, swap);
            for (uint32_t i = 0; i < pixels; ++i) { wrong += out[i] != (i % side >= first ? converted_pixel(in[i - first], alpha, swap) : (uint32_t)untouched); }
        }
        for (uint32_t width = 1; width <= CONVERT_WIDTH_MAX; ++width)
        {
            // Two rows, from pixel first on; then the same first pixel for out.
            for (uint32_t first = 0; first < 16; ++first)
            {
                const uint32_t from = first + width * 509;
                for (uint32_t i = 0; i < 2 * side; ++i) { out[i] = untouched; }
                desktop_convert((uint8_t*)&out[first], side * sizeof(*out), &in[from], side * (int32_t)sizeof(*in), width, 2, alpha, swap);
                for (uint32_t i = 0; i < 2 * side; ++i)
                {
                    const uint32_t x = i % side;
                    const bool inside = x >= first && x < first + width;
                    wrong += out[i] != (inside ? converted_pixel(in[from + i - first], alpha, swap) : (uint32_t)untouched);
                }
            }
        }
    }
    if (wrong != 0)
    {
        fprintf(stderr, "desktop_convert: %u pixels wrong\n", (unsigned)wrong);
        check.failed = true;
    }
    free(in);
    free(out);
}

// platform_file_open, platform_file_close, platform_file_write and platform_filesystem
// (platforms/desktop/platform_files.c), in folders beside the driver: <driver>.files/resources,
// data and cache.
static void file_checks(const char* driver, sr_allocator_t a)
{
    char folders[3][DESKTOP_PATH_SIZE];
    const char* const kinds[3] = { "resources", "data", "cache" };
    for (uint32_t i = 0; i < 3; ++i)
    {
        snprintf(folders[i], DESKTOP_PATH_SIZE, "%s.files/%s", driver, kinds[i]);
    }
    desktop_files_init(folders[0], folders[1], folders[2]);

    // Large enough to be mapped, and not a whole number of pages.
    const uint32_t large = DESKTOP_FILE_MAP_MIN + 4099;
    uint8_t* bytes = (uint8_t*)malloc(large);
    for (size_t i = 0; i < large; ++i) { bytes[i] = (uint8_t)(i * 7 + (i >> 9)); }
    if (platform_file_write(PLATFORM_FILES_RESOURCES, "written.bin", bytes, 300))
    {
        fprintf(stderr, "platform_file_write wrote a resource\n");
        check.failed = true;
    }
    expect_no_file("a missing resource", PLATFORM_FILES_RESOURCES, "missing.bin", a);
    const platform_files_t writable[2] = { PLATFORM_FILES_DATA, PLATFORM_FILES_CACHE };
    for (uint32_t i = 0; i < 2; ++i)
    {
        const platform_files_t where = writable[i];
        // Read, in folders the first write makes; replaced by a mapped one, then a read one
        // again; and an empty one.
        if (!platform_file_write(where, "nested/folders/file.bin", bytes, 300))
        {
            fprintf(stderr, "platform_file_write failed in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a file in new folders", where, "nested/folders/file.bin", bytes, 300, 1);
        if (!platform_file_write(where, "nested/folders/file.bin", bytes, large))
        {
            fprintf(stderr, "platform_file_write failed to write a large file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a large file", where, "nested/folders/file.bin", bytes, large, 0);
        if (!platform_file_write(where, "nested/folders/file.bin", bytes + 100, 10))
        {
            fprintf(stderr, "platform_file_write failed to replace a file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a replaced file", where, "nested/folders/file.bin", bytes + 100, 10, 1);
        if (!platform_file_write(where, "empty.bin", NULL, 0))
        {
            fprintf(stderr, "platform_file_write failed to write an empty file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("an empty file", where, "empty.bin", bytes, 0, 0);
        expect_no_file("a missing file", where, "never/written.bin", a);
    }

    // Each folder's file system: the resources' from the folder above, as nothing makes it.
    for (uint32_t i = 0; i < 3; ++i)
    {
        platform_filesystem_t filesystem;
        const bool told = platform_filesystem((platform_files_t)i, &filesystem);
        if (!told || filesystem.total == 0 || filesystem.free > filesystem.total || filesystem.available > filesystem.free || (i == PLATFORM_FILES_RESOURCES && filesystem.available != 0))
        {
            fprintf(stderr, "platform_filesystem: %s wrongly (%s)\n", kinds[i], told ? "sizes" : "false");
            check.failed = true;
        }
    }

    // Without folders, nothing is opened, written or measured.
    desktop_files_init(NULL, NULL, NULL);
    platform_filesystem_t filesystem;
    if (platform_filesystem(PLATFORM_FILES_DATA, &filesystem))
    {
        fprintf(stderr, "platform_filesystem measured without folders\n");
        check.failed = true;
    }
    expect_no_file("a file without folders", PLATFORM_FILES_DATA, "empty.bin", a);
    if (platform_file_write(PLATFORM_FILES_DATA, "empty.bin", NULL, 0))
    {
        fprintf(stderr, "platform_file_write wrote without folders\n");
        check.failed = true;
    }
    free(bytes);
}

int main(int argc, char** argv)
{
    bool print_hashes = false;
    bool print_counters = false;
    bool coverage = argc == 1;
    check.pose = "";
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--hashes") == 0)
        {
            print_hashes = true;
        }
        else if (strcmp(argv[i], "--frames") == 0)
        {
            check.print_frames = true;
        }
        else if (strcmp(argv[i], "--counters") == 0)
        {
#if SR_3D_PROFILE_COUNTERS
            print_counters = true;
#else
            fprintf(stderr, "%s: --counters needs SR_3D_PROFILE_COUNTERS (the profile configuration: tools/check/regression.sh --counters)\n", argv[0]);
            return 2;
#endif
        }
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
        {
            check.dump_dir = argv[i + 1];
            check.dump_ids = &argv[i + 2];
            check.dump_count = argc - (i + 2);
            break;
        }
        else
        {
            fprintf(stderr, "usage: %s [--hashes | --frames | --counters | --dump DIR ID...]\n", argv[0]);
            return 2;
        }
    }
    if (check.dump_count > 0)
    {
        check.capture = (uint8_t*)malloc(CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT * 3);
    }

    sr_allocator_t a = { { NULL }, &allocate, &deallocate };
    check_band_skipping(a);
    check_polygon_triangles(a);
    check_sprite_picking(a);
    check_sprite_scale(a);
    check_particles(a);
    check_opaque_images(a);
    check_magnified_mirrored_images(a);
    check_blended_sprites(a);
    check_hit_texcoords();
    check_material_texcoords(a);
    check_far_texture(a);
    check_asset_layers(a);
    check_asset_texcoords(a);
    check_depth_only(a);
    check_z_buffer_read(a);
    check_staged_clear(a);
    check_clear_image(a);
    check_submeshes(a);
    check_shared_geometry(a);
    check_materials(a);
    check_shared_materials(a);
    check_asset_submeshes(a);
    check_material_blends();
    check_mipmaps(a);
    check_mipmap_levels(a);
    sr_display_t* display = sr_display_create(536, 240, 0, a, NULL, &send, NULL, a);

    // The app's test images.
    sr_backbuffer_t* bitmap = sr_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits, a, a);
    sr_backbuffer_t* pixmap = sr_pixmap_create(gear_width + 4, gear_height + 4, NULL, a, a);
    pixmap->type = (sr_backbuffer_type_t)(pixmap->type | sr_backbuffer_type_keyed);
    sr_clear(pixmap, pixmap->key);
    for (int32_t y = 1; y <= 3; ++y)
    {
        for (int32_t x = 1; x <= 3; ++x)
        {
            sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, (int16_t)x, (int16_t)y, bitmap->width, bitmap->height, bitmap, (x == 2 && y == 2) ? SR_PIXEL_CYAN : SR_PIXEL_BLACK);
        }
    }

    test_fixed();
    library_checks();
    if (!check_probes()) { check.failed = true; }
    if (!check_sprites()) { check.failed = true; }
    if (!check_scene()) { check.failed = true; }
    if (!check_assets()) { check.failed = true; }
    animator_checks();
    blend_checks();
    convert_checks();
    file_checks(argv[0], a);

    // Every scene, at angles all the way round and pans near and far, in the app's scissor.
    static const int16_t app_scissor[4] = { 16, 16, 536 - 32, 240 - 32 };
    static const int32_t pans[][2] = { { 0, 0 }, { 60, 0 }, { -60, 0 }, { 0, 40 }, { 0, -40 }, { 300, 0 }, { -300, 0 }, { 0, 200 }, { 0, -110 }, { -250, -500 }, { 600, 300 } };
    for (int32_t degrees = 0; degrees < 360; degrees += 15)
    {
        for (size_t p = 0; p < sizeof(pans) / sizeof(*pans); ++p)
        {
            scenes(display, SETTING_FRAME, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]), app_scissor, false);
        }
    }

    // A small scissor, one a pixel high and an empty one.
    static const int16_t scissors[][4] = { { 100, 50, 200, 100 }, { 0, 120, 536, 1 }, { 10, 10, 0, 0 } };
    for (size_t k = 0; k < sizeof(scissors) / sizeof(*scissors); ++k)
    {
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            scenes(display, SETTING_SCISSORS, bitmap, pixmap, degrees, 0, 0, scissors[k], false);
        }
    }

    // The scenes on banded displays, recorded and drawn a band at a time.
    static const uint16_t band_rows[] = { 32, 7 };
    for (size_t r = 0; r < sizeof(band_rows) / sizeof(*band_rows); ++r)
    {
        sr_display_t* banded = sr_display_create(536, 240, band_rows[r], a, NULL, &send, NULL, a);
        // On threads: a mesh's pixels are the same on any (see sr_3d_draw_mesh_args_t::run).
        banded->run = &platform_run_parallel;
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            for (size_t p = 0; p < 3; ++p)
            {
                scenes(banded, r == 0 ? SETTING_BANDED32 : SETTING_BANDED7, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]), app_scissor, true);
            }
        }
        sr_display_destroy(banded);
    }

    // Displays resized between frames (as a desktop window's are), whole-frame and banded:
    // growing, shrinking, and shorter than a band.
    static const uint16_t sizes[][2] = { { 640, 300 }, { 320, 200 }, { 536, 20 }, { CAPTURE_MAX_WIDTH, CAPTURE_MAX_HEIGHT }, { 536, 240 } };
    for (size_t r = 0; r < 2; ++r)
    {
        sr_display_t* resized = sr_display_create(536, 240, r == 0 ? 0 : 32, a, NULL, &send, NULL, a);
        // The whole-frame one on threads, drawing its meshes straight away.
        if (r == 0) { resized->run = &platform_run_parallel; }
        for (size_t k = 0; k < sizeof(sizes) / sizeof(*sizes); ++k)
        {
            sr_display_resize(resized, sizes[k][0], sizes[k][1]);
            const int16_t scissor[4] = { 16, 16, (int16_t)(sizes[k][0] - 32), (int16_t)(sizes[k][1] - 32) };
            for (int32_t degrees = 0; degrees < 360; degrees += 90)
            {
                scenes(resized, r == 0 ? SETTING_RESIZED : SETTING_RESIZED_BANDED32, bitmap, pixmap, degrees, 0, 0, scissor, r != 0);
            }
        }
        sr_display_destroy(resized);
    }

    // The Nuklear demo, with the mouse moved and clicked across the screen.
    sr_backbuffer_t* bb = display->backbuffer;
    sr_scissor_reset(bb);
    test_nuklear_setup(&proggy_clean_8pt_7b);
    for (int32_t frame = 0; frame < 400; ++frame)
    {
        const int32_t x = 16 + (frame * 37) % 504;
        const int32_t y = 16 + (frame * 23) % 208;
        nk_input_begin(&nk_ctx);
        nk_input_motion(&nk_ctx, x, y);
        nk_input_button(&nk_ctx, NK_BUTTON_LEFT, x, y, (frame & 1) != 0);
        if (frame % 50 == 0)
        {
            nk_input_scroll(&nk_ctx, nk_vec2(0, -1));
        }
        nk_input_end(&nk_ctx);
        begin_frame(SETTING_NUKLEAR, 0);
        const sr_pixel_t bg = test_nuklear_update();
        sr_clear(bb, bg);
        test_nuklear_render(bb);
        present(display, SETTING_NUKLEAR, 0);
    }
    // nk_backbuffer_changed: the same input frame after frame soon draws the same, which it
    // tells, and a context compared with nothing has changed.
    for (int32_t frame = 0; frame < 4; ++frame)
    {
        nk_input_begin(&nk_ctx);
        nk_input_motion(&nk_ctx, 1, 1);
        nk_input_end(&nk_ctx);
        test_nuklear_update();
        const bool changed = test_nuklear_changed();
        nk_clear(&nk_ctx);
        if (frame == 0 && !changed) { fprintf(stderr, "nk_backbuffer_changed: a frame after another input didn't change\n"); check.failed = true; }
        if (frame == 3 && changed) { fprintf(stderr, "nk_backbuffer_changed: the same input changed what was drawn\n"); check.failed = true; }
    }
    test_nuklear_teardown();

    if (!check_probes_ran()) { check.failed = true; }

    // The perf suite, for coverage alone: what it draws isn't checked. Then on a banded display,
    // as the ESP32's are, in the app's scissor.
    if (coverage)
    {
        test_perf(display, bitmap, pixmap);
        sr_display_t* banded = sr_display_create(536, 240, 64, a, NULL, &send, NULL, a);
        sr_scissor(banded->backbuffer, app_scissor[0], app_scissor[1], app_scissor[2], app_scissor[3]);
        test_perf(banded, bitmap, pixmap);
        sr_display_destroy(banded);
    }

    if (!check_probes_end()) { check.failed = true; }

    if (print_hashes)
    {
        for (uint32_t setting = 0; setting < SETTING_COUNT; ++setting)
        {
            for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
            {
                if (check.used[setting][scene])
                {
                    printf("%s %s %016llx\n", setting_names[setting], setting == SETTING_NUKLEAR ? "demo" : scene_list[scene].name, (unsigned long long)check.folded[setting][scene]);
                }
            }
        }
    }

#if SR_3D_PROFILE_COUNTERS
    if (print_counters)
    {
        print_scene_counters();
    }
#else
    SR_UNUSED(print_counters);
#endif

    free(check.capture);
    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(bitmap);
    sr_display_destroy(display);
    return check.failed ? 1 : 0;
}
