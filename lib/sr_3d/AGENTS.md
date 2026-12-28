# lib/sr_3d

Its Doxygen describes the pipeline. What a change can break:

- It includes `sr_backbuffer.h` and nothing else of ours: its debug overlays draw with a private
  font, font8x8's glyphs from space to `9`, not one from `apps/content/fonts`.
- View space is right-handed, y up, counter-clockwise front faces, and mesh data follows it.
  Submeshes are true triangle strips: alternate triangles swap their first two vertices. Strips
  turn with degenerate triangles, which no culling mode draws.
- Pixels are the same for any number of bands or threads: bands write disjoint rows, each in
  list order, and a split mesh keeps strip order. Keep it so (`tools/check/check.c` checks
  it: `3d_scene_bands1`, `3` and `8` must match).
- A list prepared into a recording backbuffer is drawn as bands are replayed and can't be
  prepared into again until the last band (asserted). `sr_3d_clear`, `sr_3d_draw_mesh` and
  `sr_3d_draw_sprites` into a display's backbuffer queue (`sr_3d_draw_mesh_queue`, in groups of
  meshes and of sprites kept in call order, each with its camera and lights, through
  `sr_backbuffer_defer`). A whole-frame display prepares the groups at `sr_display_wait`, into a list
  of their own, every segment in scratch of its own, and its next draw call, present, z-buffer clear
  or triangle list draws them and those queued since.
- A banded display records the groups instead (`sr_3d_draw_mesh_record`): a call in each band that
  they can draw in, drawn from the queue itself, so its arrays keep recorded groups until the
  display has presented (`sr_display_t::presents`) or the recording is discarded. sr_3d stays
  deferred into it until then (`sr_3d_draw_mesh_hold`), so a destroyed display is never read after.
  Another display's groups are meanwhile recorded as they are, each mesh prepared in every band.
- A band is skipped when its calls' bytes are the last frame's, so each call holds a hash of all that
  what can draw in that band is prepared and drawn from (`sr_3d_draw_mesh_add_inputs`): by contents,
  not addresses, and images and meshes' arrays by their serials. Anything new that preparing or
  drawing reads goes into the hash, with a case in `check_changed_inputs`; anything else that changes
  stays out of the call, or every band is drawn again.
- Recorded groups are prepared by the first band drawn, with the scissor narrowed to the changed
  bands (`sr_display_t::changed_first_row`), so that still meshes elsewhere are culled. `sr_3d_bands`
  says which bands a mesh is hashed into: a band it misses keeps stale pixels, one too many only
  costs time, and is skipped if no triangle is in it (`sr_3d_draw_mesh_recorded_draws_in_band`). It
  runs once for a mesh that stands still, whose bands are kept by its hash and its place in the queue
  (`sr_3d_draw_mesh_bands_t`), so what it reads goes into that hash too. Neither runs in most frames
  once every band with meshes keeps changing (`sr_display_t::all_changed_frames`).
- A mesh drawn with `.materials` is a copy (`sr_3d_draw_mesh_copy_t`) in blocks that never move and
  empty once nothing is queued or pending. What outlives that (a mesh recorded as it is) records
  the source mesh, never the copy; the hash takes its source and the copied materials' contents.
- `sr_3d_z_buffer_restart` resets a whole z-buffer's masks and source, so only while nothing
  drawn with it is still to be drawn: not from a band, nor between a recording's passes. Every
  clear goes through `sr_3d_clear_depth`, which records one instead while the frame holds
  drawing with that z-buffer: whatever records such drawing calls `sr_3d_z_buffer_note_recorded`.
  A clear inside a frame clears rows (`sr_3d_z_buffer_clear_rows`): each band's before
  the segment it leads, or in a recording every band's by a call of its own. The source may be
  destroyed once its frame is presented, so after such a clear (`source_covered`) nothing
  dereferences it.
