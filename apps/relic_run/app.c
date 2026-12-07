// Relic Run: a one-button 3D runner, the same on every platform (TODO_relic_run.md). The runner
// is character-male-g from Mini Characters 2.0 by Kenney, the track's obstacles and scenery Mini
// Forest's (www.kenney.nl, CC0: apps/content/meshes/kenney_mini_characters_license.txt), baked by
// mesh_3d_unity_exporter. The rules are game.h's; this file shows them. Build it with an app
// name after the configuration, such as platforms/macos/run.sh release relic_run (see AGENTS.md).
//
// The runner stays at the origin, facing -z, and the world moves past it: a track position p is
// at z = -(p - distance) in world units, as 20.12 fixed point couldn't hold a position that
// grows with the distance run. The camera is behind and above, looking down the track; its view
// is fixed, so the runner is the same share of the screen's height on any panel.
//
// The floor is a grid made once, a strip a row across grass, verge and the path's slabs, moved
// by what is left of a row and recoloured each frame from the rows the track has there: water
// across a gap. It is drawn first, with no depth, after a clear to the sky's colour. Then the
// scenery, picked from a hash of each stretch of track: impostors, sprites of its meshes drawn
// once at start-up, painted back to front with no depth. Then the runner's shadow (a disc on
// the floor), the runner and the obstacles, then the relics as sprites: those ahead, a burst
// where one was picked up, and the last one picked up in the runner's hand, placed by its arm's
// bone (sr_3d_skin_bone_transform). Everything is in fog, which the sky's colour is.
//
// The animator plays the clip the game's state calls for, blending into each: walk into sprint
// in step as the run speeds up, a jump, a kick and a fall once, the crouch for a slide. The
// jump clip doesn't lift the runner: the game does, and the clip plays at the speed that spans
// the jump's ticks.
//
// Each frame draws every mesh and sprite before it waits for the display, which prepares them
// while the last frame is sent; the text is drawn over them in 2D. On a desktop the best distance
// is kept in the app's data folder; a board keeps it until it is reset.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "minogram_6x10.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "font8x8_basic.h"
#include "app.h"
#include "platform.h"
#include "game.h"
#include "character_male_g.h"
#include "fence.h"
#include "ladder.h"
#include "target.h"
#include "rocks_high.h"
#include "tree.h"
#include "tree_high.h"
#include "plant.h"
#include "stones.h"
#include "rocks_low.h"
#include "tent.h"
#include "flag.h"
#include "character_archer.h"
#include "weapon_bow.h"
#include "weapon_arrow.h"
#include <stdio.h>
#include <string.h>

// A desktop's window, which a board's panel replaces: upright, as the game is, and a Waveshare S3
// Touch AMOLED's panel. Each can be set from the build flags, such as -DDISPLAY_WIDTH=240
// -DDISPLAY_HEIGHT=536 for a T-Display-S3-AMOLED's turned upright.
#ifndef DISPLAY_WIDTH
#define DISPLAY_WIDTH 368
#endif
#ifndef DISPLAY_HEIGHT
#define DISPLAY_HEIGHT 448
#endif

#define LARGE_SIDE 300              // with both sides this long the text is in the larger font

// The camera: behind and above the runner, CAMERA_HEIGHT units up, looking down the track at
// CAMERA_PITCH degrees below level, with a view of CAMERA_FOVY degrees top to bottom. It is
// placed so that the floor meets the bottom edge VIEW_BEHIND units behind the runner, just past
// its shadow. The same on every panel; left and right are what the panel gives. The floor,
// obstacles, scenery and relics reach DRAW_UNITS ahead.
#define F(x) SR_FLOAT_TO_FIXED(x)
#define CAMERA_PITCH 20
#define CAMERA_HEIGHT F(2.8f)
#define CAMERA_FOVY 45
#define VIEW_BEHIND F(0.6f)
#define DRAW_UNITS 20

// The floor, in rows of ROW_LENGTH (game.h) along the track: FLOOR_BEHIND of them behind the
// runner, where the bottom of the screen meets the floor, and the rest ahead. Each row is
// FLOOR_COLUMNS quads across: grass in bands, a mossy verge, the path's two stone slabs, whose
// joint is to one side or the other of the middle by turns, as bricks are laid, then the verge
// and grass again. The floor moves two rows at a time, so the slabs keep their places.
#define FLOOR_ROWS (2 * (DRAW_UNITS + 2))
#define FLOOR_BEHIND 4
#define FLOOR_COLUMNS 10
#define FLOOR_QUADS (FLOOR_ROWS * FLOOR_COLUMNS)
#define FLOOR_SIDE 40               // how far the grass reaches either side, in units
#define FLOOR_RANGE_LOG2 6
#define PATH_HALF F(0.75f)
#define VERGE_HALF F(1.0f)          // the verge, from the path's edge to here
#define SLAB_JOINT F(0.2f)          // how far either side of the middle the slabs meet

// Scenery, in layers (scenery_layers): each stretch of a layer has a piece on each side, or none.

// The beam's underside, and how far across it reaches.
#define BEAM_BOTTOM F(0.5f)
#define BEAM_SPAN F(2.6f)

// How long things show, in ticks.
#define BURST_TICKS 18              // a relic picked up
#define KICKED_TICKS 45             // a target kicked away

// An archer: how far out from the middle of the track it stands, its rock's height when it
// shoots high, and its arrows: how high they fly, one every ARROW_TICKS, ARROW_SPEED units a
// second, as many as fly at once.
#define ARCHER_OUT F(2.0f)
#define ARCHER_ROCK F(0.3f)
#define ARROW_HIGH_Y F(0.62f)
#define ARROW_LOW_Y F(0.2f)
#define ARROW_TICKS 9
#define ARROW_SPEED 10
#define ARROWS_IN_FLIGHT 4
#define HINT_TICKS 240              // the controls at the start of a run

// The fog everything is drawn in, from FOG_NEAR units along the view to all fog by FOG_FAR,
// just short of how far things are drawn: the sky is its colour, so the world fades into it.
#define FOG_NEAR 9
#define FOG_FAR (DRAW_UNITS - 1)
static const sr_3d_fog_t fog = { { 150, 200, 235 }, SR_INT32_TO_FIXED(FOG_NEAR), SR_INT32_TO_FIXED(FOG_FAR) };

// The colours: the sky (the fog's), and the floor's: grass, the verge, stone and water, each in
// a few shades that a hash of each quad picks from.
#define SKY_COLOR sr_pack_pixel(150, 200, 235)
static const uint8_t floor_colors[] = {
    96, 160, 72, 255,    88, 150, 66, 255,    104, 168, 78, 255,   82, 140, 62, 255,     // grass
    92, 112, 58, 255,    80, 100, 52, 255,                                               // verge
    178, 170, 150, 255,  164, 156, 138, 255,  190, 182, 160, 255,  150, 144, 128, 255,   // stone
    60, 120, 200, 255,   52, 108, 186, 255,                                              // water
};
enum { FLOOR_GRASS = 0, FLOOR_VERGE = 4, FLOOR_STONE = 6, FLOOR_WATER = 10 };
static const uint8_t floor_shades[] = { 4, 2, 4, 2 };   // grass, verge, stone, water

static const sr_3d_material_t floor_material = {
    .ambient = { SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5 },
    .diffuse = { SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10 },
    .alpha = SR_FIXED_1,
    .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF,
    .shading = SR_3D_SHADE_FLAT,
};

