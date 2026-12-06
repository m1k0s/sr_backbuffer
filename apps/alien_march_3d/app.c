// alien_march in 3D, the same on every platform: the same game (apps/alien_march/game.h), its
// field laid out as a floor and seen from behind and above the cannon, so that the formation
// marches down the floor towards it. Build it with an app name after the configuration, such as
// platforms/macos/run.sh release alien_march_3d (see AGENTS.md).
//
// The figures (the aliens, the cannon, the saucer, a shot, a bomb and a burst) are low-poly
// meshes of a few parts each, cones, double cones and boxes, made as the app starts. An alien
// has two key frames, its limbs one way and the other, and blends to the other each time the
// formation steps, as the 2D sprites change frames. Each shield is three chunks, two pillars and
// a lintel, with four key frames from whole to rubble: a chunk blends through them as the game's
// bits for its third of the shield wear away, an approximation of the 2D shield's damage. Faces
// are lit flat, a colour a face, so the meshes need no normals. The floor is a checkerboard on
// ground that reaches past the screen's edges, so the frame needs no clear.
//
// The field's pixels are the world's units over PIXELS_PER_UNIT: x across, y up and z towards
// the camera, which is the field's y down the screen. The cannon's row is at z = 0. The camera
// looks down at the field and stands as close as it can with the field's length in the screen's
// safe area and room for the text, at the pitch that lets it stand closest. It shows the whole
// width where that costs little; otherwise most of it, and pans to follow the cannon, so the
// figures stay large on any panel either way round.
//
// Each frame draws every mesh (sr_3d_draw_mesh) before it waits for the display, which prepares
// them while the last frame is sent; they are drawn in bands on all the platform's threads before
// the text, which is drawn over them in 2D.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "minogram_6x10.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "font8x8_basic.h"
#include "app.h"
#include "platform.h"
#include "../alien_march/game.h"
#include <stdio.h>
#include <string.h>

// A desktop's window, which a board's panel replaces; each can be set from the build flags, such
// as -DDISPLAY_WIDTH=368 -DDISPLAY_HEIGHT=448 for a Waveshare S3 Touch AMOLED's panel.
#ifndef DISPLAY_WIDTH
#define DISPLAY_WIDTH 640
#endif
#ifndef DISPLAY_HEIGHT
#define DISPLAY_HEIGHT 480
#endif

#define PIXELS_PER_UNIT 8           // the field's pixels in a world unit
#define PITCH_LEAST 30              // the camera looks down between these many degrees
#define PITCH_MOST 65
#define VIEW_WIDTH 160              // the least of the field's width the camera shows, panning
#define PAN_SLACK SR_FLOAT_TO_FIXED(1.05f) // the whole width if it stands no further back than this
#define CAMERA_FOVY 30              // the camera's view, top to bottom, in degrees: less than PITCH_LEAST
#define LARGE_HEIGHT 360            // from this many rows the text is in the larger font
#define POSE_BLEND_TICKS 8          // the most ticks an alien takes to blend to its next pose

// How high things float above the floor, in the field's pixels.
#define SHIELD_RISE 10              // how high the shields stand
#define LINTEL_RISE 6               // a shield's lintel's lowest pixel above the floor
#define SAUCER_RISE 22              // the saucer's lowest pixel above the floor
#define MISSILE_RISE 3              // a shot's or bomb's
#define ALIEN_RISE 2                // an alien's
#define ALIEN_SCALE SR_FLOAT_TO_FIXED(1.5f)  // the aliens drawn larger than their sprites' boxes
#define TABLE_SCALE SR_INT32_TO_FIXED(2)     // and the title's figures larger again

// The colours: each palette entry, and a darker shade of it for a figure's limbs.
static uint8_t palette_colors[PALETTE_COUNT][8];

static const sr_3d_material_t material = {
    .ambient = { SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5 },
    .diffuse = { SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10 },
    .alpha = SR_FIXED_1,
    .shading = SR_3D_SHADE_FLAT,
};

// The floor is drawn first and is under everything, so it needs no depth: everything else is
// tested against what the others write.
static const sr_3d_material_t floor_material = {
    .ambient = { SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5, SR_FIXED_1 * 2 / 5 },
    .diffuse = { SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10, SR_FIXED_1 * 7 / 10 },
    .alpha = SR_FIXED_1,
    .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF,
    .shading = SR_3D_SHADE_FLAT,
};

// A mesh and the box it is placed by, in the field's pixels: its model space is the field's
// pixels too, centred on the box, and a model transform scales it by 1 / PIXELS_PER_UNIT.
typedef struct
{
    sr_3d_mesh_t mesh;
    sr_3d_submesh_t submesh;
    int32_t width;
    int32_t height;
    int32_t depth;
} model_t;

// The smallest range that holds positions up to largest from the centre: 2^range above it.
static int8_t positions_range(sr_fixed_t largest)
{
    int8_t range = 0;
    while (SR_INT32_TO_FIXED(1) << range <= largest)
    {
        ++range;
    }
    return range;
}

// A coordinate as a mesh stores it, in 32768ths of 2^range.
static int16_t position_stored(sr_fixed_t coordinate, int8_t range)
{
    return (int16_t)((int64_t)coordinate * ((int64_t)1 << (15 - range)) / SR_FIXED_1);
}

// ---------------------------------------------------------------------------------------------
// Figures: meshes made of parts, each a convex primitive placed by a transform per key frame.
// Every triangle is a strip of its own, so a part's faces can share its vertices. An animated
// figure's parts are each a bone of its skin, which a part's placements move it by: from its
// first, at rest, to each key frame's, which may grow or shrink it uniformly.

#define FIGURE_MAX_FRAMES 4
#define FIGURE_MAX_PARTS 8
#define FIGURE_FRAMES 2             // an alien's
#define SHIELD_STAGES 4             // a shield chunk's key frames, whole to rubble
#define SHIELD_THIRD 7              // a pillar's width: a third of the shield's bits each
#define SHIELD_DEPTH 12             // how deep the shields' chunks are, of their 16 rows
#define FIGURE_MAX_VERTICES 64
#define FIGURE_MAX_TRIANGLES 64
#define RING_MAX 8

typedef struct
{
    model_t model;
    int16_t* positions;                 // at rest
    uint16_t* strips;                   // 3 a triangle
    uint8_t* triangle_colors;           // an index into the palette a triangle
    sr_3d_skin_t skin;                  // an animated figure's: a bone a part
    sr_3d_skin_vertex_t* skin_vertices; // or NULL for a figure that stands still
    int16_t* skin_frames;
} figure_t;

// A primitive: vertices about its middle, and triangles of them in either winding.
typedef struct
{
    sr_fixed_t vertices[RING_MAX + 2][3];
    uint8_t triangles[2 * RING_MAX][3];
    int32_t vertex_count;
    int32_t triangle_count;
} primitive_t;

// A part's placement in a key frame: where its middle is, its size along each axis before it
// turns, and how far it turns about z in degrees (counter-clockwise as the camera sees it). From
// one key frame to another a part's size changes in proportion along every axis, as a bone's
// scale is uniform.
typedef struct
{
    sr_fixed_t position[3];
    sr_fixed_t size[3];
    int32_t turn;
} part_t;

// What a figure is being made of, before it is copied into memory of its own: its vertices at
// rest, as its parts are placed in the first key frame, each on its part.
static struct
{
    sr_fixed_t points[FIGURE_MAX_VERTICES][3];
    uint8_t vertex_parts[FIGURE_MAX_VERTICES];
    part_t parts[FIGURE_MAX_PARTS][FIGURE_MAX_FRAMES];
    uint8_t triangles[FIGURE_MAX_TRIANGLES][3];
    uint16_t colors[FIGURE_MAX_TRIANGLES];
    int32_t vertex_count;
    int32_t triangle_count;
    int32_t part_count;
    int32_t frames;
} builder;

static uint16_t triangle_strip_lengths[FIGURE_MAX_TRIANGLES];

// A ring of n points round y at y = 0 and radius 1, the first at an angle from +x.
static void primitive_ring(primitive_t* p, int32_t n, int32_t angle)
{
    assert(n <= RING_MAX);
    for (int32_t i = 0; i < n; ++i)
    {
        sr_fixed_t sina;
        sr_fixed_t cosa;
        sr_maths_trig(SR_INT32_TO_FIXED((angle + 360 * i / n) % 360), &sina, &cosa);
        p->vertices[i][0] = cosa;
        p->vertices[i][1] = 0;
        p->vertices[i][2] = sina;
    }
    p->vertex_count = n;
    p->triangle_count = 0;
}

