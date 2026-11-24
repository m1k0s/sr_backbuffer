# Platform interface (design)

A design, not built yet (see the 1.0 item in `TODO.md`). The aim: the platform layers become a base for any app on the library, on a desktop, a board or a phone (iOS, Android), rather than the test app's harness. `sokol_app.h` arrived at much the same shape (a description of the app, then init, frame, event and cleanup callbacks), which is some evidence it holds up.

What's wrong with `platform.h` today, for that:

- The test app shows through. `app.cpp` includes the platform's `config.h` for `SCREEN_BORDER`; `platform.h` documents what the five buttons do in the test app; the Mac layer fixes the arrow keys and space as those buttons, the window's title and the View menu.
- There's no lifecycle. The display is made once, inside `app_setup`, at a size the platform picks; nothing says the app is going to the background, coming back, losing focus or short of memory, or that the platform wants to quit. On Android the window's surface is destroyed when the app goes to the background and made again (maybe another size) when it returns, and on iOS and Android the surface only exists some time after launch.
- Input is a desktop's: no touch, no way to show a phone's keyboard, no Escape, space, digits or function keys, and buttons are a second input path of their own (`platform_button_pressed`, polled).
- The app learns nothing about the screen beyond the backbuffer's size: not the scale, not the safe area (a phone's notch and rounded corners), not the orientation, which is fixed when the display is made.
- No files: assets are compiled in, and nothing can be read or saved at run time.
- The app can't ask the platform for anything: to quit, to show the keyboard.

## The end state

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
- Touch: `APP_EVENT_TOUCH_DOWN`, `_MOVE`, `_UP`, `_CANCEL`, an event per finger (numbered 0 to `APP_TOUCH_COUNT` - 1, the lowest free when it touched, kept while it's down) with its position. Built ahead of iOS, for the boards' touch screens, as an event per finger (as SDL3's are) rather than one with every finger that changed: an event keeps a fixed size, and has the mouse's shape. iOS's touches and Android's pointers map onto it, the platform numbering their fingers.
- Every position is in backbuffer pixels.

The platform (`platform.h`), what it keeps and what it gains:

- Kept: `platform_micros`, `platform_millis`, `platform_log`, `platform_thread_count`, `platform_run_parallel`, `platform_clipboard_set`/`_get`. Gone: `platform_init`, `platform_display_create`, `platform_button_pressed` (the platform makes the display; buttons are keys).
- `platform_quit()`: ends the app after this frame (app_cleanup, then the process). Ignored on iOS, which doesn't let apps quit.
- `platform_text_input(bool on, int16_t x, int16_t y, uint16_t w, uint16_t h)`: shows or hides a phone's keyboard, keeping the text field (in backbuffer pixels) in sight; on a desktop it only turns `APP_EVENT_TEXT` on and off. An app calls it when a field gains or loses focus (Nuklear's `nk_edit_*` return `NK_EDIT_ACTIVATED` and `NK_EDIT_DEACTIVATED`).
- `platform_screen(app_screen_t* screen)`: the screen's metrics now (also in `APP_EVENT_RESIZED`): screen pixels per backbuffer pixel, the safe area (insets from each edge, in backbuffer pixels: zero on a desktop), and the orientation.
- `platform_file_read(app_files_t where, const char* name, sr_allocator_t allocator, uint32_t* size)` and `platform_file_write(where, name, data, size)`: whole files, `APP_FILES_RESOURCES` (read only: the app's bundle on macOS and iOS, its APK's assets on Android, the folder next to the program on Linux and Windows, a flash file system or nothing on a board) and `APP_FILES_DATA` (the app's own writable folder). Whole files work the same everywhere, APK assets included, which `fopen` doesn't.
- A 64-bit microsecond clock (`platform_micros` wraps every 71 minutes), so that timing code needn't care.

Each platform's `config.h` keeps only what is the platform's (a board's pins and panel, the Mac's starting pixel size if the app doesn't set one); `SCREEN_BORDER` and the buttons' meanings move into the test app.

## Usage, before and after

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

## Per platform

- macOS: as now, with `main()` calling the app as above. RESIZED in follow mode (fixed mode never resizes the backbuffer), SUSPENDED when minimised, FOCUSED/UNFOCUSED from the window, QUIT_REQUESTED from the close button and Command-Q.
- A board: `setup()` configures, makes the display at the panel's size and calls `app_init`; `loop()` polls the buttons into key events, then calls `app_frame`. No lifecycle events.
- iOS: most of `main_macos.m`'s view carries over (the IOSurfaces and their conversion, follow-mode resizing); UIKit's app delegate supplies the lifecycle, `CADisplayLink` the frames, `UITouch` the touches, the safe area from `safeAreaInsets`. A shared Apple file for the view and display, with an AppKit and a UIKit file around it.
- Android: a `GameActivity` (or `NativeActivity`) app in C. The display's `send` locks the window's buffer (`ANativeWindow_lock`), which can be 565 (`WINDOW_FORMAT_RGB_565`) and so needs no conversion, copies the rows and posts it; frames come from `AChoreographer`; the window's creation and destruction are RESUMED and SUSPENDED (the display keeps its size, resized if the new window differs); touches from the input queue; files from `AAssetManager` and the app's files directory. The build: a Gradle project whose CMake or ndk-build runs over the same sources, kept to what the NDK needs.
- Linux: built (`platforms/linux`, see `AGENTS.md`) against steps 1 to 3: X's events as `app_event`s, `WM_DELETE_WINDOW` as quit requested, unmap and map as suspended and resumed. Files will be the folder next to the program (resources) and `$XDG_DATA_HOME` (data).
- Windows: as its TODO item says, with these events and files.

## Order

1. **Done.** Split `app.h` from `platform.h`; move `SCREEN_BORDER` and the buttons' meanings into the test app; `app_configure`/`app_init`/`app_frame`/`app_cleanup`, the platform making the display. No new features: macOS and the boards only.
2. **Done.** `app_event` in place of `app_input_*` and `platform_button_pressed`, with the lifecycle events macOS has (resized, suspended, focus, quit requested) and `platform_quit`. Built with `app_event_t` as a union of a struct per shape of event, each starting with the type (as SDL's events are), since anonymous union members aren't C99 and `app.h` is included from C99, C++ and Objective-C; and with `APP_KEY_SPACE` and `APP_KEY_BUTTON_1` to `_4` brought forward from step 3, which `platform_button_pressed`'s going needed.
3. **Done.** The wider key set, `platform_screen`, the 64-bit clock. Built as `platform_screen(platform_screen_t*)`, its type in `platform.h` (scale, insets, rotation; no event, as the app asks each frame), and `platform_micros64`; the boards report their rounded corners as a safe area of 16 on every side, in place of `DISPLAY_BORDER=16` in `platformio.ini`.
4. Files.
5. iOS, with touch (its events are built: the boards send them) and `platform_text_input`.
6. Android.

How it allocates: nothing per frame or per event (events are passed by pointer to the platform's own); the display and anything the platform allocates for the app come from the config's allocator; a file read allocates the file's size from the allocator it's given.

What becomes public: `app.h` (the five app functions, `app_config_t`, `app_event_t` and their enums) and the new `platform_*` functions. It replaces `app_setup`, `app_loop`, `app_teardown`, `app_input_*`, `platform_init`, `platform_display_create` and `platform_button_pressed`.