#define FLOOR_ROW_VERTICES (2 * (FLOOR_COLUMNS + 1))
static int16_t floor_positions[FLOOR_ROWS * FLOOR_ROW_VERTICES * 3];
static uint16_t floor_strips[FLOOR_ROWS * FLOOR_ROW_VERTICES];
static uint16_t floor_strip_lengths[FLOOR_ROWS];
static uint8_t floor_triangle_colors[FLOOR_QUADS * 2];
static sr_3d_submesh_t floor_submesh;
static sr_3d_mesh_t floor_mesh;

// The shadow: a disc of SHADOW_SIDES, drawn on the floor with no depth before anything stands on
// it, from either side.
#define SHADOW_SIDES 8
static const uint8_t shadow_color[] = { 50, 70, 40, 255 };
static const sr_3d_material_t shadow_material = {
    .ambient = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    .alpha = SR_FIXED_1,
    .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF,
    .shading = SR_3D_SHADE_FLAT,
    .culling = SR_3D_CULL_NONE,
};
static int16_t shadow_positions[(SHADOW_SIDES + 1) * 3];
static uint16_t shadow_strips[SHADOW_SIDES * 3];
static uint16_t shadow_strip_lengths[SHADOW_SIDES];
static sr_3d_submesh_t shadow_submesh;
static sr_3d_mesh_t shadow_mesh;

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static sr_3d_light_t light;
static const sr_font_t* font;
static const sr_font_t* title_font;
static platform_screen_t screen;

static const sr_3d_mesh_t* runner;
static sr_3d_animator_t animator;
static sr_fixed_t hand[3];          // the runner's right hand at rest, in model space

// The archers, all in step: one animator, and what it plays.
static const sr_3d_mesh_t* archer;
static sr_3d_animator_t archer_animator;
static sr_fixed_t archer_hand[3];
static int32_t archer_clip = -1;

// What the animator was last told to play: the clip and the tick its state or action began.
static int32_t played_clip = -1;
static uint32_t played_since;

// The time of the last frame, in microseconds, and what converting frames' times to sr_fixed_t
// seconds left over, in millionths of a step, so that they add up at any frame rate.
static uint32_t last_us;
static uint32_t seconds_left;

// The best distance as last saved.
static uint32_t best_saved;

// The relic's sprite sheet: the relic, then the frames of its burst.
#define RELIC_SIZE 16
#define RELIC_FRAMES 7
static sr_backbuffer_t* relic_image;
static sr_sprite_sheet_t relic_sheet;
static sr_3d_sprite_t relic_sprite;
static sr_3d_sprite_t held_sprite;
static sr_3d_sprite_t burst_sprite;
static sr_3d_sprite_t splash_sprite;
#define MAX_SPRITES (RELIC_COUNT + 2)
static sr_3d_sprite_instance_t sprites[MAX_SPRITES];

// The world's meshes, found once.
typedef enum
{
    PIECE_FENCE,
    PIECE_LADDER,
    PIECE_TARGET,
    PIECE_ROCKS_HIGH,
    PIECE_TREE,
    PIECE_TREE_HIGH,
    PIECE_PLANT,
    PIECE_STONES,
    PIECE_ROCKS_LOW,
    PIECE_TENT,
    PIECE_FLAG,
    PIECE_BOW,
    PIECE_ARROW,
    PIECE_COUNT
} piece_t;

static const sr_3d_mesh_t* pieces[PIECE_COUNT];

static void pieces_find(void)
{
    pieces[PIECE_FENCE] = fence_mesh();
    pieces[PIECE_LADDER] = ladder_mesh();
    pieces[PIECE_TARGET] = target_mesh();
    pieces[PIECE_ROCKS_HIGH] = rocks_high_mesh();
    pieces[PIECE_TREE] = tree_mesh();
    pieces[PIECE_TREE_HIGH] = tree_high_mesh();
    pieces[PIECE_PLANT] = plant_mesh();
    pieces[PIECE_STONES] = stones_mesh();
    pieces[PIECE_ROCKS_LOW] = rocks_low_mesh();
    pieces[PIECE_TENT] = tent_mesh();
    pieces[PIECE_FLAG] = flag_mesh();
    pieces[PIECE_BOW] = weapon_bow_mesh();
    pieces[PIECE_ARROW] = weapon_arrow_mesh();
}

// ---------------------------------------------------------------------------------------------
// Making things.

static void floor_create(void)
{
    // A strip a row, left to right: each column's far left, near left, far right, near right,
    // counter-clockwise from above, its right edge the next column's left. Row 0 is nearest, its
    // near edge at z = 0. The quads' triangles are in the order floor_triangle_colors has them.
    for (int32_t row = 0; row < FLOOR_ROWS; ++row)
    {
        // The columns' edges, the slabs' joint to the left in even rows and the right in odd.
        const sr_fixed_t joint = (row & 1) != 0 ? SLAB_JOINT : -SLAB_JOINT;
        const sr_fixed_t xs[FLOOR_COLUMNS + 1] = {
            SR_INT32_TO_FIXED(-FLOOR_SIDE), SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(-2), -VERGE_HALF, -PATH_HALF, joint,
            PATH_HALF, VERGE_HALF, SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(FLOOR_SIDE),
        };
        for (int32_t i = 0; i < FLOOR_ROW_VERTICES; ++i)
        {
            const int32_t vertex = row * FLOOR_ROW_VERTICES + i;
            const int32_t edge = row + (i % 2 == 0 ? 1 : 0);
            floor_positions[vertex * 3 + 0] = SR_3D_FIXED_TO_POSITION(xs[i / 2], FLOOR_RANGE_LOG2);
            floor_positions[vertex * 3 + 1] = 0;
            floor_positions[vertex * 3 + 2] = SR_3D_FIXED_TO_POSITION(-SR_INT32_TO_FIXED(edge) * ROW_LENGTH / STEPS_PER_UNIT, FLOOR_RANGE_LOG2);
            floor_strips[vertex] = (uint16_t)vertex;
        }
        floor_strip_lengths[row] = FLOOR_ROW_VERTICES;
    }
    floor_submesh.strips = floor_strips;
    floor_submesh.strips_count = FLOOR_ROWS * FLOOR_ROW_VERTICES;
    floor_submesh.strip_lengths = floor_strip_lengths;
    floor_submesh.strip_lengths_count = FLOOR_ROWS;
    floor_submesh.triangle_colors = floor_triangle_colors;
    floor_submesh.material = &floor_material;
    floor_mesh.positions = floor_positions;
    floor_mesh.vertices_count = FLOOR_ROWS * FLOOR_ROW_VERTICES;
    floor_mesh.positions_range_log2 = FLOOR_RANGE_LOG2;
    floor_mesh.colors = floor_colors;
    floor_mesh.colors_count = sizeof(floor_colors) / 4;
    floor_mesh.submeshes = &floor_submesh;
    floor_mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&floor_mesh);
}