static void primitive_triangle(primitive_t* p, int32_t a, int32_t b, int32_t c)
{
    p->triangles[p->triangle_count][0] = (uint8_t)a;
    p->triangles[p->triangle_count][1] = (uint8_t)b;
    p->triangles[p->triangle_count][2] = (uint8_t)c;
    ++p->triangle_count;
}

static void primitive_apex(primitive_t* p, sr_fixed_t y)
{
    p->vertices[p->vertex_count][0] = 0;
    p->vertices[p->vertex_count][1] = y;
    p->vertices[p->vertex_count][2] = 0;
    ++p->vertex_count;
}

// A cone: a ring of n with an apex at y = 1 and a flat base.
static void primitive_cone(primitive_t* p, int32_t n, int32_t angle)
{
    primitive_ring(p, n, angle);
    primitive_apex(p, SR_FIXED_1);
    for (int32_t i = 0; i < n; ++i)
    {
        primitive_triangle(p, n, i, (i + 1) % n);
    }
    for (int32_t i = 1; i < n - 1; ++i)
    {
        primitive_triangle(p, 0, i, i + 1);
    }
}

// A double cone: a ring of n with apexes at y = 1 and -1. With 4 it's an octahedron.
static void primitive_spindle(primitive_t* p, int32_t n, int32_t angle)
{
    primitive_ring(p, n, angle);
    primitive_apex(p, SR_FIXED_1);
    primitive_apex(p, -SR_FIXED_1);
    for (int32_t i = 0; i < n; ++i)
    {
        primitive_triangle(p, n, i, (i + 1) % n);
        primitive_triangle(p, n + 1, i, (i + 1) % n);
    }
}

// A box from -1 to 1.
static void primitive_box(primitive_t* p)
{
    static const uint8_t faces[6][4] = {
        { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 },
    };
    for (int32_t i = 0; i < 8; ++i)
    {
        p->vertices[i][0] = (i & 4) ? SR_FIXED_1 : -SR_FIXED_1;
        p->vertices[i][1] = (i & 2) ? SR_FIXED_1 : -SR_FIXED_1;
        p->vertices[i][2] = (i & 1) ? SR_FIXED_1 : -SR_FIXED_1;
    }
    p->vertex_count = 8;
    p->triangle_count = 0;
    for (int32_t i = 0; i < 6; ++i)
    {
        primitive_triangle(p, faces[i][0], faces[i][1], faces[i][2]);
        primitive_triangle(p, faces[i][0], faces[i][2], faces[i][3]);
    }
}

// Adds a primitive, placed in each key frame, in a colour: 0 the figure's, 1 its darker shade.
static void builder_part(const primitive_t* p, uint16_t color, const part_t* frames)
{
    const int32_t first = builder.vertex_count;
    assert(first + p->vertex_count <= FIGURE_MAX_VERTICES && builder.triangle_count + p->triangle_count <= FIGURE_MAX_TRIANGLES);
    assert(builder.part_count < FIGURE_MAX_PARTS);
    const int32_t index = builder.part_count++;
    for (int32_t f = 0; f < builder.frames; ++f)
    {
        builder.parts[index][f] = frames[f];
    }
    const part_t* part = &frames[0];
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_INT32_TO_FIXED((part->turn + 360) % 360), &sina, &cosa);
    sr_3d_transform_t transform;
    sr_3d_transform_identity(&transform);
    sr_3d_transform_translate(&transform, part->position[0], part->position[1], part->position[2]);
    sr_3d_transform_rotate_z(&transform, sina, cosa);
    sr_3d_transform_scale(&transform, part->size[0], part->size[1], part->size[2]);
    for (int32_t i = 0; i < p->vertex_count; ++i)
    {
        sr_3d_transform_point(builder.points[first + i], &transform, p->vertices[i]);
        builder.vertex_parts[first + i] = (uint8_t)index;
    }
    builder.vertex_count += p->vertex_count;

    // Each triangle wound counter-clockwise from outside: the part is convex, so a face's
    // normal points away from its middle.
    sr_fixed_t middle[3] = { 0, 0, 0 };
    for (int32_t i = 0; i < p->vertex_count; ++i)
    {
        for (int32_t axis = 0; axis < 3; ++axis)
        {
            middle[axis] += builder.points[first + i][axis] / p->vertex_count;
        }
    }
    for (int32_t t = 0; t < p->triangle_count; ++t)
    {
        uint8_t* triangle = builder.triangles[builder.triangle_count];
        triangle[0] = (uint8_t)(first + p->triangles[t][0]);
        triangle[1] = (uint8_t)(first + p->triangles[t][1]);
        triangle[2] = (uint8_t)(first + p->triangles[t][2]);
        const sr_fixed_t* a = builder.points[triangle[0]];
        const sr_fixed_t* b = builder.points[triangle[1]];
        const sr_fixed_t* c = builder.points[triangle[2]];
        const sr_fixed_t ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
        const sr_fixed_t ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        const sr_fixed_t normal[3] = {
            SR_FIXED_MUL(ab[1], ac[2]) - SR_FIXED_MUL(ab[2], ac[1]),
            SR_FIXED_MUL(ab[2], ac[0]) - SR_FIXED_MUL(ab[0], ac[2]),
            SR_FIXED_MUL(ab[0], ac[1]) - SR_FIXED_MUL(ab[1], ac[0]),
        };
        const sr_fixed_t outward = SR_FIXED_MUL(normal[0], a[0] - middle[0]) + SR_FIXED_MUL(normal[1], a[1] - middle[1]) + SR_FIXED_MUL(normal[2], a[2] - middle[2]);
        if (outward < 0)
        {
            const uint8_t swap = triangle[1];
            triangle[1] = triangle[2];
            triangle[2] = swap;
        }
        builder.colors[builder.triangle_count] = color;
        ++builder.triangle_count;
    }
}

static void builder_begin(int32_t frames)
{
    assert(frames <= FIGURE_MAX_FRAMES);
    builder.vertex_count = 0;
    builder.triangle_count = 0;
    builder.part_count = 0;
    builder.frames = frames;
}

// A part's bone in a key frame: from its placement at rest to the pose's, a point x moves to
// pose.position + scale * turn * (x - rest.position), the turn about z by the difference of the
// two turns: a uniform scale, the turn, then the translation returned.
static sr_fixed_t part_bone(const part_t* rest, const part_t* pose, sr_3d_quaternion_t* turn, sr_fixed_t* translation)
{
    const sr_fixed_t scale = SR_FIXED_DIV(pose->size[0], rest->size[0]);
    for (int32_t axis = 1; axis < 3; ++axis)
    {
        const sr_fixed_t axis_scale = SR_FIXED_DIV(pose->size[axis], rest->size[axis]);
        assert(axis_scale - scale < SR_FIXED_1 / 64 && scale - axis_scale < SR_FIXED_1 / 64);
        SR_UNUSED(axis_scale);
    }
    sr_3d_quaternion_rotation(turn, SR_INT32_TO_FIXED(pose->turn - rest->turn), 0, 0, SR_FIXED_1);
    sr_3d_transform_t turning;
    sr_3d_transform_identity(&turning);
    sr_3d_transform_rotate(&turning, turn);
    sr_fixed_t turned[3];
    sr_3d_transform_point(turned, &turning, rest->position);
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        translation[axis] = pose->position[axis] - SR_FIXED_MUL(scale, turned[axis]);
    }
    return scale;
}

