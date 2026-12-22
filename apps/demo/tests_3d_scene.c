#include "sr_3d.h"
#include "meshes/test_character.h"
#include "tests.h"

// A third-person platformer-style scene that fills the screen: a tiled floor running into a
// stone-walled court, with pillars, crates, bushes and a character in the middle (Kenney's
// character-male-g, standing in its idle pose). It mixes textured materials with baked vertex
// colours (the floor), untextured vertex-coloured ones (the bushes) and meshes placed with
// translations, rotations and non-uniform scales (the walls and pillars are stretched cubes). The
// camera sits behind and above the character, looking down, as a game camera does.
//
// The floor and walls are unlit (SR_3D_TEXTURE_REPLACE: their lighting is baked into
// their textures) and have no depth at all (SR_3D_DEPTH_TEST_OFF and _WRITE_OFF). They are
// drawn first, as the PS1 drew its backgrounds, and everything else is drawn over them with
// depth: only the z-buffer segments those cover get cleared (see sr_3d_z_buffer_t). That shades
// the background behind them too, but an unlit pixel costs little, less than depth testing
// the whole background. The price is that the scene has to be laid out for it: the floor
// goes before the walls (it reaches just under them), the walls are in painter's order,
// and nothing reaches behind a wall. A flat-coloured sky above the walls, drawn before the
// rest, completes the background: the scene draws every pixel, so it needs no clear.
//
// Everything is generated on the first call: the textures into pixmaps, the meshes into
// static arrays.


#define SCENE_FIXED(f) SR_FLOAT_TO_FIXED(f)

// ---------------------------------------------------------------------------------------
// Textures

