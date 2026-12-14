# apps/demo

## The test app (`app.c`)

- Its build switches (`TEST_*` for what it draws, `DISPLAY_*` for the display it asks for) are
  at the top of `app.c`, each settable from the build flags.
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

## Scenes (`tests*.c`)

- A scene that took real effort to build (one that shows an issue no other scene covers) stays
  in the repo: a `test_*` function declared in `tests.h`, its call in `render()` commented out
  beside the other optional scenes. Lay it out from the backbuffer's size, offset by `ox`/`oy`;
  a scene that sets its own scissor sets it within the caller's and restores it after. Add it
  to `scene_list` in `tools/check/check.c` too, then `regression.sh --update` for its hashes.
  `regression.sh --show SCENE` shows it at each angle as PNGs, without editing `render()`.
- `test_3d_scene` draws every pixel (no clear) and its floor and walls have no depth, so nothing
  may reach behind a wall: see the comment at the top of `tests_3d_scene.c`.
- `meshes/test_character.h` is the scenes' own copy of `character_male_g.h`, renamed, so that
  re-exporting the games' character doesn't move the golden hashes: don't re-export it.
- The Utah teapot (`utah_teapot.h`) must be called the Utah Teapot and credited to the
  University of Utah (`tests_3d_teapot.c`).
- `tests_3d_materials.c` is for checking and coverage, not timing.

## The perf suite (`tests_perf.c`)

One line per result to `platform_log`. `-DPERF_ONLY=word` times only the benchmarks whose names
contain the word (`tools/ci.py --perf ENV --flags -DPERF_ONLY=bilinear`). It times by the app's clock, which a desktop's `--snap`
and `--record` stop (`platform_desktop.h`): a perf build under either never finishes. With `-DSR_3D_PROFILE=1` it also times each stage of
`test_3d` and `test_3d_scene`; each stage's line is cumulative, so a stage's own cost is the
difference from the line before. `-DSR_3D_PROFILE_COUNTERS=1` counts work but slows a frame,
so time with `SR_3D_PROFILE` alone. On a banded display (every ESP32 board) a result is recording
plus replaying into every band, sending nothing, with each part in brackets; only ops that present
send to the panel. An op that draws a triangle list replays after each call (`perf_replay_each`):
a frame can record a list only once.
