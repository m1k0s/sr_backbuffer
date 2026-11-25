# src

## The test app (`app.cpp`)

- Its build switches (`TEST_*` for what it draws, `DISPLAY_*` for the display it asks for) are
  at the top of `app.cpp`, each settable from the build flags.
- `render()` does the work that draws nothing first (preparing 3D), then `sr_display_wait`, then
  draws and presents, so the work overlaps the last frame's send where the display sends
  asynchronously. Keep that order.
- Every frame it sets its scissor from the backbuffer's size and draws the border, as the size
  can change and a banded display keeps no pixels. Scenes with a z-buffer remake it, and their
  projection, when the size changes.
- The app owns its key state and what it does with events; no platform knows about Nuklear.
  Undo does nothing in the demo's fields: `nk_edit_string` clears Nuklear's edit state, undo
  history included, on every call (only a persistent `nk_text_edit` with `nk_edit_buffer` keeps
  one).

## The app/platform interface (`app.h`, `platform.h`)

Documented in the headers. Everything runs on one thread, and everything that happens reaches
the app as an `app_event_t`. A platform reports touches as touches, never as mouse events.

## Scenes (`tests*.c`)

- A scene that took real effort to build (one that shows an issue no other scene covers) stays
  in the repo: a `test_*` function declared in `tests.h`, its call in `render()` commented out
  beside the other optional scenes. Lay it out from the backbuffer's size, offset by `ox`/`oy`;
  a scene that sets its own scissor sets it within the caller's and restores it after. The
  offscreen harness that dumps its frames stays in a temp dir.
- `test_3d_scene` draws every pixel (no clear) and its floor and walls have no depth, so nothing
  may reach behind a wall: see the comment at the top of `tests_3d_scene.c`.
- The Utah teapot (`utah_teapot.c`) must be called the Utah Teapot and credited to the
  University of Utah (`tests_3d_teapot.c`).
- `tests_3d_materials.c` is for checking and coverage, not timing.

## The perf suite (`tests_perf.c`)

One line per result to `platform_log`. With `-DMESH_3D_PROFILE=1` it also times each stage of
`test_3d` and `test_3d_scene`; each stage's line is cumulative, so a stage's own cost is the
difference from the line before. `-DMESH_3D_PROFILE_COUNTERS=1` counts work but slows a frame,
so time with `MESH_3D_PROFILE` alone. On a banded display it runs only the Nuklear part.

## `mesh_3d.h`

Its Doxygen describes the pipeline. What a change can break:

- View space is right-handed, y up, counter-clockwise front faces, and mesh data follows it.
  Submeshes are true triangle strips: alternate triangles swap their first two vertices. Strips
  turn with degenerate triangles, which no culling mode draws.
- Pixels are the same for any number of bands or threads: bands write disjoint rows, each in
  list order, and a split mesh keeps strip order. Keep it so (check with a frame hash).
- A list prepared into a recording backbuffer is drawn as bands are replayed and can't be
  prepared into again until the last band (asserted). `render_mesh` into a recording renders the
  whole mesh in every band, so banded displays prepare and draw a list.
- Profiling builds prepare and draw on one thread: their counters aren't thread-safe.
- Measured choices, each slower the other way on the ESP32: the per-pixel helpers are
  `SR_ALWAYS_INLINE`; `interpolate_scanline_material` takes `int16_t` span bounds (GCC then makes
  zero-overhead loops; 32-bit was 1-2% slower); unclipped meshes take a copy of the triangle loop
  without clip checks (7%); submeshes drawn on both sides (`MESH_3D_CULL_NONE`) have loops of
  their own (a side test in the one-sided loop was 1-2.6%); `shade_specular` isn't inlined and flat triangles have loops of their
  own (inlining either slowed smooth geometry 2-3%). GCC's loop choices swing with small changes:
  time a hot-loop change on the device.
