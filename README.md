# sr_backbuffer

A fixed-point software rasteriser for small screens, in a few single-header C libraries: 2D
drawing and text, a 3D mesh renderer with animation, and a backend for the
[Nuklear](https://github.com/Immediate-Mode-UI/Nuklear) UI library. It was written for ESP32-S3
boards with fast DMA-capable panels, such as the LILYGO T-Display-S3-AMOLED, which can send a
whole frame to the screen at a high frame rate. The same code runs on macOS, Linux and Windows,
where most of it is developed and tested.

![Procedural Worlds flying over the sea to a rocky, green coast, at the T-Display-S3-AMOLED's
536x240](docs/landscape.webp)

`procedural_worlds` makes this landscape up as it draws it, with `sr_backbuffer.h`'s 2D polygons
alone and no depth buffer.

![The pack viewer: an arena of trees, columns and a gate, with its trophy selected, under windows
that list the pack and the scene's hierarchy and edit the trophy's placement](docs/pack_viewer.png)

`pack_viewer` shows the scenes, meshes and animations in an asset pack. The scene is drawn by
`sr_3d.h`, and the windows are Nuklear's.

![3D: a character among crates and plants in a dungeon, Alien March 3D, teapots and a character
under coloured lights, and a fire with smoke, a fountain, a burst and a comet made of
particles](docs/screenshots.png)

![2D: the landscape and the plain of blocks of Procedural Worlds, Alien March, and antialiased
circles, ellipses, sectors, arcs and rounded rects](docs/screenshots_2d.png)

The current release is 1.1.0. Its API is stable: see [Versions](#versions).

## What's here

The repository holds three kinds of thing: the libraries, apps that use them and the platforms
the apps run on.

| Part | Where | What it is |
|---|---|---|
| **sr_backbuffer.h** | `lib/backbuffer/` | The rasteriser: backbuffers, 2D drawing, text, images, triangles with interpolated attributes, and displays that send frames whole or a band of rows at a time. |
| **sr_3d.h** | `lib/sr_3d/` | Meshes, materials and lighting, a camera, a z-buffer, animated meshes and an animator, drawn on several threads. Needs `sr_backbuffer.h` alone. |
| **sr_3d_scene.h** | `lib/sr_3d_scene/` | A scene graph: worlds that prefabs are instantiated into, whose nodes are animated and picked, and that are drawn in one call, sorted by layer and distance. Needs `sr_backbuffer.h` and `sr_3d.h`. |
| **sr_assets.h** | `lib/sr_assets/` | Asset packs: textures, sprites, materials, meshes, animation clips, fonts, prefabs and scenes in one file, read in place. Needs `sr_backbuffer.h`, `sr_3d.h` and `sr_3d_scene.h`. |
| **nuklear_backbuffer.h** | `lib/nuklear/` | Draws a Nuklear context's commands with `sr_backbuffer.h`. |
| **sr_esp32.h** | `platforms/esp32/lib/sr_esp32/` | For ESP-IDF projects: a display on any `esp_lcd` panel, a thread on the second core, allocators for each kind of RAM and packs of files read in place from flash. |
| **sr_esp32_board.h** | `platforms/esp32/lib/sr_esp32_board/` | For ESP-IDF projects: starts one of the boards below that our apps run on, with a display on its panel, and reads its buttons, touch screen, motion sensor and power. |
| **Apps** | `apps/` | The test app and small examples. Each runs unchanged on every platform. |
| **Content** | `apps/content/` | Fonts and meshes in the libraries' formats, generated, shared by the apps. An app's own meshes are in its `meshes/`. |
| **Platforms** | `platforms/` | The window or panel, input and threads behind each app, one folder per platform. |
| **Tools** | `tools/` | The desktops' build program, regression tests and coverage, the font and asset converters, and CI and board scripts. |

The libraries depend on nothing but the C standard library and allocate only through an
allocator you pass them. The platforms and apps are there to develop and show the libraries:
to use the libraries elsewhere, you need only `lib/`.

## Try it

Each desktop builds with its own compiler and a plain script, with no other build system. The
first argument is `debug` or `release` (release by default), the second an app's folder in
`apps/` (the test app, `demo`, by default):

```bash
platforms/macos/run.sh release hello_3d_world
```

| Platform | Needs | Build, or build and run |
|---|---|---|
| macOS | Xcode's Command Line Tools (`xcode-select --install`) | `platforms/macos/build.sh`, `run.sh` |
| Linux (X11; Wayland through XWayland) | a C compiler, `libx11-dev` and `libxext-dev`; `libxrender-dev` to scale on the X server, `libxi-dev` for a trackpad's pinch | `platforms/linux/build.sh`, `run.sh` |
| Windows | Visual Studio's C++ build tools with the Clang tools, and the Windows SDK (`CC=cl` builds with cl) | `platforms\windows\build.bat`, `run.bat` |
| ESP32-S3 | [PlatformIO](https://platformio.org) | `pio run -e <env>`, with `-t upload` to flash |

On a desktop the arrow keys and space stand in for a board's buttons, and the mouse for touch.

### The apps

Start with the hello worlds: each is one short file that shows the least an app does.

| App | What it shows |
|---|---|
| `hello_2d_world` | A dial and a line of text: drawing with `sr_backbuffer.h`. |
| `hello_3d_world` | A lit, turning mesh: drawing with `sr_3d.h`. |
| `hello_platform` | What a platform gives an app and tells it, as text: events, the clock, the screen, threads, memory and the clipboard. |
| `orbit_camera` | A camera turned round a mesh by dragging, scrolling, pinching and keys. |
| `animation_viewer` | An animated character's clips, played, blended, slowed, paused and stepped. |
| `animated_crate` | The animator on placements and a light: a crate that squashes, hops and spins when tapped. |
| `particle_fountain` | `sr_3d.h`'s particles: a fountain of sparks that changes colour and sways, and a burst of them when you tap. |
| `alien_march` | A fixed shooter in the arcade classics' manner: 1-bit sprites, shields that wear away, buttons or touch. |
| `alien_march_3d` | The same game in 3D: low-poly figures animated by key frames, shields that crumble in stages, on a floor seen from behind the cannon. |
| `ruin_dash` | A one-button runner: the animated character jumps, slides and kicks through a Kenney forest past archers, picking up relics. |
| `procedural_worlds` | Two endless worlds made up as they are drawn, a fractal landscape with a sea and a plain of blocks: recursive subdivision with culling and level of detail, painted back to front without a depth buffer, flown through. |
| `scene_raid` | A game loop over a scene graph, `sr_3d_scene.h`, exported from Unity: an arena whose gates open, soldiers after its trophy to tap, and the weapons they drop. |
| `pack_viewer` | A viewer of asset packs, for the desktops: a pack's scenes, prefabs, meshes and animations, with Nuklear windows to inspect and edit what is shown. |
| `demo` | The test app: every 2D and 3D scene, and Nuklear's demo with `-DTEST_NUKLEAR=1`. |

![Ruin Dash playing itself at the Waveshare ESP32-S3-Touch-AMOLED-1.8's 368x448: a jump over
water, a slide under a beam and relics picked up on a winding path](docs/ruin_dash.webp)

You can record a clip like this one on a desktop. Build an app with `-DREPORT_SNAPSHOT=1` and start
it with `--record FILE`, as described in
[docs/scripting.md](docs/scripting.md#screenshots-and-videos-without-a-script). For the clip above,
Ruin Dash was built with `-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SHOW_FPS=0` as well.

![Nuklear's demo: its overview with charts, a canvas of shapes, a node editor, a calculator and a
window of widgets](docs/nuklear_demo.png)

This is Nuklear's own demo, drawn by `nuklear_backbuffer.h`. Build `demo` with
`-DTEST_NUKLEAR_ALONE=1` to run it without the test scenes behind it.

### ESP32 boards

`platformio.ini`, at the root, has an env per board. Open the root folder in VS Code with
[PlatformIO IDE](https://platformio.org/platformio-ide), or run `pio run -e <env>`.
`SR_APP=<app>` builds another app.

| Env | Board | Status |
|---|---|---|
| `T-Display-S3` | LILYGO T-Display-S3 (ST7789) | works |
| `T-Display-S3-AMOLED-touch` | LILYGO T-Display-S3-AMOLED with touch (RM67162) | works; the reference for timings |
| `T-Display-S3-AMOLED` | LILYGO T-Display-S3-AMOLED without touch, V1 and V2 | works on V1; V2 not yet tried |
| `Waveshare-S3-Touch-AMOLED` | Waveshare ESP32-S3-Touch-AMOLED-1.8, V1 (SH8601) and V2 (CO5300) | works |

![Ruin Dash playing itself on a T-Display-S3-AMOLED with touch, filmed beside a ruler in millimetres:
relics picked up, a slide under a beam, a jump over water and a target kicked
over](docs/ruin_dash_board.webp)

This is Ruin Dash on the 1.91-inch panel of a T-Display-S3-AMOLED with touch. The game draws between
about 25 and 40 frames a second here.

![A USB power meter that reads 5.045 V, 0.0926 A and 0.467 W](docs/ruin_dash_power.webp)

The board and its panel take about 0.47 W from USB while the game runs, as the meter it was plugged
into shows.

## Using the libraries

In an ESP-IDF project, [add the repository as a component](#with-esp-idf), and in a PlatformIO one
[as a library](#with-platformio). Anywhere else, copy the headers you need from `lib/` into your
project. Include them the same way everywhere, and in exactly one C or C++20 file define the
implementation first:

```c
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define SR_3D_IMPLEMENTATION    // if you use sr_3d.h
#include "sr_3d.h"
#define SR_ASSETS_IMPLEMENTATION    // if you use sr_assets.h
#include "sr_assets.h"
```

The headers build without warnings with `-Wall`. With `-Wextra`, build the file that defines the
implementations with `-Wno-unused-parameter -Wno-missing-field-initializers
-Wno-implicit-fallthrough`. In C++, build every file that passes optional arguments by name with
`-Wno-missing-field-initializers`: the compiler counts the arguments you leave out as missing.

A display is a backbuffer the size of the screen and the functions that send it there. Each
frame waits for the last one to be sent, draws and presents:

```c
sr_display_wait(display);
sr_backbuffer_t* backbuffer = display->backbuffer;
sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, 40, 40, 100, 100, sr_pack_pixel(60, 120, 160));
sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, 6, "Hello!", 40, 170, 0, 0, font, SR_PIXEL_WHITE);
sr_display_present(display);
```

`sr_display_create()` takes your screen's send and wait functions. `platforms/` has them for
each platform here: an ESP32 panel's DMA, an AppKit view, an X11 window and a GDI one.

### With ESP-IDF

The repository is a component for ESP-IDF 5.5 and later. Name it in your project's
`main/idf_component.yml`:

```yaml
dependencies:
  sr_backbuffer:
    git: https://github.com/m1k0s/sr_backbuffer.git
```

A line under `git` with a release's tag, such as `version: v1.2.0`, keeps the project on that
release. The first release that has the component is the one after 1.1.0.

`sr_esp32_display_create()` makes a display on any panel that you drive with ESP-IDF's `esp_lcd`,
whether its driver is ESP-IDF's own or comes from the component registry:

```c
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "sr_esp32.h"

// The panel's IO and the panel, started with esp_lcd, and its size.
sr_display_t* display = sr_esp32_display_create(io, panel, 320, 170);
for (uint32_t frame = 1; ; ++frame)
{
    sr_display_wait(display);
    sr_clear(display->backbuffer, SR_PIXEL_BLACK);
    sr_fill_circle(display->backbuffer, SR_CLIP_CHECKED_NONE, 100, 60, 50, 50, SR_PIXEL_YELLOW);
    sr_display_present(display);
    // ESP-IDF's idle task must run now and then, or its watchdog complains.
    if (frame % 30 == 0) { vTaskDelay(1); }
}
```

It draws a band of rows while it sends the one before, so a frame needn't fit in RAM, and 3D is
drawn on both cores of a chip that has two. [`examples/esp_lcd_panel/`](examples/esp_lcd_panel) is a
whole project, for a LilyGO T-Display-S3 or an ST7789 on SPI.

On LilyGO's T-Display-S3 and T-Display-S3-AMOLED (with touch or without) and on Waveshare's
ESP32-S3-Touch-AMOLED-1.8, `sr_esp32_board_display_create()` starts the panel as well:

```c
#include "sr_esp32_board.h"

sr_display_t* display = sr_esp32_board_display_create(&sr_esp32_board_lilygo_t_display_s3_amoled, sr_display_rotation_90);
```

The display can then be turned, dimmed and switched off. `sr_esp32_board_read_buttons()`,
`sr_esp32_board_read_touch()`, `sr_esp32_board_read_motion()` and `sr_esp32_board_read_power()` read
what else the board has. `sr_esp32_board_start_serial()` starts the serial port that the board is
flashed through, for bytes to and from a computer. Only the drivers of the board that you name are
linked.
[`examples/board_touch/`](examples/board_touch) is a whole project, which draws where the screen is
touched.

To run a program without a board, name `sr_esp32_board_qemu`, which is Espressif's emulator of the
ESP32-S3 with a window for the panel. `idf.py qemu --graphics` builds the project and runs it there,
once ESP-IDF's `idf_tools.py install qemu-xtensa` has installed the emulator.

`sr_esp32_resources_open()` opens a pack of files in a flash partition, and
`sr_esp32_resources_find()` gives a file's bytes, which are read in place and take no RAM. To make the
pack from a folder and flash it with the program, name a data partition of your partition table and the
folder in your component's `CMakeLists.txt`, after `idf_component_register()`:

```cmake
sr_backbuffer_create_resources_image(resources ../resources)
```

[`examples/resources/`](examples/resources) is a whole project, which draws a mesh from a file.

Both headers have been run on the ESP32-S3 alone, and they can still change: they are a preview in the
first release that has them.

Include the other headers and the fonts that you use, such as `sr_3d.h` and
`noto_sans_regular_8pt_7b.h`. The component compiles their implementations, so don't define any
`*_IMPLEMENTATION`. It doesn't have the Nuklear renderer.

`idf.py menuconfig` has the component's settings, under Component config > sr_backbuffer:

- **The pixel format** is `SR_PIXEL_RGB565_SWAPPED` or `SR_PIXEL_RGB565`, for the library and your
  program alike.
- **The hot drawing code** runs from internal RAM, of which it takes up to 10 KB.
- **The library is compiled with `-O2`**, whatever your project's optimisation level is.

Set the headers' other switches in the project's `CMakeLists.txt`, between its `include()` and its
`project()`. A `#define` in your own code doesn't reach the library's files.

```cmake
idf_build_set_property(COMPILE_DEFINITIONS "SR_DITHER=0" APPEND)
```

ESP-IDF's own defaults are not the fastest. In `menuconfig`, raise the processor's speed, which is
160 MHz where an ESP32-S3 can run at 240, and turn off assertions. Drawing 3D meshes adds about
800 KB to a program, so choose a partition table with more room for it than the default's 1 MB. It
also takes 3 KB of stack or more, so give `app_main()`'s task more than the default's 3.5 KB, such as
8 KB.

### With PlatformIO

Add the repository to your env in `platformio.ini`:

```ini
[env:my_board]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.312-1/platform-espressif32.zip
board = lilygo-t-display-s3
framework = arduino
lib_deps = https://github.com/m1k0s/sr_backbuffer.git
lib_archive = yes
build_flags =
    -DSR_PIXEL_RGB565_SWAPPED
    -DSR_HOT_SECTION=\".iram1.sr_hot\"
```

To stay on one release, put its tag after the URL, as in `sr_backbuffer.git#v1.2.0`. The first
release that is a PlatformIO library is the one after 1.1.0.

- **The platform** must have ESP-IDF 5.5 or later, as pioarduino's above does, which needs PlatformIO
  6.2 or later. The Arduino core of PlatformIO's own `espressif32` has an older one.
- **The framework** is `arduino` or `espidf`.
- **`lib_archive = yes`** links only the files that your program uses. Without it, this platform links
  the drivers of every board in `sr_esp32_board.h`, and ESP-IDF's I2C and ADC drivers with them.
- **The pixel format** is `SR_PIXEL_RGB565_SWAPPED`, which is also the default, or `SR_PIXEL_RGB565`.
- **`SR_HOT_SECTION`** is optional. It runs the hot drawing code from internal RAM, which is faster
  and takes up to 10 KB.

Set the headers' other switches in `build_flags` too, as a `#define` in your own code doesn't reach
the library's files. The library is always compiled with `-O2`.

For a pack of files that `sr_esp32_resources_open()` opens, name a data partition of your partition table
and a folder in the project. Every upload then writes the pack if it has changed:

```ini
board_build.partitions = partitions.csv
custom_sr_backbuffer_resources = resources resources
```

The headers are then used as in an ESP-IDF project, from `setup()` and `loop()` or from an
`app_main()` of your own. If the program needs PSRAM, use `setup()` and `loop()`, in a C++ file: Arduino
adds it to the heap before it calls them. With your own `app_main()` it isn't in the heap, and calling
Arduino's `initArduino()` there doesn't link. The package compiles the implementations, so don't define
any `*_IMPLEMENTATION`. It doesn't have the Nuklear renderer. The projects in [`examples/`](examples)
each have a `platformio.ini`.

A project for a computer (`platform = native`) can use the package as well, without
`sr_esp32.h` and `sr_esp32_board.h`. There, the pixel format can also be `SR_PIXEL_XRGB8888`.

### Drawing without a screen

A display is only for sending frames to a screen. To render headless, into an image file, a
texture or a test, wrap your own pixels in a pixmap and draw into it, `sr_3d.h` included. The
pixmap can be a region of a larger buffer, such as a view in a frame or a thumbnail in an
atlas: point it at the region's top-left pixel and set its `pitch` to the larger buffer's row in
bytes. Drawing is clipped to the region, so it never touches the pixels around it.

```c
static sr_pixel_t frame[1080][1920];  // in the build's pixel format
// A 320x240 view at column 200, row 100 of the frame.
sr_backbuffer_t* view = sr_pixmap_create(320, 240, (uint8_t*)&frame[100][200], allocator, allocator);
view->pitch = 1920 * sizeof(sr_pixel_t);   // the frame's row, in bytes
sr_clear(view, SR_PIXEL_BLACK);
sr_fill_circle(view, SR_CLIP_CHECKED_NONE, 100, 60, 120, 120, SR_PIXEL_YELLOW);
sr_backbuffer_destroy(view);          // frees the pixmap, not the pixels
```

For the adventurous, nothing has to be allocated at all. A pixmap is a plain struct, so it can
live on the stack, with nothing to destroy:

```c
// A 64x64 thumbnail at column 0, row 0 of the frame.
sr_backbuffer_t thumbnail = { .buffer = (uint8_t*)&frame[0][0], .width = 64, .height = 64,
                              .pitch = 1920 * sizeof(sr_pixel_t),
                              .type = sr_backbuffer_type_pixmap };
sr_scissor_reset(&thumbnail);         // the scissor: the whole pixmap
sr_clear(&thumbnail, SR_PIXEL_BLACK);
```

The pitch is at most 32767 bytes, so the larger buffer is at most 16383 pixels wide in 565 and
8191 in 888.

The pixel format is set when compiling (`SR_PIXEL_XRGB8888`, `SR_PIXEL_RGB565` or
`SR_PIXEL_RGB565_SWAPPED`, the default), so pick the one your buffer uses.

The API is documented in the [wiki](https://github.com/m1k0s/sr_backbuffer/wiki), which is
generated from the comments in the headers. The top of each header describes what it offers and
how to set it up, and its configuration macros (the pixel format, fixed-point options, debug
builds) come next, with their defaults. [`apps/hello_2d_world/app.c`](apps/hello_2d_world/app.c)
and [`apps/hello_3d_world/app.c`](apps/hello_3d_world/app.c) are complete examples. Doxygen
builds the docs as HTML from `lib/backbuffer/backbuffer.dox`:
`cd lib/backbuffer && doxygen backbuffer.dox`.

### Profiling

The libraries and platforms have probes around the stages of a frame, and an app can add its own.
A board or a desktop app can record a few seconds of them as a timeline of every thread, which opens
in [Perfetto](https://ui.perfetto.dev), and a build can count them:
[docs/profiling.md](docs/profiling.md) says how. A desktop app can also show them live in
[Tracy](https://github.com/wolfpld/tracy) ([docs/live_profiling.md](docs/live_profiling.md)).

### Scripting

You can write a script that presses keys, touches the screen or moves the mouse in an app, on a
desktop or on a board. Use one to take a screenshot at a particular moment, to repeat the steps that
cause a bug, or to reach the part of an app that you want to profile. See
[docs/scripting.md](docs/scripting.md) for the commands.

### Writing an app

To have an app run on every platform here, put it in a folder of `apps/` and implement
`platforms/common/app.h`: `app_configure()`, `app_init()`, `app_frame()`, `app_event()` and
`app_cleanup()`. `platforms/common/platform.h` is what the platform gives it back: time,
logging, the screen's safe insets, the clipboard and a thread pool. An app never includes a
platform's own headers. A `sources.txt` beside the app names files it builds from elsewhere.

## How it works

A few choices run through the whole code and explain much of it:

- **Fixed point.** Coordinates, maths and shading are 20.12 fixed point (`sr_fixed_t`), with
  sine and cosine from tables. There is no floating point in the drawing and no libm.
- **Pixels.** RGB565 by default, byte-swapped for SPI panels (`SR_PIXEL_RGB565_SWAPPED`), or plain
  565 or 888, chosen at build time.
- **Memory.** Everything comes from a caller's allocator, and nothing is allocated while a
  frame is drawn.
- **Banding.** A screen whose frame doesn't fit in RAM can be drawn a band of rows at a time.
  The calls are recorded and replayed for each band, so an app draws the same way either way.
- **Overlap.** Sending a frame can overlap drawing the next one, and 3D meshes are prepared and
  drawn on several threads.

## Repository layout

```
lib/
  backbuffer/        sr_backbuffer.h, and backbuffer.dox for the docs
  sr_3d/             sr_3d.h
  sr_3d_scene/       sr_3d_scene.h
  sr_assets/         sr_assets.h
  nuklear/           nuklear_backbuffer.h and .c
apps/
  content/           fonts/ and meshes/: generated single headers
  shared/            the libraries' and fonts' implementation files, which the apps, the ESP-IDF
                     component and the PlatformIO package build from
  demo/              the test app, its scenes (tests*.c) and the performance suite (tests_perf.c)
  hello_2d_world/    and the other examples, one app.c each
  */resources/       files an app ships, such as its asset packs (.srpack)
examples/            projects that use the component or the PlatformIO package
platforms/
  common/            app.h and platform.h: the interface between an app and a platform
  desktop/           what macOS, Linux and Windows share
  posix/             the clock, memory and file calls macOS and Linux share
  macos/ linux/ windows/ esp32/
                     each platform's entry point, config.h, display driver and build files
tools/
  build/             build.c, the program the desktops' build scripts run
  check/             regression tests, coverage and the ESP32 code checks
  fonts/             make_fonts.py, which generates apps/content/fonts
  assets/            M3G to sr_3d.h headers, and make_pack.py for asset packs
  ci/                the maintainers' local CI server
external/            Nuklear 4.13.4, with small local edits
unity_exporter/      the Unity package that writes the meshes in apps/*/meshes and asset packs, with a live view and C# bindings
```

## Testing

The regression tests draw every scene in many configurations (each pixel format, the ESP32's
settings, banded and resized displays) and compare a hash of each frame with the ones in
`tools/check/golden/`:

```bash
tools/check/regression.sh
```

The hashes are the same with clang, gcc, clang-cl and cl. When a change alters the pixels,
`regression.sh --compare` shows what changed, and [tools/check/README.md](tools/check/README.md)
says what to do next. `tools/verify.sh` (`tools\verify.bat` on Windows) runs everything a
commit has to pass on this machine: every build in debug and release, with warnings as errors,
and the tests. On every pull request, GitHub builds the apps for macOS, Linux, Windows and the
ESP32, and runs the tests on Linux, under the sanitizers too, and on Windows
(`.github/workflows/build.yml`). On a push to `master` it builds and tests on Linux alone.

## Contributing

For now, pull requests come from collaborators, and anyone can open an issue.
[CONTRIBUTING.md](CONTRIBUTING.md) says how to report a problem, how to suggest a change and
what a change has to pass, and [AI_POLICY.md](AI_POLICY.md) how AI tools may be used.

## Versions

The libraries share one version, `SR_BACKBUFFER_VERSION` in `sr_backbuffer.h`, and follow
[semantic versioning](https://semver.org). Use the headers of one release together. For every 1.x
release:

- **Code** written for an earlier 1.x release compiles with it. A minor version may add a field at
  the end of a public structure, where 0 means what the structure did without the field, so zero the
  fields that you don't set. It doesn't reorder or remove fields.
- **Asset packs** that an earlier 1.x release wrote load with it. A pack with something newer in it
  may not load with an older release.
- **Pixels** may change in a minor version, as may the sizes of structures.
- **The Unity package** (`unity_exporter/`) has the library's version. Its C# API is new, and may
  still change in a minor version.

[CHANGELOG.md](CHANGELOG.md) lists what changed, and what code for 0.9.0 has to change.

## Licence and credits

The zlib licence ([LICENSE](LICENSE)). Each library file carries it at its end, for copies that
travel alone. A product built with the library needn't credit it, though a mention is appreciated.

The fonts, some meshes, Nuklear and parts of the ESP32 platform layer are other people's work, under
their own licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists them and what a product
that includes them has to carry.

`SR_ARGS` (`sr_backbuffer.h`), optional arguments by name through a variadic macro, is the idea of
Vjekoslav Krajačić ([@vkrajacic](https://x.com/vkrajacic) on X).
