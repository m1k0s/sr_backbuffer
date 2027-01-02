# Using the library on an ESP32

You can add the library to a project of your own for an ESP32, with ESP-IDF or with PlatformIO. The
project gets the 2D, 3D, scene graph and asset pack headers and the fonts, already compiled. It also
gets two headers that are only for the ESP32:

| What you want to do | What to use |
|---|---|
| Draw on a panel that ESP-IDF's `esp_lcd` drives | [`sr_esp32.h`](../platforms/esp32/lib/sr_esp32/sr_esp32.h): [a display on any panel](#on-any-panel) |
| Draw on a LilyGO or Waveshare board, and read its buttons, touch screen, motion sensor and battery | [`sr_esp32_board.h`](../platforms/esp32/lib/sr_esp32_board/sr_esp32_board.h): [a display on a supported board](#on-a-supported-board) |
| Run a program without a board | `sr_esp32_board_qemu`, [Espressif's emulator](#in-the-emulator) |
| Read meshes, images and other files without loading them into RAM | `sr_esp32.h`: [files in flash](#files-in-flash) |

Both headers are a preview in 1.2.0, the first release that has them: they can still change in the
next minor version, 1.3.0. Code written for them from then on will compile with every later 1.x
release.

The ESP32-S3 is the only chip that both headers have been run on, and it is the one that the
supported boards have. `sr_esp32.h` is written for any ESP32 that has `esp_lcd`, and our tests also
build it for the ESP32-C3.

- [Adding it to an ESP-IDF project](#adding-it-to-an-esp-idf-project)
- [Adding it to a PlatformIO project](#adding-it-to-a-platformio-project)
- [A first display](#a-first-display)
- [Buttons, touch, motion and power](#buttons-touch-motion-and-power)
- [Files in flash](#files-in-flash)
- [Drawing 3D](#drawing-3d)
- [Settings](#settings)
- [Examples](#examples)
- [Troubleshooting](#troubleshooting)

## Adding it to an ESP-IDF project

The library is a component for ESP-IDF 5.5 and later, in
[Espressif's registry](https://components.espressif.com/components/m1k0s/sr_backbuffer). Name it in
your project's `main/idf_component.yml`, and the next build fetches it:

```yaml
dependencies:
  m1k0s/sr_backbuffer: "~1.2.0"
```

`~1.2.0` takes the newest 1.2 release, but not 1.3.0, in which `sr_esp32.h` and `sr_esp32_board.h`
can still change.

Include the headers and the fonts that you use, such as `sr_3d.h` and `noto_sans_regular_8pt_7b.h`.
The component compiles their implementations, so don't define any `*_IMPLEMENTATION`. It doesn't
have the Nuklear renderer.

## Adding it to a PlatformIO project

The library is in
[PlatformIO's registry](https://registry.platformio.org/libraries/m1k0s/sr_backbuffer) too. Add it
to your env in `platformio.ini`:

```ini
[env:my_board]
platform = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.312-1/platform-espressif32.zip
board = lilygo-t-display-s3
framework = arduino
lib_deps = m1k0s/sr_backbuffer@~1.2.0
lib_archive = yes
build_flags =
    -DSR_PIXEL_RGB565_SWAPPED
    -DSR_HOT_SECTION=\".iram1.sr_hot\"
```

- **`platform`** must have ESP-IDF 5.5 or later, as pioarduino's above does, which needs PlatformIO
  6.2 or later. The Arduino core of PlatformIO's own `espressif32` has an older one.
- **`framework`** is `arduino` or `espidf`.
- **`lib_deps`** takes the newest 1.2 release, but not 1.3.0, in which `sr_esp32.h` and
  `sr_esp32_board.h` can still change.
- **`lib_archive = yes`** links only the files that your program uses. Without it, this platform
  links the drivers of every board in `sr_esp32_board.h`, and ESP-IDF's I2C and ADC drivers with
  them.
- **`build_flags`** has the [settings](#settings).

Include the headers and the fonts that you use. The package compiles their implementations, so don't
define any `*_IMPLEMENTATION`. It doesn't have the Nuklear renderer.

With Arduino, write the program with `setup()` and `loop()`, in a C++ file, and not with an
`app_main()`. Yours would replace Arduino's, which adds PSRAM to the heap before it calls them, and
calling Arduino's `initArduino()` from it doesn't link.

A project for a computer (`platform = native`) can use the package as well, without `sr_esp32.h` and
`sr_esp32_board.h`.

## A first display

A display has a backbuffer, which you draw each frame into, and sends the frame to the panel. It
draws one band of rows while it sends the one before, so a frame needn't fit in RAM. Your program
doesn't see the bands: it draws the whole frame each time.

### On a supported board

`sr_esp32_board_display_create()` starts the board and its panel. This is a whole program for
ESP-IDF:

```c
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "sr_esp32_board.h"
#include "noto_sans_regular_8pt_7b.h"

void app_main(void)
{
    sr_display_t* display = sr_esp32_board_display_create(&sr_esp32_board_lilygo_t_display_s3, sr_display_rotation_90);
    if (display == NULL) { return; }    // The log says why.

    for (uint32_t frame = 1; ; ++frame)
    {
        sr_display_wait(display);
        sr_backbuffer_t* backbuffer = display->backbuffer;
        sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
        sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(frame % backbuffer->width), 60, 50, 50, SR_PIXEL_YELLOW);
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, 6, "Hello!", 20, 40, 0, 0, &noto_sans_regular_8pt_7b, SR_PIXEL_WHITE);
        sr_display_present(display);

        // ESP-IDF's idle task must run now and then, or its watchdog complains.
        if (frame % 30 == 0) { vTaskDelay(1); }
    }
}
```

With Arduino, the same calls go in `setup()` and `loop()`:

```cpp
#include <Arduino.h>
#include "sr_esp32_board.h"

static sr_display_t* display;

void setup()
{
    display = sr_esp32_board_display_create(&sr_esp32_board_lilygo_t_display_s3, sr_display_rotation_90);
}

void loop()
{
    if (display == NULL) { return; }
    sr_display_wait(display);
    sr_clear(display->backbuffer, SR_PIXEL_BLACK);
    sr_fill_circle(display->backbuffer, SR_CLIP_CHECKED_NONE, 100, 60, 50, 50, SR_PIXEL_YELLOW);
    sr_display_present(display);
}
```

Name the board that you have. On another one, the screen usually stays dark and nothing is logged.

| Board | Name it as | Panel | Touch | Motion | Battery |
|---|---|---|---|---|---|
| LilyGO T-Display-S3 | `sr_esp32_board_lilygo_t_display_s3` | 170x320 | no | no | voltage and charge |
| LilyGO T-Display-S3-AMOLED, V1 and V2 | `sr_esp32_board_lilygo_t_display_s3_amoled` | 240x536 | no | no | voltage and charge |
| LilyGO T-Display-S3-AMOLED with touch | `sr_esp32_board_lilygo_t_display_s3_amoled_touch` | 240x536 | yes | no | voltage and charge |
| Waveshare ESP32-S3-Touch-AMOLED-1.8, V1 and V2 | `sr_esp32_board_waveshare_s3_touch_amoled_1_8` | 368x448 | yes | yes | voltage, charge and charging |

Only the drivers of the board that you name are linked. The sizes are those at
`sr_display_rotation_0`, and 90 and 270 are landscape on every board. `sr_esp32_board()->safe_inset`
says how far in from the edges to keep text, as the panels' corners are rounded.

The display can also be turned with `sr_esp32_board_set_rotation()`, dimmed with
`sr_esp32_board_set_brightness()` and switched off with `sr_esp32_board_set_panel_on()`.

### On any panel

`sr_esp32_display_create()` makes a display on any panel that you drive with ESP-IDF's `esp_lcd`, on
SPI, QSPI or a parallel bus, whether the panel's driver is ESP-IDF's own or comes from the component
registry. Start the panel as you do today, then hand over its IO, its handle and its size:

```c
#include "sr_esp32.h"

// io and panel come from esp_lcd_new_panel_io_spi() and esp_lcd_new_panel_st7789(), for instance.
sr_display_t* display = sr_esp32_display_create(io, panel, 320, 170);
```

Draw with it as in the program above. The function's
[documentation](../platforms/esp32/lib/sr_esp32/sr_esp32.h) says what the panel and its bus need,
above all a bus whose largest transfer holds a band. RGB and MIPI-DSI panels aren't supported.

[`examples/esp_lcd_panel/`](../examples/esp_lcd_panel/README.md) is a whole project, with two panels
to start from, and its README says what to change when a new panel's picture isn't right.

### In the emulator

To run a program without a board, name `sr_esp32_board_qemu`, which is Espressif's emulator of the
ESP32-S3 with a window for the panel. Install the emulator once, then build the project and run it:

```bash
python "$IDF_PATH/tools/idf_tools.py" install qemu-xtensa
idf.py qemu --graphics
```

The window shows what the program draws, but not how fast a board would draw it. In your own
project, the window's keys and mouse don't reach the program: `sr_esp32_board_read_buttons()` and
`sr_esp32_board_read_touch()` read nothing there.

The apps in this repository do get them. `tools/board.py QEMU --app ruin_dash` builds a game and
runs it in the emulator, where the keys are a board's buttons and the mouse, with its left button
down, is a finger on the screen. `tools/qemu.py --install` installs the emulator for it.

## Buttons, touch, motion and power

Call each of these functions in `sr_esp32_board.h` once a frame, from the task that draws. What a
board lacks reads as nothing, so the program needn't check which board it is on:

| Function | What it gives |
|---|---|
| `sr_esp32_board_read_buttons()` | The buttons that are held. Compare them with the last frame's to find a press. |
| `sr_esp32_board_read_touch()` | What fingers did since the last call: down, move, up. The positions are the backbuffer's, however the display is turned. |
| `sr_esp32_board_read_motion()` | The acceleration and the rotation rate. Create the display with `.motion_rate = 100`, for 100 samples a second, to turn the sensor on. |
| `sr_esp32_board_read_power()` | Where the power comes from, and the battery's charge and voltage. |

This clears a drawing when BOOT is pressed and draws where the screen is touched:

```c
static uint32_t last_held;
const uint32_t held = sr_esp32_board_read_buttons();
if ((held & ~last_held & SR_ESP32_BUTTON_1) != 0) { clear_drawing(); }
last_held = held;

sr_esp32_board_touch_t touch;
sr_esp32_board_read_touch(&touch);
for (uint32_t i = 0; i < touch.count; ++i)
{
    const sr_esp32_touch_t* finger = &touch.touches[i];
    if (finger->type == SR_ESP32_TOUCH_DOWN || finger->type == SR_ESP32_TOUCH_MOVE) { add_dot(finger->x, finger->y); }
}
```

`sr_esp32_board_start_serial()` starts the serial port that the board is flashed through, to
exchange bytes with a computer.

## Files in flash

A program can have a folder of files flashed with it, such as meshes, images and text. The build
packs them into a flash partition, and the program reads them where they are, so they take no RAM.

**1. Add a partition** for the pack to your partition table. This one, `partitions.csv`, suits a
board with 16 MB of flash, as the supported ones have, and both build systems:

```
# Name,    Type, SubType, Offset,  Size
nvs,       data, nvs,     0x9000,  0x5000
otadata,   data, ota,     0xe000,  0x2000
app0,      app,  ota_0,   0x10000, 3M
resources, data, 0x40,    ,        1M
coredump,  data, coredump, ,       64K
```

**2. Name the partition and the folder.** In ESP-IDF, that is in your component's `CMakeLists.txt`,
after `idf_component_register()`, with a path relative to that file:

```cmake
sr_backbuffer_create_resources_image(resources ../resources)
```

The project also has to use the partition table. Put this in its `sdkconfig.defaults`:

```
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
```

In PlatformIO, both go in `platformio.ini`, with a folder in the project:

```ini
board_build.partitions = partitions.csv
custom_sr_backbuffer_resources = resources resources
```

`idf.py flash`, or an upload in PlatformIO, then writes the pack with the program.

**3. Open the pack** and find each file by its path in the folder:

```c
static sr_esp32_resources_t resources;  // It stays open, as the files are read in place.
if (sr_esp32_resources_open("resources", &resources) == ESP_OK)
{
    uint32_t size;
    const void* data = sr_esp32_resources_find(&resources, "forest.srpack", &size);
    if (data != NULL) { forest = sr_assets_load(data, size, sr_esp32_allocator()); }
}
```

**4. Change a file** in the folder, then write only the pack, which takes a few seconds. In ESP-IDF, the
command is the partition's label with `-flash` after it:

```bash
idf.py resources-flash monitor
```

It doesn't take `idf.py`'s `-p`. With more than one board plugged in, name the port in the environment
variable `ESPPORT`.

In PlatformIO, upload as usual. An upload leaves out what the board already has, so the program isn't
written again:

```bash
pio run -t upload -t monitor
```

An `.srpack` file is an asset pack, with meshes, textures, fonts and scenes for
[`sr_assets.h`](../lib/sr_assets/sr_assets.h). [The Unity package](../unity_exporter/README.md)
exports them.

## Drawing 3D

`sr_3d.h` draws on both cores of a chip that has two: the display starts a worker thread on the core
that your program isn't on. Nothing in the program changes for it, but 3D needs more room than
ESP-IDF's defaults give:

- **Stack:** 3 KB or more. Give `app_main()`'s task 8 KB, in `menuconfig` under Component config >
  ESP System Settings > Main task stack size, or draw in a task of your own that stays on one core
  (`xTaskCreatePinnedToCore()`).
- **Flash:** about 800 KB more code, so choose a partition table with more room for the program than
  the default's 1 MB.
- **PSRAM:** turn it on in `menuconfig`, under Component config > ESP PSRAM. Although the display
  draws in bands, a z-buffer covers the whole screen. It takes 2 bytes a pixel, which is 109 KB at
  320x170 and 330 KB at 368x448. Create it with `sr_esp32_allocator()`, which takes large blocks
  from PSRAM.

[`examples/resources/`](../examples/resources/README.md) has all three.

## Settings

In ESP-IDF, `idf.py menuconfig` has the component's settings, under Component config >
sr_backbuffer. In PlatformIO they are in `build_flags`:

| Setting | ESP-IDF's default | In PlatformIO |
|---|---|---|
| The pixel format: the high byte of each pixel first, as most panels on SPI and QSPI expect, or the low byte first. The supported boards need the first. | high byte first | `-DSR_PIXEL_RGB565_SWAPPED`, the default, or `-DSR_PIXEL_RGB565` |
| Running the hot drawing code from internal RAM, which is faster and takes up to 10 KB of it. | on | `-DSR_HOT_SECTION=\".iram1.sr_hot\"` turns it on |
| Compiling the library with `-O2`, whatever your project's optimisation level is. | on | always on |

The headers' other switches, such as `SR_DITHER`, have to reach the library's own files, so a
`#define` in your code isn't enough. In PlatformIO, add them to `build_flags`. In ESP-IDF, set them
in the project's `CMakeLists.txt`, between its `include()` and its `project()`:

```cmake
idf_build_set_property(COMPILE_DEFINITIONS "SR_DITHER=0" APPEND)
```

ESP-IDF's own defaults are not the fastest. In `menuconfig`, raise the processor's speed, which is
160 MHz where an ESP32-S3 can run at 240, and turn off assertions once the program works.

## Examples

Each of these is a whole project, for ESP-IDF and for PlatformIO. Its program is in `main/main.c`,
which ESP-IDF starts with `app_main()`. With PlatformIO, which uses the Arduino framework there, it
starts with the `setup()` and `loop()` in `main/arduino.cpp`.

| Example | What it shows |
|---|---|
| [`examples/esp_lcd_panel/`](../examples/esp_lcd_panel/README.md) | A bouncing ball on any `esp_lcd` panel, with a LilyGO T-Display-S3 and an ST7789 on SPI to start from. |
| [`examples/board_touch/`](../examples/board_touch/README.md) | Drawing on a supported board's touch screen. |
| [`examples/resources/`](../examples/resources/README.md) | A turning mesh and a caption, read from files in flash. |

## Troubleshooting

- **The screen stays dark.** On a supported board, check that the program names the right one. On a
  panel of your own, check its backlight and reset pins. If the display couldn't be made, the
  function that makes it returned `NULL` and logged why on the serial port.
- **The shapes are right but the colours are wrong.** The bytes of each pixel are probably in the
  wrong order: choose the other pixel format. If only red and blue are exchanged, it is the panel's
  own setting, `rgb_ele_order`.
- **There isn't enough memory for the display.** Its two bands are in internal RAM, 80 KB at
  320x170. Wi-Fi needs the same RAM: create the display with `.band_rows = 32` to halve them.
- **The watchdog logs an error every 5 seconds.** The program draws without a pause: call
  `vTaskDelay(1)` about once a second, as the first program above does.
- **The program stops with a stack overflow.** [3D needs 3 KB of stack or more](#drawing-3d).
- **The program doesn't fit in its partition.** Choose a partition table with more room for it, as
  in [Drawing 3D](#drawing-3d).
- **PlatformIO links drivers that the program doesn't use.** Add `lib_archive = yes`.
