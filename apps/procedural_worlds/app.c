// Two worlds made up as they are drawn, the same on every platform: a fractal landscape with a
// sea, and a plain scattered with blocks. Build it with an app name after the configuration, such
// as platforms/macos/run.sh release procedural_worlds (see AGENTS.md).
//
// A port, to fixed point and sr_backbuffer, of the demonstration program of a small graphics
// library that M.H.E. Larcombe wrote in assembly for the Acorn Archimedes and that was carried
// over to C for an MSc course on graphics. Nothing is stored: every frame regenerates what the
// camera sees from the world's number.
//
// - The world has no edge. What the camera can see is a square round it, divided into quarters,
//   and those into quarters, down to a level of detail. Each division is a box: one wholly
//   outside the view is dropped with everything in it, and one wholly inside one of the view's
//   bounding planes no longer tests against it (off_division). The landscape's divisions stop
//   dividing once they are a few pixels across on the screen, so detail follows distance, judged
//   by a division's side alone (terrain_divides), which neighbours agree on, so that neighbours
//   drawn are at most a level apart and meet without cracks. The blocks' divide to the deepest
//   level out to the far plane, which the fog hides them before, so none pops into view.
// - The square is centred on the point of a lattice, LATTICE units apart, nearest the camera, so
//   every division is aligned to the lattice wherever the camera is: a division is the same
//   whichever square it is reached from. The lattice's points take the landscape's heights from
//   their position, and everything between from them.
// - Everything is made relative to the camera, which stays at the origin: positions in the world
//   are whole units that wrap round at 2^32, a world 2^32 units across, and only what is near
//   the camera becomes fixed point.
// - The quarters are visited furthest first, and each division draws its polygons back to
//   front, so the painter's algorithm draws the scene without a depth buffer.
// - The random numbers that shape a division are seeded from its position and the world's
//   number, so that it is the same however it was reached, and its neighbours agree along the
//   edges they share: the landscape's heights are midpoint displacement, perturbed less at each
//   level.
// - Polygons are clipped in 3D, against the view's four sides and its near and far planes, and
//   filled with sr_fill_polygon.
// - The landscape is coloured by each triangle's mean height, in bands blended into each other
//   (sand, grass, drier grass, rock, snow), and turns to rock where it is steep.
// - Fog thickens with depth to the sky's colour at the far plane: each polygon by its mean
//   depth, the sea or the plain beyond row by row (fog, horizon), so the world fades into the
//   sky rather than ending.
// - The top right shows the frames a second and the polygons filled a frame.
//
// What changed in the port: the arithmetic is sr_fixed_t; random numbers are uniform in 0 to 1
// (the original's random() / 0xffffffff gave 0 to 1/2, which biased the landscape downwards and
// made blocks at most half their division), so the landscape lies about sea level rather than
// above it, and is smoother to stand more levels of detail (TERRAIN_ROUGHNESS); the horizon is
// filled, with sky above it and the sea or the plain below (the original's horizon filler didn't
// work, and was left out); the colours are shaded smoothly rather than in a 256-colour palette,
// and the landscape's change with height and slope rather than being one; the world has no
// edge; the landscape has no cracks between levels of detail; and the camera flies.
//
// The controls:
// - Left and right turn, up and down fly forward and back, Page Up and Page Down climb and
//   descend; dragging (the mouse or a finger) turns and looks up and down; scrolling zooms.
// - Space (a board's first button) changes world type, Enter (a board's second) makes the next
//   world of the type.
// - Left alone for a few seconds, the camera flies itself, wandering on for ever.

#include "sr_backbuffer.h"
#include "minogram_6x10.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>

// The lattice the divisions are aligned to, in units, with the ground or the sea at a height of
// 0 and up the third axis. The square the camera sees is twice it across, centred within half of
// it of the camera, so it holds everything up to TERRAIN_FAR away. The divisions' corners are
// whole units.
#define LATTICE 32768

// The deepest the divisions go, and how many pixels across the landscape's division is on the
// screen when it stops dividing. The blocks' divisions are 256 units across at the deepest.
#define TERRAIN_LEVELS 14
#define BLOCKS_LEVELS 7
#define DETAIL_PIXELS 16

// The landscape: how far the lattice's points are above or below the sea, at most, how far a
// division's middle is moved up or down at the first level, and the multiple of that each level
// after is moved by. The original's multiple, 2^(0.6 - 1) = 0.76 against the divisions' 0.5,
// steepens the slopes at every level: fine for the 5 levels it drew by default, a fur of needles
// at 14.
#define TERRAIN_LATTICE_HEIGHT SR_INT32_TO_FIXED(LATTICE * 5 / 32)
#define TERRAIN_PERTURB SR_INT32_TO_FIXED(LATTICE * 5 / 32)
#define TERRAIN_ROUGHNESS SR_FLOAT_TO_FIXED(0.55f)
// Its colour turns to rock, 0xRRGGBB, as the upward component of a slope's unit normal falls
// from TERRAIN_STEEP_FROM to TERRAIN_STEEP_TO; snow lies on steeper slopes, turning to rock
// only from TERRAIN_SNOW_STEEP_FROM to TERRAIN_SNOW_STEEP_TO (terrain_color).
#define TERRAIN_ROCK 0x6e665e
#define TERRAIN_STEEP_FROM SR_FLOAT_TO_FIXED(0.8f)
#define TERRAIN_STEEP_TO SR_FLOAT_TO_FIXED(0.5f)
#define TERRAIN_SNOW_STEEP_FROM SR_FLOAT_TO_FIXED(0.45f)
#define TERRAIN_SNOW_STEEP_TO SR_FLOAT_TO_FIXED(0.25f)

// The blocks: the tallest is BLOCKS_HEIGHT, and a division has one with this probability.
#define BLOCKS_HEIGHT 100
#define BLOCKS_PROBABILITY SR_FLOAT_TO_FIXED(0.9f)

// How near and far the camera sees, in units: as far over the landscape as its square holds,
// and over the blocks as far as the blocks drawn stay few, as every one is drawn out to it.
#define NEAR SR_INT32_TO_FIXED(4)
#define TERRAIN_FAR SR_INT32_TO_FIXED(16384)
#define BLOCKS_FAR SR_INT32_TO_FIXED(4096)

// The fog: none nearer than the far plane's depth over FOG_CLEAR, thickening to the sky's colour
// at the far plane, which cuts the world off unseen.
#define FOG_CLEAR 8

// How fast the camera moves: turning in degrees a second, flying and climbing in units a second.
#define TURN_SPEED SR_INT32_TO_FIXED(60)
#define FLY_SPEED SR_INT32_TO_FIXED(2048)
#define CLIMB_SPEED SR_INT32_TO_FIXED(1024)
// Left alone this long, in milliseconds, it flies itself, wandering left and right on and on.
// Over the landscape it starts TERRAIN_START_BACK units short of the highest of the lattice's
// points round the start, looking at it.
#define AUTOPILOT_MS 3000
#define AUTOPILOT_TURN SR_INT32_TO_FIXED(12)
#define AUTOPILOT_WANDER_MS 40000u
#define AUTOPILOT_FLY SR_INT32_TO_FIXED(800)
#define AUTOPILOT_HEIGHT SR_INT32_TO_FIXED(1024)
#define TERRAIN_START_BACK 8192
// How near the ground and how high it can fly, in units, and how far it can look up and down, in
// degrees. Its height over the landscape is found to TERRAIN_HEIGHT_LEVEL, nearer than the
// divisions near it are drawn.
#define CLEARANCE SR_INT32_TO_FIXED(64)
#define HEIGHT_MAX SR_INT32_TO_FIXED(8192)
#define TERRAIN_HEIGHT_LEVEL 8
#define TILT_MIN SR_INT32_TO_FIXED(-80)
#define TILT_MAX SR_INT32_TO_FIXED(30)
#define ZOOM_MIN (SR_FIXED_1 / 2)
#define ZOOM_MAX SR_INT32_TO_FIXED(8)

typedef enum
{
    WORLD_TERRAIN,
    WORLD_BLOCKS,
    WORLD_TYPE_COUNT
} world_type_t;

// The world it starts in, 0 for the landscape and 1 for the blocks, and the world's number.
#ifndef PROCEDURAL_WORLDS_TYPE
#define PROCEDURAL_WORLDS_TYPE 0
#endif
#ifndef PROCEDURAL_WORLDS_NUMBER
#define PROCEDURAL_WORLDS_NUMBER 1
#endif

// The view's bounding planes. A point is outside one where dot(normal, point) - distance is
// above 0, the point relative to the camera.
// - Polygons are clipped in 3D to CLIP_COUNT: the sides of a guard band GUARD_SCALE times the
//   screen's size, then the far and near planes. What is left projects well inside an int16_t,
//   and sr_fill_polygon clips it to the screen in 2D.
// - Each of the screen's sides (left, top, right, bottom) has a plane SCREEN_OUTSIDE_PIXELS
//   outside its edge, beyond which a division or a polygon is dropped, and one
//   SCREEN_INSIDE_PIXELS inside it, within which it is drawn with that side's SR_CLIP_CHECKED_*
//   bit set: its points can't round off the screen.
// A check word has a bit for each plane that a division, and so everything in it, is wholly
// inside, and needn't be tested against again: the clip planes' in CLIP_ALL, the screen's inside
// planes' in SCREEN_ALL, each side's its SR_CLIP_CHECKED_* bit shifted up by SCREEN_SHIFT. Being
// inside a side's inside plane puts a division inside its guard band's too. So the divisions
// test the screen as they divide, and only the polygons of those crossing an edge are tested,
// against the sides they cross. The app draws to the whole backbuffer, the default scissor.
#define CLIP_COUNT 6
#define CLIP_ALL ((1u << CLIP_COUNT) - 1)
#define SCREEN_SHIFT 8
#define SCREEN_ALL (0xfu << SCREEN_SHIFT)
#define GUARD_SCALE 4
#define SCREEN_OUTSIDE_PIXELS 1
#define SCREEN_INSIDE_PIXELS 2