// Copies what the builder holds into a figure of its own, placed by a box of this size.
static void builder_end(figure_t* figure, int32_t width, int32_t height, int32_t depth, sr_allocator_t allocator)
{
    memset(figure, 0, sizeof(*figure));
    // An animated figure's bones, worked out first: the range holds their translations as well
    // as the positions, as a skin's translations take the positions' steps.
    const bool animated = builder.frames > 1;
    sr_3d_quaternion_t turns[FIGURE_MAX_FRAMES][FIGURE_MAX_PARTS];
    sr_fixed_t translations[FIGURE_MAX_FRAMES][FIGURE_MAX_PARTS][3];
    sr_fixed_t scales[FIGURE_MAX_FRAMES][FIGURE_MAX_PARTS];
    sr_fixed_t largest = 0;
    for (int32_t f = 0; animated && f < builder.frames; ++f)
    {
        for (int32_t part = 0; part < builder.part_count; ++part)
        {
            scales[f][part] = part_bone(&builder.parts[part][0], &builder.parts[part][f], &turns[f][part], translations[f][part]);
            for (int32_t axis = 0; axis < 3; ++axis)
            {
                const sr_fixed_t c = translations[f][part][axis];
                largest = c > largest ? c : -c > largest ? -c : largest;
            }
        }
    }
    for (int32_t i = 0; i < builder.vertex_count; ++i)
    {
        for (int32_t axis = 0; axis < 3; ++axis)
        {
            const sr_fixed_t c = builder.points[i][axis];
            largest = c > largest ? c : -c > largest ? -c : largest;
        }
    }
    const int8_t range = positions_range(largest);
    figure->positions = (int16_t*)allocator.allocate(allocator.data, (size_t)(builder.vertex_count * 3) * sizeof(int16_t));
    figure->strips = (uint16_t*)allocator.allocate(allocator.data, (size_t)(builder.triangle_count * 3) * sizeof(uint16_t));
    figure->triangle_colors = (uint8_t*)allocator.allocate(allocator.data, (size_t)builder.triangle_count);
    assert(figure->positions != NULL && figure->strips != NULL && figure->triangle_colors != NULL);
    for (int32_t i = 0; i < builder.vertex_count; ++i)
    {
        for (int32_t axis = 0; axis < 3; ++axis)
        {
            figure->positions[i * 3 + axis] = position_stored(builder.points[i][axis], range);
        }
    }
    if (animated)
    {
        // Every vertex on its part's bone alone.
        figure->skin_vertices = (sr_3d_skin_vertex_t*)allocator.allocate(allocator.data, (size_t)builder.vertex_count * sizeof(sr_3d_skin_vertex_t));
        figure->skin_frames = (int16_t*)allocator.allocate(allocator.data, (size_t)(builder.frames * builder.part_count * SR_3D_SKIN_BONE_SIZE) * sizeof(int16_t));
        assert(figure->skin_vertices != NULL && figure->skin_frames != NULL);
        for (int32_t i = 0; i < builder.vertex_count; ++i)
        {
            figure->skin_vertices[i].bones[0] = builder.vertex_parts[i];
            figure->skin_vertices[i].bones[1] = builder.vertex_parts[i];
            figure->skin_vertices[i].weight = 0;
        }
        const int32_t shift = SR_3D_QUATERNION_SHIFT - SR_3D_SKIN_ROTATION_SHIFT;
        const int32_t half = 1 << (shift - 1);
        for (int32_t f = 0; f < builder.frames; ++f)
        {
            for (int32_t part = 0; part < builder.part_count; ++part)
            {
                int16_t* key = &figure->skin_frames[(f * builder.part_count + part) * SR_3D_SKIN_BONE_SIZE];
                const sr_3d_quaternion_t* q = &turns[f][part];
                key[0] = (int16_t)((q->x + half) >> shift);
                key[1] = (int16_t)((q->y + half) >> shift);
                key[2] = (int16_t)((q->z + half) >> shift);
                key[3] = (int16_t)((q->w + half) >> shift);
                for (int32_t axis = 0; axis < 3; ++axis)
                {
                    key[4 + axis] = position_stored(translations[f][part][axis], range);
                }
                key[7] = (int16_t)(((int64_t)scales[f][part] * (1 << SR_3D_SKIN_SCALE_SHIFT) + SR_FIXED_1 / 2) / SR_FIXED_1);
            }
        }
        figure->skin.vertices = figure->skin_vertices;
        figure->skin.rigid_count = (uint16_t)builder.vertex_count;
        figure->skin.frames = figure->skin_frames;
        figure->skin.frames_count = (uint16_t)builder.frames;
        figure->skin.bones_count = (uint8_t)builder.part_count;
    }
    for (int32_t t = 0; t < builder.triangle_count; ++t)
    {
        for (int32_t k = 0; k < 3; ++k)
        {
            figure->strips[t * 3 + k] = builder.triangles[t][k];
        }
        figure->triangle_colors[t] = (uint8_t)builder.colors[t];
    }
    model_t* model = &figure->model;
    model->width = width;
    model->height = height;
    model->depth = depth;
    model->submesh.strips = figure->strips;
    model->submesh.strips_count = (uint16_t)(builder.triangle_count * 3);
    model->submesh.strip_lengths = triangle_strip_lengths;
    model->submesh.strip_lengths_count = (uint16_t)builder.triangle_count;
    model->submesh.triangle_colors = figure->triangle_colors;
    model->submesh.material = &material;
    model->mesh.positions = figure->positions;
    model->mesh.vertices_count = (uint16_t)builder.vertex_count;
    model->mesh.positions_range_log2 = range;
    model->mesh.skin = animated ? &figure->skin : NULL;
    model->mesh.colors = palette_colors[PALETTE_TEXT];
    model->mesh.colors_count = 2;
    model->mesh.submeshes = &model->submesh;
    model->mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&model->mesh);
}

static void figure_destroy(figure_t* figure, sr_allocator_t allocator)
{
    allocator.free(allocator.data, figure->positions);
    allocator.free(allocator.data, figure->strips);
    allocator.free(allocator.data, figure->triangle_colors);
    if (figure->skin_vertices != NULL)
    {
        allocator.free(allocator.data, figure->skin_vertices);
        allocator.free(allocator.data, figure->skin_frames);
    }
}

// The figures, in the field's pixels about their middles. F() is a constant in fixed point.
#define F(x) SR_FLOAT_TO_FIXED(x)
#define STILL(x, y, z, sx, sy, sz, turn) { { { F(x), F(y), F(z) }, { F(sx), F(sy), F(sz) }, turn }, { { F(x), F(y), F(z) }, { F(sx), F(sy), F(sz) }, turn } }
#define MOVING(x, y, z, sx, sy, sz, turn0, turn1) { { { F(x), F(y), F(z) }, { F(sx), F(sy), F(sz) }, turn0 }, { { F(x), F(y), F(z) }, { F(sx), F(sy), F(sz) }, turn1 } }

enum
{
    FIGURE_DRONE,       // a squid: a diamond head and two tentacles that splay and close
    FIGURE_BEETLE,      // a crab: a flat body, claws that rise and fall, and two legs
    FIGURE_JELLY,       // a jellyfish: a dome that squashes, and three tentacles that sway
    FIGURE_CANNON,
    FIGURE_SAUCER,      // turned about its upright as it flies
    FIGURE_STAR,        // a burst: two double cones crossed, spun as it shows
    FIGURE_SHOT,
    FIGURE_BOMB,        // spun about its upright as it falls
    FIGURE_PILLAR_LEFT, // a shield's thirds, each with SHIELD_STAGES key frames from whole to rubble
    FIGURE_LINTEL,
    FIGURE_PILLAR_RIGHT,
    FIGURE_COUNT
};
static figure_t figures[FIGURE_COUNT];