// A disc of radius 1 on y = 0: a triangle a side, each a strip of its own.
static void shadow_create(void)
{
    shadow_positions[0] = shadow_positions[1] = shadow_positions[2] = 0;
    for (int32_t i = 0; i < SHADOW_SIDES; ++i)
    {
        sr_fixed_t sina;
        sr_fixed_t cosa;
        sr_maths_trig(SR_INT32_TO_FIXED(360 * i / SHADOW_SIDES), &sina, &cosa);
        // Just under 1, so that the range of 2^0 holds it.
        shadow_positions[(i + 1) * 3 + 0] = SR_3D_FIXED_TO_POSITION(cosa * 15 / 16, 0);
        shadow_positions[(i + 1) * 3 + 1] = 0;
        shadow_positions[(i + 1) * 3 + 2] = SR_3D_FIXED_TO_POSITION(sina * 15 / 16, 0);
        shadow_strips[i * 3 + 0] = 0;
        shadow_strips[i * 3 + 1] = (uint16_t)(i + 1);
        shadow_strips[i * 3 + 2] = (uint16_t)((i + 1) % SHADOW_SIDES + 1);
        shadow_strip_lengths[i] = 3;
    }
    shadow_submesh.strips = shadow_strips;
    shadow_submesh.strips_count = SHADOW_SIDES * 3;
    shadow_submesh.strip_lengths = shadow_strip_lengths;
    shadow_submesh.strip_lengths_count = SHADOW_SIDES;
    shadow_submesh.material = &shadow_material;
    shadow_mesh.positions = shadow_positions;
    shadow_mesh.vertices_count = SHADOW_SIDES + 1;
    shadow_mesh.positions_range_log2 = 0;
    memcpy(shadow_mesh.color, shadow_color, 4);
    shadow_mesh.submeshes = &shadow_submesh;
    shadow_mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&shadow_mesh);
}

// The relic, a gold coin with a glint, then its burst: a ring of sparks growing and fading.
static void relic_create(sr_allocator_t allocator)
{
    const int16_t stride = RELIC_SIZE + 1;
    relic_image = sr_pixmap_create(RELIC_FRAMES * stride - 1, RELIC_SIZE, NULL, allocator, allocator);
    assert(relic_image != NULL);
    sr_clear(relic_image, relic_image->transparent);
    sr_fill_circle(relic_image, SR_CLIP_CHECKED_NONE, 1, 1, 14, 14, sr_pack_pixel(170, 110, 20));
    sr_fill_circle(relic_image, SR_CLIP_CHECKED_NONE, 2, 2, 12, 12, sr_pack_pixel(250, 200, 40));
    sr_fill_circle(relic_image, SR_CLIP_CHECKED_NONE, 5, 5, 6, 6, sr_pack_pixel(220, 160, 30));
    sr_fill_circle(relic_image, SR_CLIP_CHECKED_NONE, 4, 3, 4, 4, sr_pack_pixel(255, 250, 200));
    for (int32_t frame = 1; frame < RELIC_FRAMES; ++frame)
    {
        const int16_t x = (int16_t)(frame * stride);
        const int16_t size = (int16_t)(4 + frame * 2);
        const int16_t at = (int16_t)((RELIC_SIZE - size) / 2);
        const uint8_t fade = (uint8_t)(255 - frame * 25);
        sr_draw_circle(relic_image, SR_CLIP_CHECKED_NONE, (int16_t)(x + at), at, size, size, sr_pack_pixel(fade, fade, (uint8_t)(fade / 2)));
        sr_fill_circle(relic_image, SR_CLIP_CHECKED_NONE, (int16_t)(x + RELIC_SIZE / 2 - 1), RELIC_SIZE / 2 - 1, 2, 2, sr_pack_pixel(255, 255, 255));
    }
    relic_sheet = (sr_sprite_sheet_t){ .image = relic_image, .w = RELIC_SIZE, .h = RELIC_SIZE, .stride_x = stride, .count = RELIC_FRAMES };
    relic_sprite = (sr_3d_sprite_t){ .sheet = &relic_sheet, .size = { F(0.3f), F(0.3f) } };
    held_sprite = (sr_3d_sprite_t){ .sheet = &relic_sheet, .size = { F(0.16f), F(0.16f) } };
    burst_sprite = (sr_3d_sprite_t){ .sheet = &relic_sheet, .size = { F(0.6f), F(0.6f) }, .compositing = SR_3D_DEPTH_WRITE_OFF };
    splash_sprite = (sr_3d_sprite_t){ .sheet = &relic_sheet, .size = { F(1.2f), F(1.2f) }, .compositing = SR_3D_DEPTH_WRITE_OFF };
}

// A character's hand at rest: the lowest point of its arm's bone, in model space.
static void hand_find(const sr_3d_mesh_t* mesh, uint32_t arm, sr_fixed_t* point)
{
    const sr_3d_skin_t* skin = mesh->skin;
    int16_t lowest[3] = { 0, 32767, 0 };
    for (uint32_t i = 0; i < mesh->vertices_count; ++i)
    {
        const int16_t* p = &mesh->positions[i * 3];
        if (skin->vertices[i].bones[0] == arm && p[1] < lowest[1])
        {
            memcpy(lowest, p, sizeof(lowest));
        }
    }
    // 32768 stands for 2^positions_range_log2: in fixed point, a shift that is at most 12, so a
    // coordinate below 2^15 stays below 2^27.
    const int32_t shift = mesh->positions_range_log2 + SR_FIXED_SHIFT - 15;
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        const int32_t scaled = shift >= 0 ? lowest[axis] * (1 << shift) : lowest[axis] / (1 << -shift);
        point[axis] = mesh->positions_center[axis] + scaled;
    }
}

// ---------------------------------------------------------------------------------------------
// Drawing the world.

// A step is a whole number of fixed-point units, so steps convert to world units in 32 bits for
// |steps| < 2^27 (the view reaches about 46 thousand).
#if (1 << SR_FIXED_SHIFT) % STEPS_PER_UNIT != 0
#error STEPS_PER_UNIT must divide SR_FIXED_1
#endif
#define FIXED_PER_STEP (SR_FIXED_1 / STEPS_PER_UNIT)

// A place along the track, relative to the runner, in world units: its z.
static sr_fixed_t track_z(int32_t at)
{
    return -(at - game.distance) * FIXED_PER_STEP;
}

static sr_fixed_t steps_to_units(int32_t steps)
{
    return steps * FIXED_PER_STEP;
}

// Draws a mesh at a place, turned about its upright, then x, then z, in degrees, and scaled
// before it turns.
static void draw_placed(const sr_3d_mesh_t* mesh, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z, int32_t turn_y, int32_t turn_x, int32_t turn_z, sr_fixed_t sx, sr_fixed_t sy, sr_fixed_t sz)
{
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, x, y, z);
    sr_fixed_t sina;
    sr_fixed_t cosa;
    if (turn_y != 0)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(((turn_y % 360) + 360) % 360), &sina, &cosa);
        sr_3d_transform_rotate_y(&model, sina, cosa);
    }
    if (turn_x != 0)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(((turn_x % 360) + 360) % 360), &sina, &cosa);
        sr_3d_transform_rotate_x(&model, sina, cosa);
    }
    if (turn_z != 0)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(((turn_z % 360) + 360) % 360), &sina, &cosa);
        sr_3d_transform_rotate_z(&model, sina, cosa);
    }
    sr_3d_transform_scale(&model, sx, sy, sz);
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, mesh, NULL, &model, .fog = &fog);
}

// Bits mixed from a number, for whatever is picked at random from where it is on the track.
static uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// Whether a stretch of track meets an obstacle of the kinds given, a bit each.
static bool track_has(int32_t first, int32_t last, uint32_t kinds)
{
    for (uint32_t i = 0; i < game.obstacle_count; ++i)
    {
        const obstacle_t* obstacle = game_obstacle(i);
        if ((kinds & (1u << obstacle->kind)) != 0 && first < obstacle->at + obstacle->length && last >= obstacle->at)
        {
            return true;
        }
    }
    return false;
}

