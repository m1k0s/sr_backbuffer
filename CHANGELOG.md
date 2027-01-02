# Changelog

Changes to the libraries (`sr_backbuffer.h`, `sr_3d.h`, `sr_3d_scene.h`, `sr_assets.h` and
`nuklear_backbuffer.h`, which share one version, `SR_BACKBUFFER_VERSION`) and to the platforms, apps
and tools around them. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and versions follow [semantic versioning](https://semver.org), as the README's Versions section
describes. A change to the pixels drawn is listed under Changed.

## [Unreleased]

## [1.2.0] - 2027-01-02

### Added

- An ESP-IDF project can add the library as a component, by this repository's URL. The component
  compiles the implementations and the fonts, and `menuconfig` has its pixel format (`docs/esp32.md`).
- A PlatformIO project can add the library with `lib_deps`, by this repository's URL, and set its pixel
  format in `build_flags` (`docs/esp32.md`). Its framework can be Arduino or ESP-IDF. The examples are
  PlatformIO projects too, which start with Arduino's `setup()` and `loop()`.
- `sr_esp32.h`, a preview, has what an ESP-IDF project needs around the library:
  `sr_esp32_display_create()` makes a display on any panel that `esp_lcd` drives, which draws one band
  of rows while it sends another, and `sr_esp32_run_parallel()` draws 3D on both cores.
  `examples/esp_lcd_panel/` is a project for a T-Display-S3 or an ST7789 on SPI.
  `sr_esp32_resources_open()` opens a pack of files in a flash partition, whose bytes are then read
  in place. The build packs a folder and flashes it with the program:
  `sr_backbuffer_create_resources_image()` in an ESP-IDF project's CMake files, or
  `custom_sr_backbuffer_resources` in `platformio.ini`. `examples/resources/` is a project that draws a
  mesh from a file.
- `sr_esp32_board.h`, a preview, starts a LilyGO T-Display-S3, a LilyGO T-Display-S3-AMOLED (with
  touch or without) or a Waveshare ESP32-S3-Touch-AMOLED-1.8 and makes a display on its panel:
  `sr_esp32_board_display_create()`. The display can be turned, dimmed and switched off.
  `sr_esp32_board_read_buttons()`, `sr_esp32_board_read_touch()`, `sr_esp32_board_read_motion()` and
  `sr_esp32_board_read_power()` read what else the board has. Only the drivers of the board that a
  program names are linked. `examples/board_touch/` is a project that draws where the screen is
  touched.
- `sr_esp32_board_start_serial()`, `sr_esp32_board_write_serial()` and `sr_esp32_board_read_serial()`
  in `sr_esp32_board.h` exchange bytes with a computer through the serial port that the board is
  flashed through, or through UART0 in QEMU.
- `sr_esp32_board_qemu` in `sr_esp32_board.h` is Espressif's emulator of the ESP32-S3, whose window is
  the panel, so that a program can be run without a board.

### Changed

- The rows of a board's bands are set with `SR_ESP32_BAND_ROWS`, in place of `LCD_BAND_ROWS`. A whole
  frame is the panel's longer side or more, such as 1024, not 0.
- The desktops convert RGB565 frames for the window with NEON or SSE2 instructions, and store large
  ones past the cache. On an M3 Pro, a 2380x1546 frame of the pack viewer takes 0.23 ms to send
  rather than 0.48; on a Ryzen 7 5700G, converting a 3024x1898 one takes 0.67 ms rather than 1.21.

### Fixed

- On a Waveshare ESP32-S3-Touch-AMOLED-1.8 V1, turning the display to landscape and back with no frame
  between no longer leaves portrait frames sent at half the speed.
- On a Waveshare ESP32-S3-Touch-AMOLED-1.8, the first readings that `platform_motion()` gives are no
  longer several g and hundreds of degrees a second when the app takes over 100 ms to ask for them.

## [1.1.0] - 2026-12-30

### Added

- In Unity, Window > SR > Live View shows the open scene, or the prefab open in Prefab Mode, as the
  library draws it on a board, and follows each edit (`unity_exporter/README.md`).
- In Unity, C# can use the whole library: the namespace `SR` has its 2D, 3D, scene graph and asset
  packs, with a component, `SR.Screen`, that shows what a script draws, in the editor and in players
  on macOS, Windows, Linux, iOS, Android and the Web (`unity_exporter/README.md`). A pack exported
  into the project gets its ids as C# constants. 3D is drawn on every processor, or on
  `SR.Threads.count` threads.
- In Unity, a project that adds `SR_PIXEL_RGB565` to its scripting define symbols has its C# draw in a
  board's RGB565 with its dithering, not in XRGB8888 (`unity_exporter/README.md`).
- Each release has the Unity package as one `.tgz`, with its libraries, for a project that has no
  checkout of this repository (`unity_exporter/README.md`). The package's version is the library's.
- In Unity, Window > SR > Packs lists the packs exported from the project. Each keeps its assets, its
  file and its settings, and is exported again with one click, or the last one with Assets > SR >
  Export Pack Again.
- In Unity, the Inspector lists what is in a `.srpack` file, whose icon is a picture of its scene, or of
  its prefabs, meshes or images (`unity_exporter/README.md`).

### Changed

- The Unity exporter is a package, so its scripts are no longer copied into the project. A project
  that has copies must delete them first, and its scripts that name `SrFade` name `SR.Fade` instead.
- The Unity exporter's menus are all under SR: Assets > SR for packs and meshes, GameObject > SR for a
  mesh in the scene, in place of File > Export, and Window > SR. One mesh a prefab (Flattened) and
  names are settings of each pack in Window > SR > Packs, not menu items.
- On macOS, an app's parallel work runs on threads as urgent as its main thread, which macOS doesn't
  keep on the slower processors: a frame of `pack_viewer` takes 15 to 30% less time on an M3 Pro.
- The Unity exporter strips a mesh once, not at every export: exporting a scene again takes tens of
  milliseconds rather than a second.

### Fixed

- The implementations build without warnings with `-Wall`, in the default pixel format and with
  `SR_ANTIALIAS` 0 too, where a function was unused. The README says which warnings of `-Wextra` to
  turn off.
- With `-Wextra` and `NDEBUG`, including `sr_backbuffer.h` no longer warns of unused parameters.
- The Unity exporter compiles in Unity 6000.6, where `GetInstanceID()` is an error, and in 6000.7
  without warnings.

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
  circles, ellipses, rounded rects and arcs, outlined and filled. Only the edge pixels are blended,
  so the cost is in the edge. Triangles that share an edge each blend it, so a shape built of them
  shows its seams: draw it as one polygon. `SR_ANTIALIAS 0` leaves antialiasing out of a build, and
  the flag is then ignored.
- Thick outlines: `sr_draw_rect()`, `sr_draw_rect_rounded()`, `sr_draw_circle()` and `sr_draw_arc()`
  take an optional `.thickness`, measured inwards from the shape's edge.
- Alpha pixmaps (`sr_backbuffer_type_alpha`): images whose texels (`sr_alpha_texel_t`, made with
  `sr_alpha_texel()`) hold a premultiplied colour and an 8-bit alpha. `sr_draw_image()` and
  `sr_draw_sprite()` blend them over what is drawn already, dithered on 565 under `SR_DITHER`.
  `sr_blend_alpha_texel()` and the functions beside it do the same in a scanline function of your
  own.
- `SR_DRAW_BILINEAR`, which scales images and sprites smoothly. A keyed image keeps a smooth
  outline.
- Sprites: `sr_draw_sprite()` draws a frame of a sheet (`sr_sprite_sheet_t`) at its own size or
  scaled, and flipped with `SR_SPRITE_FLIP_X` and `SR_SPRITE_FLIP_Y`. A sheet is a grid of frames,
  or has a table of them (`sr_sprite_frame_t`), as Unity's sprite atlases do. A table leaves out the
  empty edges of each frame, which then draw faster, while positions and sizes still apply to the
  whole frame (`sr_sprite_sheet_frame_size()`).
- Mipmaps, so that far or slanted textures no longer shimmer: `sr_pixmap_create()` with `.mipmapped`
  set makes a pixmap with smaller levels in the same buffer, `sr_pixmap_update_mipmaps()` averages
  them from its pixels, and `sr_pixmap_mipmap()` gives a level to draw into. The size must be powers
  of two.
- Polygons with any number of points, filled or interpolated.
- `sr_display_invalidate()`, which has the next frame send every band, for a screen that has lost
  what it showed.
- `sr_backbuffer_identify()` and `sr_font_identify()`, which tell an image or a font that an app
  defines itself from another that was at the same address before, so that a banded display redraws
  it.
- Drawing without a screen: the documentation covers drawing into a pixmap of your own pixels, or
  into a region of a larger image, with no display.
- `sr_allocator_usage()`, which gives the memory that an allocator holds, the most it has held and
  its largest free block. An allocator supports it through `sr_allocator_t::usage`.
- Probes: `SR_PROBE_BEGIN()` and `SR_PROBE_END()` time a part of a function on any thread. They
  count in builds with `SR_PROBES`, where `sr_probe()` lists them, and feed a profiler in builds
  with `SR_PROBE_HOOKS`. Otherwise they compile to nothing.
- `sr_hash_string()`, `sr_run_serial()`, and more compiler shims: `SR_MAY_ALIAS`, `SR_NEVER_TAKEN`,
  `SR_EVEN_ODDS`, `SR_CLEANUP()`, `SR_ATOMIC_ADD32()` and `SR_ATOMIC_INCREMENT32()`.

**`sr_3d.h`: 3D drawing**

- Skinned meshes (`sr_3d_skin_t`): each vertex is on one bone, or on two blended by a weight. A
  bone's key frame takes 16 bytes. `sr_3d_skin_bone_transform()` gives where a bone is in a pose, to
  put a sword in a hand.
- Animation: clips (`sr_3d_animation_clip_t`), and poses (`sr_3d_pose_t`) that blend two key frames
  as the mesh is drawn. An animator (`sr_3d_animator_t`) plays clips, once or looping, and blends
  into the next from its start or in step with the last (`SR_3D_PLAY_SYNCED`). It has a speed,
  pauses and seeks, and `sr_3d_animator_passed()` tells whether a step went past a time, such as a
  footstep. `sr_3d_linear_interpolate()` animates values of your own in the same way.
- Lights (`sr_3d_lighting_t`): an ambient light and up to `SR_3D_MAX_LIGHTS` (4) others, each
  directional, omni or spot, the last two fading with distance. `sr_3d_mesh_instance_t::lighting`
  gives an instance lights of its own.
- Blending: a material's `transparency`, additive blending (`SR_3D_BLEND_ADD`), alpha pixmaps as
  textures, and a `.fade` for a whole mesh. Nothing is sorted: draw what blends after what is behind
  it, or let `sr_3d_scene.h` order it.
- Textures with a chroma key, whose key is cut out of the colour and the depth, for leaves and
  fences.
- Texture coordinates: a material can scale and offset them (`texcoord_scale`, `texcoord_offset`),
  to tile or scroll a texture. Mipmaps are chosen for each run of pixels, or for each triangle
  without perspective correction.
- Fog (`sr_3d_fog_t`), an optional argument of each draw. It is worked out at each vertex, and
  textured materials aren't fogged, but sprites are.
- Billboards: `sr_3d_draw_sprites()` draws sprites (`sr_3d_sprite_t`) that stand in the world, face
  the camera and are depth tested with the meshes. Each instance has a scale and a fade, and a size
  in the world or in pixels.
- Particles, for fire, smoke, sparks and fountains: an emitter (`sr_3d_particles_emitter_t`) says
  how they are born, move, grow and fade. `sr_3d_particles_create()` allocates all their memory,
  `sr_3d_particles_advance()` moves them, `sr_3d_particles_burst()` adds many at once and
  `sr_3d_draw_sprites()` draws them.
- Orthographic cameras (`sr_3d_orthographic_init()`), for isometric views.
- Picking: `sr_3d_camera_ray()` makes the ray through a point of the screen, and `sr_3d_pick_mesh()`
  and `sr_3d_pick_sprite()` find where it meets a mesh, posed if it is animated, or a pixel that a
  sprite draws. A hit (`sr_3d_hit_t`) gives the triangle, the point, the normal and the distance,
  and `sr_3d_hit_texcoords()` the texture coordinates.
- `sr_3d_clear()`, which starts a frame. It clears to a colour, or starts from an image (`.image`)
  and a depth (`.depth`) drawn before, so that the still part of a scene is drawn once.
  `.z_buffer_only` clears the depth between two passes, such as a world and a weapon drawn over it.
- Drawing the depth alone (`SR_3D_COLOR_WRITE_OFF`, or a `NULL` backbuffer), and drawing without a
  z-buffer, which saves its 2 bytes a pixel.
- Depth offsets (`depth_offset_factor`, `depth_offset_units`), for a decal on the surface that it
  lies on.
- Drawing some of a mesh's submeshes (`.submeshes`), or drawing it with other materials: `.material`
  for them all, or `.materials` for one each. A mesh can have up to `SR_3D_MESH_MAX_SUBMESHES` (32).
- `sr_3d_z_buffer_read()`, which copies depths out of a z-buffer, and `sr_3d_mesh_identify()`, which
  tells that an app changed a mesh's arrays in place.

**`sr_3d_scene.h`: a scene graph (new)**

- Prefabs (`sr_3d_prefab_t`) are read-only templates, scenes (`sr_3d_scene_t`) add a camera, fog and
  a background to one, and worlds (`sr_3d_world_t`) hold the live nodes. `sr_3d_world_instantiate()`
  puts a prefab under any node of a world, as many times as needed.
- A node holds a mesh, a sprite, a camera, a light or particles, and is placed under another node or
  on a bone of a skin. Nodes are added, removed, walked, found by id and moved to other parents, in
  place if asked (`sr_3d_world_node_reparent()`). A handle kept after its node has gone is caught.
- `sr_3d_world_advance()` plays each instance's animations. They move nodes, pose skins and change
  visibility, picking, fades, materials, lights, cameras and emitters, blended between key frames or
  held until the next. `sr_3d_world_node_play()` changes a clip, and `sr_3d_world_node_animator()`
  gives a node's animator.
- Nodes share their prefab's materials, lights and cameras until one is given a copy of its own to
  change: `sr_3d_world_node_unshare_material()`, `sr_3d_world_node_unshare_light()` and
  `sr_3d_world_node_unshare_camera()`.
- `sr_3d_world_draw()` draws a world in one call: by layer, and in each layer what is opaque from
  front to back, then what blends from back to front. It lights each mesh with the lights that reach
  it, the strongest if there are too many. It can draw over what is drawn already.
- `sr_3d_world_pick()` finds the nearest pickable node at a point of the last draw. A hidden node
  can be picked, so a simple mesh can stand in for a detailed one.

**`sr_assets.h`: asset packs (new)**

- A pack is one file of textures, sprite sheets, sprites, materials, meshes, clips, fonts, prefabs
  and scenes. Its arrays are read in place, so a pack in flash costs little RAM. So are its pixels
  in `SR_PIXEL_RGB565_SWAPPED` builds, which every board's is; others convert them as it loads.
- `sr_assets_load()` makes the libraries' own structs for everything in a pack, in one allocation.
  It checks every array, index and reference first, and `sr_assets_error_t` says why it refuses a
  pack.
- `sr_assets_get()` finds an asset by the hash of its name, and `sr_assets_count()` and
  `sr_assets_at()` list them. A pack can store the names too (`sr_assets_name()`).
- `sr_assets_write()` writes packs from the libraries' structs, in builds with `SR_ASSETS_WRITER`.

**`nuklear_backbuffer.h`: a Nuklear backend**

- `NK_BACKBUFFER_ANTIALIAS`, which antialiases circles, rounded rects and arcs. It is off by
  default.
- `nk_backbuffer_changed()`, which tells whether a frame draws anything different from the last one,
  so that an app can skip drawing and sending it.
- `NK_BACKBUFFER_WIDGETS`, which records where widgets are, so that a script finds them by name
  (`nk_backbuffer_find_widget()`).

**Platforms**

- Files: `platform_file_open()` and `platform_file_write()` read and write whole files in an app's
  resources, data and cache. The desktops map large files and the boards map their resources from
  flash, so they take no heap. The boards keep data and cache in LittleFS. `platform_filesystem()`
  gives the space left.
- `platform_motion()` reads a board's accelerometer and gyroscope (the Waveshare boards), and
  `platform_power()` the battery and what charges it.
- `platform_set_rotation()` turns the display while an app runs, and `app_config_t::orientation`
  asks for portrait or landscape whatever the screen's shape. The Waveshare boards show landscape,
  which their panels can't do by themselves.
- `platform_set_brightness()` and `platform_keep_screen_on()`. A board turns its panel off after 5
  minutes without input (`IDLE_SECONDS`), so that an AMOLED panel doesn't burn in, and wakes at a
  press.
- `app_config_t::vsync` paces boards too, at 30 frames a second by default (`VSYNC_FPS`), so that
  the processor rests between frames.
- A trackpad's pinch arrives as `APP_EVENT_ZOOM`.
- On the desktops, `app_config_t::pixel_size` 0, the default, sizes pixels for the display's
  density. On Linux and Windows, Ctrl-1 to 4 choose a size, as Command-1 to 4 do on macOS.
- Built with `REPORT_SNAPSHOT`, a desktop app saves a frame (`--snap`), records a video's frames
  (`--record`), and runs a script of clicks, drags, touches and keys, with widgets found by name
  (`--script`). The app's clock moves by a fixed step, so each run draws the same frames. See
  `docs/scripting.md`.
- A timeline of every thread's probes: a board (`board.py --trace`) or a desktop app (`--trace`)
  records one that Perfetto opens, and a desktop app can show it live in Tracy. See
  `docs/profiling.md` and `docs/live_profiling.md`.

**Apps**

- Games: `alien_march`, a fixed shooter; `alien_march_3d`, the same rules in 3D; and `ruin_dash`, a
  one-button runner with a skinned character, whose course gets harder as it goes.
- Examples: `hello_platform` (what the platform offers), `animation_viewer` and `animated_crate`
  (animation), `particle_fountain`, `procedural_worlds` (endless landscapes with no mesh or
  z-buffer) and `scene_raid` (a game loop over a scene exported from Unity).
- `pack_viewer`, a desktop app that shows an asset pack: its scenes, prefabs and meshes with their
  animations, a hierarchy and an inspector to edit nodes and materials, and its textures, sprites
  and fonts.

**Tools**

- The Unity exporter writes asset packs. Prefabs and scenes keep their hierarchy, with materials and
  their blending, skinned meshes, animation clips, sprites and atlases, lights, cameras, fog and
  particle systems. It warns of what the libraries can't draw.
- `m3g_to_header.py` converts M3G (JSR 184) files to prefabs and scenes, animation included.
  `make_pack.py` makes a pack from mesh, font and scene headers, and compares or views one.
- `make_fonts.py` makes the fonts from their sources.
- `board.py` times any app's frames on a board (`--fps`), against another revision and on the same
  frames in each build if asked. It also takes a frame's picture (`--snap`) and plays input
  (`--input`).
- `regression.sh --sanitize` runs the regression tests under the address and undefined behaviour
  sanitizers.
- `THIRD_PARTY_NOTICES.md` lists the work of others in the repository, and what a product that
  includes it has to carry.

### Changed

- The licence is zlib rather than MIT: a product built with the library no longer has to carry its
  notice. Versions up to 0.9.0 stay MIT.
- A banded display draws and sends only the bands that changed since the last frame. What an app
  changes behind a pointer counts too: an image has a version, which every draw into it changes, and
  code that writes pixels any other way adds 1 to it (`sr_backbuffer_t::version`). Every ESP32
  board's display is banded by default, in 64 rows (`LCD_BAND_ROWS`).
- `sr_3d_draw_mesh()` into a display's backbuffer is deferred: meshes drawn one after another are
  prepared together, on every thread, and can be prepared while the last frame is still being sent.
  An app no longer needs a triangle list for speed.
- A mesh takes less memory: half as much for positions and a quarter for normals. A triangle's
  colour can come from a palette, so that meshes with flat colours split into fewer strips.
- `SR_ATTRIBUTES_MAX_SIZE` is 9 by default rather than 8, and `sr_3d.h` needs at least 9.
- `SR_3D_PERSPECTIVE_STEP`, the most pixels between perspective corrections, is 64 by default rather
  than 32. Texture coordinates follow a curve between corrections where a straight line would show,
  which takes about 120 KB of flash on the ESP32. A step of 8 or less leaves the curves out.
- Pixels: `sr_fill_arc()` and `sr_draw_arc()` without antialiasing draw exactly a part of
  `sr_fill_circle()`'s and `sr_draw_circle()`'s circle. Materials without a texture are drawn
  without perspective correction. Large triangles with affine textures no longer leave seams. Lit
  colours can differ by a step, as normals have 8 bits.
- Nuklear's filled polygons with many points are filled, where they were drawn as an outline, and
  its thick outlines are one shape each.
- The desktops build without Xcode or any other build system: `build.sh` (`build.bat`) runs
  `tools/build/build.c`, which compiles several files at once. The Mac needs only the Command Line
  Tools.
- The ESP32 platform uses ESP-IDF's APIs alone, not Arduino's, though it still builds with
  PlatformIO's Arduino framework. About 12 KB more internal RAM is free at start.
- Linux and Windows present frames on a thread of their own. Linux shows each frame at the display's
  own refresh rate, through the X Present extension, rather than at 60 Hz.
- The fonts in `apps/content/fonts` are all under licences that let a product include them. The Noto
  fonts come in sizes whose strokes have an even width: Sans and Sans Mono at 8 and 13 points, and
  Serif at 7 and 12.

**Faster**

Each was measured as it was made, on an ESP32-S3 unless it says otherwise, against the code just
before it:

- What stands still costs almost nothing on a banded display: `orbit_camera` at rest takes 0.3 ms a
  frame rather than 26.2.
- On the T-Display-S3-AMOLED, a banded display runs the test scene at 113 fps, against 85 for a
  whole frame, as each band is sent while the next is drawn. The Nuklear demo alone runs at 412
  rather than 125 while only its frame rate changes. A 3D scene that fills the screen is a little
  slower, at 28 rather than 30.
- `sr_3d_draw_mesh()` draws on both cores: `animation_viewer` runs at 39 to 44 fps, against 26 to 30
  on one.
- Filled arcs take 65% less time and outlined ones 67% less (48 pixels in radius, 240 degrees),
  though a very small outlined arc takes longer. On a banded display, a filled circle 224 pixels
  across takes 30% less, and its outline 43% less.
- Opaque textured triangles with perspective correction take up to 20% less time to fill, and
  triangles in general cost less to set up, above all small ones and those in several bands.
- Smooth meshes wholly in view are prepared up to 11% faster, and `sr_3d_transform_multiply()` is
  about twice as fast.
- A 64 KB data cache makes 3D frames up to 5% faster. It takes 32 KB of internal RAM, which
  `-DDATA_CACHE_KB=32` gives back.
- The desktops convert frames to 32-bit pixels on every thread: 70 microseconds a frame rather than
  235 at 720x1280 on an M3 Pro.
- The Unity exporter writes big scenes in minutes rather than hours.

### Fixed

- Perspective-correct textures stay in place far from the camera, on large triangles and on surfaces
  seen almost edge-on. With a 1024-texel texture 500 units away, texels were up to 116 from their
  places, which showed as seams.
- Textures, colours and depth are right on triangles that reach far off the screen, such as a wall
  that passes the camera. The texture could jump by hundreds of texels from one frame to the next.
- The colours of a lit, textured material no longer wrap where the light is very bright, which drew
  streaks of the wrong colour.
- Circles, ellipses and sectors are right at any size. From a radius of about 800 they drew the
  wrong pixels.
- A vertex can have `SR_ATTRIBUTES_MAX_SIZE` attributes, as documented, rather than one fewer.
- On a banded display, clearing a z-buffer between two passes of a frame takes effect between them,
  not before the first.
- A triangle list that runs out of memory keeps what fits, and no longer asks the allocator again
  for every triangle. A size that would wrap counts as running out.
- The headers' implementations compile as C++20, as `sr_backbuffer.h` says they may, and not as C
  alone.
- `sr_3d.h` compiles with `SR_3D_DEBUG_STRIPS`, `SR_3D_DEBUG_VERTICES` and `SR_3D_DEBUG_CLIP`.
- A Nuklear window that is still active when the mouse moves to another no longer takes the wheel
  from it.
- On macOS, an app gets the mouse's moves only over its own window and while it has the focus, and a
  pixel size too large for the screen no longer makes a window that overflows it.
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

[Unreleased]: https://github.com/m1k0s/sr_backbuffer/compare/v1.2.0...HEAD
[1.2.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v1.2.0
[1.1.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v1.1.0
[1.0.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v1.0.0
[0.9.0]: https://github.com/m1k0s/sr_backbuffer/releases/tag/v0.9.0