static void figures_create(sr_allocator_t allocator)
{
    for (int32_t i = 0; i < FIGURE_MAX_TRIANGLES; ++i)
    {
        triangle_strip_lengths[i] = 3;
    }
    primitive_t cone3;
    primitive_t cone4;
    primitive_t cone5;
    primitive_t diamond;
    primitive_t spindle8;
    primitive_t star;
    primitive_t box;
    primitive_cone(&cone3, 3, 90);
    primitive_cone(&cone4, 4, 45);
    primitive_cone(&cone5, 5, 90);
    primitive_spindle(&diamond, 4, 0);
    primitive_spindle(&spindle8, 8, 0);
    primitive_spindle(&star, 4, 45);
    primitive_box(&box);

    // The tentacles and limbs are cones turned about z: 0 points up, 180 down, and more turns
    // further counter-clockwise.
    builder_begin(FIGURE_FRAMES);
    const part_t drone_head[] = STILL(0, 1, 0, 3.5f, 3, 2.5f, 0);
    const part_t drone_left[] = MOVING(-1.6f, -1.2f, 0, 0.9f, 3, 0.9f, 155, 175);
    const part_t drone_right[] = MOVING(1.6f, -1.2f, 0, 0.9f, 3, 0.9f, 205, 185);
    builder_part(&diamond, 0, drone_head);
    builder_part(&cone3, 1, drone_left);
    builder_part(&cone3, 1, drone_right);
    builder_end(&figures[FIGURE_DRONE], 12, 8, 6, allocator);

    builder_begin(FIGURE_FRAMES);
    const part_t beetle_body[] = STILL(0, 0, 0, 4.5f, 2.4f, 3, 0);
    const part_t beetle_claw_left[] = MOVING(-3.5f, 0.5f, 0, 0.9f, 3, 0.9f, 50, 100);
    const part_t beetle_claw_right[] = MOVING(3.5f, 0.5f, 0, 0.9f, 3, 0.9f, -50, -100);
    const part_t beetle_leg_left[] = MOVING(-2, -1.5f, 0, 0.7f, 2.5f, 0.7f, 150, 170);
    const part_t beetle_leg_right[] = MOVING(2, -1.5f, 0, 0.7f, 2.5f, 0.7f, 190, 210);
    builder_part(&diamond, 0, beetle_body);
    builder_part(&cone3, 1, beetle_claw_left);
    builder_part(&cone3, 1, beetle_claw_right);
    builder_part(&cone3, 1, beetle_leg_left);
    builder_part(&cone3, 1, beetle_leg_right);
    builder_end(&figures[FIGURE_BEETLE], 12, 8, 6, allocator);

    builder_begin(FIGURE_FRAMES);
    // The dome pulses: smaller in the second frame, its rim where it was.
    const part_t jelly_dome[] = {
        { { 0, F(-0.5f), 0 }, { F(4.5f), F(4), F(3.5f) }, 0 },
        { { 0, F(-0.5f), 0 }, { F(4.5f * 0.88f), F(4 * 0.88f), F(3.5f * 0.88f) }, 0 },
    };
    const part_t jelly_left[] = MOVING(-2.6f, -0.5f, 0, 0.8f, 3.2f, 0.8f, 165, 195);
    const part_t jelly_middle[] = MOVING(0, -0.5f, 0.6f, 0.8f, 3.2f, 0.8f, 195, 165);
    const part_t jelly_right[] = MOVING(2.6f, -0.5f, 0, 0.8f, 3.2f, 0.8f, 165, 195);
    builder_part(&cone5, 0, jelly_dome);
    builder_part(&cone3, 1, jelly_left);
    builder_part(&cone3, 1, jelly_middle);
    builder_part(&cone3, 1, jelly_right);
    builder_end(&figures[FIGURE_JELLY], 12, 8, 6, allocator);

    // The rest stand still: one key frame each.
    builder_begin(1);
    const part_t cannon_base[] = STILL(0, -2, 0, 6, 2, 4, 0);
    const part_t cannon_turret[] = STILL(0, 0, 0, 3.5f, 3, 3, 0);
    const part_t cannon_barrel[] = STILL(0, 1, -3.5f, 0.7f, 0.7f, 3, 0);
    builder_part(&box, 0, cannon_base);
    builder_part(&cone4, 0, cannon_turret);
    builder_part(&box, 1, cannon_barrel);
    builder_end(&figures[FIGURE_CANNON], 13, 8, 8, allocator);

    builder_begin(1);
    const part_t saucer_disc[] = STILL(0, -0.5f, 0, 8, 1.6f, 8, 0);
    const part_t saucer_dome[] = STILL(0, 0.5f, 0, 3, 2.5f, 3, 0);
    builder_part(&spindle8, 0, saucer_disc);
    builder_part(&cone4, 1, saucer_dome);
    builder_end(&figures[FIGURE_SAUCER], 16, 7, 16, allocator);

    builder_begin(1);
    const part_t star_flat[] = STILL(0, 0, 0, 6, 1.5f, 6, 0);
    const part_t star_tall[] = STILL(0, 0, 0, 1.5f, 5, 1.5f, 45);
    builder_part(&star, 0, star_flat);
    builder_part(&star, 0, star_tall);
    builder_end(&figures[FIGURE_STAR], 12, 8, 12, allocator);

    builder_begin(1);
    const part_t shot[] = STILL(0, 0, 0, 0.6f, 0.6f, SHOT_HEIGHT / 2.0f, 0);
    builder_part(&box, 0, shot);
    builder_end(&figures[FIGURE_SHOT], 1, 1, SHOT_HEIGHT, allocator);

    builder_begin(1);
    const part_t bomb[] = STILL(0, 0, 0, 1.4f, 3, 1.4f, 0);
    builder_part(&diamond, 0, bomb);
    builder_end(&figures[FIGURE_BOMB], 3, 6, 3, allocator);

    // A shield's chunks: whole, chipped and tipped, broken, and fallen to rubble, each smaller
    // with its foot where it was. The right pillar is the left's mirror.
#define PILLAR(scale, turn) { { 0, F(-5 + 5 * (scale)), 0 }, { F(3.5f * (scale)), F(5 * (scale)), F(6 * (scale)) }, turn }
    builder_begin(SHIELD_STAGES);
    const part_t pillar_left[SHIELD_STAGES] = { PILLAR(1, 0), PILLAR(0.8f, 6), PILLAR(0.5f, -10), PILLAR(0.25f, 3) };
#undef PILLAR
    builder_part(&box, 0, pillar_left);
    builder_end(&figures[FIGURE_PILLAR_LEFT], SHIELD_THIRD, SHIELD_RISE, SHIELD_DEPTH, allocator);

    builder_begin(SHIELD_STAGES);
    part_t pillar_right[SHIELD_STAGES];
    for (int32_t i = 0; i < SHIELD_STAGES; ++i)
    {
        pillar_right[i] = pillar_left[i];
        pillar_right[i].turn = -pillar_left[i].turn;
    }
    builder_part(&box, 0, pillar_right);
    builder_end(&figures[FIGURE_PILLAR_RIGHT], SHIELD_THIRD, SHIELD_RISE, SHIELD_DEPTH, allocator);

    builder_begin(SHIELD_STAGES);
#define LINTEL(y, scale, turn) { { 0, F(y), 0 }, { F(4 * (scale)), F(2 * (scale)), F(6 * (scale)) }, turn }
    const part_t lintel[SHIELD_STAGES] = { LINTEL(0, 1, 0), LINTEL(-0.5f, 0.85f, -5), LINTEL(-2, 0.6f, 8), LINTEL(-5.4f, 0.3f, 0) };
#undef LINTEL
    builder_part(&box, 0, lintel);
    builder_end(&figures[FIGURE_LINTEL], SHIELD_WIDTH - 2 * SHIELD_THIRD, SHIELD_RISE - LINTEL_RISE, SHIELD_DEPTH, allocator);
}

#undef F
#undef STILL
#undef MOVING

// ---------------------------------------------------------------------------------------------
// The floor: the field, a checkerboard of squares, and the ground round it out past the screen's
// edges, so that the floor covers every pixel and the frame needs no clear. It is a grid whose
// lines are the squares' and one more each side, where the screen's corners meet the ground:
// every cell shares its corners with its neighbours, so no pixel falls between them. Made again
// as the camera moves.

#define FLOOR_SQUARE 16             // the floor's squares, in the field's pixels
#define FLOOR_ROWS ((GROUND_Y + FLOOR_SQUARE - 1) / FLOOR_SQUARE)
#define FLOOR_COLUMNS (FIELD_WIDTH / FLOOR_SQUARE)
#define FLOOR_QUADS ((FLOOR_COLUMNS + 2) * (FLOOR_ROWS + 2))

// The squares' two colours, then the ground's round them.
static const uint8_t floor_colors[] = { 16, 22, 44, 255, 24, 32, 60, 255, 9, 11, 24, 255 };
static int16_t floor_positions[FLOOR_QUADS * 4 * 3];
static uint16_t floor_strips[FLOOR_QUADS * 4];
static uint16_t floor_strip_lengths[FLOOR_QUADS];
static uint8_t floor_triangle_colors[FLOOR_QUADS * 2];  // a quad's two triangles
static model_t floor_model;
static int32_t floor_left;          // the field's x of the floor's left edge
static int32_t floor_front;         // and its y of the floor's nearest