static void draw_floor(void)
{
    // The first row's track position, on an even row's edge, so that the slabs' joints keep
    // their places, and how far the floor moves to put it there.
    const int32_t first_row = (game.distance / ROW_LENGTH - FLOOR_BEHIND) & ~1;
    for (int32_t row = 0; row < FLOOR_ROWS; ++row)
    {
        const int32_t at = (first_row + row) * ROW_LENGTH;
        const bool water = track_has(at, at, 1u << OBSTACLE_GAP);
        for (int32_t column = 0; column < FLOOR_COLUMNS; ++column)
        {
            // Which of grass, verge, stone and water, and a shade of it from a hash of the quad.
            const int32_t kind = water ? 3 : column == 3 || column == 6 ? 1 : column == 4 || column == 5 ? 2 : 0;
            static const uint8_t firsts[] = { FLOOR_GRASS, FLOOR_VERGE, FLOOR_STONE, FLOOR_WATER };
            const uint32_t h = hash((uint32_t)(first_row + row) * FLOOR_COLUMNS + (uint32_t)column);
            const uint8_t color = (uint8_t)(firsts[kind] + (h >> 8) % floor_shades[kind]);
            floor_triangle_colors[(row * FLOOR_COLUMNS + column) * 2] = floor_triangle_colors[(row * FLOOR_COLUMNS + column) * 2 + 1] = color;
        }
    }
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, 0, track_z(first_row * ROW_LENGTH));
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, &floor_mesh, NULL, &model, .fog = &fog);
}

static void draw_shadow(void)
{
    if (game.height < 0)
    {
        return;
    }
    // Smaller as the runner rises.
    const sr_fixed_t size = F(0.28f) - steps_to_units(game.height) / 6;
    draw_placed(&shadow_mesh, 0, F(0.01f), F(0.02f), 0, 0, 0, size, SR_FIXED_1, size);
}

// An archer beside the track, on a rock when it shoots high, facing across it with its bow in
// its right hand, and the arrows it has loosed flying across, while the run lasts.
static void draw_archer(const obstacle_t* obstacle, sr_fixed_t z)
{
    // Which side it stands, from where it is: -1 left, 1 right.
    const int32_t side = ((obstacle->at / ROW_LENGTH) & 1) != 0 ? 1 : -1;
    const bool high = obstacle->kind == OBSTACLE_ARROWS_HIGH;
    const sr_fixed_t x = side * ARCHER_OUT;
    if (high)
    {
        draw_placed(pieces[PIECE_ROCKS_LOW], x, 0, z, 0, 0, 0, F(0.7f), SR_FIXED_DIV(ARCHER_ROCK, F(0.52f)), F(0.7f));
    }
    sr_3d_pose_t pose;
    sr_3d_animator_pose(&archer_animator, &pose);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, x, high ? ARCHER_ROCK : 0, z);
    // Turned a quarter from facing -z to face the track: -z turns towards -x.
    sr_3d_transform_rotate_y(&model, side > 0 ? SR_FIXED_1 : -SR_FIXED_1, 0);
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, archer, &pose, &model, .fog = &fog);

    // The bow, its grip in the hand: modelled upright from its grip.
    sr_3d_transform_t bone;
    sr_3d_skin_bone_transform(archer, &pose, CHARACTER_ARCHER_BONE_ARM_RIGHT, &bone);
    sr_3d_transform_t bow;
    sr_3d_transform_multiply(&bow, &model, &bone);
    sr_3d_transform_translate(&bow, archer_hand[0], archer_hand[1], archer_hand[2]);
    sr_3d_transform_translate(&bow, 0, -pieces[PIECE_BOW]->positions_center[1], 0);
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, pieces[PIECE_BOW], NULL, &bow, .fog = &fog);

    // An archer the runner has passed stops: its arrows would fly across the camera.
    if (game.state != STATE_RUN || z > F(0.5f))
    {
        return;
    }
    for (int32_t k = 0; k < ARROWS_IN_FLIGHT; ++k)
    {
        const int32_t age = (int32_t)(game.tick % ARROW_TICKS) + k * ARROW_TICKS;
        const sr_fixed_t across = F(0.35f) + SR_INT32_TO_FIXED(age * ARROW_SPEED) / TICKS_PER_SECOND;
        if (across > 2 * ARCHER_OUT)
        {
            break;
        }
        // Along x, its tip first.
        draw_placed(pieces[PIECE_ARROW], x - side * across, high ? ARROW_HIGH_Y : ARROW_LOW_Y, z, side > 0 ? 270 : 90, 0, 0, SR_FIXED_1, SR_FIXED_1, SR_FIXED_1);
    }
}

// What the archers play: shooting while the run lasts, cheering when it ends, holding their bows
// otherwise. The shot's recoil loops once an arrow.
static void archers_animate(sr_fixed_t seconds)
{
    int32_t clip = CHARACTER_ARCHER_CLIP_HOLDING_RIGHT;
    sr_fixed_t speed = SR_FIXED_1;
    if (game.state == STATE_RUN)
    {
        clip = CHARACTER_ARCHER_CLIP_HOLDING_RIGHT_SHOOT;
        speed = SR_FLOAT_TO_FIXED(0.2f) * TICKS_PER_SECOND / ARROW_TICKS;
    }
    else if (game.state != STATE_TITLE)
    {
        clip = CHARACTER_ARCHER_CLIP_EMOTE_YES;
    }
    if (clip != archer_clip)
    {
        sr_3d_animator_play(&archer_animator, (uint32_t)clip, F(0.2f), SR_3D_PLAY_FROM_START);
        archer_clip = clip;
    }
    archer_animator.speed = speed;
    sr_3d_animator_advance(&archer_animator, seconds);
}

static void draw_obstacles(void)
{
    for (uint32_t i = 0; i < game.obstacle_count; ++i)
    {
        const obstacle_t* obstacle = game_obstacle(i);
        const sr_fixed_t z = track_z(obstacle->at + obstacle->length / 2);
        if (z > F(3.0f) || z < -SR_INT32_TO_FIXED(DRAW_UNITS))
        {
            continue;
        }
        switch (obstacle->kind)
        {
        case OBSTACLE_FENCE:
            draw_placed(pieces[PIECE_FENCE], 0, 0, z, 0, 0, 0, F(1.4f), F(1.15f), SR_FIXED_1);
            break;
        case OBSTACLE_BEAM:
            // A ladder laid across the path at head height, on a rock each side: its foot is
            // its origin, so turned a quarter about z it reaches along -x from there, stretched
            // to BEAM_SPAN, and its half-width of 0.25 is now up and down.
            draw_placed(pieces[PIECE_LADDER], BEAM_SPAN / 2, BEAM_BOTTOM + F(0.25f), z, 0, 0, 90, SR_FIXED_1, BEAM_SPAN, SR_FIXED_1);
            draw_placed(pieces[PIECE_ROCKS_HIGH], F(-1.25f), F(0.45f), z, 0, 0, 0, F(0.7f), F(0.9f), F(0.7f));
            draw_placed(pieces[PIECE_ROCKS_HIGH], F(1.25f), F(0.45f), z, 180, 0, 0, F(0.7f), F(0.9f), F(0.7f));
            break;
        case OBSTACLE_TARGET:
            if (obstacle->broken_tick < 0)
            {
                draw_placed(pieces[PIECE_TARGET], 0, 0, z, 0, 0, 0, F(1.3f), F(1.3f), F(1.3f));
            }
            else
            {
                // Kicked away: flying on and up, tumbling, then falling out of sight.
                const int32_t t = (int32_t)game.tick - obstacle->broken_tick;
                if (t < KICKED_TICKS)
                {
                    const sr_fixed_t y = F(0.06f) * t - F(0.0025f) * t * t;
                    draw_placed(pieces[PIECE_TARGET], F(0.01f) * t, y, z - F(0.09f) * t, 0, -t * 14, 0, F(1.3f), F(1.3f), F(1.3f));
                }
            }
            break;
        case OBSTACLE_ARROWS_HIGH:
        case OBSTACLE_ARROWS_LOW:
            draw_archer(obstacle, z);
            break;
        default:
            break;
        }
    }
}

