# TODO

Suggestions from the polygon-raster work, by area. Each is tagged:

- **TODO**: still open.
- **DONE** (commit): done in that commit.
- **WONTDO**: decided against, with the reason.
- **DEPRECATED**: overtaken by something else, which is named.

Times are from a T-Display-S3-AMOLED unless stated.

## 1.0 (before the repository goes public)

The aim: a stable 1.0, then a public repository. Items elsewhere in this file that 1.0 needs are named here rather than repeated.

Legal and history:

- **TODO** Decide on a licence. Permissive: MIT, BSD-2-Clause, zlib (SDL's, common for game libraries) or Apache-2.0 (with a patent grant). Middle ground: MPL-2.0, file-level copyleft (changes to these files must be shared, but they can go into closed products), which suits single-header libraries. LGPL is awkward for a header compiled into a static embedded binary (its relinking clause); GPL-3.0 makes users' code open too and is often paired with a commercial licence. The fonts' and assets' licences (below) have to fit it.
- **TODO** Replace the Crash model (see the big items; drop the morph-targets item with it).
- **TODO** Clean the git history before publishing it: `src/crash.c` is in 13 commits, so deleting it isn't enough. Rewrite the history (`git filter-repo`) or publish a fresh, squashed repository. One commit (163c432) is authored with an employer address: check that nothing in the repository falls under an employment IP agreement; the rewrite can fix its author.
- **TODO** Audit the fonts' licences and credit them: their files carry no attribution. FreeMono, FreeSans and FreeSerif are GNU FreeFont (GPLv3 with a font exception, which may not cover bitmaps compiled into a program); Noto Sans is under the OFL, whose text has to ship with it; ProggyClean, Org_01 and Picopixel are permissive as far as is known; geebeeyay_8x8 and minogram_6x10 are of unknown origin. Credit them or replace the ones that don't fit the licence.
- **TODO** A third-party notices file: Nuklear (public domain or MIT, with this repository's local edits), the fonts, `lcd_rm67162.cpp` (based on LilyGO's driver from their T-Display-S3-AMOLED examples: MIT, Copyright (c) 2023 Xinyuan-LilyGO; `lcd_sh8601.cpp` was written for this repository in its style), the board definitions (`lilygo-t-display-s3.json` from an older version of PlatformIO's espressif32 platform, Apache 2.0, and the other two copies of it with their names changed). (`src/gear.xbm` and the macOS app's icon, a scaled-down `test_shapes`, are this repository's own.)

API (changes after 1.0 would break users):

- **TODO** Prefix `mesh_3d.h`'s public names (`camera_t`, `transform_t`, `color_t`, `light_t`, `mesh_t`, `material_t`, `vertex_t`, `render_mesh`, ...): they are generic enough to clash with users' code.
- **TODO** Have the exporter write designated initialisers: with positional ones every field added to `material_t` or `mesh_t` breaks every exported mesh (as texture wrapping did).
- **TODO** Settle the changes to existing structures first: the camera's world transform, `light_t` (colour, intensity, transform), culling and winding control, perspective correction at run time and how `sr_draw_image` offers bilinear sampling (see the 3D pipeline and shading sections). Additions that change no existing structure can wait.
- **TODO** Version macros, a changelog and release tags (semantic versioning).
- **TODO** Move `mesh_3d` into its own library (see build and tooling).

Platforms and builds:

- **DONE** Drop SDL on macOS: `platforms/macos`, AppKit in one Objective-C file (`main_macos.m`: `main()` runs the loop, taking AppKit's events, waiting for the view's display link with `SCREEN_VSYNC`; the window's view shows each frame as an `IOSurface`, converted from 565 unless the build is `SR_PIXEL_888`; `NSEvent` input). The Xcode project stays for the signing (renamed `backbuffer`). The clock and thread pool are `platforms/posix/platform_posix.c`, which the coverage driver builds too. Platforms pass input to the app (`app_input_key`, `_text`, `_mouse_move`, `_mouse_button`, `_scroll` in `platform.h`), which feeds Nuklear itself; `app_nuklear_context` is gone. A `CGImage` as the layer's contents was copied on every commit (2.6 ms a 1280x720 frame on an M3 Pro); an `IOSurface` isn't (27 us), so the conversion from 565 (0.3-0.45 ms) is what a present costs. Four surfaces, as with three the window server was still holding every free one at the start of 15% of uncapped frames. The Release app uncapped draws the default scenes at about 560 fps against SDL's 260-300, and 120 fps (the refresh) with vsync at 37% of a core. `SCREEN_VSYNC` stays: it's one wait. `external/SDL2-2.30.6` is gone.
- **DONE** macOS fixed-size resizing: the backbuffer keeps its size and is shown at the largest whole number of screen pixels per pixel that fits the window, centred with black bars (smoothly scaled down below one), so pixels stay square and even. `SCREEN_PIXEL_SIZE` (2 by default: a pixel per point on Retina) sizes the window at start, and View's Command-1 to 4 resize it; the window can shrink to half a screen pixel per pixel.
- **DONE** macOS follow-size resizing (`SCREEN_RESIZE_FOLLOW`): the backbuffer takes the window's size divided by the pixel size. `sr_display_resize(display, width, height)` (public: between frames, keeping `display->backbuffer`'s pointer, buffers growing to the larger of what's needed and twice what they had and kept, the scissor reset, a failed allocation leaving the display as it was), called by the platform before the next frame; `render()` sets its scissor every frame; the scenes that keep a z-buffer remake it when the size changes. Checked offscreen (ASan and UBSan, three pixel formats): frames drawn into a display resized between frames, whole-frame and banded with 37- and 64-row bands, growing, shrinking and shorter than a band, are identical to those of a display created at that size, and a failed allocation at each step leaves the display as it was. The coverage driver resizes displays too.
- **TODO** The platform interface as a base for other apps and for iOS and Android, as designed in the platform interface section below: `app.h` (configure, init with the display, frame, events, cleanup) apart from `platform.h`, the platform making the display, lifecycle and touch events, the test app's settings out of the platforms, screen metrics, files. Its order puts it before the Linux and Windows builds, which can then be written against it.
- **TODO** Linux and Windows builds, native as the macOS one is, so that the desktop builds need nothing beyond the operating system. Linux: Xlib directly (MIT-SHM for the blit), reusing libximage's code; Wayland desktops run it through XWayland. X11 has no vsync for a blit, so pace frames with a timer. Windows: Win32 directly (`StretchDIBits` scales and also takes 565 pixels, with `BI_BITFIELDS`). With `SR_PIXEL_888` (each pixel 0x00RRGGBB, the 32-bit layout both take: X11's TrueColor visuals and a 32-bit DIB), the backbuffer goes to the window as it is; the 565 formats need converting on X11 (Win32 takes 565). Win32 scales the image for high-DPI screens itself; on X11 draw at the window's size (or use XRender to scale). Linux builds `platforms/posix/platform_posix.c` (its `sem_t` branch is untried); Windows has its own on Win32 threads. Each turns its events into the `app_input_*` calls. Both build with plain scripts that run the compiler and linker over the files (`build.sh` with `cc`, `build.bat` with `cl`). An iOS layer could reuse most of `main_macos.m`'s view.
- **TODO** Portability for MSVC: wrappers for `__builtin_clz`, `__builtin_clzll`, `__builtin_ctz`, `__builtin_popcount` and `__builtin_bswap16`; and for `__attribute__` in `SR_HOT`, `SR_NOINLINE` and the `mesh_3d` inline shims.
- **TODO** Make every listed board work or drop it: `T-Display-S3` works; `Waveshare-S3-Touch-AMOLED-V1` works; `Waveshare-S3-Touch-AMOLED-V2` builds but hasn't been tried.
- **TODO** Check the ESP32 loop task's stack high-water mark (see the stack section).
- **TODO** Package the library for its users: a PlatformIO `library.json` (or Arduino `library.properties`), maybe an ESP-IDF component. Desktop users of single headers need nothing more.
- **TODO** Continuous integration (GitHub Actions): the three desktop builds and every board, running the tests below.

Tests, examples and documentation:

- **TODO** Automated regression tests: the frame-hash harness with committed golden hashes, run in CI next to the coverage tool. There are none today.
- **TODO** Cover the coverage gaps (see build and tooling), the guard-band clipping and the untouched z-segment shortcut first: they are features nothing exercises.
- **TODO** Minimal 2D and 3D examples, apart from the test app.
- **TODO** Publish the Doxygen documentation (GitHub Pages, say), `mesh_3d.h`'s included.
- **TODO** Update `README.md`: features, platforms, building, the licence and credits; and a screenshot that shows the 3D scene (the current one is a 4.4 MB animated WebP of the 2D scenes).
- **TODO** Copy the current `MeshExporter.cs` into the Unity project (see build and tooling).
- **TODO** Decide which working files to publish: `.zed/`, `CLAUDE.md`, `AGENTS.md` and this file (or turn it into a roadmap and GitHub issues). Add a `CONTRIBUTING.md`.

## Platform interface (design)

A design, not built yet (see the 1.0 item). The aim: the platform layers become a base for any app on the library, on a desktop, a board or a phone (iOS, Android), rather than the test app's harness. `sokol_app.h` arrived at much the same shape (a description of the app, then init, frame, event and cleanup callbacks), which is some evidence it holds up.

What's wrong with `platform.h` today, for that:

- The test app shows through. `app.cpp` includes the platform's `config.h` for `SCREEN_BORDER`; `platform.h` documents what the five buttons do in the test app; the Mac layer fixes the arrow keys and space as those buttons, the window's title and the View menu.
- There's no lifecycle. The display is made once, inside `app_setup`, at a size the platform picks; nothing says the app is going to the background, coming back, losing focus or short of memory, or that the platform wants to quit. On Android the window's surface is destroyed when the app goes to the background and made again (maybe another size) when it returns, and on iOS and Android the surface only exists some time after launch.
- Input is a desktop's: no touch, no way to show a phone's keyboard, no Escape, space, digits or function keys, and buttons are a second input path of their own (`platform_button_pressed`, polled).
- The app learns nothing about the screen beyond the backbuffer's size: not the scale, not the safe area (a phone's notch and rounded corners), not the orientation, which is fixed when the display is made.
- No files: assets are compiled in, and nothing can be read or saved at run time.
- The app can't ask the platform for anything: to quit, to show the keyboard.

### The end state

Two headers: `app.h`, what an app provides (the platform calls it), and `platform.h`, what a platform provides (the app calls it). Every call goes the same way on every platform, all on one thread (the platform's main or UI thread, or its frame thread on Android).

The app (`app.h`):

```c
// Called first, before anything else: the platform has filled in its defaults, the app
// changes what it wants. Nothing else of the platform's can be called yet.
void app_configure(app_config_t* config);

// Called once, with the app's display, which it keeps until app_cleanup: the platform makes it
// from the config. Its size can change between frames (APP_EVENT_RESIZED), and on a phone it
// can be made at a provisional size before the screen's surface exists (resized before the
// first frame).
void app_init(sr_display_t* display);

// Draw a frame and present it. Only called while the app is visible: not between
// APP_EVENT_SUSPENDED and APP_EVENT_RESUMED.
void app_frame(void);

// Everything else that happens, between frames, in order.
void app_event(const app_event_t* event);

// Called last; the display is destroyed after it returns.
void app_cleanup(void);

typedef struct
{
    const char* title;                  // the window's title (desktop)
    uint16_t width, height;             // the backbuffer's starting size (desktop; a board's and a phone's come from the screen)
    sr_display_rotation_t rotation;
    uint16_t band_rows;                 // 0: whole frame; otherwise banded (desktop, to try banding: a board's driver picks its own, as LCD_BAND_ROWS does)
    uint32_t pixel_size;                // screen pixels per backbuffer pixel (desktop, phone)
    app_resize_t resize;                // APP_RESIZE_FIXED or APP_RESIZE_FOLLOW (desktop); a phone's is FOLLOW
    bool vsync;
    sr_allocator_t allocator;           // for the display, and anything the platform allocates for the app
} app_config_t;
```

The events (`app_event_t`: a type and a union of what each carries, so that new types don't change any call):

- Lifecycle: `APP_EVENT_RESIZED` (the backbuffer's new size, and the screen's metrics), `APP_EVENT_SUSPENDED` (to the background, minimised, or the surface gone: no frames until RESUMED; save what must survive, as a phone may end the app without another call), `APP_EVENT_RESUMED`, `APP_EVENT_FOCUSED`, `APP_EVENT_UNFOCUSED` (release held keys), `APP_EVENT_LOW_MEMORY`, `APP_EVENT_QUIT_REQUESTED` (the window's close button, Command-Q; the app quits with `platform_quit`, or carries on).
- Keys: `APP_EVENT_KEY_DOWN` (with `repeat`), `APP_EVENT_KEY_UP`, `APP_EVENT_TEXT` (a code point, composed by the platform's input method). `app_key_t` grows to Escape, space, digits, F1 to F12, Alt/Option, and `APP_KEY_BUTTON_1` to `_4` for a board's buttons, which become key events like any other (the platform polls the pins and reports changes), so `platform_button_pressed` goes and the app keeps its own key state.
- Mouse: `APP_EVENT_MOUSE_MOVE`, `_DOWN`, `_UP` (button, click count), `APP_EVENT_SCROLL`.
- Touch: `APP_EVENT_TOUCH_BEGAN`, `_MOVED`, `_ENDED`, `_CANCELLED`, each with the touches that changed (an id per finger, kept while it's down, and its position).
- Every position is in backbuffer pixels.

The platform (`platform.h`), what it keeps and what it gains:

- Kept: `platform_micros`, `platform_millis`, `platform_log`, `platform_thread_count`, `platform_run_parallel`, `platform_clipboard_set`/`_get`. Gone: `platform_init`, `platform_display_create`, `platform_button_pressed` (the platform makes the display; buttons are keys).
- `platform_quit()`: ends the app after this frame (app_cleanup, then the process). Ignored on iOS, which doesn't let apps quit.
- `platform_text_input(bool on, int16_t x, int16_t y, uint16_t w, uint16_t h)`: shows or hides a phone's keyboard, keeping the text field (in backbuffer pixels) in sight; on a desktop it only turns `APP_EVENT_TEXT` on and off. An app calls it when a field gains or loses focus (Nuklear's `nk_edit_*` return `NK_EDIT_ACTIVATED` and `NK_EDIT_DEACTIVATED`).
- `platform_screen(app_screen_t* screen)`: the screen's metrics now (also in `APP_EVENT_RESIZED`): screen pixels per backbuffer pixel, the safe area (insets from each edge, in backbuffer pixels: zero on a desktop), and the orientation.
- `platform_file_read(app_files_t where, const char* name, sr_allocator_t allocator, uint32_t* size)` and `platform_file_write(where, name, data, size)`: whole files, `APP_FILES_RESOURCES` (read only: the app's bundle on macOS and iOS, its APK's assets on Android, the folder next to the program on Linux and Windows, a flash file system or nothing on a board) and `APP_FILES_DATA` (the app's own writable folder). Whole files work the same everywhere, APK assets included, which `fopen` doesn't.
- A 64-bit microsecond clock (`platform_micros` wraps every 71 minutes), so that timing code needn't care.

Each platform's `config.h` keeps only what is the platform's (a board's pins and panel, the Mac's starting pixel size if the app doesn't set one); `SCREEN_BORDER` and the buttons' meanings move into the test app.

### Usage, before and after

The test app today, and what the platform does:

```cpp
// platform (main_macos.m, main_esp32.cpp)
app_setup();                                    // calls platform_init, platform_display_create
for (;;) { pump events into app_input_*(); app_loop(); }
app_teardown();

// app.cpp
void app_setup(void)
{
    platform_init();
    display = platform_display_create(rotation, allocator);
    ...
}
void app_loop(void)
{
    if (platform_button_pressed(0)) ...         // polled, with its meaning documented in platform.h
    render();                                   // SCREEN_BORDER from the platform's config.h
}
void app_input_key(app_key_t key, bool down) { /* to Nuklear */ }
```

After:

```cpp
// platform: owns the order of calls; an app never calls them
app_configure(&config);
display = sr_display_create(... from config and the screen ...);
app_init(display);
// then, per platform: its own loop (macOS, a board), CADisplayLink (iOS), Choreographer (Android)
app_event(&event) ...;                          // between frames
app_frame();                                    // while visible
app_cleanup();
sr_display_destroy(display);

// app.cpp
#define APP_BORDER 4                            // the test app's own
void app_configure(app_config_t* config) { config->title = "Backbuffer"; config->rotation = sr_display_rotation_270; }
void app_init(sr_display_t* d) { display = d; ... }
void app_event(const app_event_t* e)
{
    switch (e->type)
    {
    case APP_EVENT_KEY_DOWN: case APP_EVENT_KEY_UP: keys[e->key.key] = e->type == APP_EVENT_KEY_DOWN; break;   // buttons too
    case APP_EVENT_SUSPENDED: save_state(); break;
    case APP_EVENT_QUIT_REQUESTED: platform_quit(); break;
    default: break;
    }
    nuklear_event(e);                           // what app_input_* do now
}
void app_frame(void) { update(); render(); }
```

### Per platform

- macOS: as now, with `main()` calling the app as above. RESIZED in follow mode (fixed mode never resizes the backbuffer), SUSPENDED when minimised, FOCUSED/UNFOCUSED from the window, QUIT_REQUESTED from the close button and Command-Q.
- A board: `setup()` configures, makes the display at the panel's size and calls `app_init`; `loop()` polls the buttons into key events, then calls `app_frame`. No lifecycle events.
- iOS: most of `main_macos.m`'s view carries over (the IOSurfaces and their conversion, follow-mode resizing); UIKit's app delegate supplies the lifecycle, `CADisplayLink` the frames, `UITouch` the touches, the safe area from `safeAreaInsets`. A shared Apple file for the view and display, with an AppKit and a UIKit file around it.
- Android: a `GameActivity` (or `NativeActivity`) app in C. The display's `send` locks the window's buffer (`ANativeWindow_lock`), which can be 565 (`WINDOW_FORMAT_RGB_565`) and so needs no conversion, copies the rows and posts it; frames come from `AChoreographer`; the window's creation and destruction are RESUMED and SUSPENDED (the display keeps its size, resized if the new window differs); touches from the input queue; files from `AAssetManager` and the app's files directory. The build: a Gradle project whose CMake or ndk-build runs over the same sources, kept to what the NDK needs.
- Linux and Windows: as their TODO item says, with these events and files.

### Order

1. Split `app.h` from `platform.h`; move `SCREEN_BORDER` and the buttons' meanings into the test app; `app_configure`/`app_init`/`app_frame`/`app_cleanup`, the platform making the display. No new features: macOS and the boards only.
2. `app_event` in place of `app_input_*` and `platform_button_pressed`, with the lifecycle events macOS has (resized, suspended, focus, quit requested) and `platform_quit`.
3. The wider key set, `platform_screen`, the 64-bit clock.
4. Files.
5. iOS, with touch and `platform_text_input`.
6. Android.

How it allocates: nothing per frame or per event (events are passed by pointer to the platform's own); the display and anything the platform allocates for the app come from the config's allocator; a file read allocates the file's size from the allocator it's given.

What becomes public: `app.h` (the five app functions, `app_config_t`, `app_event_t` and their enums) and the new `platform_*` functions. It replaces `app_setup`, `app_loop`, `app_teardown`, `app_input_*`, `platform_init`, `platform_display_create` and `platform_button_pressed`.

## Big items

- **DONE** (708b758, 1f750cf) Multithreading, in `mesh_3d` only: triangle lists are drawn in bands of rows on every core, binned at prepare time, with the same pixels for any number of bands or threads. `platform_run_parallel` is a thread pool on both platforms (a task on the ESP32's other core; a thread per core on SDL). A presented frame of `test_3d_scene` went from 37.41 to 26.78 ms on the ESP32 (37 fps); in the SDL app the scene went from 2.75 to 0.51 ms on an M3 Pro's 12 threads.
- **DONE** (6900610) Parallel prepare: triangle lists are per-mesh segments with scratch of their own, and `prepare_meshes` prepares them on every core, biggest first. On the ESP32 `test_3d_scene`'s prepare went from 6.22 to 4.80 ms on both cores (Crash is a big share of it, which limits the speed-up), well inside the 6.7 ms send; a presented frame from 26.21 to 25.69 ms. On the Mac the prepare is so short (20 us) that waking the threads costs more than it saves (25 us).
- **DONE** (6c44aef) Prepare a big mesh on several threads: a mesh that costs (positions plus strip vertices) more than all the other instances together, and at least twice `MESH_3D_SPLIT_COST` (512), is split into up to `MESH_3D_SPLIT_PARTS` (4) parts. One run of jobs transforms its positions and normals a range per part, each giving its bounds, which the calling thread combines; a second prepares its strips a range per part (cut at strip starts, across submeshes) into consecutive segments, so every band draws the same triangles in the same order and the pixels are identical. On the T-Display-S3-AMOLED `test_3d_teapot` at 240x160 on both cores went from 13.33 to 11.13 ms (its prepare on all threads 7.56 to 5.36 ms, presented 14.15 to 12.82 ms); on the Waveshare V1 (banded, 64-row bands, timed in the app as the perf suite stops on banded displays) from 20.71 to 18.18 ms a frame, at 480x320 from 26.41 to 23.96 ms. `test_3d_scene` isn't split (Crash is about half its prepare but not more than the rest, and splitting it cost 6% in a same-binary A/B) and is unchanged (24.93 ms presented on the T-Display, 33.59 ms a frame on the Waveshare). Single-thread prepares came out about 2% slower on the T-Display, within what code layout moves them between builds.
- **DONE** (d5bcbb1) Compute the gradients at prepare time: `prepare_mesh` sets each triangle up (`sr_set_up_triangle`: sorted vertices and gradients, in the room its three vertices took), once per triangle instead of once per band it crosses and off the draw; degenerate triangles are dropped there. On the ESP32 a presented frame of `test_3d_scene` on both cores went from 25.69 to 24.72 ms; the prepare on both cores from 4.80 to 5.56 ms, still hidden by the send (present + prepare 7.12 → 7.14 ms). With the gradients no longer worked out again in each band, 4 bands per thread now draw as fast as 2 (23.20 ms) and 8 lose less (24.03 against 25.20 ms). `sr_interpolate_triangle` called directly is 0.14 us slower per triangle (about 2%), as its clip tests and plane rasteriser are now functions it shares with `sr_interpolate_set_up_triangle`.
- **TODO** (optional) Tune bands per thread per platform: two per thread was best on the ESP32, four at 720p on the Mac (48 bands: 0.54 against 0.57 ms with 24). With the gradients set up once and the floor merged, four per thread is now best on the ESP32 (22.45 against 22.89 ms with two, unpresented).
- **TODO** SIMD, ideally through compiler intrinsics. The ESP32-S3 has 128-bit SIMD instructions (its PIE extension, the `EE.*` instructions used by esp-dsp and esp-nn). As far as I know there are no standard compiler intrinsics for them, only assembly or those libraries' kernels; this needs checking. About nothing for `test_3d_scene`: its texture fetches are gathers, and the clears it could have sped up are gone.
- **TODO** Simple particles
- **TODO** Simple animations
- **TODO** Crash Bandicoot for PS1 was using morph targets; find them if possible
- **TODO** Replace the Crash model with something that is not copyrighted!

## Polygon rasterisation (ideas from libximage)

- **DONE** (77ce539) Rasterise a whole polygon in one pass with an active edge table (`sr_interpolate_polygon`), instead of splitting it into triangles: concave and self-intersecting polygons, even-odd fill, the triangles' top-left fill rule and per-scanline clipping.
- **DONE** (77ce539) Edges carry no attributes: attributes are planar, so a span's start values come from the attribute plane (a row base plus x times da/dx).
- **DONE** (77ce539) Assert the planar-attributes precondition (allowing for rounding).
- **DONE** (77ce539, cff4d01) Trim the polygon code's stack: byte-sized edge indices, a small edge table for up to 8 corners and a full one above that, `sr_fill_polygon` building edges straight from its `int16_t` coordinates.
- **WONTDO** Clip polygons against the scissor by inserting vertices into the ring (libximage's `clip_bound`): rounding the new vertices moves the edges, which brings back the double-drawn and missing pixels that 5021505 fixed. Per-scanline clipping already does the same job.
- **DONE** (610b241) Interpolate triangle attributes on their plane (`SR_TRIANGLE_RASTERIZER` 1, the default). Option 2, triangles through `sr_interpolate_polygon`, is slower for small triangles.
- **DONE** (cff4d01) `sr_fill_polygon` and `sr_fill_arc` through the edge table, replacing Darel Rex Finley's fill (arcs 55% faster, 16-gons about 40%).
- **DONE** (2120541) Scaled `sr_draw_image` as one quad. `sr_fill_rect_multi_color` is one quad when its colours are planar.
- **WONTDO** Rounded rects and ellipses as polygons: the existing span code is faster and matches the outlines `sr_draw_rect_rounded`/`sr_draw_circle` draw.
- **DONE** (99b131a) `sr_fill_rect_rounded`: draw each corner row as one span instead of three, writing each pixel once (it wrote some up to 4 times). 96x64 with radius 12 went from 92.69 to 82.44 us on the ESP32 (a plain rect is 80.55 us), `test_shapes` from 1259 to 1154 us.
- **DONE** (7e56a93) `sr_fill_circle` wrote some pixels more than once (up to 3 times): the two centre rows at even heights, and the first region's last row when the second region reached it too. Each is now written once; a 64x64 circle went from 58.74 to 57.11 us on the ESP32.
- **DONE** (065929f) Near-plane clipping in `mesh_3d.h`, after libximage's `clip_bound_3d`: triangles are clipped in view space, before projection, against the near plane and a guard band 2^16 pixels out (the side planes only where projected coordinates would stop fitting: inside it the per-scanline scissor clipping is exact and cheaper), with new vertices interpolated from an edge's inside vertex to its outside one, so shared edges stay shared. No far plane. Meshes with nothing outside the planes take a copy of the triangle loop without the checks: with them in it, `3d geometry facing away` was 7.7% slower on the ESP32, though none of its triangles reached them; now it is 0.8%. A clipped triangle costs about 47 us there. `test_3d_scene`'s floor now runs under the camera (6 triangles clipped every frame, out of sight) and the camera can go down to 0.5 units. The prepare on one core went from 7.37 to 7.90 ms (0.28 ms of it clipping, the rest the floor's extra row and its clipping checks), still hidden by the send on both cores; a presented frame on both cores from 24.58 to 24.77 ms.

## Stack (ESP32 loop task, 8 KB)

- **TODO** Check the real high-water mark on the board (`uxTaskGetStackHighWaterMark`), with the Nuklear demo showing. The compile-time estimate for the deepest chain (a Nuklear arc through `sr_fill_polygon`) is about 3 KB.
- **TODO** If that's too tight: `SET_LOOP_TASK_STACK_SIZE(16 * 1024)` in `main_esp32.cpp`, or `-DSR_MAX_POLY_CORNERS=32` (about 1.5 KB less, coarser arcs).

## Nuklear

The renderer (`lib/nuklear/nuklear_backbuffer.c`) draws Nuklear's command buffer with `sr_backbuffer` calls. Timings are for the heavier demo (`-DINCLUDE_MAIN -DINCLUDE_CANVAS -DINCLUDE_OVERVIEW`); the ESP32 builds the calculator alone by default.

- **DONE** (f544bf5) Thick strokes: `NK_BACKBUFFER_RENDERER` 1, the default, builds strokes thicker than a pixel from filled shapes with `sr_interpolate_polygon` at subpixel precision, in 32-bit fixed point, and draws nothing for a colour with alpha 0. Renderer 0 is the renderer as it was, instruction for instruction. Ported from 205a146 and 01c5902 (from the deleted `code-review-fixes` branch), rewritten for the top-left fill rule. A frame of the demo goes from 9.57 to 9.93 ms with renderer 1; on the Waveshare V1 (banded, presented) from 15.54 to 16.42 ms. `test_nuklear_strokes` (every outline at 1 to 6 px) goes from 2.07 to 6.91 ms; it was 11.9 ms with the 64-bit maths and 10.9 ms with 32-bit maths, before joints, curves and bands were cut into fewer pieces.
- **DONE** (f544bf5) The UI stays opaque: `NK_BACKBUFFER_BLEND` (0 by default) blends partly transparent plain filled rects. On the ESP32 a blended pixel costs about 14 times an opaque one, and with the app's translucent window backgrounds it made a frame of the demo 4 times as slow.
- **DONE** (f544bf5) Scenes that check the renderer (`tests_nuklear_backend.c`): `test_nuklear_strokes` and `test_nuklear_scissor`. The perf suite times the demo (its command counts, its build, drawn directly and in 64-row bands) and `test_nuklear_strokes`, and only those on a banded display. After each result it shows the pass and the result's name on the screen. `DISPLAY_ROTATION` in `app.cpp` turns the display (0 for portrait on the T-Display, giving the demo's windows more height).
- **WONTDO** A renderer that draws Nuklear's vertex output (`nk_convert`, `NK_INCLUDE_VERTEX_BUFFER_OUTPUT`) as triangles, possibly on several threads through a triangle list. Converting the demo alone took 8.4 ms with anti-aliasing off (2,800 vertices, 1,576 triangles, 77 draw commands) and 10.8 ms with it on, more than renderer 0's whole render (about 7.2 ms after the 2.4 ms build), before rasterising anything.
- **TODO** (optional) Blend more than plain filled rects under `NK_BACKBUFFER_BLEND`: rounded rects, circles, triangles and polygons are drawn opaque. Only worth it if blending gets much cheaper on the ESP32.
- **TODO** (optional) A filled polygon with more than `SR_MAX_POLY_CORNERS` points is drawn as its outline (`sr_interpolate_polygon` has the same limit). Fill it in pieces, e.g. a fan when it is convex, or let the fill take more corners.

## Integer widths

Locals and loop counters are 32-bit; 8- and 16-bit types are for storage and the draw calls' screen coordinates (see `AGENTS.md`, Conventions).

- **DONE** (0fe5796) Locals and loop counters 32-bit everywhere, the remaining plain `int`s fixed-width; frames identical. On the T-Display 38 perf results faster, 46 within 0.3%, 9 up to 0.9% slower.
- **DONE** (fcbd609) The lit scanline's clamped colour: spans that never go below 0 clamp only the upper bound, which gave its loop back the register it needed for a zero-overhead loop. `test_3d_teapot` 480x320 on two threads -3.5%, `test_3d_scene` -1 to -2%.
- **DONE** (500320c) 32-bit scanline callback (`x`, `y`, `width`, `n`), `sr_attributes_step*` and `sr_pack_aa_pixel_blend`; `sr_scissor_contains` internal; the shapes' row helpers, blits, clip helpers and glyph helpers 32-bit behind the public `int16_t` calls (`_clip`/`_noclip`). Filled triangles and polygons 3-5% faster, 3D unchanged. `mesh_3d`'s `interpolate_scanline_material` keeps `int16_t` span bounds: GCC's zero-overhead loops need them.
- **DONE** (b7cb082) Bring these commits in with the Nuklear backend work. The rule was applied to the Nuklear code before the merge (f544bf5), and the only conflict was `AGENTS.md`'s types bullet, now one bullet.
- **TODO** (optional) Time 500320c on the Waveshare V1 once the whole perf suite runs on banded displays (only its Nuklear part does, since f544bf5).
- **TODO** (optional) Assert the range where fixed-point values become `int16_t` coordinates: `sr_compute_arc_polygon`'s points (`cx + radius * cos`) and `sr_draw_curve`'s, which rely on the caller's values to stay within 16 bits.
- **TODO** (optional) Try `fcbd609`'s shift-then-clamp in the library-wide `sr_pack_pixel_fixed` (clamping to the channel's own range after the shift, so the limits are immediates), timed on the device.
- **TODO** (optional) `interpolate_scanline_zrgb_no_depth`'s unclamped loop lost its zero-overhead loop in fcbd609 (17 instructions a pixel against 15); no timed scene uses such a material.
- **TODO** (optional) A script in `tools/` that lists the hot scanlines' zero-overhead loops and loop bodies from `firmware.elf` (as was done by hand for these commits), so that a change that loses one shows before it is timed. GCC's choices swing with small changes to the surrounding code, so it is a pointer to what to time, not a verdict.

## Build and tooling

- **DONE** (9b303bc) `platform_micros` and `platform_log` for timing and logging on either platform.
- **DONE** (1d3ee49) Heavier test scenes under `TESTS_STRESS`.
- **DONE** (6a2f318) `test_polygons` scene.
- **DONE** (a662aba) Stop the Arduino framework's `-Os` overriding the project's `-O2` (`build_unflags`).
- **DONE** (eaab75b) Ignore clangd's `.cache` folders.
- **DONE** (be12288) `SR_UNUSED(var)` instead of `(void)var;`, which some compilers generated code for.
- **DONE** (8d285ef) Measure test coverage of `sr_backbuffer.h` and `mesh_3d.h`: `tools/coverage/coverage.sh`, clang's source-based coverage (`-fprofile-instr-generate -fcoverage-mapping`) on a host driver that runs every scene in `tests.h` (at 24 angles and 11 pans, then in three more scissors: a small one, one a pixel high and an empty one), `test_3d_scene` in 1, 3 and 8 bands on threads, the Nuklear demo with the mouse moved and clicked and the perf suite. Six builds: SDL's settings, the ESP32's (`SR_PIXEL_565_SWAP16`, no perspective correction), `SR_PIXEL_888`, `SR_TRIANGLE_RASTERIZER` 0 and 2 and the profiler's (`MESH_3D_PROFILE`, `MESH_3D_PROFILE_COUNTERS`). Together they run 87% of the lines of `sr_backbuffer.h` (115 of its 127 functions) and 94% of `mesh_3d.h` (91 of 103). Most of the rest is unused API (`sr_pack_pixel_argb`, `sr_unpack_pixel_argb`, `sr_attributes_step1`/`2`/`5`/`7`/`8` and `sr_attributes_step`, `transform_rotate_z`, `z_buffer_destroy`), deliberately disabled code (the bilinear sampler), allocation failures, precondition failures (non-planar polygons, singular matrices) and `sr_display_wait`'s callback, which only the ESP32's display has. What no scene reaches but should is in the next item.
- **TODO** Cover what the coverage measurement found nothing draws: anti-aliased lines the scissor clips (`sr_scissor_clip_line` never runs); polygons with more than 8 corners (`sr_interpolate_polygon_large`); circles and rounded rects of radius 0 and two branches of `sr_draw_circle`'s second region; text with characters the font lacks; image scaling that clamps (`sr_image_scanline_clamp`); materials that test depth without writing it or write it without testing it (8 of the 16 mesh scanline functions never run, among them the shortcut for untouched z segments); a triangle list that grows past its first block of segments; gradients too steep to fit (`sr_gradients_initialize`'s degenerate returns); and meshes far enough off-screen to reach the guard band, which nothing clips against yet, or to take `project_coordinate`'s division.
- **TODO** Move `mesh_3d` into its own directory under `lib/`: it has become a substantial single-header renderer in its own right.
- **DONE** `T-Display-S3` works: `lcd_st7789.cpp`, an ST7789 driver on ESP-IDF's `esp_lcd` I80 panel IO (8-bit parallel), whole-frame, sent asynchronously by DMA in 6.9 ms at 16 MHz (20 MHz lost a byte every few seconds, 40 MHz didn't work at all).
- **DONE** `Waveshare-S3-Touch-AMOLED` renders, banded: band pixmaps (`sr_pixmap_create_band`) and banded displays, with `LCD_BAND_ROWS` in `lcd_display.c` and the CO5300 driver sending bands by queued DMA. The 3D scene runs at about 30 fps on the original board (SH8601 panel), with 64-row bands and QSPI at 80 MHz (26 fps with 32-row bands at 40 MHz), timed with the first version, in which the app drew each band itself.
- **DONE** Record and replay: a banded display (`sr_display_create_banded`) has a backbuffer that records, which the app draws a frame into once, as into any backbuffer, and `sr_display_present` replays a band at a time (the recording functions are internal; `sr_backbuffer_band_rows` and `sr_backbuffer_is_recording` are what other code needs); `sr_draw_callback` records a caller's function, as `draw_triangle_list` and `render_mesh` do. Replaces the first version's band loop in the app (`sr_display_begin_band`, `sr_display_present_band`, `draw_triangle_list_rows`, `nk_backbuffer_render_band`). Recorded frames replayed a band at a time, or whole, are identical to frames drawn straight into a pixmap (an offscreen harness: the 3D scene on threads, every 2D primitive and every test scene, 1 to 367 rows a band, three pixel formats, all three triangle rasterizers, both text forms, ASan and UBSan), and the 3D scene draws correctly on the Waveshare board, a frame of it at the starting view in 32.7 ms (prepare 5.3, recording 0.2, replaying 25.7, setting up and waiting on the bands' sends 1.4), against the first version's 33.6 (5.3, drawing 26.4, sends 1.8).
- **DONE** Triangle lists prepared against a recording backbuffer split each of its bands into their own bands (`triangle_list_create`'s `bands` each), aligned with them, so the app passes two bands per thread on every display instead of working the count out from the display's band height. Timed in one binary, switching every 64 frames (Waveshare, starting view): the old 13 bands not aligned 32.86 ms a frame (replay 25.76), aligned with a band per thread 32.78 (25.54), with two 32.61 (25.36). Working out each band's region per triangle cost the prepare 0.28 ms, so the bands' first rows go in a table once per frame. Builds of different code differ by up to 0.6 ms in the replay alone (where code falls in the instruction cache), so compare layouts in one binary.
- **DONE** The 2D test scenes (and the app's overlays) lay themselves out from the backbuffer's size, not the scissor, which only clips: they draw the same frame banded as whole (the offscreen harness, every scene at 1 to 367 rows a band, three pixel formats). Scenes anchored to a corner now sit 6 pixels from the screen's edge, partly under a border wider than that (the ESP32's 16), which still clips them; pan to see it. `test_rect_multi_color` took its y from the scissor's x.
- **TODO** Banding: the perf suite draws into the display's backbuffer, which records on a banded display, so there it runs only its Nuklear part, presented (f544bf5); time recording, and replaying and sending per band, there. Timed in the app for now (Waveshare, a frame of the 3D scene): 40 MHz and 32-row bands 38.6 ms (prepare 5.3, drawing 28.4, sends 4.8); 64 rows 35.7; 112 rows 36.4; 80 MHz and 32 rows 37.0; 80 MHz and 64 rows 33.6 (prepare 5.3, drawing 26.4, sends 1.8).
- **TODO** (optional) Banding: set the panel's window once per frame and stream every band into it (memory write continue), instead of three commands per band: about 260 us a band of the remaining 1.8 ms. A banded frame can't hide the prepare behind the send (the cores draw during every send), so the prepare's 5.3 ms is the other cost the T-Display doesn't pay.
- **TODO** Try `Waveshare-S3-Touch-AMOLED-V2` on a V2 board (CO5300, CST820) when one arrives: the same driver at `LCD_X_OFFSET` 16, as Waveshare's ESP-IDF colour bar example drives it. If the panel stays dark, try resetting it through the TCA9554 expander as Waveshare's Arduino examples do (see AGENTS.md), on V2 only; check 80 MHz QSPI holds, and time the 3D scene against V1. Then consider one env for both revisions, probing I2C for the CST820 (0x15) or FT3168 (0x38) at start-up, as Waveshare's ESP-IDF examples do.
- **TODO** (optional) Banding: skip the bands that haven't changed (a hash of each band's calls, compared with the last frame's; images changed in place need a version), drawing and sending nothing for them, as LVGL's dirty areas do, for UIs that mostly stand still. A display with a whole frame buffer could record too, for this alone.
- **TODO** (optional) Recording: work done once when recording rather than in every band a call crosses: drop calls an opaque one covers a whole band of (a clear under the 3D scene); set triangles up (`sr_set_up_triangle`) and sort polygon edges; clip lines to the scissor; turn big solid circles, rounded rects and arcs into spans. A recording in internal RAM rather than PSRAM, where there's room (a banded board has).
- **DONE** One display model: `sr_display_create(width, height, band_rows, pixel_allocator, destroy, send, wait, allocator)` for whole-frame and banded displays alike, the library owning the backbuffer and band pixmaps, the display only sending rects of pixels (LVGL's `flush_cb`), with the rule that `send` returns once what was sent before has gone. Replaces `present`, `sr_display_create_banded`, `begin_band`/`present_band`; band pixmaps are internal. The SDL display is banded with `SCREEN_BAND_ROWS` (in its `config.h`, or the build flags), so record and replay run in the app off the board.
- **TODO** (optional) A completion signal for `send` (`sr_display_send_done`, as LVGL's `lv_disp_flush_ready`, from the DMA interrupt), if a driver ever can't make `send` wait for what it sent before.
- **DONE** (f14d190) `SCREEN_VSYNC` in the SDL config: 0 presents uncapped (and then uses OpenGL). The SDL app then draws a presented frame of `test_3d_scene` in 1.99 ms on 12 threads, against the 8.3 ms refresh.
- **DEPRECATED** Find out why SDL's Metal renderer still paces presents to the refresh with vsync off in the app (a `.app` bundle), when a bare test binary's run uncapped at about 3 ms. SDL is to go (see 1.0).
- **TODO** (optional) Async present on the desktop: with vsync off, SDL's present (1.4 ms, `SDL_RenderPresent` on the main thread) was most of the Mac's 2 ms frame. On macOS a present is now the conversion from 565 (0.3-0.45 ms, which threads could share or `SR_PIXEL_888` skips) and a 27 us commit, so this only matters on Linux and Windows: a frame can be presented while the workers draw the next one's bands, easily from another thread on Win32 and X11.
- **DONE** (497729d) Each generated mesh file is one accessor, `const mesh_t* <file name>_mesh(void)`, which the exporter writes whole; callers draw it with `render_mesh` or `prepare_mesh`.
- **TODO** Copy `mesh_3d_unity_exporter/MeshExporter.cs` into the Unity project: it now writes `depth_mode` and `texture_blend`, and the whole accessor function.
- **DONE** (13c43bf) Merge `polygon-raster` into `master` (a fast-forward) and push `master` to `origin`.

## Performance suite and profiler

- **DONE** (3374b1c) Performance suite (`TEST_PERF`, `tests_perf.c`).
- **DONE** (78cf163) Staged 3D profiling (`MESH_3D_PROFILE`): stop `render_mesh` after a stage, time each stage by difference.
- **DONE** (4121908) Time `test_3d_scene` in the suite, with its stage breakdown.
- **DONE** (5c28768) Rasteriser micro-benchmarks: cost per triangle and per row, by attribute count.
- **DONE** (c7b1b0a) Count the lazy z-buffer's work.
- **DONE** (7f1b7e9) Name the counts for what they count ("write pixels", "written") and count pixels per scanline function.
- **DONE** (3d5dda1) Split the counters from the stages (`MESH_3D_PROFILE_COUNTERS`), reset per frame, with a do-nothing scanline function for the rasterize stage.
- **DONE** (71f4776) Draw the counters over the app's frame, one per line.
- **DEPRECATED** On-screen per-frame timings under `MESH_3D_PROFILE_VISUAL`: the overlay shows counters only; see the next item.
- **TODO** Per-frame timings on screen, from stack-frame based collection with Sean Barrett's iperf.
- **DONE** (516eccc) More counters: small (at most 4×4 pixels) and big (at least 50×50) triangles drawn (by their bounding box on screen, after clipping; `MESH_3D_PROFILE_SMALL_TRIANGLE`, `MESH_3D_PROFILE_BIG_TRIANGLE`) and lit vertices. `test_3d_scene` draws 76 small and 60 big of its 580 front-facing triangles; 875 of its 1,185 vertices are lit; `test_3d` 81 small and 2 big of 449. Materials have no specular lighting yet, so there are no specular vertices to count.
- **TODO** (optional) Time each scanline function separately (the profiler would draw one kind at a time).
- **TODO** (optional) Counters in `sr_backbuffer.h`, under a switch of its own: calls and pixels per low-level writer (horizontal and vertical spans, single pixels, AA lines, the rasteriser's scanlines, blits, `sr_clear`). The `mesh_3d.h` counters only see `render_mesh`, so 2D shapes, lines, images, text and Nuklear go uncounted.

## 2D rasteriser speed

- **DONE** (4686366) 1:1 bitmap blits a source byte at a time: `-O2` had turned the Duff's-device loops into jumps with the mask on the stack (483 → 256 µs).
- **DONE** (b43c706) Divide the triangle gradients by one reciprocal of the area instead of two 64-bit divisions per attribute (the divisions turned out to cost only about 60 cycles each).
- **DONE** (5084ec6) Hot rasteriser code in IRAM on the T-Display-S3-AMOLED (`SR_HOT_SECTION`, about 3 KB). The flag is set for that board only, the only one it was tried on.
- **TODO** (optional) Hot rasteriser code in IRAM on the T-Display-S3 too (`-DSR_HOT_SECTION=\".iram1.sr_hot\"` in its env): its 109 KB frame buffer leaves about 156 KB of internal RAM free, so it has room the AMOLED board barely has. Untried; time it with the perf suite against the build without it.
- **WONTDO** More code in IRAM, such as the unlit test-only scanline: about 13 KB crashed the board at boot (it shares internal RAM with the 257 KB frame buffer), for about 1% each time.
- **WONTDO** Specialise `sr_interpolate_dda_pair` for each attribute count: the extra 4.5 KB of code made small triangles 11–33% slower.
- **DONE** (f3bfb5c) Step the edges in locals (field by field: a struct copy is a `memcpy` call under ESP-IDF) and pass over the attributes once per row (19% less per row with 6 attributes).
- **TODO** (optional) Triangle setup. Done: a 32-bit reciprocal of the area (83239b4, below) and the gradients worked out once per triangle at prepare time (d5bcbb1), which also sorts the vertices and drops degenerate triangles there. A lit, textured triangle (6 attributes) one row tall went from 2,087 cycles to 927 to draw on the ESP32. What is left in the draw, measured with the cycle counter per draw of a set-up triangle (0, 3 and 6 attributes): the clip tests 68–79 cycles; the handedness and copying the gradients 42, 132 or 134; the three edges' setup 211–231; the plane row 2, 112 or 175; then the rows. In `test_3d_scene` (583 triangles drawn 766 times in 4 bands, on one thread) that is 2.67 of 28.7 ms: clip tests 0.78 ms, handedness and gradients 0.68, edges 0.81, plane rows 0.41; the rows take 25.8 ms. Much of it is the first touch of each triangle's data in PSRAM: there the clip tests and the gradient copy cost up to three times what they do on one triangle drawn over and over. Each option saves little on its own. The edges could be set up at prepare time too, for 84 more bytes a triangle (at most about 0.4 ms of a frame on both cores). The plane rasteriser could read the gradients where they are rather than copy them. The prepare could work out which triangles need no clip tests in their bands. The prepare's own setup (`sr_set_up_triangle`) takes about 4 us a triangle, 2.4 ms of the prepare on one core, hidden by the send.
- **WONTDO** Divide the gradients with 32-bit multiplies (Moller-Granlund's 2-by-1 division with a normalised reciprocal): exact, but only 0.05 ms in `test_3d_scene`. The cycle counts above show the divisions are most of the per-attribute cost, so it was this implementation that didn't save much (spills, a generic 64-bit shift), not the idea.
- **DONE** (83239b4) Divide the gradients by a 32-bit reciprocal of the area, rounded up: two 32 x 32-bit products instead of an exact division, never below the exact gradient and at most 1/4096 above, and the same pixels in every scene. A lit textured triangle's setup went from 9.07 to 7.43 us; a presented frame of `test_3d_scene` on both cores from 26.78 to 26.21 ms. (Rounded down, exact gradients came out 1/4096 low and broke `test_large_gradients`' checker; correcting with the remainder gave back half the gain.)

## 3D pipeline

- **DONE** (9d680ec) Model transforms (`transform_t`: translate, rotate, scale, multiply, invert) and a camera that owns its view. `render_mesh` takes the model transform; the light is in world space. Normals go through the inverse transpose. The transform code is written out without loops, with the reciprocal square root in place of `isqrt64`.
- **WONTDO** Make `normal_matrix` public: its normalising is internal to `render_mesh`. `transform_invert` is public instead.
- **WONTDO** Cache the modelview with dirty flags: computing it costs a few dozen multiplies per mesh against nine per position and normal. It would need a scene graph to live in.
- **DONE** (dfb0723) Pan Crash with the other meshes in `test_3d`.
- **DONE** (1284c91) Light uniformly scaled meshes in model space. Skip normals for meshes whose materials are all `MESH_3D_TEXTURE_REPLACE`.
- **TODO** Combined view-projection matrix: it would save two multiplies per vertex in `project_coordinate`. Under 0.1 ms in `test_3d_scene`; needs measuring.
- **TODO** (optional) Cheaper vertex assembly. Lighting is per vertex already (Gouraud); this is about its cost. Measured with the cycle counter on the ESP32, `test_3d_scene`'s prepare (one band, one thread, about 8.4 ms with the counters) spends 0.72 ms assembling 1,185 vertices (146 cycles each), 0.46 ms of it lighting the 875 lit ones (`shade`, 125 cycles each). The rest of it: the transform loop 2.18 ms, setting triangles up and binning them (`emit_triangle`) 2.61 ms, the back-face test 0.65 ms (1,363 triangles, 114 cycles each) and the normals' setup 0.31 ms. A vertex is assembled once per strip that uses it: 449 of the 1,185 are repeats (736 distinct vertices; 552 of the lit ones are distinct, 503 distinct normal and colour pairs). Assembling each vertex once would save about 0.27 ms on one core; working out N.L once per normal would save less. On both cores the prepare is hidden by the send, so neither shows in a frame. It would need each vertex to be known as the same one across strips: the strips hold `vertex_t` by value, so a mesh format with a vertex array and strips of indices into it (an exporter change), or a cache keyed by the vertex's indices.
- **DONE** (f66ebd1, cae94fe, 52b1ce2) Async present: `sr_display_present` returns while the RM67162 driver sends the frame (`sr_display_wait` before drawing again), and `render_mesh` is split into a geometry stage (`prepare_mesh`, into a `triangle_list_t`) and a raster stage (`draw_triangle_list`), so `test_3d_scene` is prepared during the send. A presented frame of the scene went from about 41.2 to 37.30 ms (26.8 fps). Preparing costs 6.0 ms, 2 ms more than inline, for copying each triangle's vertices into the list; it fits inside the 6.7 ms send.
- **WONTDO** Keep each assembled vertex once in a triangle list, with three indices per triangle: since d5bcbb1 the list holds triangles set up at prepare time (their top vertex, the other two's positions and the gradients), which take as much room as three vertices; keeping vertices instead would set triangles up again in the draw. It wouldn't have removed the repeated assembly either: that happens before anything is stored (see cheaper vertex assembly).
- **TODO** Store the camera's world transform, so that it can be moved around easily. Compute the view (its inverse) on demand, cached until the transform changes.
- **TODO** Camera controls.
- **TODO** Touch and mouse input, to spin the camera around (the desktop's mouse; the Waveshare board's touch screen).
- **TODO** Revisit `light_t`: give it a transform (its direction from that) and a colour and intensity (`color` is reserved but unused; the light is white).
- **TODO** Culling control: back faces only for now. Add front and none, plus clockwise winding as well as counter-clockwise (M3G's `PolygonMode` has culling and winding settings).
- **TODO** (optional) Cheaper clipping: a clipped triangle costs about 47 us on the ESP32, mostly 64-bit divisions (the interpolation fraction and the projection of each new vertex) and struct copies through `memcpy`. A 32-bit reciprocal for the fraction (as triangle setup has) and copying the vertices field by field would help a scene that clips many.
- **TODO** Subdivide large triangles near the camera in affine builds, as the PS1 did: with the camera low over `test_3d_scene`'s floor the affine texture warps badly, where a triangle's depth runs from the near plane to several units.
- **TODO** Turn perspective correction on and off at run time, per material or per mesh (as OpenGL's `GL_PERSPECTIVE_CORRECTION_HINT` or M3G's quality hints), orthogonal to `MESH_3D_PERSPECTIVE_CORRECTION`: the define says whether it is supported at all; a low-end platform built without it ignores the request. Affine texturing warps badly on triangles close to the camera, where depth varies most (see the near-plane clipping).
- **TODO** Shading modes other than Gouraud: flat (one colour per triangle, also cheaper), Blinn-Phong or Phong (per pixel, expensive here). M3G's `PolygonMode` has flat and smooth shading.
- **TODO** Is it worth supporting 3D sprites, for billboards (as M3G's `Sprite3D`)?

## Z-buffer

- **DONE** (40bd740) 16-bit z-buffer (`depth_t`), cleared with `memset` (the clear halved: 14.7 → 7.35 ms).
- **DONE** (6db143c) Per-material depth test and write switches, after M3G's `CompositingMode`.
- **WONTDO** Bias each frame's depths so that no clear is needed (like rotating `setDepthRange` slices): it costs a bit of precision per halving of the clear rate, too much at 16 bits.
- **DEPRECATED** Clear only each mesh's screen bounds: replaced by the lazy clear.
- **DEPRECATED** A backdrop drawn first with depth test off and write on, to stand in for the clear: replaced by the lazy clear.
- **DONE** (f24d2f9) Lazy clear by row segment (a 32-bit mask per row, a bit per 32-pixel segment). Test-only materials treat untouched segments as far.
- **WONTDO** 16-pixel segments: about 16% less cleared, but 1.7 ms slower in `test_3d_scene` (64-bit masks, more split spans and `memset` calls).
- **WONTDO** Two depths per 32-bit access: slower (the depth stage went from 11.3 to 13.8 ms). The cost is cache-line fills from PSRAM, not loads and stores.
- **WONTDO** 8-bit depth: about 0.25 units of resolution at z = 4 and 4.5 units at z = 17, so the scene's objects would z-fight.
- **WONTDO** Quarter-size z-buffer (half width, half height): holes and halos at every depth edge inside a 2×2 block.
- **TODO** (optional) Per-material depth offset, after M3G's `setDepthOffset(factor, units)`, for decals and coplanar surfaces.
- **TODO** (optional) Draw less into the z-buffer: the bushes are the largest depth writer among the foreground objects. 0.5–1 ms.
- **TODO** (scene-specific) Draw the convex crates and pillars back to front with no depth, as the PS1 did (it had no z-buffer), keeping depth for Crash and the bushes: 2–4 ms in `test_3d_scene`, but only for scenes laid out for it.
- **TODO** A 1-bit coverage mask (16 KB): draw the foreground first and have the floor and walls skip the pixels it covered. About 29,000 background pixels a frame are shaded and then covered, and the floor and walls overlap by about 7,500. 0.5–1 ms now that unlit pixels cost about 10 cycles (1.5–3 ms was the estimate before that).

## Shading

- **DONE** (6db143c) Plain counted loops instead of Duff's device in the mesh scanlines, so the per-pixel helpers stay inlined.
- **DONE** (fff41ba) Read the texture's fields once per span. Modulate without dividing by 255 (shading 24% faster).
- **DONE** (9e1d1aa) `MESH_3D_TEXTURE_REPLACE`: the texel as it is, unlit, with three attributes instead of six.
- **DONE** (8382730) Unlit texture spans with u and v taken to texels once per span and stepped in registers, unclamped when both ends of the span are inside the texture (`test_3d_scene` 42.77 → 38.14 ms).
- **WONTDO** Power-of-two textures for speed: a shift instead of the multiply by the pitch saves nothing on the Xtensa, whose shifts by a variable amount need the shift amount register set first; the 32-bit multiply is as cheap. Nor would masking every pixel to wrap (two more instructions a pixel). Only a repeated axis needs a power of two (see wrapping).
- **DONE** (ff636a1) Texture wrapping as well as clamping: `material_t::texture_wrap` (`MESH_3D_TEXTURE_REPEAT_U`/`_V`, a power-of-two size along a repeated axis) and `mesh_t::texcoords0_scale` for coordinates past 1. A repeated axis's start is folded into the first tile, so a span inside one tile takes the unclamped path; a span whose u alone leaves its tile masks u (one more instruction a pixel); anything else takes the clamped path, which wraps per pixel. `test_3d_scene`'s floor draws each row's run of cells of the same band as one quad (its 240 triangles become 108: a frame's front-facing triangles go from 707 to 575 and its spans from 9,705 to 8,336), and the sand no longer shows the mirroring. A presented frame on both cores went from 24.72 to 24.57 ms (36.29 from 37.04 ms on one core), and the prepare on both cores from 5.56 to 5.10 ms; `test_3d` is about 0.4% slower (the clamped path's check for wrapping). The TODO estimate of 0.5–1.5 ms was too high: merging spans with the clamped path made the frame 1.65 ms slower, which the masked loop more than won back, but the prepare it saves was already hidden by the send.
- **TODO** Work out how best to expose bilinear sampling. `sr_interpolate_scanline_UV_pixmap_bilinear` exists, but only behind an `if (false)` path in `sr_draw_image`.
- **DONE** (c094906) Faster lit pixels: attributes stepped in registers, no clamping when a span's colour and texels stay in range, a 32-bit range check and the per-pixel helpers forced inline (`test_3d_scene` 37.04 → 34.39 ms, `test_3d` 19.44 → 17.67 ms).

## `test_3d_scene`

- **DONE** (e608cfa) A full-screen third-person scene: sand floor, temple walls and pillars from stretched cubes, crates, bushes, Crash.
- **DEPRECATED** The floor and walls testing depth without writing it, drawn last (50b99cd): replaced by drawing them first with no depth (a36c444).
- **DONE** (b6c0987) Bake the floor and wall lighting into their textures: a texture per wall direction, four brightness bands for the floor (68.5 → 48.3 ms).
- **DONE** (a36c444) Draw the floor and walls first with no depth; keep the bushes inside the room (48.3 → 43.3 ms).
- **DONE** (1caa4b9) The scene owns its sky: quads above the walls instead of a full-screen fill. The room is closed (full-width back wall, floor and sky tucked under the walls) and the camera limited, so every pixel is drawn (38.14 → 37.04 ms).
- **DONE** (191ecf9) The app's per-frame clear is a line in the scene list, commented out when `test_3d_scene` runs alone (1.23 ms).
- **DONE** (52b1ce2) Reach 25 fps (40 ms a frame) before merging: a presented frame of `test_3d_scene` is 37.30 ms (26.8 fps).
- **DONE** (0891a79) Restore the app's scene list, which e608cfa had altered by mistake.
- **DONE** (1f750cf) Reach 30 fps: a presented frame of `test_3d_scene` is 26.78 ms (37 fps) on both cores.
- **TODO** Animate the camera in the scene.