// Makes the floor reach from left to right across the field's x, and from far to near in its y,
// in its pixels: left at most -1 and right at least FIELD_WIDTH + 1, far at most -1 and near at
// least FLOOR_ROWS * FLOOR_SQUARE + 1.
static void floor_create(int32_t left, int32_t right, int32_t far, int32_t near)
{
    int32_t xs[FLOOR_COLUMNS + 3];
    int32_t zs[FLOOR_ROWS + 3];
    xs[0] = left;
    xs[FLOOR_COLUMNS + 2] = right;
    for (int32_t i = 0; i <= FLOOR_COLUMNS; ++i)
    {
        xs[i + 1] = i * FLOOR_SQUARE;
    }
    zs[0] = far;
    zs[FLOOR_ROWS + 2] = near;
    for (int32_t i = 0; i <= FLOOR_ROWS; ++i)
    {
        zs[i + 1] = i * FLOOR_SQUARE;
    }
    model_t* m = &floor_model;
    m->width = right - left;
    m->height = 0;
    m->depth = near - far;
    floor_left = left;
    floor_front = near;
    const int8_t range = positions_range(SR_INT32_TO_FIXED(m->width > m->depth ? m->width : m->depth) / 2);
    for (int32_t quad = 0; quad < FLOOR_QUADS; ++quad)
    {
        const int32_t row = quad / (FLOOR_COLUMNS + 2);
        const int32_t column = quad % (FLOOR_COLUMNS + 2);
        const bool ground = row == 0 || column == 0 || row == FLOOR_ROWS + 1 || column == FLOOR_COLUMNS + 1;
        // Far left, near left, far right, near right: counter-clockwise from above.
        for (int32_t i = 0; i < 4; ++i)
        {
            const int32_t vertex = quad * 4 + i;
            const int32_t x = xs[column + i / 2] - left;
            const int32_t z = zs[row + i % 2] - far;
            floor_positions[vertex * 3 + 0] = position_stored(SR_INT32_TO_FIXED(2 * x - m->width) / 2, range);
            floor_positions[vertex * 3 + 1] = 0;
            floor_positions[vertex * 3 + 2] = position_stored(SR_INT32_TO_FIXED(2 * z - m->depth) / 2, range);
            floor_strips[vertex] = (uint16_t)vertex;
        }
        floor_triangle_colors[quad * 2] = floor_triangle_colors[quad * 2 + 1] = (uint8_t)(ground ? 2 : (row + column) & 1);
        floor_strip_lengths[quad] = 4;
    }
    m->submesh.strips = floor_strips;
    m->submesh.strips_count = FLOOR_QUADS * 4;
    m->submesh.strip_lengths = floor_strip_lengths;
    m->submesh.strip_lengths_count = FLOOR_QUADS;
    m->submesh.triangle_colors = floor_triangle_colors;
    m->submesh.material = &floor_material;
    m->mesh.positions = floor_positions;
    m->mesh.vertices_count = FLOOR_QUADS * 4;
    m->mesh.positions_range_log2 = range;
    m->mesh.colors = floor_colors;
    m->mesh.colors_count = sizeof(floor_colors) / 4;
    m->mesh.submeshes = &m->submesh;
    m->mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&m->mesh);
}

// ---------------------------------------------------------------------------------------------
// The scene.

// Each shield third's bits when whole, and how many each shield has left as of the changes
// counted.
static int32_t shield_bits_whole[3];
static int32_t shield_bits_left[SHIELD_COUNT][3];
static uint32_t shield_versions_counted[SHIELD_COUNT];

// The first column of a shield's third: a pillar, the lintel between, the other pillar.
static int32_t shield_third_left(int32_t third)
{
    return third == 0 ? 0 : third == 1 ? SHIELD_THIRD : SHIELD_WIDTH - SHIELD_THIRD;
}

static void shield_count(int32_t shield, int32_t* counts)
{
    for (int32_t third = 0; third < 3; ++third)
    {
        const int32_t left = shield_third_left(third);
        const int32_t right = third == 2 ? SHIELD_WIDTH : shield_third_left(third + 1);
        counts[third] = 0;
        for (int32_t y = 0; y < SHIELD_HEIGHT; ++y)
        {
            for (int32_t x = left; x < right; ++x)
            {
                counts[third] += shield_pixel(shield, x, y) ? 1 : 0;
            }
        }
    }
}

// The meshes drawn this frame, each a model's in its colour: they stay as they are until the
// frame is presented, as sr_3d_draw_mesh needs.
#define MAX_MESHES 80
static sr_3d_mesh_t frame_meshes[MAX_MESHES];
static uint32_t frame_mesh_count;

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static sr_3d_light_t light;
static const sr_font_t* font;
static const sr_font_t* title_font;
static platform_screen_t screen;

// The cannon's row on the screen, for touches: where the field's left and right edges land.
static int32_t cannon_row_left;
static int32_t cannon_row_right;

// A length in the field's pixels, in world units.
static sr_fixed_t world(int32_t pixels)
{
    return SR_INT32_TO_FIXED(pixels) / PIXELS_PER_UNIT;
}

// How a model is placed besides where: its pose, how far it turns about its upright and about
// the camera's line, in degrees, and its size.
typedef struct
{
    sr_3d_pose_t pose;
    int32_t turn_y;
    int32_t turn_z;
    sr_fixed_t scale;
} placing_t;

static const placing_t placed_as_made = { { 0, 0, 0 }, 0, 0, SR_FIXED_1 };

// Draws a model, in a palette colour (-1 for its own), its box's left column, front row (the
// field's y it reaches down to, towards the camera) and lowest pixel above the floor given in the
// field's pixels.
static void draw_model(const model_t* model, int32_t color, int32_t left, int32_t front, int32_t rise, const placing_t* placing)
{
    if (frame_mesh_count >= MAX_MESHES || model->mesh.vertices_count == 0)
    {
        return;
    }
    sr_3d_mesh_t* mesh = &frame_meshes[frame_mesh_count++];
    *mesh = model->mesh;
    if (color >= 0)
    {
        mesh->colors = palette_colors[color];
    }
    // The box's centre, in half pixels, then the turns, then scaled from the field's pixels to
    // world units.
    sr_3d_transform_t transform;
    sr_3d_transform_identity(&transform);
    sr_3d_transform_translate(&transform,
                              world(2 * left + model->width - FIELD_WIDTH) / 2,
                              world(2 * rise + model->height) / 2,
                              world(2 * (front - CANNON_Y) - model->depth) / 2);
    sr_fixed_t sina;
    sr_fixed_t cosa;
    if (placing->turn_y != 0)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(((placing->turn_y % 360) + 360) % 360), &sina, &cosa);
        sr_3d_transform_rotate_y(&transform, sina, cosa);
    }
    if (placing->turn_z != 0)
    {
        sr_maths_trig(SR_INT32_TO_FIXED(((placing->turn_z % 360) + 360) % 360), &sina, &cosa);
        sr_3d_transform_rotate_z(&transform, sina, cosa);
    }
    const sr_fixed_t scale = SR_FIXED_MUL(world(1), placing->scale);
    sr_3d_transform_scale(&transform, scale, scale, scale);
    sr_3d_draw_mesh(display->backbuffer, z_buffer, &camera, &light, mesh, &placing->pose, &transform);
}

// A figure in place of a sprite: its box's front is the sprite's bottom row.
static void draw_figure(int32_t figure, int32_t color, int32_t x, int32_t y, int32_t sprite_rows, int32_t rise, const placing_t* placing)
{
    draw_model(&figures[figure].model, color, x, y + sprite_rows, rise, placing);
}

// An alien's figure for its sprite, and its pose: blending to the key frame of the sprite's
// frame over the ticks since it changed.
static int32_t alien_figure(int32_t sprite)
{
    return sprite == SPRITE_DRONE_0 ? FIGURE_DRONE : sprite == SPRITE_BEETLE_0 ? FIGURE_BEETLE : FIGURE_JELLY;
}

static sr_3d_pose_t alien_pose(int32_t frame, int32_t ticks_since, int32_t interval)
{
    const int32_t blend_ticks = interval < POSE_BLEND_TICKS ? (interval < 1 ? 1 : interval) : POSE_BLEND_TICKS;
    const int32_t ticks = ticks_since < blend_ticks ? ticks_since : blend_ticks;
    sr_3d_pose_t pose = { (uint16_t)(1 - frame), (uint16_t)frame, SR_INT32_TO_FIXED(ticks) / blend_ticks };
    return pose;
}