// A piece of scenery, its size and how far from the path it stands at the least.
typedef struct
{
    piece_t piece;
    sr_fixed_t scale;
    sr_fixed_t clearance;
} scenery_t;

// The edge: small pieces close along the verge, so the path is always lined.
static const scenery_t scenery_edge[] = {
    { PIECE_PLANT, F(1.1f), F(0.2f) },
    { PIECE_PLANT, F(0.9f), F(0.15f) },
    { PIECE_STONES, F(0.6f), F(0.25f) },
    { PIECE_ROCKS_LOW, F(0.55f), F(0.3f) },
};

// Behind it: trees and the odd camp, far enough out to stand clear of the path.
static const scenery_t scenery_back[] = {
    { PIECE_TREE, F(1.2f), F(0.7f) },
    { PIECE_TREE, F(1.2f), F(0.7f) },
    { PIECE_TREE_HIGH, F(1.2f), F(0.7f) },
    { PIECE_TREE_HIGH, F(1.2f), F(0.7f) },
    { PIECE_TENT, F(1.2f), F(1.0f) },
    { PIECE_FLAG, F(1.0f), F(0.3f) },
};

// A layer of scenery: its pieces, a stretch of track each, from how far out of the middle (past
// a piece's clearance) to how much further, how often a stretch is left bare, 1 in skip, and
// the size of its impostors' frames in pixels, or 0 to draw its meshes.
typedef struct
{
    const scenery_t* kinds;
    uint32_t kinds_count;
    int32_t steps;
    sr_fixed_t out;
    sr_fixed_t spread;
    uint32_t skip;
    int32_t impostor_size;
} scenery_layer_t;

static const scenery_layer_t scenery_layers[] = {
    { scenery_edge, sizeof(scenery_edge) / sizeof(scenery_edge[0]), STEPS_PER_UNIT, F(1.0f), F(0.3f), 6, 64 },
    { scenery_back, sizeof(scenery_back) / sizeof(scenery_back[0]), STEPS_PER_UNIT * 2, F(1.6f), F(2.5f), 8, 128 },
};
#define SCENERY_LAYERS (sizeof(scenery_layers) / sizeof(scenery_layers[0]))
#define SCENERY_KINDS 6             // the most kinds a layer has

// Impostors: sprites of a layer's pieces, each drawn once at IMPOSTOR_TURNS turns, through the
// camera's pitch, into a sheet of a frame a turn.
#define IMPOSTOR_TURNS 8
#define IMPOSTOR_FOVY 10            // degrees: narrow, from far off, so nearly parallel
#define MAX_SCENERY_SPRITES 96

typedef struct
{
    sr_backbuffer_t* image;
    sr_sprite_sheet_t sheet;
    sr_fixed_t radius;              // round the piece's axis at the height of its middle, unscaled
} impostor_t;

static impostor_t impostors[PIECE_COUNT];
static sr_3d_sprite_t scenery_sprites[SCENERY_LAYERS][SCENERY_KINDS];
static sr_3d_sprite_instance_t scenery_instances[MAX_SCENERY_SPRITES];
static uint32_t scenery_count;

// A rough hypotenuse, never short: the longer side and half the shorter.
static sr_fixed_t hypot_over(sr_fixed_t a, sr_fixed_t b)
{
    return a > b ? a + b / 2 : b + a / 2;
}

static void impostor_create(piece_t piece, int32_t size, sr_allocator_t allocator)
{
    impostor_t* impostor = &impostors[piece];
    if (impostor->image != NULL)
    {
        return;
    }
    const sr_3d_mesh_t* mesh = pieces[piece];
    const sr_fixed_t* center = mesh->positions_center;
    const sr_fixed_t* extents = mesh->positions_extents;
    // Turned about its origin's axis, as draw_placed turns it, so round that axis.
    const sr_fixed_t across = hypot_over((center[0] < 0 ? -center[0] : center[0]) + extents[0], (center[2] < 0 ? -center[2] : center[2]) + extents[2]);
    const sr_fixed_t radius = hypot_over(across, extents[1]);
    impostor->radius = radius;
    impostor->image = sr_pixmap_create((uint16_t)size, (uint16_t)(size * IMPOSTOR_TURNS), NULL, allocator, allocator);
    assert(impostor->image != NULL);
    sr_3d_z_buffer_t* frame_z_buffer = sr_3d_z_buffer_create((uint16_t)size, (uint16_t)size, allocator);
    assert(frame_z_buffer != NULL);

    sr_3d_camera_t view;
    view.half_width = SR_INT32_TO_FIXED(size) / 2;
    view.half_height = view.half_width;
    sr_fixed_t sin_half;
    sr_fixed_t cos_half;
    sr_maths_trig(SR_INT32_TO_FIXED(IMPOSTOR_FOVY) / 2, &sin_half, &cos_half);
    const sr_fixed_t distance = SR_FIXED_DIV(radius, sin_half);
    sr_3d_perspective_init(&view.projection, SR_INT32_TO_FIXED(IMPOSTOR_FOVY), SR_FIXED_1, distance - radius * 2, distance + radius * 2);
    sr_fixed_t sin_pitch;
    sr_fixed_t cos_pitch;
    sr_maths_trig(SR_INT32_TO_FIXED(CAMERA_PITCH), &sin_pitch, &cos_pitch);
    const sr_fixed_t eye[3] = { 0, SR_FIXED_MUL(distance, sin_pitch), SR_FIXED_MUL(distance, cos_pitch) };
    const sr_fixed_t target[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&view.transform, eye, target, up);

    for (int32_t turn = 0; turn < IMPOSTOR_TURNS; ++turn)
    {
        sr_backbuffer_t* frame = sr_pixmap_create((uint16_t)size, (uint16_t)size, impostor->image->buffer + turn * size * impostor->image->pitch, allocator, allocator);
        assert(frame != NULL);
        sr_3d_clear(frame, frame_z_buffer, impostor->image->transparent);
        sr_3d_transform_t model;
        sr_3d_transform_identity(&model);
        sr_3d_transform_translate(&model, 0, -center[1], 0);
        if (turn != 0)
        {
            sr_fixed_t sina;
            sr_fixed_t cosa;
            sr_maths_trig(SR_INT32_TO_FIXED(turn * 360 / IMPOSTOR_TURNS), &sina, &cosa);
            sr_3d_transform_rotate_y(&model, sina, cosa);
        }
        sr_3d_draw_mesh(frame, frame_z_buffer, &view, &light, mesh, NULL, &model);
        sr_backbuffer_destroy(frame);
    }
    sr_3d_z_buffer_destroy(frame_z_buffer);
    impostor->sheet = (sr_sprite_sheet_t){ .image = impostor->image, .w = (int16_t)size, .h = (int16_t)size, .columns = 1, .count = IMPOSTOR_TURNS };
}