typedef struct
{
    sr_fixed_t normal[3];
    sr_fixed_t distance;
} bound_t;

static sr_display_t* display;
static const sr_font_t* font;

static world_type_t world_type = (world_type_t)PROCEDURAL_WORLDS_TYPE;
static uint32_t world_number = PROCEDURAL_WORLDS_NUMBER;

// The camera: where it is in the world, as whole units (wrapping round) and the fraction of a
// unit beyond them, 0 to under 1, across, and its height; its pan (degrees anticlockwise from
// looking along y) and tilt (degrees up from level); its basis, the screen's across and down and
// the way it looks; way, level ahead; and zoom, the focal length's multiple of the screen's
// width.
static uint32_t camera_units[2];
static sr_fixed_t camera_fraction[2];
static sr_fixed_t camera_height;
static sr_fixed_t pan;
static sr_fixed_t tilt;
static sr_fixed_t zoom = SR_FIXED_1;
static sr_fixed_t across[3];
static sr_fixed_t down[3];
static sr_fixed_t forward[3];
static sr_fixed_t way[3];
static bound_t clip_bounds[CLIP_COUNT];
static bound_t screen_outside[4];
static bound_t screen_inside[4];
// The far plane's depth, the world's TERRAIN_FAR or BLOCKS_FAR, and the fog's nearest.
static sr_fixed_t far_depth;
static sr_fixed_t fog_near;

// The screen: its centre and half its size, in pixels; and the focal length, in pixels.
static sr_fixed_t center_x;
static sr_fixed_t center_y;
static sr_fixed_t half_width;
static sr_fixed_t half_height;
static sr_fixed_t focal;

// What the landscape's divisions are measured against when deciding to divide (terrain_divides):
// the camera's height above the ground under it, in whole units, at least 1; and the focal
// length in whole pixels, at least twice DETAIL_PIXELS.
static int32_t detail_height = 1;
static int32_t detail_focal = 2 * DETAIL_PIXELS;

// The light's direction, a unit vector; the colours as 0xRRGGBB, and the sea's and the plain's
// lit from above; and the sky, which is the fog's colour too.
static sr_fixed_t light[3];
static uint32_t plain_color;
static uint32_t water_color;
static uint32_t sky_color;
static uint32_t water_lit;
static uint32_t plain_lit;
static sr_pixel_t sky_pixel;

// The polygons filled this frame (after clipping), and the frames drawn, the polygons filled and
// the milliseconds passed since the statistics were last shown.
static uint32_t polygons;
static uint32_t period_frames;
static uint32_t period_polygons;
static uint32_t period_ms;

// The landscape's perturbation at each level, and the most its surface can still move at each
// level: the sum of the perturbations at that level and below.
static sr_fixed_t terrain_perturb[TERRAIN_LEVELS + 1];
static sr_fixed_t terrain_excursion[TERRAIN_LEVELS + 1];

// The input: which keys are down, the drag (where it was, how far it has gone since the last
// frame), and how long since any of them did anything, in milliseconds.
static bool keys[APP_KEY_COUNT];
static bool dragging;
static int32_t drag_x, drag_y;
static int32_t drag_dx, drag_dy;
static uint32_t idle_ms;
static uint32_t last_ms;

// The statistics at the top right, remade every STATS_MS: their text, its width in pixels, the
// column their right edge is up to and the row of their baseline.
#define STATS_MS 1000
static char stats[48];
static uint32_t stats_length;
static int32_t stats_width;
static int32_t stats_right;
static int32_t stats_y;

// ---- Random numbers, from a division's position ----

static uint32_t random_state;

// Starts the numbers for the point at (x, y), whole units. x and y are multiplied by different
// odd numbers, so that points don't repeat along a line, as y + (x << 16), the original's,
// would every 65536 units.
static void random_seed(uint32_t x, uint32_t y)
{
    random_state = x * 0x9e3779b1u ^ y * 0x85ebca77u ^ world_number * 0xc2b2ae3du;
}

// The next number, all 32 bits of it: the state stepped and its bits mixed.
static uint32_t random_next(void)
{
    random_state += 0x9e3779b9u;
    uint32_t z = random_state;
    z = (z ^ (z >> 16)) * 0x85ebca6bu;
    z = (z ^ (z >> 13)) * 0xc2b2ae35u;
    return z ^ (z >> 16);
}

// From 0 to just under 1.
static sr_fixed_t random_fraction(void)
{
    return (sr_fixed_t)(random_next() >> (32 - SR_FIXED_SHIFT));
}

// From -magnitude to just under magnitude.
static sr_fixed_t random_noise(sr_fixed_t magnitude)
{
    return SR_FIXED_MUL(magnitude, 2 * random_fraction() - SR_FIXED_1);
}

// ---- Vectors ----

static sr_fixed_t fixed_abs(sr_fixed_t a)
{
    return a < 0 ? -a : a;
}

static sr_fixed_t fixed_max(sr_fixed_t a, sr_fixed_t b)
{
    return a > b ? a : b;
}

static sr_fixed_t fixed_min(sr_fixed_t a, sr_fixed_t b)
{
    return a < b ? a : b;
}

static sr_fixed_t dot(const sr_fixed_t* a, const sr_fixed_t* b)
{
    return SR_FIXED_MUL(a[0], b[0]) + SR_FIXED_MUL(a[1], b[1]) + SR_FIXED_MUL(a[2], b[2]);
}

// The dot product with a's components made positive: how far a box of half-extents b reaches
// along a.
static sr_fixed_t dot_abs(const sr_fixed_t* a, const sr_fixed_t* b)
{
    return SR_FIXED_MUL(fixed_abs(a[0]), b[0]) + SR_FIXED_MUL(fixed_abs(a[1]), b[1]) + SR_FIXED_MUL(fixed_abs(a[2]), b[2]);
}

// The point at whole units (x, y) and height z, relative to the camera. The difference in whole
// units wraps round as the world does, so it is right wherever the camera is.
static void relative(sr_fixed_t* v, uint32_t x, uint32_t y, sr_fixed_t z)
{
    v[0] = SR_INT32_TO_FIXED((int32_t)(x - camera_units[0])) - camera_fraction[0];
    v[1] = SR_INT32_TO_FIXED((int32_t)(y - camera_units[1])) - camera_fraction[1];
    v[2] = z - camera_height;
}

// Scales a vector to length 1.
static void normalize(sr_fixed_t* v)
{
    const sr_fixed_t scale = sr_maths_reciprocal_sqrt(dot(v, v));
    v[0] = SR_FIXED_MUL(v[0], scale);
    v[1] = SR_FIXED_MUL(v[1], scale);
    v[2] = SR_FIXED_MUL(v[2], scale);
}

