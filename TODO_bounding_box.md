# Bounding-box cull

A mesh entirely outside the view is rejected today only after its geometry stage has begun:
`mesh_3d_begin` (modelview, determinant, light, scratch), then `mesh_3d_transform_positions`
(every position transformed and projected), then `mesh_3d_bound` sees it is off the scissor. A
box in `mesh_t` (an axis-aligned bounding box in model space, as Unity's `Bounds`) lets the
library reject it from one transformed point and the modelview, before any of that.

A box rather than a sphere: tested exactly against each plane, a box never reaches further
than the sphere around it, and much less for long thin meshes (`test_3d_scene`'s walls, floor,
pillars and sky, whose spheres would rarely leave the view). It handles a non-uniform scale
without a column length, and nothing about it takes a root.

## What the caller writes

**Exported meshes:** nothing changes in the app. The generated file gains the box, after the
submeshes:

```c
static const mesh_t crashbandicoot PROGMEM = {
    positions, sizeof(positions) / sizeof(*positions),
    ...
    submeshes, sizeof(submeshes) / sizeof(*submeshes),
    { SR_FLOAT_TO_FIXED(0.013), SR_FLOAT_TO_FIXED(0.42), SR_FLOAT_TO_FIXED(0.031) },
    { SR_FLOAT_TO_FIXED(0.31), SR_FLOAT_TO_FIXED(0.45), SR_FLOAT_TO_FIXED(0.22) },
};
```

**Meshes built at run time** (`test_3d_scene`'s boxes, floor, walls, bushes, sky; the perf
grid): before, the mesh is filled in and drawn; after, one call once its positions are set:

```c
// Before
box_mesh(&wooden_crate, &wood_submesh, &wood);
...
prepare_meshes(list, backbuffer, z_buffer, &camera, &light, instances, count, run);

// After
box_mesh(&wooden_crate, &wood_submesh, &wood);
mesh_compute_bounds(&wooden_crate);     // once, after its positions are set (or changed)
...
prepare_meshes(list, backbuffer, z_buffer, &camera, &light, instances, count, run);
```

A mesh copied from another with the same positions (the teapot variants, the materials grid's
cubes) copies its box with it. A mesh whose extents are all 0 (a zeroed `mesh_t`, an older
generated file) has no box and is never culled whole: it goes through the geometry stage as
now. A flat mesh (the floor) has one zero extent and is culled as usual. Draw calls
(`render_mesh`, `prepare_mesh`, `prepare_meshes`) don't change.

## API

In `mesh_t`, at the end (so older positional initialisers still compile, with no box;
`-Wno-missing-field-initializers` is on everywhere):

```c
sr_fixed_t bounds_centre[3];    ///< The centre of a box, aligned with model space's axes, containing every position.
sr_fixed_t bounds_extents[3];   ///< Its half-sizes along x, y and z; all 0 for no box (the mesh is never culled whole). See mesh_compute_bounds().
```

One new function:

```c
/**
 *  Computes a mesh's bounding box (bounds_centre, bounds_extents) from its positions: the
 *  smallest box aligned with model space's axes that holds them all. For a mesh built at run
 *  time; exported meshes have theirs. Call it again if the positions change.
 */
void mesh_compute_bounds(mesh_t* mesh);
```

Profiling builds gain a counter: `meshes_culled`, of `meshes`, those rejected by their box
before transforming (so `meshes_in_view` stays what passed the full test).

Nothing else becomes public. Nothing is allocated: the cull uses no memory, and a culled mesh
takes no scratch.

## What the library does

`mesh_3d_begin`, which starts every mesh's geometry stage (render_mesh, prepare_mesh and
prepare_meshes, whole or split), tests the box first (`mesh_3d_culled`):

1. The modelview `M` (view x model, as `mesh_3d_begin` works it out: 27 multiplies) and the
   centre in view space, `c`.