static void impostors_create(sr_allocator_t allocator)
{
    for (uint32_t l = 0; l < SCENERY_LAYERS; ++l)
    {
        const scenery_layer_t* layer = &scenery_layers[l];
        if (layer->impostor_size == 0)
        {
            continue;
        }
        assert(layer->kinds_count <= SCENERY_KINDS);
        for (uint32_t kind = 0; kind < layer->kinds_count; ++kind)
        {
            const scenery_t* scenery = &layer->kinds[kind];
            impostor_create(scenery->piece, layer->impostor_size, allocator);
            const impostor_t* impostor = &impostors[scenery->piece];
            const sr_fixed_t size = SR_FIXED_MUL(impostor->radius * 2, scenery->scale);
            // A sprite has one depth, its middle's, so tested against each other a big one could
            // wrongly hide a small one beside it. They are painted back to front instead, straight
            // after the floor, without depth (testing or writing it cost 4-6 ms a frame on the
            // Waveshare V2), and the meshes drawn over them: scenery stands far enough out that,
            // as far ahead as it shares the screen with the path, it is off the screen's side.
            scenery_sprites[l][kind] = (sr_3d_sprite_t){ .sheet = &impostor->sheet, .size = { size, size }, .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF };
        }
    }
}

static void draw_scenery(void)
{
    scenery_count = 0;
    for (uint32_t l = 0; l < SCENERY_LAYERS; ++l)
    {
        const scenery_layer_t* layer = &scenery_layers[l];
        const int32_t first = (game.distance - STEPS_PER_UNIT * 2) / layer->steps;
        const int32_t last = (game.distance + STEPS_PER_UNIT * DRAW_UNITS) / layer->steps;
        for (int32_t stretch = first < 0 ? 0 : first; stretch <= last; ++stretch)
        {
            const int32_t at = stretch * layer->steps;
            // None in water, nor where an archer stands or a beam's rocks are.
            if (track_has(at - STEPS_PER_UNIT / 2, at + layer->steps, (1u << OBSTACLE_GAP) | (1u << OBSTACLE_ARROWS_HIGH) | (1u << OBSTACLE_ARROWS_LOW) | (1u << OBSTACLE_BEAM)))
            {
                continue;
            }
            for (int32_t side = 0; side < 2; ++side)
            {
                const uint32_t h = hash(((uint32_t)stretch * 2u + (uint32_t)side) * 8u + l + game.seed);
                if ((h & 0xff) % layer->skip == 0)
                {
                    continue;
                }
                const uint32_t kind = (h >> 8) % layer->kinds_count;
                const scenery_t* piece = &layer->kinds[kind];
                // Out by the layer's and its clearance and some of the spread, anywhere along its
                // stretch, turned any way.
                const sr_fixed_t out = layer->out + piece->clearance + (sr_fixed_t)((h >> 12) & 0xff) * layer->spread / 255;
                const int32_t along = (int32_t)((h >> 20) % (uint32_t)layer->steps);
                if (layer->impostor_size != 0)
                {
                    if (scenery_count < MAX_SCENERY_SPRITES)
                    {
                        sr_3d_sprite_instance_t* sprite = &scenery_instances[scenery_count++];
                        sprite->sprite = &scenery_sprites[l][kind];
                        sprite->position[0] = side == 0 ? -out : out;
                        sprite->position[1] = SR_FIXED_MUL(pieces[piece->piece]->positions_center[1], piece->scale);
                        sprite->position[2] = track_z(at + along);
                        sprite->frame = (uint16_t)((h >> 24) * IMPOSTOR_TURNS / 256);
                        sprite->flags = 0;
                    }
                    continue;
                }
                draw_placed(pieces[piece->piece], side == 0 ? -out : out, 0, track_z(at + along), (int32_t)((h >> 24) * 360 / 256), 0, 0,
                            piece->scale, piece->scale, piece->scale);
            }
        }
    }
    if (scenery_count != 0)
    {
        // Back to front: the farthest, the most negative z, first.
        for (uint32_t i = 1; i < scenery_count; ++i)
        {
            const sr_3d_sprite_instance_t sprite = scenery_instances[i];
            uint32_t j = i;
            for (; j > 0 && scenery_instances[j - 1].position[2] > sprite.position[2]; --j)
            {
                scenery_instances[j] = scenery_instances[j - 1];
            }
            scenery_instances[j] = sprite;
        }
        sr_3d_draw_sprites(display->backbuffer, z_buffer, &camera, scenery_instances, scenery_count, .fog = &fog);
    }
}

// The animator's clip for the game's state, with how it plays: in step and looping, once.
static void runner_animate(sr_fixed_t seconds)
{
    int32_t clip = CHARACTER_MALE_G_CLIP_IDLE;
    uint32_t since = game.tick - game.state_ticks;
    uint32_t flags = SR_3D_PLAY_IN_STEP;
    sr_fixed_t blend = F(0.2f);
    sr_fixed_t speed = SR_FIXED_1;
    switch (game.state)
    {
    case STATE_TITLE:
        break;
    case STATE_RUN:
        since = 0;
        switch (game.action)
        {
        case ACTION_RUN:
            // The sprint's stride covers about 4.5 units a second, the walk's 2.
            if (game.speed < STEPS_PER_UNIT * 5 / 2)
            {
                clip = CHARACTER_MALE_G_CLIP_WALK;
                speed = SR_INT32_TO_FIXED(game.speed) / (STEPS_PER_UNIT * 2);
            }
            else
            {
                clip = CHARACTER_MALE_G_CLIP_SPRINT;
                speed = SR_INT32_TO_FIXED(game.speed) * 2 / (STEPS_PER_UNIT * 9);
            }
            break;
        case ACTION_JUMP:
            clip = CHARACTER_MALE_G_CLIP_JUMP;
            since = game.tick - game.action_ticks;
            flags = SR_3D_PLAY_ONCE;
            blend = F(0.05f);
            // The clip's 0.5 seconds over the jump's ticks.
            speed = SR_INT32_TO_FIXED(TICKS_PER_SECOND) / 2 / JUMP_TICKS;
            break;
        case ACTION_SLIDE:
            clip = CHARACTER_MALE_G_CLIP_CROUCH;
            since = game.tick - game.action_ticks;
            flags = SR_3D_PLAY_FROM_START;
            blend = F(0.08f);
            break;
        case ACTION_KICK:
            clip = CHARACTER_MALE_G_CLIP_ATTACK_KICK_RIGHT;
            since = game.tick - game.action_ticks;
            flags = SR_3D_PLAY_ONCE;
            blend = F(0.05f);
            break;
        }
        break;
    case STATE_CRASHED:
        clip = CHARACTER_MALE_G_CLIP_DIE;
        flags = SR_3D_PLAY_ONCE;
        blend = F(0.05f);
        break;
    case STATE_FELL:
        clip = CHARACTER_MALE_G_CLIP_FALL;
        flags = SR_3D_PLAY_FROM_START;
        blend = F(0.1f);
        break;
    case STATE_OVER:
        // Up again and pleased with a new best; still down otherwise.
        clip = game.new_best ? CHARACTER_MALE_G_CLIP_EMOTE_YES : played_clip;
        since = played_since;
        flags = SR_3D_PLAY_FROM_START;
        blend = F(0.3f);
        break;
    }
    if (clip != played_clip || since != played_since)
    {
        sr_3d_animator_play(&animator, (uint32_t)clip, blend, flags);
        played_clip = clip;
        played_since = since;
    }
    animator.speed = speed;
    sr_3d_animator_advance(&animator, seconds);
}