- Perspective runs (`sr_3d_curve_reach`, `sr_3d_curve_run`): a curved run whose `within` is wrongly
  false draws the same pixels in the clamping loop at nearly twice the time, which no check of pixels
  sees: after changing its sums, count the runs that fail it. Judge how runs are chosen by pictures of
  `3d`'s frame 0, not by the total error: its texel edges lie almost on pixel centres, where an error
  that differs from row to row shows as bumps.
- The bounding-box cull (`sr_3d_culled`) and the bands recorded for it (`sr_3d_bands`) only
  reject what would draw nothing: any change to them must leave `regression.sh` unchanged.
- Instances that differ only in `.submeshes` share a geometry on threads
  (`sr_3d_prepare_meshes_share`), so `sr_3d_begin` may not depend on which are drawn, and a new
  field of `sr_3d_mesh_instance_t` that it reads goes into `sr_3d_prepare_meshes_alike`. Copies of a
  mesh drawn with `.materials` share too: what `sr_3d_begin` reads of materials goes into
  `SR_3D_NEEDS_*`, and what draws a part reads its instance's mesh, not the geometry's.
- Profiling builds prepare and draw on one thread: their counters aren't thread-safe.
- A zero `.run` means the display's threads (none for other pixmaps), not one thread: code
  that must stay on the calling thread (the perf suite's serial timings, `check.c`'s `bands1`
  reference) passes `sr_run_serial`.
- The scanline layers that the variants call with constant flags are `SR_ALWAYS_INLINE_LARGE`,
  which cl doesn't force (its comment has the trade-off): a large function specialised by its
  callers takes it, not `SR_ALWAYS_INLINE`.
- Measured choices, each slower the other way on the ESP32: the per-pixel helpers are
  `SR_ALWAYS_INLINE`; `sr_3d_interpolate_scanline_material` takes `int16_t` span bounds (GCC then
  makes zero-overhead loops; 32-bit was 1-2% slower); unclipped meshes take a copy of the triangle
  loop without clip checks (7%); submeshes drawn on both sides (`SR_3D_CULL_NONE`) have loops of
  their own (a side test in the one-sided loop was 1-2.6%); `sr_3d_shade_apart` (specular, per
  bone) isn't inlined and flat triangles have loops of their own (inlining either slowed smooth
  geometry 2-3%). Smooth triangles of one colour are found at draw time
  (`sr_3d_triangle_list_draw_triangle`), not in the triangle loop (3-11% on smooth meshes'
  prepare). GCC's loop choices swing with small changes anywhere in a scanline function
  (`tools/check/codegen.py --build`, which `tools/precommit.sh` runs, names the loop that moved):
  time a hot-loop change on the device.
- The triangle loop is inlined into `sr_3d_emit`, whose frame holds two `sr_3d_submesh_lighting_t` and
  whose loop reads `sr_3d_geometry_t`. Growing either, or the code around the loop, changed
  the loop's registers and cost meshes that ran none of the new code 1-3% on the ESP32. Add
  fields at a struct's end or out of line, and compare `sr_3d_prepare_mesh_emit`'s `entry`
  and loop with the parent's (`xtensa-esp32s3-elf-objdump -d` on the `.o`). Code that matches
  can still time 2-5% apart: prepare runs from flash, past the 16 KB instruction cache, so new
  code anywhere moves it. Time that again after the next change before chasing it.
- A z-buffer's `depth` holds a value only in segments its `cleared` bits mark: the rest is
  whatever the memory held, from `sr_3d_z_buffer_create` on. A test or probe reading depth
  checks those bits first.
- The test-only scanlines (`_no_write`) are reached through `_restoring` wrappers, which take a
  staged depth (`sr_3d_clear`'s `.depth`) out of their loops, and are `SR_NOIPA`: a test inside
  moved their loops, and called from one wrapper GCC specialised them.
- A flag callers pass to an inlined function as a constant (`orthographic`) is tested as
  `SR_NEVER_TAKEN(flag)`, with nothing else on it, not even bitwise: GCC estimates a function's
  branches before inlining it, and a plain test moved the other copy's registers though it
  folded away there. Code inside an existing never-taken branch moves them too, even one more
  argument to an out-of-line call, unless that argument is NULL in the other copy.
