# Changelog

Changes to the libraries (`sr_backbuffer.h`, `sr_3d.h`, `sr_3d_scene.h`, `sr_assets.h` and
`nuklear_backbuffer.h`, which share one version, `SR_BACKBUFFER_VERSION`) and to the platforms, apps
and tools around them. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and versions follow [semantic versioning](https://semver.org), as the README's Versions section
describes. A change to the pixels drawn is listed under Changed.

## [Unreleased]

## [1.0.0] - 2026-12-28

The first stable release. Since 0.9.0, the libraries have gained:

- in 2D, antialiasing, sprites, alpha blending, bilinear scaling and thick outlines;
- in 3D, skinned animation, several lights, blending, fog, billboards, particles, mipmaps and
  picking;
- a scene graph, `sr_3d_scene.h`, and asset packs, `sr_assets.h`, with exporters for Unity and M3G.

Banded displays skip the bands that haven't changed, and most drawing is faster on the ESP32.

From here on, code written for one 1.x release compiles with the later ones, and every 1.x release
loads the asset packs that 1.0 writes. The README's Versions section has the details.

### Upgrading from 0.9.0

Code for 0.9.0 needs changes. These names have changed:

| 0.9.0 | 1.0.0 |
|---|---|
| `SR_PIXEL_888`, `SR_PIXEL_565`, `SR_PIXEL_565_SWAP16` | `SR_PIXEL_XRGB8888`, `SR_PIXEL_RGB565`, `SR_PIXEL_RGB565_SWAPPED`. An old name stops the build. |
| `sr_backbuffer_t::transparent` | `key`, which is used only if `type` has `sr_backbuffer_type_keyed` |
| `sr_backbuffer_t::allocator` | `sr_display_t::allocator` |
| `sr_draw_aa_line()`, `sr_aa_pixel_t` | `sr_draw_line()` with the flag `SR_DRAW_ANTIALIAS` and a plain `sr_pixel_t` |
| `SR_MAX_POLY_CORNERS` | `SR_MAX_POLY_EDGES_PER_ROW`, which limits the edges that cross one row, not the points |
| `sr_3d_perspective_t` | `sr_3d_projection_t` |
| `sr_3d_material_t::ambient` | `emissive` |
| `sr_3d_material_t::alpha` | `transparency`, where 0 is opaque: remove `.alpha = SR_FIXED_1` |
| `sr_3d_material_t::depth_mode` | `compositing` |
| `sr_3d_mesh_t::bounds_centre`, `bounds_extents` | `positions_center`, `positions_extents` |
| `sr_3d_mesh_compute_bounds()` | `sr_3d_mesh_compute_extents()` |

`SR_TRIANGLE_RASTERIZER` is gone: triangles are always drawn as its default, 1, drew them.

The 3D calls take a set of lights rather than one, and the pose of an animated mesh, or `NULL`:

```c
// 0.9.0
sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, &mesh, &model);

// 1.0.0
const sr_3d_lighting_t lighting = { .lights = { light } };
sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, &mesh, NULL, &model);
```

Other changes to make:

- **Images with a chroma key.** A pixmap is opaque unless its type says otherwise. For one with a
  key, add `image->type |= sr_backbuffer_type_keyed`.
- **Images initialised by position.** `sr_backbuffer_t` has lost its two allocators, so `key`
  follows `type`.
- **Threads.** `sr_3d_prepare_meshes()` and `sr_3d_draw_triangle_list()` no longer take `run`. Set
  `display->run` and `display->run_threads` once, or pass `.run = ...` by name. Where you passed
  `NULL`, pass `.run = &sr_run_serial`.
- **Meshes.** The layout is new: positions take 16 bits a coordinate and normals 8, and a strip is a
  list of `uint16_t` vertex indices, each the same in every array. Export meshes again. For a mesh
  built as the program runs, `SR_3D_FLOAT_TO_POSITION()` and `SR_3D_FLOAT_TO_NORMAL()` pack its
  values.
- **Mesh and font headers.** Each declares a constant, not a function: write `&cube_mesh` for
  `cube_mesh()`. A mesh is a single header, as a font is: define `CUBE_IMPLEMENTATION` in one file.
- **Instances.** `sr_3d_mesh_instance_t` has new fields. Zero an instance before you fill it in.
- **Deferred meshes.** `sr_3d_draw_mesh()` into a display's backbuffer draws later, at the latest
  when the frame is presented. Leave the mesh, its materials and its textures as they are until
  then.
- **Bright materials.** An untextured material's diffuse and specular colours, times the light's,
  must stay under 128 a channel, which debug builds assert.
- **Macros.** `sr_pixmap_create()`, `sr_draw_rect()`, `sr_draw_rect_rounded()`, `sr_draw_circle()`,
  `sr_draw_arc()`, `sr_3d_draw_mesh()`, `sr_3d_prepare_meshes()` and `sr_3d_draw_triangle_list()`
  are macros that take optional arguments by name. To take the address of one, use its
  `_with_args()` function. In C++, calling them needs C++20.
- **Boards.** The envs `T-Display-S3-AMOLED` and `Waveshare-S3-Touch-AMOLED` replace their `-V1` and
  `-V2` envs.

### Added

**`sr_backbuffer.h`: 2D drawing**

- Antialiasing, with the flag `SR_DRAW_ANTIALIAS`: lines, curves, polylines, triangles, polygons,
  circles, ellipses, rounded rects and arcs, outlined and filled. `SR_ANTIALIAS 0` leaves it out of
  a build.
- Thick outlines: `sr_draw_rect()`, `sr_draw_rect_rounded()`, `sr_draw_circle()` and `sr_draw_arc()`
  take an optional `.thickness`.
- Alpha pixmaps (`sr_backbuffer_type_alpha`), whose texels carry an alpha and blend over what is
  drawn already.
- `SR_DRAW_BILINEAR`, which scales images and sprites smoothly.
- Sprites: `sr_draw_sprite()` draws a frame of a sheet (`sr_sprite_sheet_t`), scaled and flipped. A
  sheet is a grid, or has a table of frames whose empty edges are trimmed.
- Mipmaps for textures: `sr_pixmap_create()` with `.mipmapped = true`, and
  `sr_pixmap_update_mipmaps()`.
- Polygons with any number of points.
- `sr_display_invalidate()`, which has the next frame send every band, for a screen that has lost
  what it showed.
- `sr_backbuffer_identify()` and `sr_font_identify()`, which tell an image or a font that an app
  defines itself from another that was at the same address before.
- `sr_allocator_usage()`, which gives how much memory an allocator holds.
- Probes, `SR_PROBE_BEGIN()` and `SR_PROBE_END()`, which time parts of the code and can feed a
  profiler.

**`sr_3d.h`: 3D drawing**

- Skinned meshes (`sr_3d_skin_t`), with animation clips, poses that blend two key frames, and an
  animator (`sr_3d_animator_t`) that plays clips and blends from one to the next.
- An ambient light and up to `SR_3D_MAX_LIGHTS` (4) others: directional, omni or spot.
- Blending: a material's transparency, additive blending (`SR_3D_BLEND_ADD`), alpha textures and a
  fade for a whole mesh.
- Textures with a chroma key, cut out of the colour and the depth.
- Mipmaps, chosen along each row of a triangle, and a scale and an offset for texture coordinates.
- Fog (`sr_3d_fog_t`).
- Billboards: `sr_3d_draw_sprites()` draws sprites that stand in the world and face the camera.
- Particles (`sr_3d_particles_create()`), for fire, smoke and sparks.
- Orthographic cameras (`sr_3d_orthographic_init()`).
- Picking: `sr_3d_camera_ray()`, `sr_3d_pick_mesh()` and `sr_3d_pick_sprite()`.
- `sr_3d_clear()`, which starts a frame from a colour, or from an image and a depth drawn before.
- Drawing the depth alone, or without a z-buffer, and depth offsets for decals.
- Drawing some of a mesh's submeshes, or all of them with other materials.
- `sr_3d_z_buffer_read()`, which copies depths out of a z-buffer.

**`sr_3d_scene.h`: a scene graph (new)**

- Prefabs, which are templates of nodes, and worlds that they are instantiated into. A node holds a
  mesh, a sprite, a camera, a light or particles, under another node or on a bone.
- `sr_3d_world_advance()` plays the world's animations. They move nodes, and change their visibility
  and fade, materials, lights, cameras and particles.
- `sr_3d_world_draw()` draws a world in one call, ordered by layer and distance.
- `sr_3d_world_pick()` finds the node at a point of the screen.

**`sr_assets.h`: asset packs (new)**

- One file of textures, sprites, materials, meshes, clips, fonts, prefabs and scenes, read in place.
  `sr_assets_load()` checks all of a pack before it is used, and can say why it refuses one.

**`nuklear_backbuffer.h`: a Nuklear backend**

- `NK_BACKBUFFER_ANTIALIAS`, which antialiases circles, rounded rects and arcs.
- `nk_backbuffer_changed()`, which tells whether a frame draws anything different from the last one,
  so that an app can skip it.
- `NK_BACKBUFFER_WIDGETS`, which records where widgets are, for scripts to find them by name.

**Platforms**

- Files (an app's resources, data and cache), motion sensors, the battery, the screen's brightness
  and keeping it on, and turning the display while an app runs.
- An app chooses portrait or landscape (`app_config_t::orientation`). The Waveshare boards show
  landscape.
- Boards turn their panel off after 5 minutes without input, and pace frames at 30 a second by
  default.
- A trackpad's pinch arrives as `APP_EVENT_ZOOM`.
- The desktops choose the pixel size from the display's density, unless an app sets one.
- Desktop apps can save a frame (`--snap`), record frames (`--record`) and run a script of clicks,
  drags and keys (`--script`): see `docs/scripting.md`.
- Boards and desktops can record a timeline of every thread that Perfetto opens (`--trace`), and
  desktops can show one live in Tracy: see `docs/profiling.md` and `docs/live_profiling.md`.

**Apps**

- Games: `alien_march`, `alien_march_3d` and `ruin_dash`.
- Examples: `hello_platform`, `animation_viewer`, `animated_crate`, `particle_fountain`,
  `procedural_worlds` and `scene_raid`.
- `pack_viewer`, a desktop app that shows the contents of asset packs.

**Tools**

- The Unity exporter writes asset packs: prefabs and scenes with their materials, animations,
  sprites, lights, cameras and particles.
- `m3g_to_header.py` converts M3G (JSR 184) files, and `make_pack.py` makes a pack from mesh, font
  and scene headers.
- `make_fonts.py` makes the fonts.
- `board.py --fps` times an app's frames on a board, against another revision if asked.
- `regression.sh --sanitize` runs the regression tests under the address and undefined behaviour
  sanitizers.
- `THIRD_PARTY_NOTICES.md` lists the work of others in the repository, and what a product that
  includes it has to carry.

### Changed

- The licence is zlib rather than MIT: a product built with the library no longer has to carry its
  notice. Versions up to 0.9.0 stay MIT.
- A banded display draws and sends only the bands that changed since the last frame. Every ESP32
  board's display is banded by default, in 64 rows.
- `sr_3d_draw_mesh()` into a display's backbuffer prepares a mesh once for all its bands, on every
  thread, while the last frame is being sent. It is about as fast as a triangle list that an app
  prepares itself.
- Triangles, blended or not, take less time to fill on the ESP32, as do circles, rounded rects and
  arcs.
- `SR_ATTRIBUTES_MAX_SIZE` is 9 by default rather than 8, and `sr_3d.h` needs at least 9.
- `SR_3D_PERSPECTIVE_STEP` is 64 by default rather than 32. Texture coordinates follow a curve
  between corrections, which takes about 120 KB of flash on the ESP32. A step of 8 or less leaves
  the curves out.
- Pixels: arcs without antialiasing match the circle that they are part of. An untextured material
  is drawn without perspective correction. The affine textures of large triangles no longer leave
  seams, and lit colours can differ by a step.
- The desktops build without Xcode or any other build system: `build.sh` (`build.bat`) runs
  `tools/build/build.c`. The Mac needs only the Command Line Tools.
- The ESP32 platform uses ESP-IDF's APIs alone, not Arduino's, though it still builds with
  PlatformIO's Arduino framework.
- Linux and Windows present frames on a thread of their own, and Linux follows the display's own
  refresh rate.
- The fonts in `apps/content/fonts` are all under licences that let a product include them. The Noto
  fonts come in sizes whose strokes have an even width: Sans and Sans Mono at 8 and 13 points, and
  Serif at 7 and 12.

### Fixed

- Perspective-correct textures stay in place far from the camera, on large triangles and on surfaces
  seen almost edge-on.
- Textures, colours and depth are right on triangles that reach far off the screen.
- The colours of a lit, textured material no longer wrap where the light is very bright.
- Circles, ellipses and sectors are right at any size. From a radius of about 800 they drew the
  wrong pixels.
- A vertex can have `SR_ATTRIBUTES_MAX_SIZE` attributes, as documented, rather than one fewer.
- On a banded display, clearing a z-buffer between two passes of a frame takes effect between them.
- A triangle list that runs out of memory keeps what fits, and no longer asks the allocator again
  for every triangle.
- The headers' implementations compile as C++20, as `sr_backbuffer.h` says they may, and not as C
  alone.
- `sr_3d.h` compiles with `SR_3D_DEBUG_STRIPS`, `SR_3D_DEBUG_VERTICES` and `SR_3D_DEBUG_CLIP`.
- A Nuklear window that is still active when the mouse moves to another no longer takes the wheel
  from it.
- On macOS, an app gets the mouse's moves only over its own window, and a pixel size too large for
  the screen no longer makes a window that overflows it.
- On macOS and Windows, `APP_EVENT_FOCUSED` no longer arrives before `app_init()`.
- On boards with a CST816 or CST820 touch controller, a tap that starts and ends between two frames
  is no longer lost.
- The second revision of the Waveshare board no longer shows a mirrored picture when its display is
  turned by 180 degrees.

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

[Unreleased]: https://github.com/m1k0s/sr_backbuffer/compare/v1.0.0...HEAD
[1.0.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v1.0.0
[0.9.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v0.9.0
