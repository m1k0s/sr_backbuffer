# AGENTS.md

Guidance for AI coding agents working in this repository.

## What this is

A macOS SDL2 test harness for **`sr_backbuffer`**, a single-header, fixed-point software rasteriser (2D primitives, text, bitmaps/pixmaps, triangle interpolation, a small 3D mesh pipeline) plus a **Nuklear** UI backend that renders through it. The library targets embedded displays (ESP32 / PlatformIO builds use the same header, hence `PROGMEM`, 565 pixel formats and fixed-point everywhere); this project is the desktop harness used to develop and check it.

## Layout

- `lib/backbuffer/sr_backbuffer.h`: the library, a stb-style single header (~4.5k lines). `backbuffer.dox` is its Doxygen config; `docs/` is generated output (gitignored).
- `lib/sdl_display/`: creates an SDL window/texture that presents an `sr_display_t` backbuffer.
- `lib/nuklear/`: Nuklear → `sr_backbuffer` renderer (`nk_backbuffer_render`, font bridge).
- `src/main.cpp`: app entry: setup, fixed-timestep update with interpolation, render loop, keyboard input.
- `src/tests*.c`, `src/tests_nuklear.h`: visual test scenes (lines, shapes, text, tris, bitmaps, fixed-point checks, 3D, Nuklear demo).
- `src/mesh_3d.h`: single-header 3D mesh/camera/lighting code; `cube.c`, `buckyball.c`, `crash.c` hold generated mesh data.
- `src/fonts/`: Adafruit-GFX-style font headers, each instantiated once in `src/fonts.c`.
- `src/config.h`: screen size and window name.
- `external/`: vendored `Nuklear-4.13.4` and `SDL2-2.30.6` (framework). Don't modify these.

A copy of `sr_backbuffer.h` also lives in the sibling `../ESP32Backbuffer/lib/backbuffer/`. It is a separate copy, not a link: changes here don't propagate automatically.

## Build and run

The Xcode project is the source of truth for sources, flags and defines.

```bash
./build_debug.sh      # xcodebuild Debug  -> build/Debug/SDL2-backbuffer.app
./build_release.sh    # xcodebuild Release
./run_debug.sh        # build + open the app
```

- There are no automated tests. "Tests" are visual scenes in the running app, so verify by building, and run the app when the change affects rendering.
- **Warnings are errors** (`GCC_TREAT_WARNINGS_AS_ERRORS`), including `-Wdocumentation`, strict prototypes, 64→32 conversion, enum conversion and uninitialised variables. Build **both Debug (-O0) and Release (-O3)**: some issues only show up in one (e.g. plain `inline` in C gives no linkable symbol at -O0, so use `static inline`).
- Code must also compile cleanly under GCC/PlatformIO for the embedded targets, which is stricter in places (e.g. "missing braces around initializer"). Initialise nested structs/arrays with full braces.
- New source files must be added to the Xcode target in `project.pbxproj`, or they won't build.
- `compile_flags.txt` is for clangd only. Keep its include paths/defines in step with the Xcode settings.

## Conventions

- C99 for library and test code; `main.cpp` is C++14. Public headers wrap declarations in `extern "C"`.
- 4-space indent, LF, UTF-8, trailing newline (`.editorconfig`). Allman braces. `snake_case` names; library symbols are `sr_`/`SR_`-prefixed, types end in `_t`.
- Single-header pattern: `#define X_IMPLEMENTATION` before the include in **exactly one** translation unit (`sr_backbuffer_implementation.c`, `tests_3d.c` for mesh_3d, `fonts.c` for fonts). Double definition is a recurring bug, so don't add a second one.
- Pixel format is chosen by `SR_PIXEL_888` / `SR_PIXEL_565` / `SR_PIXEL_565_SWAP16`. This project builds with `SR_PIXEL_565`, the header defaults to `SR_PIXEL_565_SWAP16`. Code must work under all three.
- Math is fixed-point (`sr_fixed_t`, `SR_FIXED_SHIFT` = 14). Use `SR_FIXED_MUL`/`SR_FIXED_DIV` rather than raw `*`/`/`, and convert with the `SR_*_TO_FIXED` / `SR_FIXED_TO_*` macros. Avoid floats in library hot paths.
- Memory goes through the caller-supplied `sr_allocator_t`; don't call `malloc`/`free` directly in the library.
- Use `assert` for preconditions, as the existing code does. Prefer `snprintf` over `sprintf`.
- Public API in `sr_backbuffer.h` is documented with Doxygen `/** ... */` comments, and `@param` names must match the actual parameters (clang checks this).
- `if (false) { ... }` branches are deliberately disabled test/alternate code paths (e.g. the bilinear sampler in `sr_draw_image`), kept as live code rather than `#if 0` so they stay type-checked and API changes break the build. Don't treat them as dead code or remove them.
- Mesh/font data files are generated: regenerate rather than hand-edit where possible, and don't reformat them.

## Commits

Short, imperative or descriptive subject lines explaining *what* was fixed and often *why* (see `git log`). Only commit when asked.
