# Changelog

Changes to the library (`sr_backbuffer.h`, `sr_3d.h` and `nuklear_backbuffer.h`, which share one
version, `SR_BACKBUFFER_VERSION`) and to the platforms, apps and tools around it. The format
follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[semantic versioning](https://semver.org): before 1.0, a minor version may break the API. A change
to the pixels drawn is listed under Changed.

## [Unreleased]

### Added

- `SR_MAY_ALIAS` in `sr_backbuffer.h`, beside the other compiler shims (`SR_NOINLINE`): GCC's
  and clang's `may_alias`, nothing on MSVC. Define it to spell it for another compiler.

## [0.9.0] - 2026-11-30

The first versioned release. Earlier history is in git.

### Added

**`sr_backbuffer.h`: 2D drawing**

- Pixmaps in `SR_PIXEL_888`, `SR_PIXEL_565` or `SR_PIXEL_565_SWAP16` (the default, for SPI
  panels), and 1-bit bitmaps, in memory the library allocates or the caller's own, which can be
  in program memory. Each backbuffer has a scissor that clips what is drawn.
- Pixels, lines, antialiased lines, horizontal and vertical lines, rects (outlined, filled,
  rounded, or filled with a gradient between four corner colours, blended where they aren't
  opaque), circles and ellipses, arcs and sectors,
  triangles, polygons and polylines, and Bezier curves.
- Images scaled to a rect by nearest pixel, with a pixmap's chroma key, or a bitmap's set bits in
  a colour.
- Text in proportional fonts whose glyphs are in a bitmap or a pixmap, Latin-1, clipped to a
  box, and text measurement.
- Triangles and polygons whose vertices carry up to `SR_ATTRIBUTES_MAX_SIZE` attributes,
  interpolated by a scanline function: the library's do colour gradients and premultiplied
  alpha, and the caller's can do anything else. `SR_TRIANGLE_RASTERIZER` picks one of three
  rasterisers, which draw the same pixels.
- Ordered dithering of gradients and blends into 565 (`SR_DITHER`, on by default).
- `sr_draw_callback()`, a caller's function drawn in order with the other calls.
- Displays (`sr_display_t`): a backbuffer the size of the screen, sent whole or a band of rows at
  a time for a screen whose frame doesn't fit in RAM. A banded display records the frame's calls
  and replays them into each band. Sending overlaps drawing the next frame. Displays resize
  between frames, growing their buffers by doubling, and can be turned in steps of 90 degrees.
- 20.12 fixed point, sine and cosine from tables, a reciprocal square root, pixel packing and
  unpacking, and the allocator (`sr_allocator_t`) and parallel job (`sr_run_parallel_t`) types
  everything takes. Nothing is allocated per frame, except as a banded display's recording
  grows, and a failed allocation leaves nothing allocated.

**`sr_3d.h`: 3D meshes**

- Meshes of triangle strips indexing shared positions, normals, texture coordinates and vertex
  colours, in submeshes of one material each, which can stay in program memory.
- Materials: Blinn-Phong lighting from one coloured directional light, smooth or flat; a
  diffuse texture, modulated or replacing the colour, clamped or repeating in each direction;
  perspective-correct or affine; back, front or no culling; depth test and write each on or off.
- Transforms, a look-at, quaternions to combine and blend rotations, and placements (a position,
  rotation and scale) to make a transform from.
- A perspective camera, clipping against the near plane, and culling by bounding box.
- A z-buffer of 1/z (`SR_3D_DEPTH_BITS` fraction bits), cleared lazily.
- `sr_3d_draw_mesh()`, or triangle lists that prepare meshes on several threads while the
  backbuffer is busy and draw them in bands of rows on several threads, with the same pixels for
  any number of bands or threads. Both work on banded displays.
- Profiling and debugging builds: counters, stopping after a stage, and strips, vertices and
  clipping drawn over the picture.

**`nuklear_backbuffer.h`: a Nuklear backend**

- Draws a Nuklear context's commands through `sr_backbuffer.h`, with `sr_font_t` fonts. One
  renderer draws every outline a pixel wide; the default builds thicker strokes from filled
  shapes. `NK_BACKBUFFER_BLEND` blends partly transparent rects.

**Version macros:** `SR_BACKBUFFER_VERSION` and its major, minor and patch parts.

**Platforms, apps and tools**

- ESP32-S3 boards (LilyGO T-Display-S3 and T-Display-S3-AMOLED, Waveshare S3 Touch AMOLED)
  through PlatformIO and Arduino, with touch where the board has it. Desktop harnesses for macOS
  (AppKit), Linux (Xlib) and Windows (Win32 and GDI).
- The test app (`apps/demo`): 2D and 3D scenes, the Nuklear demo and a performance suite. Three
  examples: `hello_2d_world`, `hello_3d_world` and `orbit_camera`. Fonts and meshes they share,
  and the Unity scripts that export meshes.
- Regression tests that hash every scene's frames in every configuration against golden hashes,
  the same on clang, gcc, clang-cl and cl, with coverage and a check of the ESP32 build's pixel
  loops. A local CI that runs them on every platform, and runs the performance suite on boards.

[Unreleased]: https://github.com/m1k0s/sr_backbuffer/compare/v0.9.0...HEAD
[0.9.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v0.9.0