// A burst: a star that spins, and shrinks away over its last ticks.
static void draw_star(const blast_t* blast, int32_t rise, sr_fixed_t size)
{
    placing_t placing = placed_as_made;
    placing.turn_y = (int32_t)(game.tick * 17 % 360);
    placing.turn_z = (int32_t)(game.tick * 11 % 360);
    const int32_t ticks = blast->ticks < 8 ? blast->ticks : 8;
    placing.scale = SR_FIXED_MUL(size, SR_FIXED_1 / 3 + SR_INT32_TO_FIXED(ticks) * 2 / 3 / 8);
    draw_figure(FIGURE_STAR, blast->color, blast->x, blast->y, 8, rise, &placing);
}

// A shield's chunks, each blended through its stages by how much of its third has worn away.
static void draw_shield(int32_t shield)
{
    static const int32_t chunks[3] = { FIGURE_PILLAR_LEFT, FIGURE_LINTEL, FIGURE_PILLAR_RIGHT };
    for (int32_t third = 0; third < 3; ++third)
    {
        const int32_t left = shield_bits_left[shield][third];
        if (left == 0)
        {
            continue;
        }
        // From whole, the first key frame, to the last as the last bit goes.
        const int32_t worn = shield_bits_whole[third] - left;
        const sr_fixed_t stage = SR_INT32_TO_FIXED(worn * (SHIELD_STAGES - 1)) / shield_bits_whole[third];
        placing_t placing = placed_as_made;
        placing.pose.frame = (uint16_t)SR_FIXED_TO_INT32(stage);
        placing.pose.next_frame = (uint16_t)(placing.pose.frame + 1 < SHIELD_STAGES ? placing.pose.frame + 1 : placing.pose.frame);
        placing.pose.blend = stage - SR_INT32_TO_FIXED(placing.pose.frame);
        draw_model(&figures[chunks[third]].model, PALETTE_SHIELD, shield_x[shield] + shield_third_left(third), SHIELD_Y + SHIELD_DEPTH, third == 1 ? LINTEL_RISE : 0, &placing);
    }
}

static void draw_play(void)
{
    draw_model(&floor_model, -1, floor_left, floor_front, 0, &placed_as_made);
    placing_t placing = placed_as_made;
    placing.pose = alien_pose(game.march_frame, game.march_interval - game.march_ticks, game.march_interval);
    placing.scale = ALIEN_SCALE;
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        const int32_t figure = alien_figure(row_sprite[row]);
        for (int32_t column = 0; column < FORMATION_COLUMNS; ++column)
        {
            if (game.alive[row] & (1u << column))
            {
                draw_figure(figure, row_palette[row], alien_x(column), alien_y(row), sprite_height(SPRITE_DRONE_0), ALIEN_RISE, &placing);
            }
        }
    }
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        draw_shield(i);
    }
    if (game.saucer_active)
    {
        placing = placed_as_made;
        placing.turn_y = (int32_t)(game.tick * 6 % 360);
        draw_figure(FIGURE_SAUCER, PALETTE_SAUCER, game.saucer_x, SAUCER_Y, sprite_height(SPRITE_SAUCER), SAUCER_RISE, &placing);
    }
    for (int32_t i = 0; i < BLAST_COUNT; ++i)
    {
        const blast_t* blast = &game.blasts[i];
        if (blast->ticks > 0)
        {
            // Up where the saucer flies if it's there; on the floor otherwise. A spark is smaller.
            const int32_t rise = blast->y < SAUCER_Y + 4 ? SAUCER_RISE : 0;
            draw_star(blast, rise, blast->sprite == SPRITE_SPARK ? SR_FIXED_1 / 2 : SR_FIXED_1);
        }
    }
    if (game.shot.active)
    {
        draw_figure(FIGURE_SHOT, PALETTE_SHOT, game.shot.x, game.shot.y, SHOT_HEIGHT, MISSILE_RISE, &placed_as_made);
    }
    placing = placed_as_made;
    placing.turn_y = (int32_t)(game.tick * 20 % 360);
    for (int32_t i = 0; i < BOMB_COUNT; ++i)
    {
        const missile_t* bomb = &game.bombs[i];
        if (bomb->active)
        {
            draw_figure(FIGURE_BOMB, PALETTE_BOMB, bomb->x, bomb->y, sprite_height(SPRITE_BOMB_0), MISSILE_RISE, &placing);
        }
    }
    if (game.state == STATE_CANNON_HIT)
    {
        // The cannon bursts, over and over until the next life.
        const blast_t burst = { 8 - (int32_t)(game.tick % 8), game.cannon_x, CANNON_Y, SPRITE_BURST, PALETTE_CANNON };
        draw_star(&burst, 0, SR_FIXED_1 * 3 / 2);
    }
    else if (game.state != STATE_GAME_OVER)
    {
        draw_figure(FIGURE_CANNON, PALETTE_CANNON, game.cannon_x, CANNON_Y, sprite_height(SPRITE_CANNON), 0, &placed_as_made);
    }
}

// The title: the score table's figures in a column on the floor, turning to and fro and
// marching on the spot.
#define TABLE_X 64
#define TABLE_Y 40
#define TABLE_SPACING 30
static const int32_t table_figures[] = { FIGURE_SAUCER, FIGURE_DRONE, FIGURE_BEETLE, FIGURE_JELLY };
static const int32_t table_colors[] = { PALETTE_SAUCER, PALETTE_DRONE, PALETTE_BEETLE, PALETTE_JELLY };
static const char* const table_points[] = { "= ? MYSTERY", "= 30 POINTS", "= 20 POINTS", "= 10 POINTS" };
#define TABLE_COUNT 4

static void draw_title(void)
{
    draw_model(&floor_model, -1, floor_left, floor_front, 0, &placed_as_made);
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_INT32_TO_FIXED((int32_t)(game.tick * 3 % 360)), &sina, &cosa);
    placing_t placing = placed_as_made;
    placing.pose = alien_pose((int32_t)((game.tick / 30) & 1), (int32_t)(game.tick % 30), 30);
    placing.turn_y = SR_FIXED_TO_INT32(sina * 35);
    placing.scale = TABLE_SCALE;
    for (int32_t i = 0; i < TABLE_COUNT; ++i)
    {
        const model_t* model = &figures[table_figures[i]].model;
        draw_model(model, table_colors[i], TABLE_X - model->width / 2, TABLE_Y + i * TABLE_SPACING + 8, model->height / 2, &placing);
    }
}

// ---------------------------------------------------------------------------------------------
// The camera.

// Where a point of the world lands on the screen, in pixels; false if it's behind the camera.
static bool project(const sr_fixed_t* point, sr_fixed_t* x, sr_fixed_t* y)
{
    // Into view space: the camera's transform is a rotation and a translation, so its inverse
    // is the rotation's transpose.
    sr_fixed_t d[3];
    sr_fixed_t v[3];
    for (int32_t i = 0; i < 3; ++i)
    {
        d[i] = point[i] - camera.transform.t[i];
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        v[i] = SR_FIXED_MUL(camera.transform.m[0][i], d[0]) + SR_FIXED_MUL(camera.transform.m[1][i], d[1]) + SR_FIXED_MUL(camera.transform.m[2][i], d[2]);
    }
    if (v[2] > -SR_FIXED_1 / 16)
    {
        return false;
    }
    *x = camera.half_width + SR_FIXED_MUL(SR_FIXED_DIV(SR_FIXED_MUL(camera.projection.x_scale, v[0]), -v[2]), camera.half_width);
    *y = camera.half_height - SR_FIXED_MUL(SR_FIXED_DIV(SR_FIXED_MUL(camera.projection.y_scale, v[1]), -v[2]), camera.half_height);
    return true;
}

// A point of the field in the world: its x and y, and a height above the floor, in its pixels.
static void field_point(sr_fixed_t* point, int32_t x, int32_t y, int32_t rise)
{
    point[0] = world(x - FIELD_WIDTH / 2);
    point[1] = world(rise);
    point[2] = world(y - CANNON_Y);
}

// How the camera stands, as camera_fit picks it, and where it has panned to.
static int32_t camera_pitch;
static sr_fixed_t camera_distance;
static int32_t camera_view_width;   // how much of the field's width it shows
static sr_fixed_t camera_pan;       // the field's x it looks along, in its pixels

