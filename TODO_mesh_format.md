# Mesh format: lockstep vertices, colour per triangle

Issue 298 measured ways to shrink the strips' 8 bytes a vertex. The measurements (on the issue)
point past index tweaks to a different format: M3G's model of one index per vertex into
attribute arrays of one length, read in lockstep. Colour per triangle keeps palette-coloured
meshes from splitting their vertices, which is what makes lockstep pay off for them.

The current format mirrors an .obj file: an index per attribute, which made exporting quick. It
costs 8 bytes a strip vertex and strips that break at every colour or normal seam.

Animation is its own design, `TODO_skinning.md`, which builds on this one. Here morph frames
carry over as they are, a set of positions and normals a frame, now for every vertex.

## What the caller writes

Drawing doesn't change. Building a mesh as the program runs does. The scene's box, before:

```c
static int16_t box_positions[6 * 4 * 3];
static int8_t box_normals[6 * 3];                       // one a face
static const uint16_t box_texcoords[4 * 2] = { ... };   // shared by every face
static const uint8_t box_colors[4] = { 255, 255, 255, 255 };
static sr_3d_vertex_t box_strips[6 * 4];
    v->position = f * 4 + corner; v->normal = f; v->texcoord0 = corner; v->color = 0;

mesh->positions = box_positions; mesh->positions_count = 6 * 4 * 3;
mesh->normals = box_normals; mesh->normals_count = 6 * 3;
mesh->texcoords0 = box_texcoords; mesh->texcoords0_count = 4 * 2;
mesh->colors = box_colors; mesh->colors_count = 4;
submesh->strips = box_strips;
```

After: every array has an entry a vertex, and a strip is vertex indices.

```c
static int16_t box_positions[6 * 4 * 3];
static int8_t box_normals[6 * 4 * 3];                   // a face's normal at each of its corners
static uint16_t box_texcoords[6 * 4 * 2];               // each face's corners
static uint16_t box_strips[6 * 4];                      // vertex indices
    box_strips[f * 4 + corner] = f * 4 + corner;

mesh->positions = box_positions; mesh->vertices_count = 6 * 4;
mesh->normals = box_normals;
mesh->texcoords0 = box_texcoords;
memset(mesh->color, 255, 4);                            // no colour arrays: one colour, white
submesh->strips = box_strips;
```