2. Five planes in view space, each inside where `n . p >= 0`: the near plane
   (`n = (0, 0, -1)`, offset by `near`) and the four through the eye and the scissor's edges
   (not the viewport's: a smaller scissor culls more). Each side plane has a zero component,
   from the projection's scale and the edge's offset from the viewport's centre; the left one is
   `(scale_x, 0, left - half_width)`.
3. Culled if the box is wholly outside one plane: `n . c + sum_j |n . M_j| e_j < 0`, where
   `M_j` are the modelview's columns and `e_j` the extents: the box's reach along `n`, exact
   for the box in any orientation and scale. About 9 multiplies a plane (`n . M_j` is two, as
   `n` has a zero), in `int64_t`. No far plane, as nothing is clipped against it now.

About 55 multiplies a mesh in all, against at least 9 for each of its positions (24 for a
crate) and their projections.

A box wholly outside a plane means every position is too, so `mesh_3d_bound` would also have
drawn nothing: **pixels can't change, and `regression.sh` must pass unchanged.** The test rounds
outwards (the reach padded by a few 1/4096ths for the fixed-point centre and the transform's
rounding). It also culls meshes that `mesh_3d_bound` can't: one straddling the near plane but
wholly off to a side, which it now transforms and clips only for the scissor to reject every
triangle.

`mesh_3d_begin` is reordered so the modelview is worked out first and reused, not twice.

`prepare_meshes`: a whole instance is culled in its own job, on whichever thread runs it, and
the job ends there. A split one is started on the calling thread, so it is culled there before
any transforming job: none is run for it, and its parts' jobs end at once. The instances keep
their jobs and segments (empty ones), so nothing about ordering them changes.

## Banded displays

`render_mesh` into a banded display records one `sr_draw_callback`, replayed in each band with
the scissor clipped to the band, so the box test in `mesh_3d_geometry` already drops a mesh in
the bands it can't reach, before transforming it there (today each band transforms every
position only for `mesh_3d_bound` to reject it). On top of that, at record time:

- A mesh the box culls against the whole scissor isn't recorded at all.
- Otherwise the callback is recorded only for the rows the box can reach, not the scissor's
  `scissor_y0` to `scissor_y1`, so the bands outside them never call it. The box's reach along
  view space's y and z, `e'_y = sum_j |M[1][j]| e_j` and `e'_z` likewise, bound it in view space;
  with it wholly in front of the near plane (`d - e'_z >= near`, `d = -c.z`), every point of it
  has depth at least `d - e'_z` and a y within `e'_y` of `c.y`, so its slopes `y / depth` lie
  between the extremes of `(c.y +- e'_y) / (d -+ e'_z)`: conservative, and no root. The rows are
  those slopes projected as `camera_project_point` projects y, rounded outwards and clamped to
  the scissor. A box that reaches the near plane keeps the scissor's rows.

`prepare_meshes` and `draw_triangle_list` need nothing for bands: the geometry runs once against
the whole scissor, and the triangles are already sorted into the bands they reach.

## Data

- `MeshExporter.cs` writes the box: from the positions as written (rounded to 1/4096), their
  minimum and maximum along each axis, the centre halfway and the extents half the difference,
  rounded up. The same rule as `mesh_compute_bounds`, so the two agree on a mesh (not Unity's
  `Mesh.bounds`, from the positions before rounding).
- A script adds the lines to the generated meshes (`cube.c`, `crash.c`, `buckyball.c`,
  `utah_teapot.c`) from their own positions, rather than hand edits; diff a re-export against
  it. (The user re-exports.)
- The run-time meshes in `test_3d_scene.c`, `tests_perf.c` and the edge-case tests call
  `mesh_compute_bounds`.

## Measuring

`test_3d_scene` pans and turns, so some of its 29 instances leave the view (the counters give
how many). The bigger win is a scene of many instances mostly off-screen, which no scene has:
a perf case such as a grid of 64 crates with the camera seeing a quarter of them would show it.
Timed on the ESP32 against master, prepare alone and a presented frame. The band rows show in
`test_3d` (`render_mesh`) on a banded display; `check.cpp`'s banded frames must hash as before.

## Follow-up, not in this change

A box wholly inside all five planes needs no clip checks and no near-plane test: the mesh could
skip `mesh_3d_transform_positions`' bounds tracking and take `checked = 0`, `outcodes = 0`
directly. Separate, and measured on its own. The box also suits picking (in `TODO.md`): a ray
against it in model space.