// Places the camera looking down the field along its x pan, at a pitch and a distance from the
// middle of the field's length.
static void camera_place(int32_t pitch, sr_fixed_t distance, sr_fixed_t pan)
{
    sr_fixed_t sin_pitch;
    sr_fixed_t cos_pitch;
    sr_maths_trig(SR_INT32_TO_FIXED(pitch), &sin_pitch, &cos_pitch);
    sr_fixed_t target[3];
    field_point(target, FIELD_WIDTH / 2, (SAUCER_Y + GROUND_Y) / 2, 0);
    target[0] = (pan - SR_INT32_TO_FIXED(FIELD_WIDTH / 2)) / PIXELS_PER_UNIT;
    const sr_fixed_t eye[3] = { target[0], target[1] + SR_FIXED_MUL(distance, sin_pitch), target[2] + SR_FIXED_MUL(distance, cos_pitch) };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);
}

// The cannon's row on the screen, for touches: x is linear across the screen at one depth.
static void cannon_row_find(void)
{
    sr_fixed_t point[3];
    sr_fixed_t x;
    sr_fixed_t y;
    field_point(point, 0, CANNON_Y, 4);
    project(point, &x, &y);
    cannon_row_left = SR_FIXED_TO_INT32(x);
    field_point(point, FIELD_WIDTH, CANNON_Y, 4);
    project(point, &x, &y);
    cannon_row_right = SR_FIXED_TO_INT32(x);
}

// Places the camera for the backbuffer's size: as near as it can stand with a view_width wide
// stretch of the field, its whole length, inside the safe area, below a line of text and above
// another, at the pitch that lets it stand nearest. A wide screen takes a shallow view, a tall
// one a steep one. Returns its distance.
static sr_fixed_t camera_fit_width(int32_t view_width, int32_t left, int32_t right, int32_t top, int32_t bottom)
{
    // The corners of what's in play: the floor's, and the saucer's lane above its far edge.
    const int32_t first = (FIELD_WIDTH - view_width) / 2;
    const int32_t last = first + view_width;
    sr_fixed_t corners[6][3];
    field_point(corners[0], first, 0, 0);
    field_point(corners[1], last, 0, 0);
    field_point(corners[2], first, GROUND_Y, 0);
    field_point(corners[3], last, GROUND_Y, 0);
    field_point(corners[4], first, SAUCER_Y, SAUCER_RISE + 8);
    field_point(corners[5], last, SAUCER_Y, SAUCER_RISE + 8);

    // At each pitch, from further back each step until it all fits, or until it's further than
    // the best pitch so far.
    camera_pitch = PITCH_LEAST;
    camera_distance = SR_INT32_TO_FIXED(400);
    for (int32_t pitch = PITCH_LEAST; pitch <= PITCH_MOST; pitch += 5)
    {
        for (sr_fixed_t distance = SR_INT32_TO_FIXED(4); distance < camera_distance; distance += SR_FIXED_1 / 4)
        {
            camera_place(pitch, distance, SR_INT32_TO_FIXED(FIELD_WIDTH / 2));
            bool fits = true;
            for (int32_t i = 0; i < 6 && fits; ++i)
            {
                sr_fixed_t x;
                sr_fixed_t y;
                fits = project(corners[i], &x, &y) && x >= SR_INT32_TO_FIXED(left) && x <= SR_INT32_TO_FIXED(right) &&
                       y >= SR_INT32_TO_FIXED(top) && y <= SR_INT32_TO_FIXED(bottom);
            }
            if (fits)
            {
                camera_pitch = pitch;
                camera_distance = distance;
            }
        }
    }
    return camera_distance;
}

// The furthest the camera pans each way, in the field's pixels.
static sr_fixed_t pan_least(void)
{
    return SR_INT32_TO_FIXED(camera_view_width / 2);
}

static sr_fixed_t pan_most(void)
{
    return SR_INT32_TO_FIXED(FIELD_WIDTH - camera_view_width / 2);
}

// Places the camera for the backbuffer's size: showing the field's whole width where that lets
// it stand about as near, as a wide screen does; VIEW_WIDTH of it otherwise, panning to follow
// the cannon. Then makes the floor reach past the screen's corners wherever it pans.
static void camera_fit(const sr_backbuffer_t* backbuffer)
{
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(CAMERA_FOVY), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 4, SR_INT32_TO_FIXED(200));

    const int32_t left = screen.inset_left;
    const int32_t right = backbuffer->width - screen.inset_right;
    const int32_t top = screen.inset_top + font->y_advance + 2;
    const int32_t bottom = backbuffer->height - screen.inset_bottom - font->y_advance - 2;
    const sr_fixed_t panning = camera_fit_width(VIEW_WIDTH, left, right, top, bottom);
    if (camera_fit_width(FIELD_WIDTH, left, right, top, bottom) <= SR_FIXED_MUL(panning, PAN_SLACK))
    {
        camera_view_width = FIELD_WIDTH;
    }
    else
    {
        camera_view_width = VIEW_WIDTH;
        camera_fit_width(VIEW_WIDTH, left, right, top, bottom);
    }

    // Where the screen's corners meet the ground, panned each way: the camera looks down by more
    // than half its view, so each does, and the floor reaches a square past the furthest.
    int32_t reach_left = -FLOOR_SQUARE;
    int32_t reach_right = FIELD_WIDTH + FLOOR_SQUARE;
    int32_t reach_far = -FLOOR_SQUARE;
    int32_t reach_near = (FLOOR_ROWS + 1) * FLOOR_SQUARE;
    for (int32_t corner = 0; corner < 8; ++corner)
    {
        camera_place(camera_pitch, camera_distance, corner & 4 ? pan_most() : pan_least());
        // The corner's direction in view space, then in the world.
        const sr_fixed_t view[3] = {
            SR_FIXED_DIV(corner & 1 ? SR_FIXED_1 : -SR_FIXED_1, camera.projection.x_scale),
            SR_FIXED_DIV(corner & 2 ? SR_FIXED_1 : -SR_FIXED_1, camera.projection.y_scale),
            -SR_FIXED_1,
        };
        sr_fixed_t direction[3];
        for (int32_t i = 0; i < 3; ++i)
        {
            direction[i] = SR_FIXED_MUL(camera.transform.m[i][0], view[0]) + SR_FIXED_MUL(camera.transform.m[i][1], view[1]) + SR_FIXED_MUL(camera.transform.m[i][2], view[2]);
        }
        assert(direction[1] < 0);
        const sr_fixed_t t = SR_FIXED_DIV(camera.transform.t[1], -direction[1]);
        const int32_t x = SR_FIXED_TO_INT32((camera.transform.t[0] + SR_FIXED_MUL(t, direction[0])) * PIXELS_PER_UNIT) + FIELD_WIDTH / 2;
        const int32_t z = SR_FIXED_TO_INT32((camera.transform.t[2] + SR_FIXED_MUL(t, direction[2])) * PIXELS_PER_UNIT) + CANNON_Y;
        reach_left = x - FLOOR_SQUARE < reach_left ? x - FLOOR_SQUARE : reach_left;
        reach_right = x + FLOOR_SQUARE > reach_right ? x + FLOOR_SQUARE : reach_right;
        reach_far = z - FLOOR_SQUARE < reach_far ? z - FLOOR_SQUARE : reach_far;
        reach_near = z + FLOOR_SQUARE > reach_near ? z + FLOOR_SQUARE : reach_near;
    }
    floor_create(reach_left, reach_right, reach_far, reach_near);
    camera_pan = SR_INT32_TO_FIXED(FIELD_WIDTH / 2);
    camera_pan = camera_pan < pan_least() ? pan_least() : camera_pan > pan_most() ? pan_most() : camera_pan;
    camera_place(camera_pitch, camera_distance, camera_pan);
    cannon_row_find();
}

// Pans the camera an eighth of the way each frame towards the cannon, as far as it pans.
static void camera_follow(void)
{
    sr_fixed_t target = SR_INT32_TO_FIXED(FIELD_WIDTH / 2);
    if (game.state != STATE_TITLE)
    {
        target = SR_INT32_TO_FIXED(game.cannon_x + sprite_width(SPRITE_CANNON) / 2);
    }
    target = target < pan_least() ? pan_least() : target > pan_most() ? pan_most() : target;
    camera_pan += (target - camera_pan) / 8;
    camera_place(camera_pitch, camera_distance, camera_pan);
    cannon_row_find();
}