A mesh of a colour a face (the floors, alien_march_3d's figures) gives each submesh
`triangle_colors`, indices into the mesh's `colors`; one that blends colours across a triangle
(the cube, the perf suite's quad) gives the mesh `vertex_colors`.

## The format

```c
typedef struct
{
    const uint16_t* strips;             ///< Vertex indices, every strip one after another.
    uint16_t strips_count;
    const uint16_t* strip_lengths;
    uint16_t strip_lengths_count;
    const uint8_t* triangle_colors;     ///< An index into the mesh's colors for each triangle the strips make, degenerate ones included, in order; or NULL.
    const sr_3d_material_t* material;
} sr_3d_submesh_t;

typedef struct
{
    const int16_t* positions;           ///< 3 a vertex, as now (range, centre, extents unchanged). Each key frame's after the last.
    uint16_t vertices_count;            ///< How many vertices: every per-vertex array has this many (in each key frame).
    int8_t positions_range_log2;
    sr_fixed_t positions_center[3];
    sr_fixed_t positions_extents[3];
    const int8_t* normals;              ///< 3 a vertex, or NULL if no material is lit smooth. Each key frame's after the last.
    uint16_t frames_count;              ///< As now.
    const sr_3d_animation_clip_t* clips;
    uint16_t clips_count;
    const uint16_t* texcoords0;         ///< 2 a vertex, or NULL if no material has a texture.
    sr_fixed_t texcoords0_scale;
    const uint8_t* colors;              ///< A palette: red, green, blue and alpha each, at most 256 colours.
    uint16_t colors_count;
    const uint8_t* vertex_colors;       ///< An index into colors a vertex, interpolated, or NULL.
    uint8_t color[4];                   ///< The colour of triangles that have neither kind of index (M3G's default colour).
    const sr_3d_submesh_t* submeshes;
    uint16_t submeshes_count;
} sr_3d_mesh_t;
```

`sr_3d_vertex_t` goes. Counts are of vertices, not array entries (today they count entries).

- **Colour:** a triangle's colour is its submesh's `triangle_colors` entry, else its vertices'
  `vertex_colors`, else `color`. Flat shading takes the triangle's colour, or its last vertex's,
  as now. Smooth shading lights each vertex with the triangle's colour: a strip vertex shared by
  triangles of two colours is lit again for the second, which the strip loop's per-slot "lit
  for" tag already handles if the tag includes the colour. That is the work separate strips do
  today.
- **Index width:** `uint16_t`, 65535 vertices. Colour indices are `uint8_t`: palette meshes have
  27 (Crash) and 146 (the character) colours.
- **Splitting by colour instead** (a submesh and material a colour, no colour indices) duplicates
  exactly the vertices a per-vertex colour does: Crash 880 vertices against 533. Still open to a
  mesh of a few large regions, but not the exporter's way.

## Size

Whole meshes, vertex data, frames and indices together, from the issue's measurements.

| | now | lockstep | how |
|---|---|---|---|
| Crash | 14.0 KB | 10.0 KB | 533 vertices from 379 positions, 48 strips from 166 |
| Utah teapot | 24.9 KB | 15.3 KB | 903 vertices from 821 positions, one colour |
| buckyball | 2.0 KB | 1.9 KB | flat faces: 180 vertices from 60 positions |
| cube | 302 B | about 400 B | 24 vertices from 8 positions |
| character, 47 morph frames | 243 KB | about 386 KB | 903 vertices from 550 positions, each in every frame |

The character's strips shrink from 684 to 104, but its morph frames grow with its vertices: 1.64
times. `TODO_skinning.md` takes it to about 28 KB. Meshes of flat faces grow a little: each face
needs its own vertices for its normal.

## Rendering

- The geometry stage transforms vertices into the scratch as it transforms positions now:
  `vertices_count` of them, more than today's positions where seams split them (Crash 1.41
  times, the character 1.64). Morph frames blend per vertex as they blend per position now.
- Lighting stays per strip vertex and lazy, assembled only for triangles that face the camera,
  in the strip loop's slots. Lighting each vertex once up front is the M3G way and would light
  the character's 903 vertices once instead of 1241 strip vertices, but it lights back faces'
  vertices too and needs about 16 bytes a vertex more scratch. Measure both after the format
  works; keep the lazy one unless the other wins on the ESP32.
- The strip loop reads one `uint16_t` a vertex instead of four, and a colour a triangle where
  there are `triangle_colors`. The smooth one-colour test at draw time
  (`sr_3d_triangle_list_draw_triangle`) stays: lit colours differ even when the colour doesn't.
- Clipping, culling, banding and recording are untouched: they see triangles of assembled
  vertices as now.

## The exporter

- Welds Unity's vertices into lockstep vertices of (position, normal, texture coordinate), and
  colour where it isn't per triangle. Within a tolerance as today's pools are. Morph frames are
  sampled per lockstep vertex.
- A submesh whose every triangle has one colour gets `triangle_colors`, and is stripped by vertex
  alone; otherwise the colours go in `vertex_colors`. One colour across the mesh: `color`, no
  arrays.
- `TriangleStripper.cs` needs only its byte costs changed (2 a vertex, 1 a triangle colour): it
  already strips any vertex type.

## Migration

- Every generated mesh is converted by script, the character too: welded, restripped with
  `TriangleStripper.cs`, colours moved, morph frames written per vertex. Their pixels shouldn't
  change (the same positions, normals and colours per triangle); `regression.sh` checks it.
- Callers that build meshes (about 12 files in `apps/`, `tools/check/`): the scene's box and
  floor, the perf suite's grid and quad, the materials, shading, edge-case and animation tests,
  alien_march_3d's builder, hello_3d_world, orbit_camera, animated_crate.
- `MeshExporter.cs` writes the new layout. CHANGELOG lines for the format and the removed
  `sr_3d_vertex_t`.

Public changes: the mesh and submesh fields above. Removed: `sr_3d_vertex_t`, `normals_count`,
`texcoords0_count`, `positions_count` (now `vertices_count`).

## Steps

1. The library and its callers: lockstep vertices, colour per triangle and per vertex, the
   default colour.
2. The conversion script over every generated mesh; regression unchanged.
3. Time `test_3d`, `test_3d_scene` and the teapot on the ESP32 against master, and the lazy
   lighting against lighting each vertex once.
4. The exporter writes the new layout; check a re-export against the converted files.

## Open questions

- 8-bit strip indices for meshes of 256 vertices or fewer (the buckyball, the figures): a second
  strip loop. Only if a real mesh wants the bytes.
