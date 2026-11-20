# AGENTS.md

Guidance for AI coding agents working in this repository.

## What this is

**`sr_backbuffer`**: a single-header, fixed-point software rasteriser (2D primitives, text, bitmaps/pixmaps, triangle interpolation, a small 3D mesh pipeline) plus a **Nuklear** UI backend that renders through it, and a test app that runs on two platforms:

- **ESP32-S3** (primary target): PlatformIO + Arduino firmware for small SPI/QSPI displays. Hence `PROGMEM`, 565 pixel formats and fixed-point everywhere.
- **macOS SDL2**: a desktop harness (Xcode project) used to develop and check the library.

Both platforms build the same shared code; only a thin platform layer differs.

## Layout

- `lib/backbuffer/sr_backbuffer.h`: the library, a stb-style single header (~4.5k lines). `backbuffer.dox` is its Doxygen config; `docs/` is generated output (gitignored, apart from the README screenshot `docs/backbuffer.webp`).
- `lib/nuklear/`: Nuklear → `sr_backbuffer` renderer (`nk_backbuffer_render`, font bridge).
- `src/`: shared by both platforms.
  - `app.cpp`: the test app: setup, fixed-timestep update with interpolation, render loop, button handling. `TEST_NUKLEAR` switches the Nuklear test on; `TEST_PERF` (also settable from the build flags) runs the performance suite instead of the scene. `render()` does the work that draws nothing first, then waits for the last frame to have been sent (`sr_display_wait`), then draws and presents: on the T-Display-S3-AMOLED `sr_display_present` returns while the RM67162 driver is still sending the backbuffer (the CO5300 driver and SDL present synchronously), so that work overlaps the send.
  - `platform.h`: the interface between the app and a platform. Each platform provides `platform_init`, `platform_display_create`, `platform_millis`, `platform_micros`, `platform_log` and `platform_button_pressed`, and calls `app_setup`/`app_loop`/`app_teardown` from its entry point.
  - `tests*.c`, `tests.h`, `tests_nuklear.h`: visual test scenes (lines, shapes, text, tris, bitmaps, fixed-point checks, 3D, Nuklear demo). `TESTS_STRESS` (in `tests.h`) turns on heavier variants of some scenes.
  - `tests_perf.c`: the performance suite (`test_perf`): times each rasterizer function on fixed, seeded workloads and the rasterizer's own cost per triangle and per row (`raster <n> attr <h> rows`: one triangle with a scanline function that does nothing), then each scene, a whole frame and `sr_display_present`; it writes one line per result to `platform_log`. With `-DMESH_3D_PROFILE=1` (a `mesh_3d.h` switch: `render_mesh` can stop after each stage) it also breaks `test_3d` and `test_3d_scene` down by stage; each stage's line is cumulative, so a stage's own cost is the difference from the line before. With `-DMESH_3D_PROFILE_COUNTERS=1` (counters gathered as `render_mesh` renders, at most an addition per mesh, vertex or span: meshes, triangles, vertices, spans, pixels, pixels per scanline function, z-buffer work) it logs one frame's counts; `app.cpp` draws each frame's in the top left corner, one per line. Counters slow a frame slightly, so time with `MESH_3D_PROFILE` alone.
  - `mesh_3d.h`: single-header 3D mesh/camera/lighting code with a Doxygen-documented public API; `cube.c`, `buckyball.c`, `crash.c` hold generated mesh data. Submeshes are true triangle strips (alternate triangles swap their first two vertices to keep the winding). View space is right-handed and y-up, as in OpenGL, with counter-clockwise front faces, and mesh data follows it (the exporter converts from Unity's left-handed space). `render_mesh` takes a mesh's model transform (`transform_t`: an affine 3x4 matrix built up as OpenGL's is, with `transform_translate`/`_rotate_x/y/z`/`_scale`) and a camera, whose `view` is the inverse of its placement (`transform_invert`); it multiplies the two on each call, which costs next to nothing beside the vertices, so nothing caches it. The light is given in world space. Normals go through the inverse transpose, so non-uniform scales light correctly. `render_mesh` also takes a caller-owned `z_buffer_t` (`z_buffer_create`, the backbuffer's size), which the caller clears once per frame with `z_buffer_clear`, so meshes in a scene depth-test against each other. Its entries are 16-bit (`depth_t`): the interpolated 1/z with `MESH_3D_DEPTH_BITS` fraction bits, saturated (larger is nearer, 0 is far), so that the depth test needs no per-pixel division. Clearing is lazy: `z_buffer_clear` only resets a mask per row, a bit per 32-pixel segment, and a span that writes depth clears the segments it touches first. Each material's `depth_mode` can turn depth testing and/or writing off, as M3G's `CompositingMode` does; a material that tests but doesn't write treats untouched segments as far without reading them, so a background drawn last that way (as `test_3d_scene`'s floor and walls are) only pays for depth where something is in front of it. A material's `texture_blend` can be `MESH_3D_TEXTURE_REPLACE` (M3G's `FUNC_REPLACE`): the texel as it is, with no lighting or vertex colour and only 1/z and u, v interpolated, the cheapest textured material; bake its lighting into the texture.
  - `tests_3d_scene.c`: `test_3d_scene`, a full-screen third-person scene (sand floor with baked vertex colours, stone walls and pillars from stretched cubes, crates, double-sided bushes, Crash) with procedurally generated textures and meshes. The floor and walls are unlit (`MESH_3D_TEXTURE_REPLACE`), with their lighting baked into copies of their textures (one per wall direction, and four brightness bands of sand that the floor's cells pick from), and have no depth: they are drawn first, in painter's order, and everything else over them with depth. So nothing may reach behind a wall (the bushes are placed to keep their leaves inside the room). A flat-coloured sky above the walls, drawn first too, completes it: the scene draws every pixel, so it needs no clear, and it limits how far the camera pans to where that holds and every vertex stays in front of the camera (there is no near-plane clipping). Overlapping surfaces are tucked under their neighbours (the floor under the walls, the sky under their tops), since edges with different vertices leave cracks between them. It is the realistic load for 3D work (`test_3d` covers a fifth of the screen); its call in `render()` is commented out.
  - `fonts/`: Adafruit-GFX-style font headers, each instantiated once in `fonts.c`.
- `mesh_3d_unity_exporter/`: the Unity editor scripts that generated the mesh data. `MeshExporter.cs` is the exporter (File > Export > Export Mesh); `TriangleStripper.cs` turns each submesh's triangles into strips, using degenerate triangles (a repeated vertex, which `front_facing` always culls) to turn a strip, and has no Unity dependencies, so it can be compiled and tested outside Unity. Neither is built here: copy both into a Unity project's `Assets/Editor/`, and keep the copies here in step with the ones in use.
- `platforms/esp32/`: `src/main_esp32.cpp` (Arduino `setup()`/`loop()`, button pins), `src/config.h` (pins, `SCREEN_BORDER`), `lib/lcd` (CO5300 and RM67162 panel drivers), `lib/lcd_display` (`sr_display_t` on top of them), `boards/` (PlatformIO board definitions), `compile_flags.txt` (clangd for this subtree).
- `platforms/sdl/`: `src/main_sdl.c` (`main()`, keyboard mapping, SDL → Nuklear event pump), `src/config.h` (window size/name, `SCREEN_BORDER`), `lib/sdl_display` (SDL window/texture presenting an `sr_display_t`), the Xcode project, assets and build scripts.
- `platformio.ini` (root): `src_dir = .` with a `build_src_filter` that compiles `src/`, `platforms/esp32/src/` and Nuklear's `demo/demo.c`; `lib_dir = lib` for the shared libraries and `lib_extra_dirs = platforms/esp32/lib`.
- `external/`: vendored `Nuklear-4.13.4` and `SDL2-2.30.6` (framework). Leave SDL2 alone. Nuklear carries deliberate local edits (`nuklear.h`, `demo/common/canvas.c`, `overview.c`, `style_configurator.c`, `calculator.c`), and `demo/demo.c` is our own file built from Nuklear's demo `main.c` files. Keep further edits small, and when upgrading Nuklear, carry them over (diff against the upstream tag).

## Build and run

The Xcode project and `platformio.ini` are the source of truth for sources, flags and defines.

```bash
platforms/sdl/build_debug.sh      # xcodebuild Debug  -> platforms/sdl/build/Debug/SDL2-backbuffer.app
platforms/sdl/build_release.sh    # xcodebuild Release
platforms/sdl/run_debug.sh        # build + open the app
~/.platformio/penv/bin/pio run                          # all ESP32 board envs
~/.platformio/penv/bin/pio run -e T-Display-S3-AMOLED   # one env (-t upload to flash)
```

- There are no automated tests. "Tests" are visual scenes in the running app, so verify by building, and run the app when the change affects rendering.
- To measure performance on the ESP32, flash a perf build (`PLATFORMIO_BUILD_FLAGS=-DTEST_PERF=1 ~/.platformio/penv/bin/pio run -e <env> -t upload`) and read the lines between `perf: begin` and `perf: end` off the USB serial port; the suite repeats, so any complete run will do. Compare builds of the same suite (e.g. a `git worktree` of the old revision with `tests_perf.c` and the platform hooks copied in), and reflash the normal build afterwards. Host timings are noisy (identical code can differ by ~10%) and don't reflect the Xtensa core; the device's are repeatable to a fraction of a percent.
- **Verify on both platforms.** Shared code must build with Xcode **Debug (-O0) and Release (-O3)** and with `pio run` for every board env. `T-Display-S3` currently fails to link because `lib/lcd` has no ST7789 driver; it should still get through compilation.
- For rendering changes, an offscreen check is usually faster and more reliable than eyeballing the app. Write a small harness (in a temp dir, not the repo) that creates an `sr_pixmap_create` backbuffer with a `malloc`/`free` allocator, calls the scene functions from `src/tests*.c` (e.g. `test_3d`) at fixed angles/offsets, and dumps each frame as a PPM or hashes it. Compile it with clang against `src/sr_backbuffer_implementation.c`, the needed `src/*.c`, `-DSR_PIXEL_565 -Isrc -Ilib/backbuffer`, then compare frames before and after a change, across header versions (`git show <rev>:lib/backbuffer/sr_backbuffer.h` into an include dir placed first), or across constant values. Identical frames prove a refactor changes nothing; differing pixel counts measure a precision change. Convert PPMs with `sips -s format png` to look at them.
- If you spend significant effort putting together a scene that demonstrates an issue visually (for example a harness that draws something no existing scene covers), keep it in the repo, not only in a temp dir that gets cleaned out. Add it as a `test_*` function declared in `tests.h`, and add its call to `render()` in `app.cpp` commented out, next to the other optional scenes (`test_aa_lines`, `test_scissor_overhang`, ...). Draw it relative to the caller's scissor, offset by `ox`/`oy` so it can be panned on small screens, and restore the scissor afterwards. The offscreen harness that dumps the frames stays in the temp dir.
- **Warnings are errors** on both platforms. Xcode (`GCC_TREAT_WARNINGS_AS_ERRORS`) adds `-Wdocumentation`, strict prototypes, 64→32 conversion, enum conversion and uninitialised variables; some issues only show up in one configuration (e.g. plain `inline` in C gives no linkable symbol at -O0, so use `static inline`).
- The Arduino framework adds `-Os` after the project's `build_flags`, which would override their `-O2`, so `platformio.ini` removes it with `build_unflags`. At `-Os` GCC stops inlining small per-pixel helpers (e.g. `sample`, `sr_pack_pixel_fixed`) into larger functions, which costs a call per pixel; check the disassembly (`xtensa-esp-elf-objdump -d` on `.pio/build/<env>/firmware.elf`) when a scanline gets slower. Even at `-O2` it stopped inlining `modulate_pixel` once the scanline that uses it grew, so the per-pixel helpers in `mesh_3d.h` are `MESH_3D_ALWAYS_INLINE`. `-O2` has its own trap: it turned the Duff's-device bit blits into a tangle of jumps with their state on the stack, so prefer plain loops in per-pixel code (the Xtensa runs counted loops without overhead).
- The ESP32-S3 runs code from flash through a 16 KB instruction cache. For `T-Display-S3-AMOLED` (the only board it has been tried on), `platformio.ini` sets `-DSR_HOT_SECTION=\".iram1.sr_hot\"`, which puts the functions marked `SR_HOT` (`MESH_3D_HOT` in `mesh_3d.h`: the triangle setup, `sr_interpolate_dda_pair` and the default mesh scanlines, about 3 KB) in IRAM. IRAM comes out of the internal RAM the 257 KB DMA frame buffer needs (the largest free internal block is about 262 KB): with about 13 KB of code in IRAM the board crashed at boot before USB came up, and could only be reflashed by holding BOOT while pressing RST. Keep the set small, and check how much `.iram0.text` grows (`xtensa-esp32s3-elf-size -A` on `firmware.elf`) before flashing.
- ESP-IDF compiles with `-fno-builtin-memcpy`, so copying a struct can become a `memcpy` call. Copy fields one by one in hot code (as `sr_interpolate_dda_pair` does with its edges).
- PlatformIO uses GCC with `-Werror -Wall -Wextra`, which is stricter in places (e.g. "missing braces around initializer", unused parameters). Initialise nested structs/arrays with full braces. Format specifiers differ too: `int32_t` is `long` on Xtensa and `int` on macOS, so cast to `int` for `%d` rather than using `%ld`.
- New source files: shared ones go in `src/` (PlatformIO picks them up automatically) **and** must be added to the Xcode target in `platforms/sdl/SDL2-backbuffer.xcodeproj/project.pbxproj`, or the SDL build won't see them. The Xcode project's main group is the repo root, so file paths in it are repo-relative.
- `compile_flags.txt` is for clangd only: the root one covers shared and SDL code, `platforms/esp32/compile_flags.txt` the ESP32 subtree. Keep their include paths/defines in step with the Xcode and PlatformIO settings.

## Platform differences

These are deliberate and set per platform, not in shared code:

| Setting | SDL | ESP32 |
|---|---|---|
| Pixel format | `SR_PIXEL_565` (Xcode) | per board env in `platformio.ini` |
| `MESH_3D_PERSPECTIVE_CORRECTION` | 1 (the default in `mesh_3d.h`) | `-DMESH_3D_PERSPECTIVE_CORRECTION=0` |
| Nuklear examples in `demo()` | all (`INCLUDE_ALL`, the default) | `-DINCLUDE_CALCULATOR -DINCLUDE_CALCULATOR_COMPACT` |
| Screen size, border, pins | `platforms/sdl/src/config.h` | `platforms/esp32/src/config.h` |
| Buttons 0–4 | Left, Right, Up, Down, Space | `PIN_BUTTON_1`, `PIN_BUTTON_2`; 2–4 absent |

Shared code must not include platform headers (`<SDL2/SDL.h>`, `<Arduino.h>`); put platform code behind `platform.h`.

## Conventions

- C99 for library and test code; `app.cpp` and `main_esp32.cpp` are C++ (C++14 in Xcode), `main_sdl.c` is C. Public headers wrap declarations in `extern "C"`. Nuklear's demo sources don't build as C++, so `demo.c` is its own C translation unit and `tests_nuklear.h` only declares `demo()`.
- 4-space indent, LF, UTF-8, trailing newline (`.editorconfig`). Allman braces. `snake_case` names; library symbols are `sr_`/`SR_`-prefixed, types end in `_t`.
- Single-header pattern: `#define X_IMPLEMENTATION` before the include in **exactly one** translation unit (`sr_backbuffer_implementation.c`, `tests_3d.c` for mesh_3d, `fonts.c` for fonts). Double definition is a recurring bug, so don't add a second one.
- Pixel format is chosen by `SR_PIXEL_888` / `SR_PIXEL_565` / `SR_PIXEL_565_SWAP16`. The header defaults to `SR_PIXEL_565_SWAP16`. Code must work under all three.
- Math is fixed-point (`sr_fixed_t`, `SR_FIXED_SHIFT` = 12, i.e. 20.12: range ±524288, steps of 1/4096). Use `SR_FIXED_MUL`/`SR_FIXED_DIV` rather than raw `*`/`/`, and convert with the `SR_*_TO_FIXED` / `SR_FIXED_TO_*` macros. Avoid floats in library hot paths. Don't hard-code the shift: derive dependent constants from `SR_FIXED_SHIFT` (as `MESH_3D_ONE_OVER_Z_SHIFT` does), since it has been changed before.
- Fixed-point pitfalls that have caused real bugs:
  - Overflow: keep intermediate products (cross products, attribute × delta) in `int64_t` and divide or shift down at the end. Truncating them to `sr_fixed_t` first broke large-triangle gradients.
  - Left-shifting a negative value is undefined behaviour (UBSan flags it). Multiply by a power of two instead, e.g. `x * (1 << n)`; it compiles to the same shift.
  - Precision: small values that get interpolated across a span (1/z, u/z) have per-pixel steps of only a few units, and rounding error builds up until adjacent triangles disagree, visible as a seam along the shared edge. Scale such values up before interpolating and remove the scale per pixel.
- Memory goes through the caller-supplied `sr_allocator_t`; don't call `malloc`/`free` directly in the library.
- Use `assert` for preconditions, as the existing code does. Prefer `snprintf` over `sprintf`.
- Mark a deliberately unused variable or parameter with `SR_UNUSED(var)`, not `(void)var;`, which some compilers (ARM's ADS) generated code for; `SR_UNUSED` casts its address instead.
- Public API in `sr_backbuffer.h`, `mesh_3d.h` and `platform.h` is documented with Doxygen `/** ... */` comments (`///<` for struct members), and `@param` names must match the actual parameters (clang checks this). Keep the docs in step when changing behaviour.
- `if (false) { ... }` branches are deliberately disabled test/alternate code paths (e.g. the bilinear sampler in `sr_draw_image`), kept as live code rather than `#if 0` so they stay type-checked and API changes break the build. Don't treat them as dead code or remove them.
- Mesh/font data files are generated: regenerate rather than hand-edit where possible, and don't reformat them. The mesh generator is `mesh_3d_unity_exporter/MeshExporter.cs`, but it needs Unity to run, so a change to the mesh data layout or vertex ordering (e.g. the switch to true triangle strips) has to be applied to the generated files by script, consistently across all of them, and to the exporter as well (tell the user, who re-exports). Otherwise the next regeneration undoes it. The exported files also carry hand edits (e.g. `texcoords0`, the cube's material and true strips in `cube.c` and `buckyball.c`), so diff a re-export against the file it replaces.

## History

This repo was ESP32Backbuffer; the SDLBackbuffer history was merged into it (`git log` shows both lines, and commits that were cherry-picked between them appear twice). `git log --follow` works across the moves into `platforms/`. For a shared file, plain `git log -- <path>` only walks the ESP32 side, because the file was identical on both sides at the merge; add `--full-history` to see the SDL-side commits too.

## Commits

Short, imperative or descriptive subject lines explaining *what* was fixed and often *why* (see `git log`). Only commit when asked.