static void draw_runner(sr_3d_pose_t* pose)
{
    sr_3d_animator_pose(&animator, pose);
    if (game.height < -STEPS_PER_UNIT)
    {
        return;
    }
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, steps_to_units(game.height), 0);
    if (game.state == STATE_TITLE)
    {
        // Facing the camera.
        sr_3d_transform_rotate_y(&model, 0, -SR_FIXED_1);
    }
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, runner, pose, &model, .fog = &fog);
}

static void draw_sprites(const sr_3d_pose_t* pose)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < game.relic_count && count < MAX_SPRITES - 2; ++i)
    {
        const relic_t* relic = game_relic(i);
        const sr_fixed_t z = track_z(relic->at);
        if (z > F(2.0f) || z < -SR_INT32_TO_FIXED(DRAW_UNITS))
        {
            continue;
        }
        sr_3d_sprite_instance_t* sprite = &sprites[count];
        sprite->position[0] = 0;
        sprite->position[1] = steps_to_units(relic->height);
        sprite->position[2] = z;
        sprite->flags = 0;
        if (relic->taken_tick < 0)
        {
            // Bobbing, and turning by mirroring every so often.
            sr_fixed_t sina;
            sr_fixed_t cosa;
            sr_maths_trig(SR_INT32_TO_FIXED((int32_t)((game.tick * 6 + (uint32_t)relic->at) % 360)), &sina, &cosa);
            sprite->sprite = &relic_sprite;
            sprite->position[1] += sina / 20;
            sprite->frame = 0;
            sprite->flags = ((game.tick / 20) & 1) != 0 ? SR_SPRITE_FLIP_X : 0;
            ++count;
        }
        else
        {
            const uint32_t t = game.tick - (uint32_t)relic->taken_tick;
            if (t < BURST_TICKS)
            {
                sprite->sprite = &burst_sprite;
                sprite->frame = (uint16_t)(1 + t * (RELIC_FRAMES - 1) / BURST_TICKS);
                ++count;
            }
        }
    }
    // A splash where the runner fell in.
    if (game.state == STATE_FELL && game.state_ticks < 2 * BURST_TICKS)
    {
        sr_3d_sprite_instance_t* sprite = &sprites[count++];
        sprite->sprite = &splash_sprite;
        sprite->position[0] = 0;
        sprite->position[1] = F(0.2f);
        sprite->position[2] = 0;
        sprite->frame = (uint16_t)(1 + game.state_ticks * (RELIC_FRAMES - 1) / (2 * BURST_TICKS));
        sprite->flags = 0;
    }
    // The last relic picked up, in the runner's hand.
    if (game.relics > 0 && game.height >= 0 && game.state != STATE_TITLE)
    {
        sr_3d_transform_t bone;
        sr_3d_skin_bone_transform(runner, pose, CHARACTER_MALE_G_BONE_ARM_RIGHT, &bone);
        sr_3d_sprite_instance_t* sprite = &sprites[count++];
        sr_3d_transform_point(sprite->position, &bone, hand);
        sprite->position[1] += steps_to_units(game.height);
        sprite->sprite = &held_sprite;
        sprite->frame = 0;
        sprite->flags = 0;
    }
    if (count > 0)
    {
        sr_3d_draw_sprites(display->backbuffer, z_buffer, &camera, sprites, count, .fog = &fog);
    }
}

// ---------------------------------------------------------------------------------------------
// The text over the scene.

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } align_t;

#define TEXT_COLOR sr_pack_pixel(255, 255, 255)
#define SHADOW_TEXT_COLOR sr_pack_pixel(30, 40, 60)
#define GOLD_COLOR sr_pack_pixel(255, 210, 60)

// Text with its layout box's top at a row, and a shadow a pixel down and right: x is the box's
// left column, or if centred its middle, or if right aligned its right edge.
static void draw_text(sr_backbuffer_t* backbuffer, const sr_font_t* text_font, const char* text, int32_t x, int32_t y, align_t align, sr_pixel_t color)
{
    const uint32_t length = (uint32_t)strlen(text);
    int16_t w;
    int16_t h;
    sr_font_text_size(text_font, length, text, &w, &h);
    x -= align == ALIGN_CENTER ? w / 2 : align == ALIGN_RIGHT ? w : 0;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, (int16_t)(x + 1), (int16_t)(y + 1 + text_font->baseline), 0, 0, text_font, SHADOW_TEXT_COLOR);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, (int16_t)x, (int16_t)(y + text_font->baseline), 0, 0, text_font, color);
}

// The text a frame draws: a banded display draws it when the frame is presented, so it can't
// be on the stack.
static char distance_text[24];
static char relics_text[24];
static char best_text[32];

static void draw_overlay(sr_backbuffer_t* backbuffer)
{
    const int32_t left = screen.inset_left + 2;
    const int32_t right = backbuffer->width - screen.inset_right - 2;
    const int32_t middle = (left + right) / 2;
    // The runner stands at the bottom, so the text keeps above it: the title, the best distance
    // and what to press a third of the way down, the hint under the distance and relics.
    const int32_t top = screen.inset_top + 2;
    const int32_t centre_y = backbuffer->height / 3;
    const int32_t best_y = centre_y + title_font->y_advance + 4;
    const int32_t press_y = best_y + font->y_advance * 2;
    const bool blink = (game.tick / 30) % 3 != 0;

    if (game.state == STATE_TITLE)
    {
        draw_text(backbuffer, title_font, "RELIC RUN", middle, centre_y, ALIGN_CENTER, GOLD_COLOR);
        if (game.best_distance > 0)
        {
            snprintf(best_text, sizeof(best_text), "BEST %u m", (unsigned)game.best_distance);
            draw_text(backbuffer, font, best_text, middle, best_y, ALIGN_CENTER, TEXT_COLOR);
        }
        if (blink)
        {
            draw_text(backbuffer, font, "PRESS TO RUN", middle, press_y, ALIGN_CENTER, TEXT_COLOR);
        }
        return;
    }

    snprintf(distance_text, sizeof(distance_text), "%u m", (unsigned)game_units());
    snprintf(relics_text, sizeof(relics_text), "%u RELICS", (unsigned)game.relics);
    draw_text(backbuffer, font, distance_text, left, top, ALIGN_LEFT, TEXT_COLOR);
    draw_text(backbuffer, font, relics_text, right, top, ALIGN_RIGHT, GOLD_COLOR);
    if (game.state == STATE_RUN && game.state_ticks < HINT_TICKS && blink)
    {
        draw_text(backbuffer, font, "PRESS: JUMP, SLIDE, KICK", middle, top + font->y_advance * 2, ALIGN_CENTER, TEXT_COLOR);
    }
    if (game.state == STATE_OVER)
    {
        draw_text(backbuffer, title_font, game.new_best ? "NEW BEST!" : "GAME OVER", middle, centre_y, ALIGN_CENTER, game.new_best ? GOLD_COLOR : TEXT_COLOR);
        snprintf(best_text, sizeof(best_text), "BEST %u m", (unsigned)game.best_distance);
        draw_text(backbuffer, font, best_text, middle, best_y, ALIGN_CENTER, TEXT_COLOR);
        if (game.state_ticks >= TICKS_PER_SECOND / 2 && blink)
        {
            draw_text(backbuffer, font, "PRESS TO RUN", middle, press_y, ALIGN_CENTER, TEXT_COLOR);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The best distance, as text in the app's data folder.

#define BEST_FILE "best.txt"

static void best_load(void)
{
    platform_file_t file;
    if (!platform_file_open(PLATFORM_FILES_DATA, BEST_FILE, display->backbuffer->allocator, &file))
    {
        return;
    }
    uint32_t best = 0;
    const char* text = (const char*)file.data;
    for (uint32_t i = 0; i < file.size && text[i] >= '0' && text[i] <= '9' && best < 100000000u; ++i)
    {
        best = best * 10 + (uint32_t)(text[i] - '0');
    }
    platform_file_close(&file);
    game.best_distance = best_saved = best;
}

static void best_save(void)
{
    if (game.best_distance == best_saved)
    {
        return;
    }
    char text[16];
    const int length = snprintf(text, sizeof(text), "%u\n", (unsigned)game.best_distance);
    platform_file_write(PLATFORM_FILES_DATA, BEST_FILE, text, (uint32_t)length);
    best_saved = game.best_distance;
}

// ---------------------------------------------------------------------------------------------
// The app.

static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL)
    {
        sr_3d_z_buffer_destroy(z_buffer);
    }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
    assert(z_buffer != NULL);
    platform_screen(&screen);
    font = backbuffer->width >= LARGE_SIDE && backbuffer->height >= LARGE_SIDE ? noto_sans_mono_regular_13pt_7b() : minogram_6x10();
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t aspect = SR_FIXED_DIV(camera.half_width, camera.half_height);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(CAMERA_FOVY), aspect, SR_FIXED_1 / 4, SR_INT32_TO_FIXED(DRAW_UNITS + 6));
}