static uint32_t scene_hash(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = x * 374761393u + y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static uint8_t scene_clamp8(int32_t v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

typedef void (*scene_texel_t)(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b);

// A texture, with light baked into it: each channel scaled by light (in 1/256ths, 256 for
// none), for a SR_3D_TEXTURE_REPLACE material, which isn't lit when it is drawn.
static sr_backbuffer_t* scene_texture_lit(sr_allocator_t allocator, uint16_t width, uint16_t height, scene_texel_t texel, const int32_t light[3])
{
    sr_backbuffer_t* texture = sr_pixmap_create(width, height, NULL, allocator, allocator);
    assert(texture != NULL);
    for (int32_t y = 0; y < height; ++y)
    {
        sr_pixel_t* row = (sr_pixel_t*)(texture->buffer + texture->pitch * y);
        for (int32_t x = 0; x < width; ++x)
        {
            int32_t r, g, b;
            texel(x, y, &r, &g, &b);
            row[x] = sr_pack_pixel(scene_clamp8(r * light[0] / 256), scene_clamp8(g * light[1] / 256), scene_clamp8(b * light[2] / 256));
        }
    }
    return texture;
}

static sr_backbuffer_t* scene_texture(sr_allocator_t allocator, uint16_t width, uint16_t height, scene_texel_t texel)
{
    static const int32_t unlit[3] = { 256, 256, 256 };
    return scene_texture_lit(allocator, width, height, texel, unlit);
}

// The textures are flat colours with soft gradients rather than detail, in the style of
// Kenney's own sets, to go with his character: lavender-grey stone, warm orange wood and a
// muted floor.

// The floor: a muted tile per cell, lighter towards its middle, with a soft groove along its
// edges. Symmetric, as it is mirrored from row to row.
static void scene_texel_floor(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b)
{
    const int32_t dx = x < 16 ? x : 31 - x;
    const int32_t dy = y < 16 ? y : 31 - y;
    const int32_t edge = dx < dy ? dx : dy;
    const int32_t shade = edge == 0 ? -22 : edge == 1 ? -8 : edge > 8 ? 8 : edge;
    *r = 176 + shade;
    *g = 166 + shade;
    *b = 160 + shade;
}

// Stone blocks: rows of 8 texels, the blocks of alternate rows offset by half a block, with a
// darker lavender mortar between them, each block lighter at its top. The top row is a
// lighter cap.
static void scene_texel_stone(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b)
{
    if (y < 4)
    {
        const int32_t shade = y == 3 ? -14 : 12 - y * 4;
        *r = 196 + shade; *g = 188 + shade; *b = 214 + shade;
        return;
    }
    const int32_t row = y / 8;
    const int32_t offset = (row & 1) * 8;
    const int32_t block = (x + offset) / 16;
    if (y % 8 == 0 || (x + offset) % 16 == 0)
    {
        *r = 104; *g = 98; *b = 128;
        return;
    }
    // A little shade of its own, and a gradient from top to bottom
    const int32_t shade = (int32_t)(scene_hash((uint32_t)block, (uint32_t)row, 2) % 3) * 5 - 5 + 12 - (y % 8) * 3;
    *r = 150 + shade;
    *g = 142 + shade;
    *b = 172 + shade;
}

// A pillar: lavender stone drums, each lighter at its top, between lighter caps at the top and
// bottom, with a darker line at every joint.
static void scene_texel_pillar(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b)
{
    SR_UNUSED(x);
    int32_t shade;
    if (y < 3 || y > 28)
    {
        shade = 40;
    }
    else if ((y - 3) % 9 == 0 || y == 28)
    {
        shade = -16;
    }
    else
    {
        shade = 14 - ((y - 3) % 9) * 3;
    }
    *r = 150 + shade;
    *g = 142 + shade;
    *b = 172 + shade;
}

// A wooden crate: a darker orange frame, horizontal planks, each lighter at its top, and a
// diagonal brace.
static void scene_texel_wood(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b)
{
    const bool frame = x < 3 || x > 28 || y < 3 || y > 28;
    const int32_t d = x - y;
    const bool brace = d >= -2 && d <= 2;
    if (frame)
    {
        *r = 186; *g = 96; *b = 52;
    }
    else if (brace)
    {
        *r = 238; *g = 150; *b = 82;
    }
    else if ((y - 3) % 7 == 6)
    {
        // The gap between two planks
        *r = 160; *g = 78; *b = 42;
    }
    else
    {
        const int32_t shade = 8 - ((y - 3) % 7) * 3;
        *r = 222 + shade; *g = 132 + shade; *b = 70 + shade;
    }
}

// A metal crate: blue-grey, a charcoal rim and a soft gold ring in the middle.
static void scene_texel_metal(int32_t x, int32_t y, int32_t* r, int32_t* g, int32_t* b)
{
    const bool rim = x < 3 || x > 28 || y < 3 || y > 28;
    const int32_t dx = 2 * x - 31;
    const int32_t dy = 2 * y - 31;
    const int32_t d2 = dx * dx + dy * dy;
    const bool ring = d2 >= 14 * 14 && d2 <= 19 * 19;
    if (rim)
    {
        *r = 74; *g = 74; *b = 92;
    }
    else if (ring)
    {
        *r = 226; *g = 186; *b = 96;
    }
    else
    {
        const int32_t shade = 8 - y / 2;
        *r = 140 + shade; *g = 144 + shade; *b = 164 + shade;
    }
}

// ---------------------------------------------------------------------------------------
// Materials

static sr_3d_material_t scene_material(sr_fixed_t ambient, sr_fixed_t diffuse, const sr_backbuffer_t* texture)
{
    sr_3d_material_t material = {
        .emissive = { ambient, ambient, ambient },
        .diffuse = { diffuse, diffuse, diffuse },
        .shininess = SCENE_FIXED(0),
        .diffuse_map = texture,
        .texture_blend = SR_3D_TEXTURE_MODULATE,
        .shading = SR_3D_SHADE_SMOOTH,
    };
    return material;
}

// ---------------------------------------------------------------------------------------
// A box: the cube from -1 to 1, each face its own strip of four vertices with the whole
// texture on it. Faces are given by their outward normal and the directions of the
// texture's u and v axes (v up the face), so that (u x v) is the normal and the strip
// (bottom left, bottom right, top left, top right) winds counter-clockwise from outside.

#define BOX_RANGE_LOG2 1    // positions from -2 to 2, so that 1 fits

static int16_t box_positions[6 * 4 * 3];
static int8_t box_normals[6 * 4 * 3];       // A face's normal at each of its corners.
static uint16_t box_texcoords[6 * 4 * 2];   // Each face's corners.
static uint16_t box_strips[6 * 4];
static uint16_t box_strip_lengths[6];

static void box_initialize(void)
{
    static const int8_t faces[6][3][3] = {
        // normal, u, v
        { {  0,  0,  1 }, {  1,  0,  0 }, { 0, 1,  0 } },
        { {  0,  0, -1 }, { -1,  0,  0 }, { 0, 1,  0 } },
        { {  1,  0,  0 }, {  0,  0, -1 }, { 0, 1,  0 } },
        { { -1,  0,  0 }, {  0,  0,  1 }, { 0, 1,  0 } },
        { {  0,  1,  0 }, {  1,  0,  0 }, { 0, 0, -1 } },
        { {  0, -1,  0 }, {  1,  0,  0 }, { 0, 0,  1 } },
    };
    static const uint16_t corner_texcoords[4 * 2] = { 0, 65535, 65535, 65535, 0, 0, 65535, 0 };
    for (uint32_t f = 0; f < 6; ++f)
    {
        for (uint32_t corner = 0; corner < 4; ++corner)
        {
            const uint32_t v = f * 4 + corner;
            const int32_t su = (corner & 1) ? 1 : -1;
            const int32_t sv = (corner & 2) ? 1 : -1;
            for (int32_t k = 0; k < 3; ++k)
            {
                box_positions[v * 3 + k] = SR_3D_FIXED_TO_POSITION(SR_INT32_TO_FIXED(faces[f][0][k] + su * faces[f][1][k] + sv * faces[f][2][k]), BOX_RANGE_LOG2);
                box_normals[v * 3 + k] = SR_3D_FIXED_TO_NORMAL(SR_INT32_TO_FIXED(faces[f][0][k]));
            }
            box_texcoords[v * 2] = corner_texcoords[corner * 2];
            box_texcoords[v * 2 + 1] = corner_texcoords[corner * 2 + 1];
            box_strips[v] = (uint16_t)v;
        }
        box_strip_lengths[f] = 4;
    }
}

static void box_mesh(sr_3d_mesh_t* mesh, sr_3d_submesh_t* submesh, const sr_3d_material_t* material)
{
    submesh->strips = box_strips;
    submesh->strips_count = sizeof(box_strips) / sizeof(*box_strips);
    submesh->strip_lengths = box_strip_lengths;
    submesh->strip_lengths_count = sizeof(box_strip_lengths) / sizeof(*box_strip_lengths);
    submesh->material = material;
    mesh->positions = box_positions;
    mesh->vertices_count = 6 * 4;
    mesh->positions_range_log2 = BOX_RANGE_LOG2;
    mesh->normals = box_normals;
    mesh->texcoords0 = box_texcoords;
    for (uint32_t c = 0; c < 4; ++c) { mesh->color[c] = 255; }
    mesh->submeshes = submesh;
    mesh->submeshes_count = 1;
    sr_3d_mesh_compute_extents(mesh);
}

// ---------------------------------------------------------------------------------------
// The floor: a grid of FLOOR_COLUMNS x FLOOR_ROWS cells, FLOOR_CELL units square, in the
// y = 0 plane. Each run of neighbouring cells along a row with the same band (see below)
// is one strip (far, near, far, near and so on, which faces up). Bands are chosen for pairs
// of cells, so runs start and end on even columns, and each strip has the vertices of every
// even column in it: a row's edge then meets its neighbours' at every vertex, as one longer
// edge meeting two would leave cracks along it once the camera turns. The texture
// repeats along u, which is the column (so FLOOR_COLUMNS at most, with texcoords0_scale),
// and is mirrored from row to row along v, so that neighbouring cells share their texture
// coordinates and the tiles run on without a seam. The outer cells reach FLOOR_TUCK under
// the walls: the walls' edges along the floor have fewer vertices than the floor's, so the
// two don't rasterise to the same pixels, and the walls, drawn over the floor, cover the
// overlap instead of leaving cracks. The nearest row runs on under the camera and behind
// it, where it is clipped against the near plane.
//
// The floor isn't lit when it is drawn (SR_3D_TEXTURE_REPLACE): the lighting a game would
// have baked, a bright path down the middle that darkens towards the edges and the back
// with some patchiness, is baked into FLOOR_BANDS copies of the floor texture at different
// brightnesses, and each pair of cells takes the one nearest its own (a submesh per band).

#define FLOOR_COLUMNS 12    // x from -9 to 9, the walls' inner faces; even, for the pairs
#define FLOOR_ROWS 11       // z from 4.5, behind the camera, to -12, the back wall's face
#define FLOOR_ROWS_BEHIND 1 // the rows nearer than z = 3, the side walls' near ends
#define FLOOR_CELL SCENE_FIXED(1.5f)
#define FLOOR_X0 (-(FLOOR_COLUMNS / 2) * FLOOR_CELL)
#define FLOOR_Z0 SCENE_FIXED(4.5f)    // the near edge; rows run towards -z
#define FLOOR_TUCK SCENE_FIXED(0.25f)  // how far the floor reaches under the walls
#define FLOOR_BANDS 4
#define FLOOR_RANGE_LOG2 4  // positions from -16 to 16: x to 9.25, z to -12.25, on steps of 1/2048

// The brightness of each band (in 1/256ths), with the floor's light (ambient plus the sun
// from above) and its warm tint applied when the textures are made.
static const int32_t floor_band_brightness[FLOOR_BANDS] = { 90, 140, 195, 250 };

// The vertices, strips and strip lengths are allocated (in PSRAM, on the ESP32): as static
// arrays they took over 5 KB of the internal RAM the frame buffer needs. A vertex at each
// corner of the grid: its texture coordinate is the corner's too. No normals: the floor isn't lit.
#define FLOOR_VERTICES ((FLOOR_COLUMNS + 1) * (FLOOR_ROWS + 1))
#define FLOOR_STRIP_VERTICES (FLOOR_ROWS * FLOOR_COLUMNS * 4)
#define FLOOR_STRIPS (FLOOR_ROWS * FLOOR_COLUMNS)
static int16_t* floor_positions;
#define FLOOR_TEXCOORDS_SCALE 16 // above FLOOR_COLUMNS, and a power of two, so that each column's u is exact
static uint16_t* floor_texcoords;
static uint16_t* floor_strips;
static uint16_t* floor_strip_lengths;
static sr_3d_submesh_t floor_submeshes[FLOOR_BANDS];

// The baked brightness at a grid vertex, in 1/256ths: the path, the falloff with distance
// and the patches, lit by the ambient light and the sun (1.25 times, saturating).
static int32_t floor_brightness(int32_t column, int32_t row)
{
    const int32_t side = column - FLOOR_COLUMNS / 2;
    int32_t brightness = 256 - (side < 0 ? -side : side) * 22 - row * 9;
    brightness += (int32_t)(scene_hash((uint32_t)column, (uint32_t)row, 7) % 48) - 24;
    if (brightness < 60) { brightness = 60; }
    brightness = brightness * 5 / 4;
    return brightness > 256 ? 256 : brightness;
}

static void floor_initialize(sr_allocator_t allocator)
{
    floor_positions = (int16_t*)allocator.allocate(allocator.data, sizeof(*floor_positions) * FLOOR_VERTICES * 3);
    floor_texcoords = (uint16_t*)allocator.allocate(allocator.data, sizeof(*floor_texcoords) * FLOOR_VERTICES * 2);
    floor_strips = (uint16_t*)allocator.allocate(allocator.data, sizeof(*floor_strips) * FLOOR_STRIP_VERTICES);
    floor_strip_lengths = (uint16_t*)allocator.allocate(allocator.data, sizeof(*floor_strip_lengths) * FLOOR_STRIPS);
    assert(floor_positions != NULL && floor_texcoords != NULL && floor_strips != NULL && floor_strip_lengths != NULL);

    for (int32_t row = 0; row <= FLOOR_ROWS; ++row)
    {
        for (int32_t column = 0; column <= FLOOR_COLUMNS; ++column)
        {
            const int32_t i = row * (FLOOR_COLUMNS + 1) + column;
            sr_fixed_t x = FLOOR_X0 + column * FLOOR_CELL;
            sr_fixed_t z = FLOOR_Z0 - row * FLOOR_CELL;
            if (column == 0) { x -= FLOOR_TUCK; } else if (column == FLOOR_COLUMNS) { x += FLOOR_TUCK; }
            if (row == FLOOR_ROWS) { z -= FLOOR_TUCK; }
            floor_positions[i * 3 + 0] = SR_3D_FIXED_TO_POSITION(x, FLOOR_RANGE_LOG2);
            floor_positions[i * 3 + 1] = 0;
            floor_positions[i * 3 + 2] = SR_3D_FIXED_TO_POSITION(z, FLOOR_RANGE_LOG2);
            // u is the column, v flips each row (counted from z = 3, as the bands are below).
            floor_texcoords[i * 2] = (uint16_t)(column * (65536 / FLOOR_TEXCOORDS_SCALE));
            floor_texcoords[i * 2 + 1] = (uint16_t)(((row + FLOOR_ROWS_BEHIND) & 1) * (65536 / FLOOR_TEXCOORDS_SCALE));
        }
    }

    // Each pair of cells' band: the nearest to the average of the two cells' corners'
    // brightness.
    uint8_t band[FLOOR_ROWS][FLOOR_COLUMNS];
    for (int32_t row = 0; row < FLOOR_ROWS; ++row)
    {
        for (int32_t column = 0; column < FLOOR_COLUMNS; column += 2)
        {
            // Counted from z = 3, so that the rows behind it don't move the others' bands.
            const int32_t r = row - FLOOR_ROWS_BEHIND;
            const int32_t brightness = (floor_brightness(column, r) + 2 * floor_brightness(column + 1, r) + floor_brightness(column + 2, r)
                + floor_brightness(column, r + 1) + 2 * floor_brightness(column + 1, r + 1) + floor_brightness(column + 2, r + 1)) / 8;
            uint32_t best = 0;
            for (uint32_t b = 1; b < FLOOR_BANDS; ++b)
            {
                const int32_t d = floor_band_brightness[b] - brightness;
                const int32_t d_best = floor_band_brightness[best] - brightness;
                if ((d < 0 ? -d : d) < (d_best < 0 ? -d_best : d_best)) { best = b; }
            }
            band[row][column] = (uint8_t)best;
            band[row][column + 1] = (uint8_t)best;
        }
    }

    // The runs band by band, each band's strips back to back.
    uint16_t* v = floor_strips;
    uint16_t* length = floor_strip_lengths;
    for (uint32_t b = 0; b < FLOOR_BANDS; ++b)
    {
        sr_3d_submesh_t* submesh = &floor_submeshes[b];
        submesh->strips = v;
        submesh->strip_lengths = length;
        for (int32_t row = 0; row < FLOOR_ROWS; ++row)
        {
            for (int32_t column = 0; column < FLOOR_COLUMNS; ++column)
            {
                if (band[row][column] != b) { continue; }
                int32_t end = column + 1;
                while (end < FLOOR_COLUMNS && band[row][end] == b) { ++end; }
                for (int32_t c = column; c <= end; c += 2)
                {
                    // The far vertex first: (near - far) x (next far - far) points up.
                    for (int32_t k = 1; k >= 0; --k)
                    {
                        *v++ = (uint16_t)((row + k) * (FLOOR_COLUMNS + 1) + c);
                    }
                }
                *length++ = (uint16_t)(end - column + 2);
                column = end - 1;
            }
        }
        submesh->strips_count = (uint16_t)(v - submesh->strips);
        submesh->strip_lengths_count = (uint16_t)(length - submesh->strip_lengths);
    }
}

static void floor_mesh(sr_3d_mesh_t* mesh, const sr_3d_material_t* materials)
{
    for (uint32_t b = 0; b < FLOOR_BANDS; ++b)
    {
        floor_submeshes[b].material = &materials[b];
    }
    mesh->positions = floor_positions;
    mesh->vertices_count = FLOOR_VERTICES;
    mesh->positions_range_log2 = FLOOR_RANGE_LOG2;
    mesh->normals = NULL;
    mesh->texcoords0 = floor_texcoords;
    mesh->texcoords0_scale = SR_INT32_TO_FIXED(FLOOR_TEXCOORDS_SCALE);
    mesh->colors = NULL;
    mesh->colors_count = 0;
    mesh->vertex_colors = NULL;
    for (uint32_t c = 0; c < 4; ++c) { mesh->color[c] = 255; }
    mesh->submeshes = floor_submeshes;
    mesh->submeshes_count = FLOOR_BANDS;
    sr_3d_mesh_compute_extents(mesh);
}

// ---------------------------------------------------------------------------------------
// A bush: BUSH_LEAVES flat, diamond-shaped leaves fanning out and drooping from its root,
// each a strip of two triangles drawn from both sides (SR_3D_CULL_NONE: the underside lit
// from below, as its normal reversed). Untextured: the vertex colours go from a darker root to
// lighter tips.

#define BUSH_LEAVES 7
#define BUSH_RANGE_LOG2 1   // positions from -2 to 2: a leaf reaches 1.4 from the root

static int16_t bush_positions[BUSH_LEAVES * 4 * 3];
static int8_t bush_normals[BUSH_LEAVES * 4 * 3];
static const uint8_t bush_colors[3 * 4] = { 66, 110, 82, 255, 96, 146, 92, 255, 134, 180, 106, 255 };
static uint8_t bush_vertex_colors[BUSH_LEAVES * 4];
static uint16_t bush_strips[BUSH_LEAVES * 4];
static uint16_t bush_strip_lengths[BUSH_LEAVES];

static void scene_normalize(sr_fixed_t* v)
{
    sr_fixed_t r = sr_maths_reciprocal_sqrt(SR_FIXED_MUL(v[0], v[0]) + SR_FIXED_MUL(v[1], v[1]) + SR_FIXED_MUL(v[2], v[2]));
    v[0] = SR_FIXED_MUL(v[0], r);
    v[1] = SR_FIXED_MUL(v[1], r);
    v[2] = SR_FIXED_MUL(v[2], r);
}

static void bush_initialize(void)
{
    const sr_fixed_t length = SCENE_FIXED(1.4f);
    const sr_fixed_t half_width = SCENE_FIXED(0.3f);
    for (uint32_t leaf = 0; leaf < BUSH_LEAVES; ++leaf)
    {
        sr_fixed_t s, c;
        sr_maths_trig(SR_INT32_TO_FIXED(leaf * 360 / BUSH_LEAVES + (int32_t)(scene_hash(leaf, 0, 8) % 20)), &s, &c);
        // root, left, right, tip
        sr_fixed_t p[12];
        const sr_fixed_t mid_x = SR_FIXED_MUL(c, SR_FIXED_MUL(length, SCENE_FIXED(0.55f)));
        const sr_fixed_t mid_z = SR_FIXED_MUL(s, SR_FIXED_MUL(length, SCENE_FIXED(0.55f)));
        const sr_fixed_t mid_y = SCENE_FIXED(0.85f);
        p[0] = 0; p[1] = SCENE_FIXED(0.1f); p[2] = 0;
        p[3] = mid_x - SR_FIXED_MUL(s, half_width); p[4] = mid_y; p[5] = mid_z + SR_FIXED_MUL(c, half_width);
        p[6] = mid_x + SR_FIXED_MUL(s, half_width); p[7] = mid_y; p[8] = mid_z - SR_FIXED_MUL(c, half_width);
        p[9] = SR_FIXED_MUL(c, length); p[10] = SCENE_FIXED(0.3f); p[11] = SR_FIXED_MUL(s, length);

        // The front's normal is (left - root) x (right - root).
        const sr_fixed_t a[3] = { p[3] - p[0], p[4] - p[1], p[5] - p[2] };
        const sr_fixed_t b[3] = { p[6] - p[0], p[7] - p[1], p[8] - p[2] };
        sr_fixed_t n[3];
        n[0] = SR_FIXED_MUL(a[1], b[2]) - SR_FIXED_MUL(a[2], b[1]);
        n[1] = SR_FIXED_MUL(a[2], b[0]) - SR_FIXED_MUL(a[0], b[2]);
        n[2] = SR_FIXED_MUL(a[0], b[1]) - SR_FIXED_MUL(a[1], b[0]);
        scene_normalize(n);
        for (int32_t k = 0; k < 12; ++k)
        {
            bush_positions[leaf * 12 + k] = SR_3D_FIXED_TO_POSITION(p[k], BUSH_RANGE_LOG2);
            bush_normals[leaf * 12 + k] = SR_3D_FIXED_TO_NORMAL(n[k % 3]);
        }

        static const uint8_t colors[4] = { 0, 1, 1, 2 };
        for (uint32_t k = 0; k < 4; ++k)
        {
            bush_vertex_colors[leaf * 4 + k] = colors[k];
            bush_strips[leaf * 4 + k] = (uint16_t)(leaf * 4 + k);
        }
        bush_strip_lengths[leaf] = 4;
    }
}

static void bush_mesh(sr_3d_mesh_t* mesh, sr_3d_submesh_t* submesh, const sr_3d_material_t* material)
{
    submesh->strips = bush_strips;
    submesh->strips_count = sizeof(bush_strips) / sizeof(*bush_strips);
    submesh->strip_lengths = bush_strip_lengths;
    submesh->strip_lengths_count = sizeof(bush_strip_lengths) / sizeof(*bush_strip_lengths);
    submesh->material = material;
    mesh->positions = bush_positions;
    mesh->vertices_count = BUSH_LEAVES * 4;
    mesh->positions_range_log2 = BUSH_RANGE_LOG2;
    mesh->normals = bush_normals;
    mesh->texcoords0 = NULL;
    mesh->colors = bush_colors;
    mesh->colors_count = sizeof(bush_colors) / 4;
    mesh->vertex_colors = bush_vertex_colors;
    mesh->submeshes = submesh;
    mesh->submeshes_count = 1;
    sr_3d_mesh_compute_extents(mesh);
}

// ---------------------------------------------------------------------------------------
// The sky: dark, flat-coloured quads rising from the tops of the back and side walls' outer faces,
// wherever the room doesn't reach. They start just below the tops, so that the walls cover
// the join instead of leaving cracks. The sky is drawn first, with no depth, so it only
// costs pixels where it shows: in the usual view the quads are off the top of the screen.
// Each quad is a strip (bottom left, bottom right, top left, top right, as seen from inside
// the room), which winds counter-clockwise towards the camera. (How high the sky reaches and
// how near the side quads come were set when every vertex had to stay in front of the
// camera, before triangles were clipped against the near plane.)

#define S(f) SCENE_FIXED(f)

#define SKY_QUADS 3
#define SKY_RANGE_LOG2 4        // positions from -16 to 16
#define SKY(f) SR_3D_FLOAT_TO_POSITION(f, SKY_RANGE_LOG2)
#define SKY_TOP SKY(12.0f)      // above anything the camera sees over the walls
#define SKY_BOTTOM SKY(5.9f)    // just below the walls' tops

static const int16_t sky_positions[SKY_QUADS * 4 * 3] = {
    // Above the back wall, facing +z.
    SKY(-10.0f), SKY_BOTTOM, SKY(-13.0f),   SKY( 10.0f), SKY_BOTTOM, SKY(-13.0f),
    SKY(-10.0f), SKY_TOP,    SKY(-13.0f),   SKY( 10.0f), SKY_TOP,    SKY(-13.0f),
    // Above the left wall, facing +x.
    SKY(-10.0f), SKY_BOTTOM, SKY(  0.0f),   SKY(-10.0f), SKY_BOTTOM, SKY(-13.0f),
    SKY(-10.0f), SKY_TOP,    SKY(  0.0f),   SKY(-10.0f), SKY_TOP,    SKY(-13.0f),
    // Above the right wall, facing -x.
    SKY( 10.0f), SKY_BOTTOM, SKY(-13.0f),   SKY( 10.0f), SKY_BOTTOM, SKY(  0.0f),
    SKY( 10.0f), SKY_TOP,    SKY(-13.0f),   SKY( 10.0f), SKY_TOP,    SKY(  0.0f),
};
static const int8_t sky_normals[SKY_QUADS * 4 * 3] = {
    0, 0, 127,      0, 0, 127,      0, 0, 127,      0, 0, 127,
    127, 0, 0,      127, 0, 0,      127, 0, 0,      127, 0, 0,
    -127, 0, 0,     -127, 0, 0,     -127, 0, 0,     -127, 0, 0,
};
static const uint8_t sky_color[4] = { 42, 40, 52, 255 };
static uint16_t sky_strips[SKY_QUADS * 4];
static uint16_t sky_strip_lengths[SKY_QUADS];

static void sky_mesh(sr_3d_mesh_t* mesh, sr_3d_submesh_t* submesh, const sr_3d_material_t* material)
{
    for (uint32_t i = 0; i < SKY_QUADS * 4; ++i)
    {
        sky_strips[i] = (uint16_t)i;
    }
    for (uint32_t i = 0; i < SKY_QUADS; ++i)
    {
        sky_strip_lengths[i] = 4;
    }
    submesh->strips = sky_strips;
    submesh->strips_count = sizeof(sky_strips) / sizeof(*sky_strips);
    submesh->strip_lengths = sky_strip_lengths;
    submesh->strip_lengths_count = sizeof(sky_strip_lengths) / sizeof(*sky_strip_lengths);
    submesh->material = material;
    mesh->positions = sky_positions;
    mesh->vertices_count = SKY_QUADS * 4;
    mesh->positions_range_log2 = SKY_RANGE_LOG2;
    mesh->normals = sky_normals;
    mesh->texcoords0 = NULL;
    for (uint32_t c = 0; c < 4; ++c) { mesh->color[c] = sky_color[c]; }
    mesh->submeshes = submesh;
    mesh->submeshes_count = 1;
    sr_3d_mesh_compute_extents(mesh);
}

// ---------------------------------------------------------------------------------------
// The scene

typedef struct
{
    sr_fixed_t x, y, z;         ///< Position.
    int16_t yaw;                ///< Rotation about y, in degrees.
    sr_fixed_t sx, sy, sz;      ///< Scale.
} scene_placement_t;

// The meshes test_3d_scene_prepare prepares, in the order they are drawn. Allocated (in
// PSRAM on the ESP32): as a static array they would take internal RAM the frame buffer needs.
#define SCENE_MAX_INSTANCES 640
static sr_3d_mesh_instance_t* scene_instances = NULL;
static uint32_t scene_instance_count;

static void scene_add(const sr_3d_mesh_t* mesh, const sr_3d_transform_t* model)
{
    assert(scene_instances != NULL);
    assert(scene_instance_count < SCENE_MAX_INSTANCES);
    sr_3d_mesh_instance_t* instance = &scene_instances[scene_instance_count++];
    instance->mesh = mesh;
    instance->model = *model;
    instance->material = NULL;
    instance->fog = NULL;
    instance->fade = 0;
    instance->submeshes = 0;
    instance->lighting = NULL;
    // The first key frame of an animated mesh (the character's idle), ignored by the others.
    instance->pose.frame = 0;
    instance->pose.next_frame = 0;
    instance->pose.blend = 0;
}

static void scene_add_placed(const sr_3d_mesh_t* mesh, const scene_placement_t* placement, size_t count)
{
    for (size_t i = 0; i < count; ++i)
    {
        const scene_placement_t* p = &placement[i];
        sr_3d_placement_t place = { { p->x, p->y, p->z }, { 0, 0, 0, 0 }, { p->sx, p->sy, p->sz } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(p->yaw), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        scene_add(mesh, &model);
    }
}

// Walls: stretched boxes 6 high and 1 thick, standing on the floor. The back wall runs the
// full width, x from -10 to 10, and the side walls stand in front of its ends, z from -12
// to 0, which closes the corners. Neighbouring boxes reach a fiftieth of a unit into each
// other, as edges that only meet leave cracks once the camera turns. They have no depth, so
// they are in painter's order: where two boxes meet, the side face of the one further from
// the middle of the view lies just behind its neighbour's front face, and has to be drawn
// first. So the back wall goes from the outside in, then the side walls, which cover its
// ends, from far to near. Each wall has its own texture, lit for the way it faces.
static const scene_placement_t scene_back_wall[] = {
    { S(-8.3333f), S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
    { S( 8.3333f), S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
    { S(-5.0f),    S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
    { S( 5.0f),    S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
    { S(-1.6667f), S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
    { S( 1.6667f), S(3.0f), S(-12.5f), 0, S(1.6875f), S(3.0f), S(0.5f) },
};

static const scene_placement_t scene_left_wall[] = {
    { S(-9.5f), S(3.0f), S(-10.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S(-9.5f), S(3.0f), S( -7.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S(-9.5f), S(3.0f), S( -4.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S(-9.5f), S(3.0f), S( -1.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
};

static const scene_placement_t scene_right_wall[] = {
    { S( 9.5f), S(3.0f), S(-10.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S( 9.5f), S(3.0f), S( -7.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S( 9.5f), S(3.0f), S( -4.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
    { S( 9.5f), S(3.0f), S( -1.5f), 0, S(0.5f), S(3.0f), S(1.52f) },
};

static const scene_placement_t scene_pillars[] = {
    { S(-3.4f), S(2.5f), S(-7.0f), 45, S(0.55f), S(2.5f), S(0.55f) },
    { S( 3.4f), S(2.5f), S(-7.0f), 45, S(0.55f), S(2.5f), S(0.55f) },
};

static const scene_placement_t scene_wooden_crates[] = {
    { S(-1.5f), S(0.45f), S(-1.2f),  15, S(0.45f), S(0.45f), S(0.45f) },
    { S(-1.5f), S(1.35f), S(-1.2f),  35, S(0.45f), S(0.45f), S(0.45f) },
    { S(-0.5f), S(0.45f), S(-2.6f), -10, S(0.45f), S(0.45f), S(0.45f) },
    { S( 2.6f), S(0.45f), S(-5.0f),   5, S(0.45f), S(0.45f), S(0.45f) },
};

static const scene_placement_t scene_metal_crates[] = {
    { S( 1.4f), S(0.45f), S(-1.6f),  30, S(0.45f), S(0.45f), S(0.45f) },
};

// The walls don't write depth, so nothing may reach behind them: every leaf stays inside
// the room (a leaf reaches 1.4 times a bush's horizontal scale from its root).
static const scene_placement_t scene_bushes[] = {
    { S(-4.2f), 0, S(-1.0f),   0, S(1.6f), S(1.4f), S(1.6f) },
    { S( 4.4f), 0, S(-2.5f),  40, S(1.4f), S(1.2f), S(1.4f) },
    { S(-6.6f), 0, S(-9.6f),  10, S(1.6f), S(2.0f), S(1.6f) },
    { S( 6.7f), 0, S(-9.7f),  70, S(1.5f), S(2.2f), S(1.5f) },
    { S(-1.2f), 0, S(-10.2f), 20, S(1.2f), S(1.0f), S(1.2f) },
};

#undef S

// test_3d_scene_staged's jungle, made once (scene_dense_initialize): a jittered grid of cells
// across the room, most holding a plant: a bush, a tall plant of bushes up a thin stem, each
// smaller and turned, or a palm, two bushes' leaves drooping from the top of a trunk. Now and
// then one holds a crate, and towards the back a pillar; small plants grow between the cells.
// The middle near the camera stays clear, where the character starts.
enum { SCENE_DENSE_WOODEN, SCENE_DENSE_METAL, SCENE_DENSE_BUSHES, SCENE_DENSE_PILLARS, SCENE_DENSE_TRUNKS, SCENE_DENSE_KINDS };
#define SCENE_DENSE_BUSHES_MAX 320
#define SCENE_DENSE_OTHERS_MAX 96
static scene_placement_t scene_dense_wooden[SCENE_DENSE_OTHERS_MAX];
static scene_placement_t scene_dense_metal[SCENE_DENSE_OTHERS_MAX];
static scene_placement_t scene_dense_bushes[SCENE_DENSE_BUSHES_MAX];
static scene_placement_t scene_dense_pillars[SCENE_DENSE_OTHERS_MAX];
static scene_placement_t scene_dense_trunks[SCENE_DENSE_OTHERS_MAX];
static uint32_t scene_dense_counts[SCENE_DENSE_KINDS];

// The next placement of a kind, or NULL with none left.
static scene_placement_t* scene_dense_next(uint32_t kind)
{
    static scene_placement_t* const kinds[SCENE_DENSE_KINDS] = { scene_dense_wooden, scene_dense_metal, scene_dense_bushes, scene_dense_pillars, scene_dense_trunks };
    const uint32_t max = kind == SCENE_DENSE_BUSHES ? SCENE_DENSE_BUSHES_MAX : SCENE_DENSE_OTHERS_MAX;
    if (scene_dense_counts[kind] == max) { return NULL; }
    return &kinds[kind][scene_dense_counts[kind]++];
}

// A number from 0 to just under 1 for a cell, another for each seed.
static sr_fixed_t scene_random(int32_t column, int32_t row, uint32_t seed)
{
    return (sr_fixed_t)(scene_hash((uint32_t)column, (uint32_t)row, seed) & (uint32_t)(SR_FIXED_1 - 1));
}

// A bush, its horizontal size kept down where its leaves, which reach 1.4 times it from its
// root, would reach behind a wall: the walls don't write depth, and their inner faces are at x
// -9 and 9 and z -12.
static void scene_dense_bush(sr_fixed_t x, sr_fixed_t y, sr_fixed_t z, int32_t yaw, sr_fixed_t size, sr_fixed_t height)
{
    scene_placement_t* p = scene_dense_next(SCENE_DENSE_BUSHES);
    if (p == NULL) { return; }
    const sr_fixed_t room_x = SR_FIXED_DIV(SCENE_FIXED(9.0f) - (x < 0 ? -x : x), SCENE_FIXED(1.45f));
    const sr_fixed_t room_z = SR_FIXED_DIV(z + SCENE_FIXED(12.0f), SCENE_FIXED(1.45f));
    if (size > room_x) { size = room_x; }
    if (size > room_z) { size = room_z; }
    *p = (scene_placement_t){ x, y, z, (int16_t)(yaw % 360), size, height, size };
}

// Whether a point is in the middle, where the character stands and the camera looks.
static bool scene_dense_clear(sr_fixed_t x, sr_fixed_t z)
{
    return x > SCENE_FIXED(-2.0f) && x < SCENE_FIXED(2.0f) && z > SCENE_FIXED(-2.5f);
}

static void scene_dense_initialize(void)
{
    if (scene_dense_counts[SCENE_DENSE_BUSHES] != 0) { return; }
    // Cells 1.6 apart, x from -7.2 to 7.2 and z from -10.4 to 2.4, a quarter of a unit either
    // way: a turned crate or pillar, which reaches 0.64 from its middle, stays inside the walls.
    for (int32_t row = 0; row < 9; ++row)
    {
        for (int32_t column = 0; column < 10; ++column)
        {
            const uint32_t h = scene_hash((uint32_t)column, (uint32_t)row, 77u);
            const sr_fixed_t x = SCENE_FIXED(-7.2f) + column * SCENE_FIXED(1.6f) + (sr_fixed_t)(h & 0x7ffu) - 0x400;
            const sr_fixed_t z = SCENE_FIXED(-10.4f) + row * SCENE_FIXED(1.6f) + (sr_fixed_t)((h >> 11) & 0x7ffu) - 0x400;
            const int32_t yaw = (int32_t)((h >> 22) % 90u);
            const sr_fixed_t r = scene_random(column, row, 78u);
            const sr_fixed_t r2 = scene_random(column, row, 79u);
            if (scene_dense_clear(x, z)) { continue; }
            const uint32_t pick = (h >> 8) % 16u;
            if (pick < 2) { continue; }
            if (pick < 4 && r2 < SR_FIXED_1 / 4)
            {
                // Now and then a crate, mostly wooden; the rest of these cells hold bushes.
                scene_placement_t* p = scene_dense_next(r < SR_FIXED_1 / 4 ? SCENE_DENSE_METAL : SCENE_DENSE_WOODEN);
                if (p == NULL) { continue; }
                *p = (scene_placement_t){ x, SCENE_FIXED(0.45f), z, (int16_t)yaw, SCENE_FIXED(0.45f), SCENE_FIXED(0.45f), SCENE_FIXED(0.45f) };
            }
            else if (pick == 4 && z < SCENE_FIXED(-5.0f))
            {
                // Pillars only towards the back, where they hide less.
                scene_placement_t* p = scene_dense_next(SCENE_DENSE_PILLARS);
                if (p == NULL) { continue; }
                *p = (scene_placement_t){ x, SCENE_FIXED(2.5f), z, 45, SCENE_FIXED(0.45f), SCENE_FIXED(2.5f), SCENE_FIXED(0.45f) };
            }
            else if (pick < 9)
            {
                // A bush, 0.7 to 1.3 wide and 0.7 to 1.5 tall.
                scene_dense_bush(x, 0, z, yaw, SCENE_FIXED(0.7f) + SR_FIXED_MUL(r, SCENE_FIXED(0.6f)), SCENE_FIXED(0.7f) + SR_FIXED_MUL(r2, SCENE_FIXED(0.8f)));
            }
            else if (pick < 13)
            {
                // A tall plant: two to four bushes up a stem, each smaller and turned.
                const int32_t levels = 2 + (int32_t)((h >> 28) % 3u);
                const sr_fixed_t base = SCENE_FIXED(0.75f) + SR_FIXED_MUL(r, SCENE_FIXED(0.35f));
                const sr_fixed_t step = SR_FIXED_MUL(base, SCENE_FIXED(1.0f));
                for (int32_t level = 0; level < levels; ++level)
                {
                    const sr_fixed_t size = SR_FIXED_MUL(base, SR_FIXED_1 - level * SCENE_FIXED(0.15f));
                    scene_dense_bush(x, level * step, z, yaw + level * 47, size, SR_FIXED_MUL(size, SCENE_FIXED(1.3f)));
                }
                scene_placement_t* stem = scene_dense_next(SCENE_DENSE_TRUNKS);
                if (stem == NULL) { continue; }
                const sr_fixed_t stem_height = (levels - 1) * step + SCENE_FIXED(0.15f);
                *stem = (scene_placement_t){ x, stem_height / 2, z, (int16_t)yaw, SCENE_FIXED(0.035f), stem_height / 2, SCENE_FIXED(0.035f) };
            }
            else
            {
                // A palm: a crown of two bushes, drooping, on a trunk 2 to 3.4 tall: a wooden
                // crate stretched thin, as a tall plant's stem is.
                const sr_fixed_t height = SCENE_FIXED(2.0f) + SR_FIXED_MUL(r, SCENE_FIXED(1.4f));
                scene_placement_t* trunk = scene_dense_next(SCENE_DENSE_TRUNKS);
                if (trunk == NULL) { continue; }
                *trunk = (scene_placement_t){ x, height / 2, z, (int16_t)yaw, SCENE_FIXED(0.08f), height / 2, SCENE_FIXED(0.08f) };
                scene_dense_bush(x, height - SCENE_FIXED(0.15f), z, yaw, SCENE_FIXED(1.2f), SCENE_FIXED(0.8f));
                scene_dense_bush(x, height - SCENE_FIXED(0.05f), z, yaw + 25, SCENE_FIXED(0.85f), SCENE_FIXED(1.0f));
            }
        }
    }
    // Small plants between the cells, at half of the corners.
    for (int32_t row = 0; row < 8; ++row)
    {
        for (int32_t column = 0; column < 9; ++column)
        {
            const uint32_t h = scene_hash((uint32_t)column, (uint32_t)row, 80u);
            if ((h & 1u) != 0) { continue; }
            const sr_fixed_t x = SCENE_FIXED(-6.4f) + column * SCENE_FIXED(1.6f) + (sr_fixed_t)((h >> 1) & 0x7ffu) - 0x400;
            const sr_fixed_t z = SCENE_FIXED(-9.6f) + row * SCENE_FIXED(1.6f) + (sr_fixed_t)((h >> 12) & 0x7ffu) - 0x400;
            if (scene_dense_clear(x, z)) { continue; }
            scene_dense_bush(x, 0, z, (int32_t)((h >> 23) % 360u), SCENE_FIXED(0.4f) + scene_random(column, row, 81u) / 3, SCENE_FIXED(0.4f) + scene_random(column, row, 82u) / 2);
        }
    }
}

// The camera's height, and how far panning takes it: within these the room and the sky cover
// the screen at every angle, on screens up to 536x240's shape. Further to the side, turned, it
// would see past the side walls' near ends, and higher up over the sky. Low down, the floor runs
// on under it and is clipped against the near plane.
#define SCENE_EYE_HEIGHT SCENE_FIXED(2.3f)
#define SCENE_PAN_SIDE SCENE_FIXED(1.5f)
#define SCENE_PAN_LOWEST SCENE_FIXED(0.9f)
#define SCENE_PAN_HIGHEST SCENE_FIXED(7.5f)

// What picking needs of the scene as it was last prepared: its camera, the direction towards
// its light, and where its kinds of instance are in scene_instances (the background first, up
// to scene_background_count; the character, at scene_player_index, next or, in the dense scene,
// last; the crates from scene_crates_first to before scene_crates_end).
static sr_3d_camera_t scene_camera;
static sr_fixed_t scene_towards_light[3];
static uint32_t scene_background_count;
static uint32_t scene_player_index;
static uint32_t scene_crates_first;
static uint32_t scene_crates_end;
// The crate selected (test_3d_scene_press), as an index into scene_instances, or -1, drawn in
// scene_selected_material: its own lit up.
static int32_t scene_selected = -1;
static sr_3d_material_t scene_selected_material;
// How far the character has been dragged along the floor (x and z), and the drag: where on the
// floor it was grabbed, and the offset then.
static sr_fixed_t scene_player_offset[2];
static bool scene_grabbed;
static sr_fixed_t scene_grab_point[3];
static sr_fixed_t scene_grab_offset[2];

// The triangles test_3d_scene_prepare prepares for test_3d_scene_draw to draw.
static sr_3d_triangle_list_t* scene_triangles = NULL;
// The bands they are drawn in.
static uint16_t scene_bands = 0;

// The scenes' meshes and materials, made on the first call: the textures into pixmaps, the
// meshes into static arrays. Not floor: that is the C library's, which cl rejects a file-scope
// variable of.
static sr_3d_material_t tiles[FLOOR_BANDS], back_stone, left_stone, right_stone, pillar_stone, wood, metal, leaves, sky;
static sr_3d_submesh_t sky_submesh, back_wall_submesh, left_wall_submesh, right_wall_submesh, pillar_submesh, wood_submesh, metal_submesh, bush_submesh;
static sr_3d_mesh_t sky_quads, floor_quads, back_wall, left_wall, right_wall, pillar, wooden_crate, metal_crate, bush;

static void scene_initialize(sr_allocator_t allocator)
{
    if (scene_instances != NULL) { return; }
    scene_instances = (sr_3d_mesh_instance_t*)allocator.allocate(allocator.data, sizeof(sr_3d_mesh_instance_t) * SCENE_MAX_INSTANCES);
    assert(scene_instances != NULL);

    // The floor and walls: unlit (their light is baked into their textures), with no depth.
    for (uint32_t b = 0; b < FLOOR_BANDS; ++b)
    {
        // A slightly warm light, as the sun's.
        const int32_t level = floor_band_brightness[b];
        const int32_t light[3] = { level, level * 248 / 256, level * 236 / 256 };
        tiles[b] = scene_material(0, 0, scene_texture_lit(allocator, 32, 32, &scene_texel_floor, light));
        tiles[b].texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
    }
    // Ambient 0.4 plus the sun's N.L for the way each wall faces: the back wall +z, the
    // left one +x (away from the sun), the right one -x.
    static const int32_t back_light[3] = { 205, 205, 205 };
    static const int32_t left_light[3] = { 102, 102, 102 };
    static const int32_t right_light[3] = { 217, 217, 217 };
    back_stone = scene_material(0, 0, scene_texture_lit(allocator, 32, 32, &scene_texel_stone, back_light));
    left_stone = scene_material(0, 0, scene_texture_lit(allocator, 32, 32, &scene_texel_stone, left_light));
    right_stone = scene_material(0, 0, scene_texture_lit(allocator, 32, 32, &scene_texel_stone, right_light));
    sr_3d_material_t* unlit[] = { &tiles[0], &tiles[1], &tiles[2], &tiles[3], &back_stone, &left_stone, &right_stone };
    for (size_t i = 0; i < sizeof(unlit) / sizeof(*unlit); ++i)
    {
        unlit[i]->texture_blend = SR_3D_TEXTURE_REPLACE;
        unlit[i]->compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF;
    }
    pillar_stone = scene_material(SCENE_FIXED(0.4f), SR_FIXED_1, scene_texture(allocator, 16, 32, &scene_texel_pillar));
    wood = scene_material(SCENE_FIXED(0.4f), SR_FIXED_1, scene_texture(allocator, 32, 32, &scene_texel_wood));
    metal = scene_material(SCENE_FIXED(0.4f), SR_FIXED_1, scene_texture(allocator, 32, 32, &scene_texel_metal));
    leaves = scene_material(SCENE_FIXED(0.35f), SCENE_FIXED(0.8f), NULL);
    leaves.culling = SR_3D_CULL_NONE;
    // The sky: its vertex colour as it is (all emissive, no diffuse), with no depth.
    sky = scene_material(SR_FIXED_1, 0, NULL);
    sky.compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF;
    // Only the floor and walls, whose triangles reach from under the camera to far away,
    // are corrected for perspective; the rest are small enough to draw affine.
    sr_3d_material_t* affine[] = { &pillar_stone, &wood, &metal, &leaves, &sky };
    for (size_t i = 0; i < sizeof(affine) / sizeof(*affine); ++i)
    {
        affine[i]->perspective = SR_3D_PERSPECTIVE_AFFINE;
    }

    box_initialize();
    floor_initialize(allocator);
    bush_initialize();
    sky_mesh(&sky_quads, &sky_submesh, &sky);
    floor_mesh(&floor_quads, tiles);
    box_mesh(&back_wall, &back_wall_submesh, &back_stone);
    box_mesh(&left_wall, &left_wall_submesh, &left_stone);
    box_mesh(&right_wall, &right_wall_submesh, &right_stone);
    box_mesh(&pillar, &pillar_submesh, &pillar_stone);
    box_mesh(&wooden_crate, &wood_submesh, &wood);
    box_mesh(&metal_crate, &metal_submesh, &metal);
    bush_mesh(&bush, &bush_submesh, &leaves);
}

// A scene's z-buffer and its camera's projection, sized to the backbuffer: again whenever its
// size changes (a desktop window's can).
static void scene_size(const sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t** z_buffer, sr_3d_camera_t* camera)
{
    if (*z_buffer != NULL && (*z_buffer)->width == backbuffer->width && (*z_buffer)->height == backbuffer->height) { return; }
    if (*z_buffer != NULL) { sr_3d_z_buffer_destroy(*z_buffer); }
    *z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(*z_buffer != NULL);
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
    sr_3d_perspective_init(&camera->projection, SCENE_FIXED(50.0f), SR_FIXED_DIV(camera->half_width, camera->half_height), SCENE_FIXED(0.3f), SCENE_FIXED(30.0f));
}

// Sunlight from above, to the left and in front: turned 48.5 degrees to the left of +z, then 53
// up. Kept for picking (scene_towards_light).
static void scene_lighting(sr_3d_lighting_t* lighting)
{
    lighting->lights[0].color.r = SR_FIXED_1;
    lighting->lights[0].color.g = SR_FIXED_1;
    lighting->lights[0].color.b = SR_FIXED_1;
    sr_3d_transform_identity(&lighting->lights[0].transform);
    sr_fixed_t s, c;
    sr_maths_trig(SR_FLOAT_TO_FIXED(48.5f), &s, &c);
    sr_3d_transform_rotate_y(&lighting->lights[0].transform, -s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(53), &s, &c);
    sr_3d_transform_rotate_x(&lighting->lights[0].transform, -s, c);
    for (int32_t i = 0; i < 3; ++i) { scene_towards_light[i] = lighting->lights[0].transform.m[i][2]; }
}

// The instances, in the order they are drawn: the sky, floor and walls, with no depth, first.
// Then test_3d_scene's character, its crates, bushes and pillars, near to far, roughly, so that
// most hidden pixels fail the depth test before shading. With dense, test_3d_scene_staged's: its
// jungle too, the palms' trunks after the crates, which picking can select, and the character last, as the staged scene draws it over the rest.
static void scene_add_instances(sr_fixed_t sina, sr_fixed_t cosa, bool dense)
{
    scene_instance_count = 0;
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    scene_add(&sky_quads, &model);
    scene_add(&floor_quads, &model);
    scene_add_placed(&back_wall, scene_back_wall, sizeof(scene_back_wall) / sizeof(*scene_back_wall));
    scene_add_placed(&left_wall, scene_left_wall, sizeof(scene_left_wall) / sizeof(*scene_left_wall));
    scene_add_placed(&right_wall, scene_right_wall, sizeof(scene_right_wall) / sizeof(*scene_right_wall));
    scene_background_count = scene_instance_count;
    // The player spins, starting with their back to the camera (the character faces -z), scaled
    // from 0.67 tall to 1.7, where it has been dragged to. A zeroed pose is its first key frame,
    // idle's first.
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, scene_player_offset[0], 0, scene_player_offset[1]);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_transform_scale(&model, SCENE_FIXED(2.5f), SCENE_FIXED(2.5f), SCENE_FIXED(2.5f));
    if (!dense)
    {
        scene_player_index = scene_instance_count;
        scene_add(&test_character_mesh, &model);
    }
    // The jungle has its own few crates, and its middle clear.
    scene_crates_first = scene_instance_count;
    if (dense)
    {
        scene_add_placed(&wooden_crate, scene_dense_wooden, scene_dense_counts[SCENE_DENSE_WOODEN]);
        scene_add_placed(&metal_crate, scene_dense_metal, scene_dense_counts[SCENE_DENSE_METAL]);
    }
    else
    {
        scene_add_placed(&wooden_crate, scene_wooden_crates, sizeof(scene_wooden_crates) / sizeof(*scene_wooden_crates));
        scene_add_placed(&metal_crate, scene_metal_crates, sizeof(scene_metal_crates) / sizeof(*scene_metal_crates));
    }
    scene_crates_end = scene_instance_count;
    if (scene_selected >= (int32_t)scene_crates_first && scene_selected < (int32_t)scene_crates_end) { scene_instances[scene_selected].material = &scene_selected_material; }
    scene_add_placed(&bush, scene_bushes, sizeof(scene_bushes) / sizeof(*scene_bushes));
    if (dense)
    {
        scene_add_placed(&bush, scene_dense_bushes, scene_dense_counts[SCENE_DENSE_BUSHES]);
        scene_add_placed(&wooden_crate, scene_dense_trunks, scene_dense_counts[SCENE_DENSE_TRUNKS]);
    }
    scene_add_placed(&pillar, scene_pillars, sizeof(scene_pillars) / sizeof(*scene_pillars));
    if (dense)
    {
        scene_add_placed(&pillar, scene_dense_pillars, scene_dense_counts[SCENE_DENSE_PILLARS]);
        scene_player_index = scene_instance_count;
        scene_add(&test_character_mesh, &model);
    }
}

// test_3d_scene_prepare, or with each_mesh test_3d_scene_meshes: the scene's instances prepared
// into its triangle list, or each drawn with sr_3d_draw_mesh, led with clear by sr_3d_clear.
static void scene_frame(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run, bool each_mesh, bool clear, bool prepass)
{
    assert(backbuffer != NULL);
    assert(band_count >= 1);

    static sr_3d_camera_t camera = { 0 };
    static sr_3d_z_buffer_t* z_buffer = NULL;
    scene_size(backbuffer, &z_buffer, &camera);
    scene_initialize(backbuffer->display->allocator);

    // The camera: behind and above the player, 2.3 up and 4 back, looking down at 15 degrees
    // at a point 4 ahead. It drifts a unit to either side once per turn of the player, still
    // looking at that point, and bobs 0.4 up and down with it. Panning moves it and the point
    // sideways and up and down, by about a pixel per pixel at the player.
    const sr_fixed_t units_per_pixel = SR_FIXED_DIV(SCENE_FIXED(2.0f), camera.half_height);
    sr_fixed_t pan_x = -SR_FIXED_MUL(ox, units_per_pixel);
    sr_fixed_t pan_y = SCENE_EYE_HEIGHT + SR_FIXED_MUL(oy, units_per_pixel);
    if (pan_x < -SCENE_PAN_SIDE) { pan_x = -SCENE_PAN_SIDE; } else if (pan_x > SCENE_PAN_SIDE) { pan_x = SCENE_PAN_SIDE; }
    if (pan_y < SCENE_PAN_LOWEST) { pan_y = SCENE_PAN_LOWEST; } else if (pan_y > SCENE_PAN_HIGHEST) { pan_y = SCENE_PAN_HIGHEST; }
    const sr_fixed_t bob = SR_FIXED_MUL(SCENE_FIXED(0.4f), cosa);
    const sr_fixed_t eye[3] = { pan_x + sina, pan_y + bob, SCENE_FIXED(4.0f) };
    const sr_fixed_t target[3] = { pan_x, pan_y + bob - SCENE_FIXED(1.0718f), 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);

    sr_3d_lighting_t lighting = { 0 };
    scene_lighting(&lighting);
    scene_camera = camera;

    // Only the z-buffer's segment masks, the scene covering the screen, unless asked to clear
    // as an app would.
    if (clear) { sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK); } else { sr_3d_z_buffer_clear(z_buffer); }

    // A new list for a new number of bands; a list that wasn't drawn starts again.
    if (!each_mesh && (scene_triangles == NULL || band_count != scene_bands))
    {
        sr_3d_triangle_list_destroy(scene_triangles);
        scene_triangles = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
        assert(scene_triangles != NULL);
        scene_bands = band_count;
    }
    if (scene_triangles != NULL) { sr_3d_triangle_list_clear(scene_triangles); }

    // The scene covers the whole screen, so it needs no clear.
    scene_add_instances(sina, cosa, false);
    const uint32_t background_count = scene_background_count;
    if (each_mesh)
    {
        // With a pre-pass, the meshes with depth write it alone first, after the background,
        // so that each of their pixels is shaded once: the pixels are the same, as a pixel level
        // with the z-buffer passes.
        static const sr_3d_material_t depth_only = { .compositing = SR_3D_COLOR_WRITE_OFF };
        for (uint32_t i = 0; i < scene_instance_count; ++i)
        {
            if (prepass && i == background_count)
            {
                for (uint32_t j = background_count; j < scene_instance_count; ++j)
                {
                    const sr_3d_mesh_instance_t* instance = &scene_instances[j];
                    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, instance->mesh, &instance->pose, &instance->model, .run = run, .material = &depth_only);
                }
            }
            const sr_3d_mesh_instance_t* instance = &scene_instances[i];
            sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, instance->mesh, &instance->pose, &instance->model, .run = run);
        }
        return;
    }
    sr_3d_prepare_meshes(scene_triangles, backbuffer, z_buffer, &camera, &lighting, scene_instances, scene_instance_count, .run = run);
}

void test_3d_scene_limit_offset(uint16_t height, sr_fixed_t* ox, sr_fixed_t* oy)
{
    assert(ox != NULL && oy != NULL);
    // scene_frame pans by units_per_pixel, 2 units for half the height: the inverse of its
    // limits, in pixels.
    const int32_t half_height = height / 2;
    const sr_fixed_t side = SCENE_PAN_SIDE * half_height / 2;
    const sr_fixed_t lowest = (SCENE_PAN_LOWEST - SCENE_EYE_HEIGHT) * half_height / 2;
    const sr_fixed_t highest = (SCENE_PAN_HIGHEST - SCENE_EYE_HEIGHT) * half_height / 2;
    if (*ox < -side) { *ox = -side; } else if (*ox > side) { *ox = side; }
    if (*oy < lowest) { *oy = lowest; } else if (*oy > highest) { *oy = highest; }
}

void test_3d_scene_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    scene_frame(backbuffer, sina, cosa, ox, oy, band_count, run, false, false, false);
}

void test_3d_scene_meshes(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_run_parallel_t run, bool clear, bool prepass)
{
    scene_frame(backbuffer, sina, cosa, ox, oy, 1, run, true, clear, prepass);
}

void test_3d_scene_draw(sr_backbuffer_t* backbuffer, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    if (scene_triangles != NULL)
    {
        sr_3d_draw_triangle_list(scene_triangles, backbuffer, .run = run);
    }
}

void test_3d_scene(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_scene_prepare(backbuffer, sina, cosa, ox, oy, 1, &sr_run_serial);
    test_3d_scene_draw(backbuffer, &sr_run_serial);
}

// ---------------------------------------------------------------------------------------
// The staged scene: test_3d_scene seen from a fixed camera, overgrown with plants near and far.
// What doesn't move is drawn once into a pixmap and its z-buffer (staged), and each frame starts
// from them (sr_3d_clear's .image and .depth), so that only the character is drawn again. It
// is staged again when the backbuffer's size or scissor changes, or a crate is selected.

void test_3d_scene_staged(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, bool staged, sr_run_parallel_t run)
{
    assert(backbuffer != NULL && backbuffer->display != NULL);
    static sr_3d_camera_t camera = { 0 };
    static sr_3d_z_buffer_t* z_buffer = NULL;
    static sr_backbuffer_t* background = NULL;
    static sr_3d_z_buffer_t* background_depth = NULL;
    static int32_t background_selected = -1;
    static sr_3d_triangle_list_t* stage = NULL;
    const sr_allocator_t allocator = backbuffer->display->allocator;
    scene_size(backbuffer, &z_buffer, &camera);
    scene_initialize(allocator);
    scene_dense_initialize();

    // test_3d_scene's camera where it starts (angle 0, unpanned), where the room and the sky
    // cover the screen.
    const sr_fixed_t eye[3] = { 0, SCENE_EYE_HEIGHT + SCENE_FIXED(0.4f), SCENE_FIXED(4.0f) };
    const sr_fixed_t target[3] = { 0, SCENE_EYE_HEIGHT + SCENE_FIXED(0.4f) - SCENE_FIXED(1.0718f), 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);
    sr_3d_lighting_t lighting = { 0 };
    scene_lighting(&lighting);
    scene_camera = camera;
    scene_add_instances(sina, cosa, true);

    // Everything every frame, as test_3d_scene draws it: what staging must match.
    if (!staged)
    {
        sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK);
        for (uint32_t i = 0; i < scene_instance_count; ++i)
        {
            const sr_3d_mesh_instance_t* instance = &scene_instances[i];
            sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, instance->mesh, &instance->pose, &instance->model, .material = instance->material, .run = run);
        }
        return;
    }

    // Staged within the backbuffer's scissor, so that its triangles are clipped as they would be
    // drawn into it, and through a triangle list, as a display draws meshes.
    const bool resized = background != NULL && (background->width != backbuffer->width || background->height != backbuffer->height);
    if (resized)
    {
        sr_backbuffer_destroy(background);
        sr_3d_z_buffer_destroy(background_depth);
        background = NULL;
    }
    if (background == NULL)
    {
        background = sr_pixmap_create(backbuffer->width, backbuffer->height, NULL, allocator, allocator);
        background_depth = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, allocator);
        assert(background != NULL && background_depth != NULL);
        background->scissor_x1 = -1; // not yet staged
    }
    const bool scissored = background->scissor_x0 != backbuffer->scissor_x0 || background->scissor_y0 != backbuffer->scissor_y0 || background->scissor_x1 != backbuffer->scissor_x1 || background->scissor_y1 != backbuffer->scissor_y1;
    if (scissored || background_selected != scene_selected)
    {
        sr_scissor(background, backbuffer->scissor_x0, backbuffer->scissor_y0, (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1));
        if (stage == NULL) { stage = sr_3d_triangle_list_create(allocator, 1); }
        assert(stage != NULL);
        sr_3d_clear(background, background_depth, SR_PIXEL_BLACK);
        // Everything but the character, which is last.
        assert(scene_player_index == scene_instance_count - 1);
        sr_3d_prepare_meshes(stage, background, background_depth, &camera, &lighting, scene_instances, scene_player_index, .run = run);
        sr_3d_draw_triangle_list(stage, background, .run = run);
        background_selected = scene_selected;
    }
    const sr_3d_mesh_instance_t* player = &scene_instances[scene_player_index];
    sr_3d_clear(backbuffer, z_buffer, SR_PIXEL_BLACK, .image = background, .depth = background_depth);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, player->mesh, &player->pose, &player->model, .run = run);
}

// ---------------------------------------------------------------------------------------
// Picking

// The nearest instance from first on that the ray through a point of the backbuffer meets,
// or -1, with the ray and the hit.
static int32_t scene_pick(sr_fixed_t x, sr_fixed_t y, uint32_t first, sr_3d_ray_t* ray, sr_3d_hit_t* hit)
{
    sr_3d_camera_ray(ray, &scene_camera, x, y);
    hit->t = SR_FIXED_MAX;
    int32_t picked = -1;
    for (uint32_t i = first; i < scene_instance_count; ++i)
    {
        const sr_3d_mesh_instance_t* instance = &scene_instances[i];
        if (sr_3d_pick_mesh(ray, instance->mesh, &instance->pose, &instance->model, hit)) { picked = (int32_t)i; }
    }
    return picked;
}

bool test_3d_scene_press(int32_t x, int32_t y)
{
    scene_grabbed = false;
    if (scene_instances == NULL || scene_instance_count == 0) { return false; }
    sr_3d_ray_t ray;
    sr_3d_hit_t hit;
    const int32_t picked = scene_pick(SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), scene_background_count, &ray, &hit);
    if (picked == (int32_t)scene_player_index)
    {
        scene_grabbed = true;
        for (int32_t i = 0; i < 3; ++i) { scene_grab_point[i] = hit.point[i]; }
        scene_grab_offset[0] = scene_player_offset[0];
        scene_grab_offset[1] = scene_player_offset[1];
        return true;
    }
    scene_selected = -1;
    if (picked >= (int32_t)scene_crates_first && picked < (int32_t)scene_crates_end)
    {
        // The crate's own material, lit up warm.
        scene_selected = picked;
        scene_selected_material = *scene_instances[picked].mesh->submeshes[0].material;
        scene_selected_material.emissive.r = SCENE_FIXED(1.1f);
        scene_selected_material.emissive.g = SCENE_FIXED(0.9f);
        scene_selected_material.emissive.b = SCENE_FIXED(0.5f);
    }
    return false;
}

void test_3d_scene_drag(int32_t x, int32_t y)
{
    if (!scene_grabbed) { return; }
    // Where the ray meets the level plane through the point grabbed; nowhere looking up.
    sr_3d_ray_t ray;
    sr_3d_camera_ray(&ray, &scene_camera, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y));
    if (ray.direction[1] >= 0) { return; }
    const sr_fixed_t t = SR_FIXED_DIV(scene_grab_point[1] - ray.origin[1], ray.direction[1]);
    if (t < ray.near) { return; }
    const sr_fixed_t at_x = ray.origin[0] + SR_FIXED_MUL(t, ray.direction[0]);
    const sr_fixed_t at_z = ray.origin[2] + SR_FIXED_MUL(t, ray.direction[2]);
    // Kept inside the room, clear of the walls and the camera.
    sr_fixed_t offset_x = scene_grab_offset[0] + at_x - scene_grab_point[0];
    sr_fixed_t offset_z = scene_grab_offset[1] + at_z - scene_grab_point[2];
    if (offset_x < SCENE_FIXED(-5.5f)) { offset_x = SCENE_FIXED(-5.5f); } else if (offset_x > SCENE_FIXED(5.5f)) { offset_x = SCENE_FIXED(5.5f); }
    if (offset_z < SCENE_FIXED(-9.0f)) { offset_z = SCENE_FIXED(-9.0f); } else if (offset_z > SCENE_FIXED(1.5f)) { offset_z = SCENE_FIXED(1.5f); }
    scene_player_offset[0] = offset_x;
    scene_player_offset[1] = offset_z;
}

void test_3d_scene_release(void)
{
    scene_grabbed = false;
}

// A ray's colour: from a palette by the instance picked, shaded by the hit's normal towards the
// light; black for none.
static sr_pixel_t scene_pick_color(int32_t picked, const sr_3d_hit_t* hit, const sr_fixed_t* towards_light)
{
    static const uint8_t palette[8][3] = {
        { 230, 80, 70 }, { 80, 200, 90 }, { 70, 120, 230 }, { 235, 200, 60 },
        { 200, 90, 220 }, { 60, 210, 210 }, { 240, 140, 50 }, { 220, 220, 220 },
    };
    if (picked < 0) { return SR_PIXEL_BLACK; }
    const uint8_t* base = palette[picked % 8];
    sr_fixed_t lit = SR_FIXED_MUL(hit->normal[0], towards_light[0]) + SR_FIXED_MUL(hit->normal[1], towards_light[1]) + SR_FIXED_MUL(hit->normal[2], towards_light[2]);
    if (lit < 0) { lit = 0; }
    const sr_fixed_t shade = SCENE_FIXED(0.35f) + SR_FIXED_MUL(SCENE_FIXED(0.65f), lit);
    return sr_pack_pixel(scene_clamp8((base[0] * shade) >> SR_FIXED_SHIFT), scene_clamp8((base[1] * shade) >> SR_FIXED_SHIFT), scene_clamp8((base[2] * shade) >> SR_FIXED_SHIFT));
}

void test_3d_pick_dot(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t size, int32_t picked, const sr_3d_hit_t* hit, const sr_fixed_t* towards_light)
{
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - size / 2), (int16_t)(y - size / 2), (int16_t)size, (int16_t)size, scene_pick_color(picked, hit, towards_light));
}

// The progressive trace: a ray for each pixel of an image a SCENE_TRACE_SCALE-th of the
// scissor's size, through the middle of the block of pixels it is drawn over within the
// scissor, and the next pixel to trace, row by row. Nothing outside the scissor is traced: a
// board's border would take long to trace and show nothing.
#define SCENE_TRACE_SCALE 2
static sr_backbuffer_t* scene_trace_image = NULL;
static uint32_t scene_trace_next = 0;

// The trace image's size for the backbuffer's scissor: its pixels cover the scissor, the last
// row and column cut by it when its size is odd.
static void scene_trace_size(const sr_backbuffer_t* backbuffer, uint16_t* w, uint16_t* h)
{
    const int32_t scissor_w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    const int32_t scissor_h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;
    *w = (uint16_t)(scissor_w > 0 ? (scissor_w + SCENE_TRACE_SCALE - 1) / SCENE_TRACE_SCALE : 0);
    *h = (uint16_t)(scissor_h > 0 ? (scissor_h + SCENE_TRACE_SCALE - 1) / SCENE_TRACE_SCALE : 0);
}

void test_3d_scene_trace_start(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);
    uint16_t w, h;
    scene_trace_size(backbuffer, &w, &h);
    if (w == 0 || h == 0) { return; }
    if (scene_trace_image == NULL || scene_trace_image->width != w || scene_trace_image->height != h)
    {
        if (scene_trace_image != NULL) { sr_backbuffer_destroy(scene_trace_image); }
        scene_trace_image = sr_pixmap_create(w, h, NULL, backbuffer->display->allocator, backbuffer->display->allocator);
        assert(scene_trace_image != NULL);
        scene_trace_image->type = (sr_backbuffer_type_t)(scene_trace_image->type | sr_backbuffer_type_keyed);
    }
    sr_clear(scene_trace_image, scene_trace_image->key);
    scene_trace_next = 0;
}

void test_3d_scene_trace_step(sr_backbuffer_t* backbuffer, uint32_t rays)
{
    assert(backbuffer != NULL);
    uint16_t w, h;
    scene_trace_size(backbuffer, &w, &h);
    if (w == 0 || h == 0) { return; }
    if (scene_trace_image == NULL || scene_trace_image->width != w || scene_trace_image->height != h) { test_3d_scene_trace_start(backbuffer); }
    sr_backbuffer_t* image = scene_trace_image;
    const int32_t left = backbuffer->scissor_x0;
    const int32_t top = backbuffer->scissor_y0;
    const uint32_t pixels = (uint32_t)w * h;
    if (scene_instances != NULL && scene_instance_count > 0)
    {
        for (uint32_t r = 0; r < rays; ++r)
        {
            const int32_t px = (int32_t)(scene_trace_next % w);
            const int32_t py = (int32_t)(scene_trace_next / w);
            const sr_fixed_t middle = (SCENE_TRACE_SCALE - 1) * SR_FIXED_1 / 2;
            sr_3d_ray_t ray;
            sr_3d_hit_t hit;
            const int32_t picked = scene_pick(SR_INT32_TO_FIXED(left + px * SCENE_TRACE_SCALE) + middle, SR_INT32_TO_FIXED(top + py * SCENE_TRACE_SCALE) + middle, 0, &ray, &hit);
            sr_draw_pixel(image, SR_CLIP_CHECKED_NONE, (int16_t)px, (int16_t)py, scene_pick_color(picked, &hit, scene_towards_light));
            scene_trace_next = scene_trace_next + 1 < pixels ? scene_trace_next + 1 : 0;
        }
    }
    const int16_t draw_w = (int16_t)(w * SCENE_TRACE_SCALE);
    const int16_t draw_h = (int16_t)(h * SCENE_TRACE_SCALE);
    sr_draw_image(backbuffer, sr_scissor_check_rect(backbuffer, (int16_t)left, (int16_t)top, draw_w, draw_h), (int16_t)left, (int16_t)top, draw_w, draw_h, image, 0);
}

uint32_t test_3d_scene_trace(sr_backbuffer_t* backbuffer, int32_t y, int32_t spacing, int32_t size)
{
    assert(backbuffer != NULL);
    assert(spacing > 0 && size > 0);
    uint32_t rays = 0;
    for (int32_t x = spacing / 2; x < backbuffer->width; x += spacing)
    {
        sr_3d_ray_t ray;
        sr_3d_hit_t hit;
        const int32_t picked = scene_pick(SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), 0, &ray, &hit);
        test_3d_pick_dot(backbuffer, x, y, size, picked, &hit, scene_towards_light);
        ++rays;
    }
    return rays;
}

void test_3d_scene_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_scene(backbuffer, sina, cosa, ox, oy);
    for (int32_t y = 4; y < backbuffer->height; y += 8) { test_3d_scene_trace(backbuffer, y, 8, 3); }
}