static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL)
    {
        sr_3d_z_buffer_destroy(z_buffer);
    }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
    assert(z_buffer != NULL);
    platform_screen(&screen);
    font = backbuffer->height >= LARGE_HEIGHT ? noto_sans_mono_regular_13pt_7b() : minogram_6x10();
    camera_fit(backbuffer);
}

// ---------------------------------------------------------------------------------------------
// The text over the scene.

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } align_t;

// Text with its layout box's top at a row: x is the box's left column, or if centred, its
// middle; right aligned, its right edge.
static void draw_text(sr_backbuffer_t* backbuffer, const sr_font_t* text_font, const char* text, int32_t x, int32_t y, align_t align, int32_t color)
{
    const uint32_t length = (uint32_t)strlen(text);
    int16_t w;
    int16_t h;
    sr_font_text_size(text_font, length, text, &w, &h);
    x -= align == ALIGN_CENTER ? w / 2 : align == ALIGN_RIGHT ? w : 0;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, (int16_t)x, (int16_t)(y + text_font->baseline), 0, 0, text_font, sr_pixel(0xff000000u | palette[color]));
}

// The text a frame draws: a banded display draws it when the frame is presented, so it can't
// be on the stack.
static char score_text[24];
static char high_score_text[24];
static char lives_text[16];
static char banner_text[24];
static char saucer_score_text[8];

static void draw_overlay(sr_backbuffer_t* backbuffer)
{
    const int32_t left = screen.inset_left;
    const int32_t right = backbuffer->width - screen.inset_right;
    const int32_t middle = (left + right) / 2;
    const int32_t top = screen.inset_top;
    const int32_t bottom = backbuffer->height - screen.inset_bottom - font->y_advance;
    snprintf(score_text, sizeof(score_text), "SCORE %05u", (unsigned)game.score);
    snprintf(high_score_text, sizeof(high_score_text), "HI %05u", (unsigned)game.high_score);
    draw_text(backbuffer, font, score_text, left, top, ALIGN_LEFT, PALETTE_TEXT);
    draw_text(backbuffer, font, high_score_text, right, top, ALIGN_RIGHT, PALETTE_TEXT);

    if (game.state == STATE_TITLE)
    {
        // Spaced out where it fits.
        static const char spaced[] = "A L I E N   M A R C H   3 D";
        int16_t w;
        int16_t h;
        sr_font_text_size(title_font, sizeof(spaced) - 1, spaced, &w, &h);
        draw_text(backbuffer, title_font, w <= right - left ? spaced : "ALIEN MARCH 3D", middle, top + font->y_advance + 4, ALIGN_CENTER, PALETTE_TEXT);
        // Each model's points beside it.
        for (int32_t i = 0; i < TABLE_COUNT; ++i)
        {
            sr_fixed_t point[3];
            sr_fixed_t x;
            sr_fixed_t y;
            field_point(point, TABLE_X + 20, TABLE_Y + i * TABLE_SPACING + 4, 4);
            if (project(point, &x, &y))
            {
                draw_text(backbuffer, minogram_6x10(), table_points[i], SR_FIXED_TO_INT32(x), SR_FIXED_TO_INT32(y) - 5, ALIGN_LEFT, table_colors[i]);
            }
        }
        if ((game.tick / 30) % 3 != 0)
        {
            draw_text(backbuffer, font, "PRESS A BUTTON OR TAP", middle, bottom, ALIGN_CENTER, PALETTE_SCORE);
        }
        return;
    }

    snprintf(lives_text, sizeof(lives_text), "LIVES %d", (int)game.lives);
    draw_text(backbuffer, font, lives_text, left, bottom, ALIGN_LEFT, PALETTE_CANNON);
    snprintf(banner_text, sizeof(banner_text), "WAVE %d", (int)game.wave);
    draw_text(backbuffer, font, banner_text, right, bottom, ALIGN_RIGHT, PALETTE_TEXT);
    if (game.saucer_score_ticks > 0)
    {
        sr_fixed_t point[3];
        sr_fixed_t x;
        sr_fixed_t y;
        field_point(point, game.saucer_score_x + sprite_width(SPRITE_SAUCER) / 2, SAUCER_Y, SAUCER_RISE + 12);
        if (project(point, &x, &y))
        {
            snprintf(saucer_score_text, sizeof(saucer_score_text), "%u", (unsigned)game.saucer_score);
            draw_text(backbuffer, minogram_6x10(), saucer_score_text, SR_FIXED_TO_INT32(x), SR_FIXED_TO_INT32(y) - 10, ALIGN_CENTER, PALETTE_SAUCER);
        }
    }
    const int32_t centre_y = backbuffer->height / 2 - font->y_advance;
    if (game.state == STATE_WAVE_CLEAR)
    {
        snprintf(banner_text, sizeof(banner_text), "WAVE %d", (int)(game.wave + 1));
        draw_text(backbuffer, font, banner_text, middle, centre_y, ALIGN_CENTER, PALETTE_SCORE);
    }
    else if (game.state == STATE_GAME_OVER)
    {
        draw_text(backbuffer, title_font, "GAME OVER", middle, centre_y, ALIGN_CENTER, PALETTE_TEXT);
        if (game.state_ticks >= TICKS_PER_SECOND)
        {
            draw_text(backbuffer, font, "PRESS TO PLAY", middle, centre_y + font->y_advance + 4, ALIGN_CENTER, PALETTE_TEXT);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The app.

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel.
    config->width = DISPLAY_WIDTH;
    config->height = DISPLAY_HEIGHT;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    const sr_allocator_t allocator = display->backbuffer->allocator;
    for (int32_t i = 0; i < PALETTE_COUNT; ++i)
    {
        // The colour, then a darker shade for limbs.
        for (int32_t shade = 0; shade < 2; ++shade)
        {
            const uint32_t numerator = shade == 0 ? 10 : 6;
            palette_colors[i][shade * 4 + 0] = (uint8_t)(((palette[i] >> 16) & 0xff) * numerator / 10);
            palette_colors[i][shade * 4 + 1] = (uint8_t)(((palette[i] >> 8) & 0xff) * numerator / 10);
            palette_colors[i][shade * 4 + 2] = (uint8_t)((palette[i] & 0xff) * numerator / 10);
            palette_colors[i][shade * 4 + 3] = 255;
        }
    }
    figures_create(allocator);

    // The shields' thirds when whole, as game_init sets them.
    game_init();
    shield_count(0, shield_bits_whole);
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        shield_count(i, shield_bits_left[i]);
        shield_versions_counted[i] = shield_versions[i];
    }

    // A white light from above, to the left and behind the camera.
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    const sr_fixed_t light_position[3] = { SR_INT32_TO_FIXED(-3), SR_INT32_TO_FIXED(6), SR_INT32_TO_FIXED(4) };
    const sr_fixed_t origin[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&light.transform, light_position, origin, up);

    title_font = font8x8_basic();
    resize(display->backbuffer);
}

void app_frame(void)
{
    game_advance();
    camera_follow();
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        if (shield_versions[i] != shield_versions_counted[i])
        {
            shield_versions_counted[i] = shield_versions[i];
            shield_count(i, shield_bits_left[i]);
        }
    }

    // Every mesh, which writes no pixels until the text is drawn, so before the wait for the last
    // frame to be sent, which prepares them meanwhile.
    frame_mesh_count = 0;
    sr_3d_z_buffer_clear(z_buffer);
    if (game.state == STATE_TITLE)
    {
        draw_title();
    }
    else
    {
        draw_play();
    }
    sr_display_wait(display);
    draw_overlay(display->backbuffer);
    sr_display_present(display);
}

void app_cleanup(void)
{
    const sr_allocator_t allocator = display->backbuffer->allocator;
    for (int32_t i = 0; i < FIGURE_COUNT; ++i)
    {
        figure_destroy(&figures[i], allocator);
    }
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
}

// Where a screen position falls across the field, for game_event: along the cannon's row.
static int32_t field_x(int32_t x, int32_t y)
{
    SR_UNUSED(y);
    const int32_t span = cannon_row_right - cannon_row_left;
    return span > 0 ? (x - cannon_row_left) * FIELD_WIDTH / span : FIELD_WIDTH / 2;
}

void app_event(const app_event_t* event)
{
    game_event(event, field_x);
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

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define ALIEN_MARCH_GAME_IMPLEMENTATION
#include "../alien_march/game.h"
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