// The camera's place: from a height h, the bottom edge's ray, the pitch plus half the view below
// level, meets the floor h cot(pitch + half the view) ahead.
static void camera_place(void)
{
    sr_fixed_t sin_bottom;
    sr_fixed_t cos_bottom;
    sr_fixed_t sin_pitch;
    sr_fixed_t cos_pitch;
    sr_maths_trig(SR_INT32_TO_FIXED(CAMERA_PITCH) + SR_INT32_TO_FIXED(CAMERA_FOVY) / 2, &sin_bottom, &cos_bottom);
    sr_maths_trig(SR_INT32_TO_FIXED(CAMERA_PITCH), &sin_pitch, &cos_pitch);
    const sr_fixed_t cot_bottom = SR_FIXED_DIV(cos_bottom, sin_bottom);
    const sr_fixed_t height = CAMERA_HEIGHT;
    const sr_fixed_t eye[3] = { 0, height, VIEW_BEHIND + SR_FIXED_MUL(height, cot_bottom) };
    const sr_fixed_t target[3] = { 0, eye[1] - sin_pitch, eye[2] - cos_pitch };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel. Upright on either, as one path ahead
    // fits a tall screen: the runner can't be cut off at the sides.
    config->width = DISPLAY_WIDTH;
    config->height = DISPLAY_HEIGHT;
    config->orientation = APP_ORIENTATION_PORTRAIT;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    runner = character_male_g_mesh();
    assert(runner->clips_count == CHARACTER_MALE_G_CLIP_COUNT);
    sr_3d_animator_init(&animator, runner->clips, runner->clips_count, CHARACTER_MALE_G_CLIP_IDLE);
    hand_find(runner, CHARACTER_MALE_G_BONE_ARM_RIGHT, hand);
    archer = character_archer_mesh();
    sr_3d_animator_init(&archer_animator, archer->clips, archer->clips_count, CHARACTER_ARCHER_CLIP_HOLDING_RIGHT);
    hand_find(archer, CHARACTER_ARCHER_BONE_ARM_RIGHT, archer_hand);
    pieces_find();
    floor_create();
    shadow_create();
    relic_create(display->backbuffer->allocator);

    // A white light from above, behind the camera and to the left.
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    const sr_fixed_t light_position[3] = { SR_INT32_TO_FIXED(-3), SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(4) };
    const sr_fixed_t origin[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&light.transform, light_position, origin, up);
    impostors_create(display->backbuffer->allocator);

    title_font = font8x8_basic();
    game_init();
    best_load();
    camera_place();
    resize(display->backbuffer);
    last_us = platform_micros();
}

void app_frame(void)
{
    // The frame's time in seconds: at most a tenth of a second, so that a stall doesn't jump the
    // animation.
    const uint32_t now_us = platform_micros();
    uint32_t us = now_us - last_us;
    last_us = now_us;
    if (us > 100000u) { us = 100000u; }
    const uint64_t steps = (uint64_t)us * (uint64_t)SR_FIXED_1 + seconds_left;
    seconds_left = (uint32_t)(steps % 1000000u);
    const sr_fixed_t seconds = (sr_fixed_t)(steps / 1000000u);

    game_advance();
    if (game.state == STATE_OVER)
    {
        best_save();
    }
    runner_animate(seconds);
    archers_animate(seconds);

    // Every mesh and sprite, which write no pixels until the text is drawn, so before the wait
    // for the last frame to be sent, which prepares them meanwhile.
    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_3d_clear(backbuffer, z_buffer, SKY_COLOR);
    draw_floor();
    draw_scenery();
    draw_shadow();
    sr_3d_pose_t pose;
    draw_runner(&pose);
    draw_obstacles();
    draw_sprites(&pose);
    sr_display_wait(display);
    draw_overlay(backbuffer);
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
    sr_backbuffer_destroy(relic_image);
    relic_image = NULL;
    for (int32_t piece = 0; piece < PIECE_COUNT; ++piece)
    {
        if (impostors[piece].image != NULL)
        {
            sr_backbuffer_destroy(impostors[piece].image);
            impostors[piece].image = NULL;
        }
    }
}

void app_event(const app_event_t* event)
{
    game_event(event);
    switch (event->type)
    {
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        resize(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
        platform_quit();
        break;
    default:
        break;
    }
}

#undef F

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define RELIC_RUN_GAME_IMPLEMENTATION
#include "game.h"
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define SR_3D_IMPLEMENTATION
#include "sr_3d.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"
#define NOTO_SANS_MONO_REGULAR_13PT_7B_IMPLEMENTATION
#include "noto_sans_mono_regular_13pt_7b.h"
#define FONT8X8_BASIC_IMPLEMENTATION
#include "font8x8_basic.h"
#define CHARACTER_MALE_G_IMPLEMENTATION
#include "character_male_g.h"
#define FENCE_IMPLEMENTATION
#include "fence.h"
#define LADDER_IMPLEMENTATION
#include "ladder.h"
#define TARGET_IMPLEMENTATION
#include "target.h"
#define ROCKS_HIGH_IMPLEMENTATION
#include "rocks_high.h"
#define TREE_IMPLEMENTATION
#include "tree.h"
#define TREE_HIGH_IMPLEMENTATION
#include "tree_high.h"
#define PLANT_IMPLEMENTATION
#include "plant.h"
#define STONES_IMPLEMENTATION
#include "stones.h"
#define ROCKS_LOW_IMPLEMENTATION
#include "rocks_low.h"
#define TENT_IMPLEMENTATION
#include "tent.h"
#define FLAG_IMPLEMENTATION
#include "flag.h"
#define CHARACTER_ARCHER_IMPLEMENTATION
#include "character_archer.h"
#define WEAPON_BOW_IMPLEMENTATION
#include "weapon_bow.h"
#define WEAPON_ARROW_IMPLEMENTATION
#include "weapon_arrow.h"