// The unit normal of the plane through a, b and c: (b - a) x (c - a). The edges can be
// thousands of units long, so the product is made in 64 bits and scaled down before it is
// normalised.
static void unit_normal(sr_fixed_t* n, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c)
{
    const int64_t u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    const int64_t v[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    int64_t cross[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
    int64_t largest = 0;
    for (int32_t i = 0; i < 3; ++i)
    {
        const int64_t size = cross[i] < 0 ? -cross[i] : cross[i];
        largest = size > largest ? size : largest;
    }
    if (largest == 0)
    {
        n[0] = 0;
        n[1] = 0;
        n[2] = SR_FIXED_1;
        return;
    }
    // The largest component between 8 and 16, which keeps 15 bits of it and can't overflow
    // the length's square.
    int32_t shift = 0;
    while ((largest >> shift) >= SR_INT32_TO_FIXED(16))
    {
        ++shift;
    }
    int32_t grow = 0;
    while ((largest << grow) < SR_INT32_TO_FIXED(8))
    {
        ++grow;
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        n[i] = (sr_fixed_t)(shift > 0 ? cross[i] / ((int64_t)1 << shift) : cross[i] * ((int64_t)1 << grow));
    }
    normalize(n);
}

// The point where the line from a to b crosses a plane, given how far each is from it (ma and
// mb, of opposite signs): its first dims components. The ratio is taken in 64 bits, as a
// fixed-point fraction of a long edge would be several units out. It is taken from the end
// further below the plane, so that two polygons sharing the edge, which may give its ends
// either way round, round the point the same way and meet there.
static void cut(sr_fixed_t* d, const sr_fixed_t* a, const sr_fixed_t* b, sr_fixed_t ma, sr_fixed_t mb, int32_t dims)
{
    if (ma > mb)
    {
        const sr_fixed_t* swap = a;
        a = b;
        b = swap;
        const sr_fixed_t m = ma;
        ma = mb;
        mb = m;
    }
    const int64_t span = (int64_t)ma - mb;
    for (int32_t i = 0; i < dims; ++i)
    {
        d[i] = a[i] + (sr_fixed_t)((int64_t)(b[i] - a[i]) * ma / span);
    }
}

// ---- Colours ----

// A colour from the original's 8-bit palette: rrggbbii, two bits each of red, green and blue
// and two of a tint added to all three.
static uint32_t palette_color(uint32_t index)
{
    const uint32_t tint = (index & 3) << 4;
    const uint32_t r = ((index >> 6) & 3) << 6 | tint;
    const uint32_t g = ((index >> 4) & 3) << 6 | tint;
    const uint32_t b = ((index >> 2) & 3) << 6 | tint;
    return r << 16 | g << 8 | b;
}

// A colour lit by brightness, 0 to 1, as the original's shader lit it: its brightness (the mean
// of its components) is scaled and every component moved by as much, keeping its hue. Where
// that would take a component below 0, the colour is greyed instead, its components' distances
// from the mean shrunk to fit.
static uint32_t shade(uint32_t color, sr_fixed_t brightness)
{
    const int32_t c[3] = { (int32_t)(color >> 16 & 0xff), (int32_t)(color >> 8 & 0xff), (int32_t)(color & 0xff) };
    const int32_t mean = (c[0] + c[1] + c[2]) / 3;
    const int32_t lit = SR_FIXED_TO_INT32(SR_FIXED_MUL(SR_INT32_TO_FIXED(mean), brightness));
    int32_t lowest = c[0] < c[1] ? c[0] : c[1];
    lowest = c[2] < lowest ? c[2] : lowest;
    int32_t out[3];
    for (int32_t i = 0; i < 3; ++i)
    {
        int32_t chroma = c[i] - mean;
        if (lowest - mean + lit < 0)
        {
            chroma = chroma * lit / (mean - lowest);
        }
        const int32_t v = lit + chroma;
        out[i] = v < 0 ? 0 : v > 255 ? 255 : v;
    }
    return (uint32_t)out[0] << 16 | (uint32_t)out[1] << 8 | (uint32_t)out[2];
}

// Lit by the light as a surface facing along normal is.
static uint32_t shade_normal(uint32_t color, const sr_fixed_t* normal)
{
    return shade(color, (dot(light, normal) + SR_FIXED_1) / 2);
}

// Lit as a surface facing along an axis, its positive way (sense above 0) or its negative.
static uint32_t shade_axis(uint32_t color, int32_t sense, int32_t axis)
{
    return shade(color, ((sense < 0 ? -light[axis] : light[axis]) + SR_FIXED_1) / 2);
}

// Two colours, 0xRRGGBB, mixed: t is b's share, 0 to 256.
static uint32_t mix(uint32_t a, uint32_t b, int32_t t)
{
    uint32_t out = 0;
    for (int32_t shift = 0; shift <= 16; shift += 8)
    {
        const int32_t ca = (int32_t)(a >> shift & 0xff);
        const int32_t cb = (int32_t)(b >> shift & 0xff);
        out |= (uint32_t)(ca + (cb - ca) * t / 256) << shift;
    }
    return out;
}

// The landscape's colour, 0xRRGGBB, at a height in units above the sea, on a slope whose unit
// normal's upward component is up: the band's at that height, blended into the next, and turning
// to rock as the slope steepens, less readily towards the snow.
static uint32_t terrain_color(int32_t height, sr_fixed_t up)
{
    // From the sea up: sand, grass, drier grass, rock and snow, in 128ths of the lattice's height.
    static const struct
    {
        int32_t height;
        uint32_t color;
    } bands[] = {
        { 2, 0xe8d898 },
        { 8, 0x5cb83a },
        { 50, 0x3c962c },
        { 82, 0x949044 },
        { 105, 0x8c7c68 },
        { 122, 0xaaa6a0 },
        { 134, 0xffffff },
    };
    const int32_t count = (int32_t)(sizeof(bands) / sizeof(bands[0]));
    const int32_t unit = SR_FIXED_TO_INT32(TERRAIN_LATTICE_HEIGHT) / 128;
    uint32_t color = bands[count - 1].color;
    if (height <= bands[0].height * unit)
    {
        color = bands[0].color;
    }
    else
    {
        for (int32_t i = 1; i < count; ++i)
        {
            const int32_t top = bands[i].height * unit;
            if (height < top)
            {
                const int32_t bottom = bands[i - 1].height * unit;
                color = mix(bands[i - 1].color, bands[i].color, (height - bottom) * 256 / (top - bottom));
                break;
            }
        }
    }
    // How steep it turns to rock: from TERRAIN_STEEP_* below the last band to TERRAIN_SNOW_STEEP_*
    // at the snow, across the band, 0 to 256 of the way.
    const int32_t snow_bottom = bands[count - 2].height * unit;
    const int32_t snow_top = bands[count - 1].height * unit;
    const int32_t snow = height <= snow_bottom ? 0 : height >= snow_top ? 256 : (height - snow_bottom) * 256 / (snow_top - snow_bottom);
    const sr_fixed_t from = TERRAIN_STEEP_FROM + (TERRAIN_SNOW_STEEP_FROM - TERRAIN_STEEP_FROM) * snow / 256;
    const sr_fixed_t to = TERRAIN_STEEP_TO + (TERRAIN_SNOW_STEEP_TO - TERRAIN_STEEP_TO) * snow / 256;
    const sr_fixed_t steep = fixed_min(fixed_max(from - (up < 0 ? -up : up), 0), from - to);
    return mix(color, TERRAIN_ROCK, (int32_t)(steep * 256 / (from - to)));
}

// A colour, 0xRRGGBB, seen through the fog at depth, in units: none nearer than fog_near, then
// thickening ever faster to the sky's colour at the far plane, which so cuts nothing visible
// off.
static sr_pixel_t fog(uint32_t color, sr_fixed_t depth)
{
    // How far from fog_near to the far plane, t, and the fog's share, t squared, both 0 to 256.
    const sr_fixed_t into = fixed_min(fixed_max(depth - fog_near, 0), far_depth - fog_near);
    const int32_t t = (int32_t)(into / ((far_depth - fog_near) >> 8));
    const int32_t share = t * t >> 8;
    uint8_t out[3];
    for (int32_t i = 0; i < 3; ++i)
    {
        const int32_t shift = 16 - 8 * i;
        const int32_t c = (int32_t)(color >> shift & 0xff);
        const int32_t sky = (int32_t)(sky_color >> shift & 0xff);
        out[i] = (uint8_t)(c + (sky - c) * share / 256);
    }
    return sr_pack_pixel(out[0], out[1], out[2]);
}

// ---- The camera ----

// The planes through the camera at the sides of a rect, half_w by half_h pixels about the
// screen's centre, in planes' order. Each leans out from the way the camera looks by the rect's
// half-size over the focal length: its normal is the across or down vector tipped back by that
// angle.
static void side_planes(bound_t* planes, sr_fixed_t half_w, sr_fixed_t half_h)
{
    const sr_fixed_t tan_h = SR_FIXED_DIV(half_w, focal);
    const sr_fixed_t tan_v = SR_FIXED_DIV(half_h, focal);
    const sr_fixed_t cos_h = sr_maths_reciprocal_sqrt(SR_FIXED_1 + SR_FIXED_MUL(tan_h, tan_h));
    const sr_fixed_t cos_v = sr_maths_reciprocal_sqrt(SR_FIXED_1 + SR_FIXED_MUL(tan_v, tan_v));
    const sr_fixed_t sin_h = SR_FIXED_MUL(tan_h, cos_h);
    const sr_fixed_t sin_v = SR_FIXED_MUL(tan_v, cos_v);
    for (int32_t i = 0; i < 3; ++i)
    {
        planes[0].normal[i] = -SR_FIXED_MUL(cos_h, across[i]) - SR_FIXED_MUL(sin_h, forward[i]);
        planes[1].normal[i] = -SR_FIXED_MUL(cos_v, down[i]) - SR_FIXED_MUL(sin_v, forward[i]);
        planes[2].normal[i] = SR_FIXED_MUL(cos_h, across[i]) - SR_FIXED_MUL(sin_h, forward[i]);
        planes[3].normal[i] = SR_FIXED_MUL(cos_v, down[i]) - SR_FIXED_MUL(sin_v, forward[i]);
    }
    for (int32_t i = 0; i < 4; ++i)
    {
        planes[i].distance = 0;
    }
}

// Sets the camera up from its position, pan and tilt, and the view's bounds from it and the
// screen.
static void camera_basis(void)
{
    sr_fixed_t sin_pan, cos_pan, sin_tilt, cos_tilt;
    sr_maths_trig(pan, &sin_pan, &cos_pan);
    sr_maths_trig(tilt < 0 ? tilt + SR_FIXED_360 : tilt, &sin_tilt, &cos_tilt);
    across[0] = cos_pan;
    across[1] = sin_pan;
    across[2] = 0;
    way[0] = -sin_pan;
    way[1] = cos_pan;
    way[2] = 0;
    forward[0] = SR_FIXED_MUL(cos_tilt, way[0]);
    forward[1] = SR_FIXED_MUL(cos_tilt, way[1]);
    forward[2] = sin_tilt;
    down[0] = SR_FIXED_MUL(sin_tilt, way[0]);
    down[1] = SR_FIXED_MUL(sin_tilt, way[1]);
    down[2] = -cos_tilt;

    side_planes(clip_bounds, GUARD_SCALE * half_width, GUARD_SCALE * half_height);
    for (int32_t i = 0; i < 3; ++i)
    {
        clip_bounds[4].normal[i] = forward[i];
        clip_bounds[5].normal[i] = -forward[i];
    }
    clip_bounds[4].distance = far_depth;
    clip_bounds[5].distance = -NEAR;
    side_planes(screen_outside, half_width + SR_INT32_TO_FIXED(SCREEN_OUTSIDE_PIXELS), half_height + SR_INT32_TO_FIXED(SCREEN_OUTSIDE_PIXELS));
    side_planes(screen_inside, half_width - SR_INT32_TO_FIXED(SCREEN_INSIDE_PIXELS), half_height - SR_INT32_TO_FIXED(SCREEN_INSIDE_PIXELS));
}

// How far outside a plane the point v is: above 0 outside.
static sr_fixed_t measure(const bound_t* plane, const sr_fixed_t* v)
{
    return dot(plane->normal, v) - plane->distance;
}

// Whether the box at m with half-extents r, relative to the camera, is wholly outside the view.
// Otherwise adds to check the planes it is wholly inside, which what it holds needn't test.
static bool off_division(uint32_t* check, const sr_fixed_t* m, const sr_fixed_t* r)
{
    uint32_t c = *check;
    for (int32_t side = 0; side < 4; ++side)
    {
        if ((c & (1u << (SCREEN_SHIFT + side))) != 0)
        {
            continue;
        }
        if (measure(&screen_outside[side], m) > dot_abs(screen_outside[side].normal, r))
        {
            return true;
        }
        if (measure(&screen_inside[side], m) <= -dot_abs(screen_inside[side].normal, r))
        {
            c |= 1u << (SCREEN_SHIFT + side) | 1u << side;
        }
    }
    for (int32_t i = 0; i < CLIP_COUNT; ++i)
    {
        if ((c & (1u << i)) != 0)
        {
            continue;
        }
        const sr_fixed_t dm = measure(&clip_bounds[i], m);
        const sr_fixed_t dr = dot_abs(clip_bounds[i].normal, r);
        if (dm > dr)
        {
            return true;
        }
        if (dm <= -dr)
        {
            c |= 1u << i;
        }
    }
    *check = c;
    return false;
}

// Whether a polygon, its count points relative to the camera, can be on the screen: false if
// it is wholly outside a side. Otherwise adds to check the sides it is wholly inside.
static bool on_screen(uint32_t* check, const sr_fixed_t* const* points, int32_t count)
{
    for (int32_t side = 0; side < 4; ++side)
    {
        if ((*check & (1u << (SCREEN_SHIFT + side))) != 0)
        {
            continue;
        }
        bool outside = true;
        bool inside = true;
        for (int32_t i = 0; i < count; ++i)
        {
            outside = outside && measure(&screen_outside[side], points[i]) > 0;
            inside = inside && measure(&screen_inside[side], points[i]) <= 0;
        }
        if (outside)
        {
            return false;
        }
        if (inside)
        {
            *check |= 1u << (SCREEN_SHIFT + side) | 1u << side;
        }
    }
    return true;
}

// ---- Polygons ----

static sr_backbuffer_t* target;

// The screen position of v, relative to the camera and in front of it.
static void project(int16_t* xy, const sr_fixed_t* v)
{
    const sr_fixed_t depth = fixed_max(dot(forward, v), 1);
    const int64_t x = center_x + (int64_t)focal * dot(across, v) / depth;
    const int64_t y = center_y + (int64_t)focal * dot(down, v) / depth;
    // Clipped to the guard band, so only rounding takes a point outside it. The clamp is a
    // safety: it can't keep the shape.
    const int64_t limit = SR_INT32_TO_FIXED(16000);
    xy[0] = (int16_t)SR_FIXED_TO_INT32((sr_fixed_t)(x < -limit ? -limit : x > limit ? limit : x) + SR_FIXED_1 / 2);
    xy[1] = (int16_t)SR_FIXED_TO_INT32((sr_fixed_t)(y < -limit ? -limit : y > limit ? limit : y) + SR_FIXED_1 / 2);
}

// Whether the triangle a, b, c, relative to the camera, faces it: by which way round its corners
// go on the screen, where all three are in front of the near plane. That is what is filled, so a
// triangle seen almost edge on is drawn if it covers pixels, whichever way its normal rounds;
// tested in 3D, such a triangle could be dropped, leaving a crack in the ground behind it
// unfilled. Otherwise, in_3d, the sign of its normal against the camera.
static bool facing(const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, bool in_3d)
{
    if (dot(forward, a) < NEAR || dot(forward, b) < NEAR || dot(forward, c) < NEAR)
    {
        return in_3d;
    }
    int16_t pa[2], pb[2], pc[2];
    project(pa, a);
    project(pb, b);
    project(pc, c);
    const int64_t turn = (int64_t)(pb[0] - pa[0]) * (pc[1] - pa[1]) - (int64_t)(pb[1] - pa[1]) * (pc[0] - pa[0]);
    return turn == 0 ? in_3d : turn < 0;
}

// Fills a polygon of 3 points, or 4 with d, relative to the camera, telling sr_fill_polygon the
// screen's sides check says it is inside, which it then doesn't clip to. Its colour, 0xRRGGBB,
// is fogged by its points' mean depth.
static void fill(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, const sr_fixed_t* d)
{
    int16_t points[8];
    project(&points[0], a);
    project(&points[2], b);
    project(&points[4], c);
    uint16_t count = 6;
    sr_fixed_t depth = dot(forward, a) + dot(forward, b) + dot(forward, c);
    if (d != NULL)
    {
        project(&points[6], d);
        count = 8;
        depth = (depth + dot(forward, d)) / 4;
    }
    else
    {
        depth /= 3;
    }
    ++polygons;
    const uint16_t checked = (uint16_t)((check & SCREEN_ALL) >> SCREEN_SHIFT);
#ifndef NDEBUG
    // SCREEN_INSIDE_PIXELS keeps a checked side's points on the screen however they round. Each
    // point is an x and a y.
    for (uint32_t i = 0; i < count; i += 2)
    {
        assert((checked & SR_CLIP_CHECKED_LEFT) == 0 || points[i] >= 0);
        assert((checked & SR_CLIP_CHECKED_RIGHT) == 0 || points[i] < target->width);
        assert((checked & SR_CLIP_CHECKED_TOP) == 0 || points[i + 1] >= 0);
        assert((checked & SR_CLIP_CHECKED_BOTTOM) == 0 || points[i + 1] < target->height);
    }
#endif
    sr_fill_polygon(target, checked, points, count, fog(color, depth));
}

static void triangle(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c);
static void quad(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, const sr_fixed_t* d);

// A triangle with a on one side of a bound and b and c on the other: the triangle at a if a is
// inside, otherwise the quadrilateral that is left.
static void clip_triangle_corner(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, sr_fixed_t ma, sr_fixed_t mb, sr_fixed_t mc)
{
    sr_fixed_t d[3], e[3];
    cut(d, a, b, ma, mb, 3);
    cut(e, a, c, ma, mc, 3);
    if (ma <= 0)
    {
        triangle(check, color, a, d, e);
    }
    else
    {
        quad(check, color, d, b, c, e);
    }
}

// Draws a triangle, relative to the camera: dropped if off the screen, otherwise clipped to the
// planes check hasn't ruled out.
static void triangle(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c)
{
    const sr_fixed_t* const points[3] = { a, b, c };
    if (!on_screen(&check, points, 3))
    {
        return;
    }
    for (int32_t i = 0; i < CLIP_COUNT && (check & CLIP_ALL) != CLIP_ALL; ++i)
    {
        const uint32_t bit = 1u << i;
        if ((check & bit) != 0)
        {
            continue;
        }
        const sr_fixed_t ma = measure(&clip_bounds[i], a);
        const sr_fixed_t mb = measure(&clip_bounds[i], b);
        const sr_fixed_t mc = measure(&clip_bounds[i], c);
        if (fixed_min(ma, fixed_min(mb, mc)) > 0)
        {
            return;
        }
        check |= bit;
        if (fixed_max(ma, fixed_max(mb, mc)) > 0)
        {
            // The corner on its own side of the bound.
            const uint32_t corner = (ma > 0 ? 1u : 0u) | (mb > 0 ? 2u : 0u) | (mc > 0 ? 4u : 0u);
            switch (corner > 3 ? 7 - corner : corner)
            {
            case 1: clip_triangle_corner(check, color, a, b, c, ma, mb, mc); break;
            case 2: clip_triangle_corner(check, color, b, c, a, mb, mc, ma); break;
            default: clip_triangle_corner(check, color, c, a, b, mc, ma, mb); break;
            }
            return;
        }
    }
    fill(check, color, a, b, c, NULL);
}

// A quadrilateral with a on one side of a bound and the rest on the other: the triangle at a if
// a is inside, otherwise the pentagon that is left, as a quadrilateral and a triangle.
static void clip_quad_corner(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, const sr_fixed_t* d, sr_fixed_t ma, sr_fixed_t mb, sr_fixed_t md)
{
    sr_fixed_t e[3], h[3];
    cut(e, a, b, ma, mb, 3);
    cut(h, a, d, ma, md, 3);
    if (ma <= 0)
    {
        triangle(check, color, a, e, h);
    }
    else
    {
        quad(check, color, e, b, d, h);
        triangle(check, color, b, c, d);
    }
}

// A quadrilateral with a and b on one side of a bound and c and d on the other: the
// quadrilateral on the inside.
static void clip_quad_edge(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, const sr_fixed_t* d, sr_fixed_t ma, sr_fixed_t mb, sr_fixed_t mc, sr_fixed_t md)
{
    sr_fixed_t f[3], h[3];
    cut(f, b, c, mb, mc, 3);
    cut(h, a, d, ma, md, 3);
    if (ma <= 0)
    {
        quad(check, color, a, b, f, h);
    }
    else
    {
        quad(check, color, h, f, c, d);
    }
}

// Draws a quadrilateral as triangle() draws a triangle.
static void quad(uint32_t check, uint32_t color, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, const sr_fixed_t* d)
{
    const sr_fixed_t* const points[4] = { a, b, c, d };
    if (!on_screen(&check, points, 4))
    {
        return;
    }
    for (int32_t i = 0; i < CLIP_COUNT && (check & CLIP_ALL) != CLIP_ALL; ++i)
    {
        const uint32_t bit = 1u << i;
        if ((check & bit) != 0)
        {
            continue;
        }
        const sr_fixed_t ma = measure(&clip_bounds[i], a);
        const sr_fixed_t mb = measure(&clip_bounds[i], b);
        const sr_fixed_t mc = measure(&clip_bounds[i], c);
        const sr_fixed_t md = measure(&clip_bounds[i], d);
        if (fixed_min(fixed_min(ma, mb), fixed_min(mc, md)) > 0)
        {
            return;
        }
        if (fixed_max(fixed_max(ma, mb), fixed_max(mc, md)) > 0)
        {
            const uint32_t inside = check | bit;
            const uint32_t clip = (ma > 0 ? 1u : 0u) | (mb > 0 ? 2u : 0u) | (mc > 0 ? 4u : 0u) | (md > 0 ? 8u : 0u);
            switch (clip > 7 ? 15 - clip : clip)
            {
            case 1: clip_quad_corner(inside, color, a, b, c, d, ma, mb, md); break;
            case 2: clip_quad_corner(inside, color, b, c, d, a, mb, mc, ma); break;
            case 3: clip_quad_edge(inside, color, a, b, c, d, ma, mb, mc, md); break;
            case 4: clip_quad_corner(inside, color, c, d, a, b, mc, ma, mb); break;
            case 6: clip_quad_edge(inside, color, b, c, d, a, mb, mc, md, ma); break;
            case 7: clip_quad_corner(inside, color, d, a, b, c, md, ma, mc); break;
            default:
                // Opposite corners outside: only a quadrilateral that isn't flat. Drawn as two
                // triangles, each clipped on its own.
                triangle(check, color, a, b, c);
                triangle(check, color, c, d, a);
                break;
            }
            return;
        }
        check |= bit;
    }
    fill(check, color, a, b, c, d);
}

// ---- The horizon ----

// The sky above the horizon and the plain or the sea below it, as far as the eye can see, in
// the fog. The camera doesn't roll, so the horizon is level and each row of the ground is at one
// depth: a pixel's ray, focal forward plus its offset across and down, has the height component
// focal forward[2] + (y - center_y) down[2] for row y, and below 0 it meets the ground, whose
// height is -camera_height, at a depth of camera_height focal over its negative. Rows the fog
// makes the same colour are filled together.
static void horizon(void)
{
    const uint32_t below = world_type == WORLD_TERRAIN ? water_lit : plain_lit;
    const int32_t width = target->width;
    const int32_t height = target->height;
    int32_t run_first_row = 0;
    sr_pixel_t run_pixel = sky_pixel;
    for (int32_t y = 0; y <= height; ++y)
    {
        sr_pixel_t pixel = sky_pixel;
        if (y < height)
        {
            // Through the row's middle.
            const sr_fixed_t row = SR_INT32_TO_FIXED(y) + SR_FIXED_1 / 2 - center_y;
            const sr_fixed_t rise = SR_FIXED_MUL(focal, forward[2]) + SR_FIXED_MUL(row, down[2]);
            if (rise < 0)
            {
                const int64_t depth = (int64_t)camera_height * focal / -rise;
                pixel = fog(below, depth > far_depth ? far_depth : (sr_fixed_t)depth);
            }
        }
        if (y == height || pixel != run_pixel)
        {
            sr_fill_rect(target, SR_CLIP_CHECKED_NONE, 0, (int16_t)run_first_row, (int16_t)width, (int16_t)(y - run_first_row), run_pixel);
            run_first_row = y;
            run_pixel = pixel;
        }
    }
}

// ---- The landscape ----

// A triangle with a under the sea and b and c above it: the land above the waterline, then the
// sea's triangle, in the order that draws the nearer last. The triangle's land is drawn only if
// visible.
static void dip_corner(uint32_t check, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, bool visible, uint32_t land, sr_fixed_t surface)
{
    sr_fixed_t d[3], e[3];
    cut(d, a, b, a[2] - surface, b[2] - surface, 2);
    d[2] = surface;
    cut(e, a, c, a[2] - surface, c[2] - surface, 2);
    e[2] = surface;
    const sr_fixed_t sea[3] = { a[0], a[1], surface };
    // Which side of the vertical plane through d and e the camera is on.
    if ((int64_t)e[1] * d[0] >= (int64_t)e[0] * d[1])
    {
        if (visible) { quad(check, land, e, d, b, c); }
        triangle(check, water_lit, sea, d, e);
    }
    else
    {
        triangle(check, water_lit, sea, d, e);
        if (visible) { quad(check, land, e, d, b, c); }
    }
}

// A triangle with a above the sea and b and c under it.
static void dip_edge(uint32_t check, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, bool visible, uint32_t land, sr_fixed_t surface)
{
    sr_fixed_t d[3], e[3];
    cut(d, a, b, a[2] - surface, b[2] - surface, 2);
    d[2] = surface;
    cut(e, a, c, a[2] - surface, c[2] - surface, 2);
    e[2] = surface;
    const sr_fixed_t sea_b[3] = { b[0], b[1], surface };
    const sr_fixed_t sea_c[3] = { c[0], c[1], surface };
    if ((int64_t)e[1] * d[0] >= (int64_t)e[0] * d[1])
    {
        quad(check, water_lit, e, d, sea_b, sea_c);
        if (visible) { triangle(check, land, a, d, e); }
    }
    else
    {
        if (visible) { triangle(check, land, a, d, e); }
        quad(check, water_lit, e, d, sea_b, sea_c);
    }
}

// A triangle of the landscape, relative to the camera, split where the sea's surface crosses it.
static void wet_triangle(uint32_t check, const sr_fixed_t* a, const sr_fixed_t* b, const sr_fixed_t* c, sr_fixed_t surface)
{
    sr_fixed_t n[3];
    unit_normal(n, a, b, c);
    const int32_t height = SR_FIXED_TO_INT32((a[2] + b[2] + c[2]) / 3 + camera_height);
    const uint32_t land = shade_normal(terrain_color(height, n[2]), n);
    const bool visible = facing(a, b, c, dot(n, a) < 0);
    const uint32_t corner = (a[2] < surface ? 1u : 0u) | (b[2] < surface ? 2u : 0u) | (c[2] < surface ? 4u : 0u);
    switch (corner)
    {
    case 0:
        if (visible) { triangle(check, land, a, b, c); }
        break;
    case 1: dip_corner(check, a, b, c, visible, land, surface); break;
    case 2: dip_corner(check, b, c, a, visible, land, surface); break;
    case 3: dip_edge(check, c, a, b, visible, land, surface); break;
    case 4: dip_corner(check, c, a, b, visible, land, surface); break;
    case 5: dip_edge(check, b, c, a, visible, land, surface); break;
    case 6: dip_edge(check, a, b, c, visible, land, surface); break;
    default:
    {
        const sr_fixed_t sea_a[3] = { a[0], a[1], surface };
        const sr_fixed_t sea_b[3] = { b[0], b[1], surface };
        const sr_fixed_t sea_c[3] = { c[0], c[1], surface };
        triangle(check, water_lit, sea_a, sea_b, sea_c);
        break;
    }
    }
}

// The height between two in a 3 by 3 grid, perturbed by a number seeded from where it is.
static void terrain_mean(sr_fixed_t* z, uint32_t x, uint32_t y, int32_t s0, int32_t s1, sr_fixed_t perturb)
{
    random_seed(x, y);
    z[(s0 + s1) >> 1] = (z[s0] + z[s1]) / 2 + random_noise(perturb);
}

// Fills in the grid of the division at (xm, ym) with half-size rr from its corners: the edges'
// middles, seeded from where they are so that the neighbour sharing the edge makes the same
// height, then the middle.
static void terrain_divide(sr_fixed_t* z, int32_t rr, uint32_t xm, uint32_t ym, sr_fixed_t perturb)
{
    const uint32_t r = (uint32_t)rr;
    terrain_mean(z, xm - r, ym, 0, 2, perturb);
    terrain_mean(z, xm, ym - r, 0, 6, perturb);
    terrain_mean(z, xm, ym + r, 2, 8, perturb);
    terrain_mean(z, xm + r, ym, 6, 8, perturb);
    random_seed(xm, ym);
    z[4] = (z[0] + z[2] + z[6] + z[8]) / 4 + random_noise(perturb);
}

// Takes the corners of a quarter of a grid, as terrain() does.
static void terrain_quarter(sr_fixed_t* z_new, const sr_fixed_t* z_old, uint32_t quadrant)
{
    z_old += (quadrant & 1 ? 3 : 0) + (quadrant & 2 ? 1 : 0);
    z_new[0] = z_old[0];
    z_new[2] = z_old[1];
    z_new[6] = z_old[3];
    z_new[8] = z_old[4];
}

// Moves a division's centre to its quarter's: by rr, half the quarter's size, each way.
static void quarter_center(uint32_t* xm, uint32_t* ym, int32_t rr, uint32_t quadrant)
{
    const uint32_t r = (uint32_t)rr;
    *xm = quadrant & 1 ? *xm + r : *xm - r;
    *ym = quadrant & 2 ? *ym + r : *ym - r;
}

// One of the four triangles round a division's middle m, from a to b along the division's edge,
// split at the edge's middle ab: the half further from the camera first. All relative to the
// camera.
static void terrain_halves(uint32_t check, const sr_fixed_t* a, const sr_fixed_t* ab, const sr_fixed_t* b, const sr_fixed_t* m, sr_fixed_t surface)
{
    // Which side of the vertical plane through m and ab the camera, at 0, and a are on.
    const int64_t ex = ab[0] - m[0];
    const int64_t ey = ab[1] - m[1];
    const bool camera = ey * m[0] - ex * m[1] < 0;
    const bool side_a = ex * (a[1] - m[1]) - ey * (a[0] - m[0]) < 0;
    if (camera == side_a)
    {
        wet_triangle(check, ab, b, m, surface);
        wet_triangle(check, a, ab, m, surface);
    }
    else
    {
        wet_triangle(check, a, ab, m, surface);
        wet_triangle(check, ab, b, m, surface);
    }
}

// Whether the landscape's division at level, centred on (xm, ym) with half-size rr, is divided:
// whether its side, 2 rr, is more than DETAIL_PIXELS across on the screen at the nearest it
// could be. That is its distance from the camera across the ground, along x or y, or the
// camera's height over the ground under it if more: the same for the division wherever it is
// asked from, which a division's height bounds wouldn't be, as a neighbour doesn't know them.
//
// Neighbouring divisions drawn are never more than a level apart. A division drawn whole is at
// least K rr away, K = detail_focal / DETAIL_PIXELS. A quarter of its neighbour, half-size
// rr / 2, touches it, so it is at least (K - 1) rr away, and divides only if nearer than
// K rr / 2: never, with K at least 2, which detail_focal keeps it. So a division drawn whole
// meets a neighbour drawn whole, or one divided once, or is a quarter of one drawn whole.
static bool terrain_divides(int32_t level, int32_t rr, uint32_t xm, uint32_t ym)
{
    if (level >= TERRAIN_LEVELS)
    {
        return false;
    }
    const int32_t dx = (int32_t)(xm - camera_units[0]);
    const int32_t dy = (int32_t)(ym - camera_units[1]);
    const int32_t ax = dx < 0 ? -dx : dx;
    const int32_t ay = dy < 0 ? -dy : dy;
    const int32_t ground = (ax > ay ? ax : ay) - rr;
    const int32_t distance = ground > detail_height ? ground : detail_height;
    return (int64_t)distance * DETAIL_PIXELS < (int64_t)rr * detail_focal;
}

// The smallest division of the landscape at level, centred on (xm, ym) with half-size rr, whose
// corners' heights are in z: four triangles round its middle, the furthest first, as the
// original drew it. A side whose neighbour is divided is halved at its middle, where the
// neighbour's quarters meet, so that they meet it there rather than leave a crack; the
// neighbour's quarters are drawn whole (terrain_divides). A side whose neighbour is drawn whole
// or is a quarter of a division drawn whole is a straight line, as the neighbour draws it.
// Not inlined: its grid of points would be in every level of terrain()'s recursion's stack.
static SR_NOINLINE void terrain_show(uint32_t check, int32_t level, int32_t rr, uint32_t xm, uint32_t ym, sr_fixed_t* z, sr_fixed_t perturb)
{
    terrain_divide(z, rr, xm, ym, perturb);
    // The grid's points, indexed as z is, relative to the camera.
    sr_fixed_t p[9][3];
    sr_fixed_t highest = z[0];
    for (int32_t i = 0; i < 9; ++i)
    {
        relative(p[i], xm + (uint32_t)((i / 3 - 1) * rr), ym + (uint32_t)((i % 3 - 1) * rr), z[i]);
        highest = fixed_max(highest, z[i]);
    }
    // The four sides, each a corner, its middle and the next corner going round the middle, and
    // where each side's neighbour is, in half-sizes: below in y, above in x, above in y, below
    // in x. Whether each neighbour is divided, so the side is halved.
    static const uint8_t edge[4][3] = { { 0, 3, 6 }, { 6, 7, 8 }, { 8, 5, 2 }, { 2, 1, 0 } };
    static const int8_t neighbor[4][2] = { { 0, -2 }, { 2, 0 }, { 0, 2 }, { -2, 0 } };
    bool halved[4];
    bool any_halved = false;
    for (int32_t side = 0; side < 4; ++side)
    {
        const int32_t nx = neighbor[side][0];
        const int32_t ny = neighbor[side][1];
        const uint32_t neighbor_x = xm + (uint32_t)(nx * rr);
        const uint32_t neighbor_y = ym + (uint32_t)(ny * rr);
        halved[side] = terrain_divides(level, rr, neighbor_x, neighbor_y);
        any_halved = any_halved || halved[side];
#ifndef NDEBUG
        if (halved[side])
        {
            // The neighbour's two quarters along the side are drawn whole.
            const int32_t half = rr / 2;
            const uint32_t toward_x = neighbor_x - (uint32_t)(nx / 2 * half);
            const uint32_t toward_y = neighbor_y - (uint32_t)(ny / 2 * half);
            assert(!terrain_divides(level + 1, half, toward_x + (uint32_t)(ny != 0 ? half : 0), toward_y + (uint32_t)(nx != 0 ? half : 0)));
            assert(!terrain_divides(level + 1, half, toward_x - (uint32_t)(ny != 0 ? half : 0), toward_y - (uint32_t)(nx != 0 ? half : 0)));
        }
#endif
    }
    const sr_fixed_t surface = -camera_height;
    const sr_fixed_t* m = p[4];
    // Wholly under the sea: a flat piece of it, in one if no side is halved.
    if (highest <= 0)
    {
        for (int32_t i = 0; i < 9; ++i)
        {
            p[i][2] = surface;
        }
        if (!any_halved)
        {
            quad(check, water_lit, p[0], p[6], p[8], p[2]);
            return;
        }
        for (int32_t side = 0; side < 4; ++side)
        {
            const uint8_t* e = edge[side];
            if (halved[side])
            {
                triangle(check, water_lit, p[e[0]], p[e[1]], m);
                triangle(check, water_lit, p[e[1]], p[e[2]], m);
            }
            else
            {
                triangle(check, water_lit, p[e[0]], p[e[2]], m);
            }
        }
        return;
    }
    // The four triangles round the middle, the furthest first.
    const uint32_t sort = (m[0] + m[1] >= 0 ? 1u : 0u) | (m[0] - m[1] >= 0 ? 2u : 0u);
    static const uint8_t order[4][4] = { { 0, 3, 1, 2 }, { 1, 2, 0, 3 }, { 3, 0, 2, 1 }, { 2, 3, 1, 0 } };
    for (int32_t i = 0; i < 4; ++i)
    {
        const uint32_t side = order[sort][i];
        const uint8_t* e = edge[side];
        if (halved[side])
        {
            terrain_halves(check, p[e[0]], p[e[1]], p[e[2]], m, surface);
        }
        else
        {
            wet_triangle(check, p[e[0]], p[e[2]], m, surface);
        }
    }
}

// One quarter (quadrant: bit 0 for the higher x, bit 1 for the higher y) of the division at
// (xm, ym) with half-size rr, whose 3 by 3 grid of heights is z_old: dropped if out of view,
// drawn if not divided, otherwise its own grid made and its quarters drawn, furthest first.
static void terrain(uint32_t check, int32_t level, int32_t rr, uint32_t xm, uint32_t ym, const sr_fixed_t* z_old, uint32_t quadrant)
{
    rr >>= 1;
    quarter_center(&xm, &ym, rr, quadrant);
    sr_fixed_t z_new[9];
    terrain_quarter(z_new, z_old, quadrant);
    sr_fixed_t upper = fixed_max(fixed_max(z_new[0], z_new[2]), fixed_max(z_new[6], z_new[8]));
    sr_fixed_t lower = fixed_min(fixed_min(z_new[0], z_new[2]), fixed_min(z_new[6], z_new[8]));
    // As high and low as the surface can still go inside it, and no lower than the sea.
    upper = fixed_max(upper + terrain_excursion[level], 0);
    lower = fixed_max(lower - terrain_excursion[level], 0);
    sr_fixed_t m[3];
    relative(m, xm, ym, (upper + lower) / 2);
    const sr_fixed_t r[3] = { SR_INT32_TO_FIXED(rr), SR_INT32_TO_FIXED(rr), (upper - lower) / 2 };
    if (off_division(&check, m, r))
    {
        return;
    }
    const sr_fixed_t perturb = terrain_perturb[level];
    if (!terrain_divides(level, rr, xm, ym))
    {
        terrain_show(check, level, rr, xm, ym, z_new, perturb);
        return;
    }
    terrain_divide(z_new, rr, xm, ym, perturb);
    const uint32_t sort = (m[0] > 0 ? 1u : 0u) | (m[1] > 0 ? 2u : 0u);
    ++level;
    terrain(check, level, rr, xm, ym, z_new, sort);
    terrain(check, level, rr, xm, ym, z_new, sort ^ 1);
    terrain(check, level, rr, xm, ym, z_new, sort ^ 2);
    terrain(check, level, rr, xm, ym, z_new, sort ^ 3);
}

// The lattice's point nearest the camera, the centre of the square it sees.
static void lattice_center(uint32_t* xc, uint32_t* yc)
{
    *xc = (camera_units[0] + LATTICE / 2) & ~(uint32_t)(LATTICE - 1);
    *yc = (camera_units[1] + LATTICE / 2) & ~(uint32_t)(LATTICE - 1);
}

// The grid of the square centred on the lattice's point (xc, yc): nine of the lattice's points,
// their heights seeded from where they are, indexed as terrain()'s grids are.
static void terrain_root(sr_fixed_t* z, uint32_t xc, uint32_t yc)
{
    for (int32_t i = 0; i < 9; ++i)
    {
        random_seed(xc + (uint32_t)((i / 3 - 1) * LATTICE), yc + (uint32_t)((i % 3 - 1) * LATTICE));
        z[i] = random_noise(TERRAIN_LATTICE_HEIGHT);
    }
}

// What the camera sees of the landscape: the square round it, its quarters furthest first.
static void terrain_world(void)
{
    uint32_t xc, yc;
    lattice_center(&xc, &yc);
    sr_fixed_t z[9];
    terrain_root(z, xc, yc);
    sr_fixed_t m[3];
    relative(m, xc, yc, 0);
    const uint32_t sort = (m[0] > 0 ? 1u : 0u) | (m[1] > 0 ? 2u : 0u);
    for (uint32_t i = 0; i < 4; ++i)
    {
        terrain(0, 0, LATTICE, xc, yc, z, sort ^ i);
    }
}

// The landscape's height under the camera, as divided down to TERRAIN_HEIGHT_LEVEL: within that
// level's excursion of what is drawn there, the sea's surface where it is lower.
static sr_fixed_t terrain_height(void)
{
    uint32_t xm, ym;
    lattice_center(&xm, &ym);
    sr_fixed_t z[2][9];
    terrain_root(z[0], xm, ym);
    int32_t rr = LATTICE;
    // The quarter of the division at (xm, ym) the camera is in.
    uint32_t quadrant = ((int32_t)(camera_units[0] - xm) >= 0 ? 1u : 0u) | ((int32_t)(camera_units[1] - ym) >= 0 ? 2u : 0u);
    for (int32_t level = 0; level <= TERRAIN_HEIGHT_LEVEL; ++level)
    {
        const sr_fixed_t* z_old = z[level & 1];
        sr_fixed_t* z_new = z[(level + 1) & 1];
        rr >>= 1;
        quarter_center(&xm, &ym, rr, quadrant);
        terrain_quarter(z_new, z_old, quadrant);
        terrain_divide(z_new, rr, xm, ym, terrain_perturb[level]);
        quadrant = ((int32_t)(camera_units[0] - xm) >= 0 ? 1u : 0u) | ((int32_t)(camera_units[1] - ym) >= 0 ? 2u : 0u);
    }
    // Between the corners of the quarter it is in, which is rr across, from its low corner.
    sr_fixed_t corners[9];
    terrain_quarter(corners, z[(TERRAIN_HEIGHT_LEVEL + 1) & 1], quadrant);
    const uint32_t left = quadrant & 1 ? xm : xm - (uint32_t)rr;
    const uint32_t bottom = quadrant & 2 ? ym : ym - (uint32_t)rr;
    const sr_fixed_t size = SR_INT32_TO_FIXED(rr);
    const sr_fixed_t u = SR_FIXED_DIV(SR_INT32_TO_FIXED((int32_t)(camera_units[0] - left)) + camera_fraction[0], size);
    const sr_fixed_t v = SR_FIXED_DIV(SR_INT32_TO_FIXED((int32_t)(camera_units[1] - bottom)) + camera_fraction[1], size);
    const sr_fixed_t near_y = corners[0] + SR_FIXED_MUL(corners[6] - corners[0], u);
    const sr_fixed_t far_y = corners[2] + SR_FIXED_MUL(corners[8] - corners[2], u);
    return fixed_max(near_y + SR_FIXED_MUL(far_y - near_y, v), 0);
}

// ---- The blocks ----

// A block at m, relative to the camera, with half-extents r: the faces that face the camera.
// Not inlined, for the same reason as terrain_show().
static SR_NOINLINE void block(uint32_t check, uint32_t color, const sr_fixed_t* m, const sr_fixed_t* r)
{
    if (off_division(&check, m, r))
    {
        return;
    }
    sr_fixed_t v[8][3];
    for (int32_t i = 0; i < 8; ++i)
    {
        v[i][0] = i & 1 ? m[0] + r[0] : m[0] - r[0];
        v[i][1] = i & 2 ? m[1] + r[1] : m[1] - r[1];
        v[i][2] = i & 4 ? m[2] + r[2] : m[2] - r[2];
    }
    if (fixed_abs(m[0]) > r[0])
    {
        if (m[0] > 0) { quad(check, shade_axis(color, -1, 0), v[2], v[0], v[4], v[6]); }
        else { quad(check, shade_axis(color, 1, 0), v[1], v[3], v[7], v[5]); }
    }
    if (fixed_abs(m[1]) > r[1])
    {
        if (m[1] > 0) { quad(check, shade_axis(color, -1, 1), v[0], v[1], v[5], v[4]); }
        else { quad(check, shade_axis(color, 1, 1), v[3], v[2], v[6], v[7]); }
    }
    if (fixed_abs(m[2]) > r[2])
    {
        if (m[2] > 0) { quad(check, shade_axis(color, -1, 2), v[0], v[2], v[3], v[1]); }
        else { quad(check, shade_axis(color, 1, 2), v[4], v[5], v[7], v[6]); }
    }
}

// The block, if any, in the division at (mx, my) with half-size size: somewhere inside it, on
// the ground, and at most BLOCKS_HEIGHT tall, all seeded from where the division is.
static void division_block(uint32_t check, uint32_t mx, uint32_t my, int32_t size)
{
    random_seed(mx, my);
    if (random_fraction() > BLOCKS_PROBABILITY)
    {
        return;
    }
    const sr_fixed_t room = SR_INT32_TO_FIXED(size);
    sr_fixed_t r[3];
    r[0] = SR_FIXED_MUL(room, random_fraction());
    r[1] = SR_FIXED_MUL(room, random_fraction());
    r[2] = SR_FIXED_MUL(SR_INT32_TO_FIXED(BLOCKS_HEIGHT / 2), random_fraction());
    sr_fixed_t m[3];
    relative(m, mx, my, r[2]);
    m[0] += random_noise(room - r[0]);
    m[1] += random_noise(room - r[1]);
    block(check, palette_color(random_next() >> 24), m, r);
}

// One quarter of the division at (xm, ym) with half-size rr, as terrain() divides the landscape:
// a block at the deepest level.
static void blocks(uint32_t check, int32_t level, int32_t rr, uint32_t xm, uint32_t ym, uint32_t quadrant)
{
    rr >>= 1;
    quarter_center(&xm, &ym, rr, quadrant);
    sr_fixed_t m[3];
    relative(m, xm, ym, SR_INT32_TO_FIXED(BLOCKS_HEIGHT / 2));
    const sr_fixed_t r[3] = { SR_INT32_TO_FIXED(rr), SR_INT32_TO_FIXED(rr), SR_INT32_TO_FIXED(BLOCKS_HEIGHT / 2) };
    if (off_division(&check, m, r))
    {
        return;
    }
    if (level == BLOCKS_LEVELS)
    {
        division_block(check, xm, ym, rr);
        return;
    }
    const uint32_t sort = (m[0] > 0 ? 1u : 0u) | (m[1] > 0 ? 2u : 0u);
    ++level;
    blocks(check, level, rr, xm, ym, sort);
    blocks(check, level, rr, xm, ym, sort ^ 1);
    blocks(check, level, rr, xm, ym, sort ^ 2);
    blocks(check, level, rr, xm, ym, sort ^ 3);
}

// What the camera sees of the blocks: the square round it, its quarters furthest first.
static void blocks_world(void)
{
    uint32_t xc, yc;
    lattice_center(&xc, &yc);
    sr_fixed_t m[3];
    relative(m, xc, yc, 0);
    const uint32_t sort = (m[0] > 0 ? 1u : 0u) | (m[1] > 0 ? 2u : 0u);
    for (uint32_t i = 0; i < 4; ++i)
    {
        blocks(0, 0, LATTICE, xc, yc, sort ^ i);
    }
}

// ---- The app ----

// The camera at the height the original started it: above the landscape looking down a little,
// or nearer the blocks looking down more. Over the landscape it starts short of the highest of
// the lattice's points round the start, so as not to start at sea, and above it.
static void reset_camera(void)
{
    camera_units[0] = LATTICE / 2;
    camera_units[1] = LATTICE / 2;
    camera_fraction[0] = 0;
    camera_fraction[1] = 0;
    far_depth = world_type == WORLD_TERRAIN ? TERRAIN_FAR : BLOCKS_FAR;
    fog_near = far_depth / FOG_CLEAR;
    if (world_type == WORLD_TERRAIN)
    {
        uint32_t xc, yc;
        lattice_center(&xc, &yc);
        sr_fixed_t z[9];
        terrain_root(z, xc, yc);
        int32_t highest = 0;
        for (int32_t i = 1; i < 9; ++i)
        {
            highest = z[i] > z[highest] ? i : highest;
        }
        camera_units[0] = xc + (uint32_t)((highest / 3 - 1) * LATTICE);
        camera_units[1] = yc + (uint32_t)((highest % 3 - 1) * LATTICE) - TERRAIN_START_BACK;
        camera_height = fixed_max(z[highest], terrain_height() + terrain_excursion[TERRAIN_HEIGHT_LEVEL]) + AUTOPILOT_HEIGHT;
        camera_height = fixed_max(camera_height, SR_INT32_TO_FIXED(LATTICE / 16));
    }
    else
    {
        camera_height = SR_INT32_TO_FIXED(LATTICE / 20);
    }
    pan = 0;
    tilt = SR_INT32_TO_FIXED(world_type == WORLD_TERRAIN ? -15 : -30);
    zoom = SR_FIXED_1;
}

// Counts a frame of ms milliseconds, and every STATS_MS remakes the statistics from the frames
// since: the frames a second, to a tenth, and the polygons filled a frame.
static void count_frame(uint32_t ms)
{
    ++period_frames;
    period_polygons += polygons;
    period_ms += ms;
    if (period_ms < STATS_MS)
    {
        return;
    }
    const uint32_t tenths = period_frames * 10000u / period_ms;
    const int length = snprintf(stats, sizeof(stats), "%u.%u fps, %u polygons", (unsigned)(tenths / 10), (unsigned)(tenths % 10), (unsigned)(period_polygons / period_frames));
    stats_length = length < 0 ? 0 : (uint32_t)length < sizeof(stats) ? (uint32_t)length : (uint32_t)sizeof(stats) - 1;
    int16_t w, h;
    sr_font_text_size(font, stats_length, stats, &w, &h);
    stats_width = w;
    period_frames = 0;
    period_polygons = 0;
    period_ms = 0;
}

// The screen's centre, the focal length and the statistics' place, for the backbuffer's size.
static void resize(const sr_backbuffer_t* backbuffer)
{
    half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    center_x = half_width;
    center_y = half_height;
    // The original's: the screen's width, a field of view of 53 degrees across.
    focal = SR_FIXED_MUL(2 * half_width, zoom);
    const int32_t focal_pixels = SR_FIXED_TO_INT32(focal);
    detail_focal = focal_pixels < 2 * DETAIL_PIXELS ? 2 * DETAIL_PIXELS : focal_pixels;

    platform_screen_t screen;
    platform_screen(&screen);
    stats_right = backbuffer->width - screen.inset_right - font->y_advance / 2;
    stats_y = screen.inset_top + font->y_advance / 2 + font->baseline;
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 480;
    config->height = 320;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    font = minogram_6x10();

    // The original's light, from across and behind the start, level; and its palette's brown
    // ground, blue-green sea and cyan sky.
    light[0] = SR_FIXED_1;
    light[1] = -SR_FIXED_1;
    light[2] = 0;
    normalize(light);
    plain_color = palette_color(0x90);
    water_color = palette_color(0x28);
    sky_color = palette_color(0x3c);
    water_lit = shade_axis(water_color, 1, 2);
    plain_lit = shade_axis(plain_color, 1, 2);
    sky_pixel = sr_pack_pixel((uint8_t)(sky_color >> 16), (uint8_t)(sky_color >> 8), (uint8_t)sky_color);

    sr_fixed_t perturb = TERRAIN_PERTURB;
    for (int32_t i = 0; i <= TERRAIN_LEVELS; ++i)
    {
        terrain_perturb[i] = perturb;
        perturb = SR_FIXED_MUL(perturb, TERRAIN_ROUGHNESS);
    }
    sr_fixed_t excursion = 0;
    for (int32_t i = TERRAIN_LEVELS; i >= 0; --i)
    {
        excursion += terrain_perturb[i];
        terrain_excursion[i] = excursion;
    }

    reset_camera();
    resize(display->backbuffer);
    last_ms = platform_millis();
}

// Turns, tilts and flies the camera by the time since the last frame, or the drag.
static void move(uint32_t ms)
{
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;
    sr_fixed_t turn = 0;
    sr_fixed_t fly = 0;
    sr_fixed_t climb = 0;
    if (keys[APP_KEY_LEFT]) { turn += TURN_SPEED; }
    if (keys[APP_KEY_RIGHT]) { turn -= TURN_SPEED; }
    if (keys[APP_KEY_UP]) { fly += FLY_SPEED; }
    if (keys[APP_KEY_DOWN]) { fly -= FLY_SPEED; }
    if (keys[APP_KEY_PAGE_UP]) { climb += CLIMB_SPEED; }
    if (keys[APP_KEY_PAGE_DOWN]) { climb -= CLIMB_SPEED; }
    const bool active = turn != 0 || fly != 0 || climb != 0 || dragging;
    idle_ms = active ? 0 : idle_ms + ms;
    if (idle_ms >= AUTOPILOT_MS)
    {
        // Left, then right, AUTOPILOT_TURN at most, once each way every AUTOPILOT_WANDER_MS.
        sr_fixed_t sin_wander, cos_wander;
        sr_maths_trig((sr_fixed_t)((int64_t)SR_FIXED_360 * (idle_ms % AUTOPILOT_WANDER_MS) / AUTOPILOT_WANDER_MS), &sin_wander, &cos_wander);
        turn = SR_FIXED_MUL(AUTOPILOT_TURN, sin_wander);
        fly = AUTOPILOT_FLY;
    }

    // A drag turns once round for the screen's width, and tilts at the same rate.
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    pan += SR_FIXED_MUL(turn, seconds) - (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dx) * 360 / backbuffer->width);
    tilt -= (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dy) * 360 / backbuffer->width);
    drag_dx = 0;
    drag_dy = 0;
    pan %= SR_FIXED_360;
    pan = pan < 0 ? pan + SR_FIXED_360 : pan;
    tilt = tilt < TILT_MIN ? TILT_MIN : tilt > TILT_MAX ? TILT_MAX : tilt;

    // Level ahead, along way as it was last frame: the fraction moved on, and the whole units it
    // passes carried into the whole units, which wrap round.
    const sr_fixed_t distance = SR_FIXED_MUL(fly, seconds);
    for (int32_t i = 0; i < 2; ++i)
    {
        const sr_fixed_t moved = camera_fraction[i] + SR_FIXED_MUL(way[i], distance);
        const int32_t whole = SR_FIXED_TO_INT32(moved);
        camera_units[i] += (uint32_t)whole;
        camera_fraction[i] = moved - SR_INT32_TO_FIXED(whole);
    }

    // Up and down, kept above the land or the blocks. Left alone over the landscape, it rises
    // and falls with it, getting AUTOPILOT_HEIGHT above it within about a second.
    const sr_fixed_t ground = world_type == WORLD_TERRAIN ? terrain_height() + terrain_excursion[TERRAIN_HEIGHT_LEVEL] : SR_INT32_TO_FIXED(BLOCKS_HEIGHT);
    if (idle_ms >= AUTOPILOT_MS && world_type == WORLD_TERRAIN)
    {
        climb = ground + AUTOPILOT_HEIGHT - camera_height;
        climb = climb < -CLIMB_SPEED ? -CLIMB_SPEED : climb > CLIMB_SPEED ? CLIMB_SPEED : climb;
    }
    camera_height += SR_FIXED_MUL(climb, seconds);
    const sr_fixed_t lowest = ground + CLEARANCE;
    camera_height = camera_height < lowest ? lowest : camera_height > HEIGHT_MAX ? HEIGHT_MAX : camera_height;
    // The ground's highest bound under the camera, so never further below than the landscape.
    const int32_t height = SR_FIXED_TO_INT32(camera_height - ground);
    detail_height = height < 1 ? 1 : height;
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    const uint32_t elapsed = now - last_ms;
    last_ms = now;
    count_frame(elapsed);
    move(elapsed > 100 ? 100 : elapsed);
    camera_basis();

    // The world is drawn as it is made, so it waits for the last frame to be sent first.
    sr_display_wait(display);
    target = display->backbuffer;
    polygons = 0;
    horizon();
    if (world_type == WORLD_TERRAIN)
    {
        terrain_world();
    }
    else
    {
        blocks_world();
    }
    sr_draw_text(target, SR_CLIP_CHECKED_NONE, stats_length, stats, (int16_t)(stats_right - stats_width), (int16_t)stats_y, 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
}

// Changes the zoom by a scale, within its range.
static void zoom_by(sr_fixed_t scale)
{
    zoom = SR_FIXED_MUL(zoom, scale);
    zoom = zoom < ZOOM_MIN ? ZOOM_MIN : zoom > ZOOM_MAX ? ZOOM_MAX : zoom;
    resize(display->backbuffer);
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        keys[event->key.key] = true;
        if (event->key.repeat)
        {
            break;
        }
        if (event->key.key == APP_KEY_SPACE || event->key.key == APP_KEY_BUTTON_1)
        {
            world_type = (world_type_t)((world_type + 1) % WORLD_TYPE_COUNT);
            reset_camera();
            resize(display->backbuffer);
            idle_ms = 0;
        }
        else if (event->key.key == APP_KEY_ENTER || event->key.key == APP_KEY_BUTTON_1 + 1)
        {
            ++world_number;
            idle_ms = 0;
        }
        break;
    case APP_EVENT_KEY_UP:
        keys[event->key.key] = false;
        break;
    case APP_EVENT_UNFOCUSED:
        // Keys down now won't report going up.
        for (int32_t i = 0; i < APP_KEY_COUNT; ++i) { keys[i] = false; }
        dragging = false;
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT)
        {
            dragging = true;
            drag_x = event->mouse_button.x;
            drag_y = event->mouse_button.y;
        }
        break;
    case APP_EVENT_MOUSE_MOVE:
        if (dragging)
        {
            drag_dx += event->mouse_move.x - drag_x;
            drag_dy += event->mouse_move.y - drag_y;
            drag_x = event->mouse_move.x;
            drag_y = event->mouse_move.y;
        }
        break;
    case APP_EVENT_MOUSE_UP:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { dragging = false; }
        break;
    case APP_EVENT_TOUCH_DOWN:
        if (event->touch.finger == 0)
        {
            dragging = true;
            drag_x = event->touch.x;
            drag_y = event->touch.y;
        }
        break;
    case APP_EVENT_TOUCH_MOVE:
        if (event->touch.finger == 0 && dragging)
        {
            drag_dx += event->touch.x - drag_x;
            drag_dy += event->touch.y - drag_y;
            drag_x = event->touch.x;
            drag_y = event->touch.y;
        }
        break;
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        if (event->touch.finger == 0) { dragging = false; }
        break;
    case APP_EVENT_SCROLL:
        // A line is a tenth nearer or further. The platform reports lines as a float.
        zoom_by(SR_FIXED_1 + SR_FLOAT_TO_FIXED(event->scroll.dy) / 10);
        break;
    case APP_EVENT_ZOOM:
    {
        const sr_fixed_t scale = SR_FLOAT_TO_FIXED(event->zoom.scale);
        if (scale > 0) { zoom_by(scale); }
        break;
    }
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

// The other single headers' code: compiled once, in this file, after the app so that its own
// code can't lean on what the implementations include. The library's is apps/shared's, which
// sources.txt names: compiled once for every app, and cached across them.
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"
