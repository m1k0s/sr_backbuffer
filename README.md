# sr_backbuffer

An optimised software rasteriser that renders to an offscreen backbuffer.

Initialy put together to explore ESP32 devices coupled with fast DMA-capable displays
(e.g. LILYGO T-Display-S3-AMOLED) that make it possible to update the full framebuffer
of their SPI display at high fps.

The 2D API has been largely driven by enabling support for ![Nuklear](https://github.com/Immediate-Mode-UI/Nuklear)
although arbitrary interpolator triangle rasterisation is also supported.

![ESP32-backbuffer running on the T-Display-S3-AMOLED board](docs/backbuffer.webp)

## Platforms

The same library and test app run on four platforms:

- **ESP32-S3** (`platforms/esp32`): the primary target. PlatformIO + Arduino, with board
  environments `T-Display-S3`, `T-Display-S3-AMOLED-touch`, `-V1` and `-V2` (revisions of the
  T-Display-S3-AMOLED, built the same for now; V2, a newer layout, not yet tried),
  `Waveshare-S3-Touch-AMOLED-V1` and
  `Waveshare-S3-Touch-AMOLED-V2` (not yet tried on a board).
  `platformio.ini` is at the repo root, so open the root folder with
  [PlatformIO IDE](https://platformio.org/platformio-ide) & VSCode, or run
  `pio run -e T-Display-S3-AMOLED-touch` (add `-t upload` to flash).
- **macOS** (`platforms/macos`): a desktop harness for developing and checking the
  library, on AppKit alone. Xcode project plus `platforms/macos/build.sh [debug|release] [app]`
  and `run.sh`.
- **Linux** (`platforms/linux`): the same harness on X11 (Xlib, MIT-SHM and RENDER; Wayland
  desktops through XWayland). `platforms/linux/build.sh [debug|release] [app]` and `run.sh`, with
  `libx11-dev`, `libxext-dev` and, for scaling on the X server, `libxrender-dev`.
- **Windows** (`platforms/windows`): the same harness on Win32 and GDI.
  `platforms\windows\build.bat [debug|release] [app]` and `run.bat`, with Visual Studio's C++ build tools (the Build
  Tools will do) and the Windows SDK; it builds with clang-cl (the C++ Clang tools component), or
  with MSVC's cl when `CC=cl`.

## Versions

The library follows [semantic versioning](https://semver.org): `SR_BACKBUFFER_VERSION` in
`sr_backbuffer.h`, one version for it, `sr_3d.h` and `nuklear_backbuffer.h`. Before 1.0 a minor
version may break the API. The API includes the public structures' layout, but not the exact
pixels drawn, which a minor version may change.

## Layout

- `lib/backbuffer`: `sr_backbuffer.h`, the single-header rasteriser.
- `lib/nuklear`: Nuklear renderer on top of it.
- `lib/sr_3d`: `sr_3d.h`, a small 3D mesh pipeline on top of it.
- `apps/content`: the fonts and meshes the apps share, in the libraries' formats.
- `apps/demo`: the test app every platform builds (`app.cpp`) and its scenes.
- `apps/hello_2d_world`, `apps/hello_3d_world`: the least an app does with each library, in
  one file (`app.c`): start from them.
- `apps/orbit_camera`: a camera turned round a mesh by dragging, scrolling, pinching and keys,
  in one file (`app.c`).
- `apps/animation_viewer`: an animated character's clips, played, blended between, slowed,
  paused and stepped with two buttons or touch, in one file (`app.c`).
- `apps/animated_crate`: the animator on placements and a light: a crate that squashes, hops
  and spins when tapped, in one file (`app.c`).
- `platforms/common`: `app.h` and `platform.h`, the interface between an app and a platform.
- `platforms/<platform>`: each platform's entry point (`main_<platform>.*`), `config.h`,
  display driver and build files; `platforms/posix` has the clock and thread pool that
  macOS and Linux share (Windows has its own), and `platforms/desktop` what the three
  desktops share (the window's layout, the frame's pixel conversion, click counts).
- `tools/check`: the regression tests and coverage: what to do when a test fails is in its
  [README](tools/check/README.md).
- `external`: vendored Nuklear 4.13.4.

## Credits

- `apps/content/meshes/character_male_g.h`: character-male-g from
  [Mini Characters](https://kenney.nl/assets/mini-characters) 2.0 by Kenney
  ([www.kenney.nl](https://www.kenney.nl)), CC0 1.0
  ([licence](apps/content/meshes/kenney_mini_characters_license.txt)).
