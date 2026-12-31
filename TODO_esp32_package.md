# The libraries as an ESP32 package

A design, built in steps (under Building it). It is about what somebody with an ESP-IDF project of
their own needs from this repository, how they add it and what they write.

Today they can copy the headers. What they then lack is everything between a working panel and a
fast frame: bands in DMA-capable memory, waiting for each transfer, which memory to put what in and
the second core. All of it exists here, but inside the ESP32 platform, which only builds our apps.

## The layers

```
 our apps            somebody's ESP-IDF project
    |                         |
 app.h, platform.h            |            stays in this repository
    |                         |
 main_esp32.cpp               |            stays: the loop, events, idle, vsync, traces
    |                         |
    +-----------+-------------+
                |
        sr_esp32_board.h                   new: our four boards, wired up
                |
           sr_esp32.h                      new: any esp_lcd panel, the worker thread, memory,
                |                          resources in flash
   sr_backbuffer.h, sr_3d.h, ...           as today
```

- **`sr_esp32`** is for any board. The user makes the panel with `esp_lcd`, as they do today.
- **`sr_esp32_board`** is for the four boards we have. It starts the panel and reads touch, buttons,
  motion and power.
- **The platform is built on both**, so there is one copy of the code and our apps keep testing it.
  `app.h` and `platform.h` don't change, nor does any app.

Both use ESP-IDF's APIs alone. ESP-IDF projects come first, then PlatformIO with either framework,
from the same files. The Arduino IDE waits until somebody asks for it.

## What a user writes

With any panel:

```c
#include "sr_esp32.h"

void app_main(void)
{
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    start_my_panel(&io, &panel);        // esp_lcd_new_panel_io_spi(), esp_lcd_new_panel_st7789() ...

    sr_display_t* display = sr_esp32_display_create(io, panel, 320, 170);
    if (display == NULL) { return; }    // the log says why

    while (true)
    {
        sr_display_wait(display);
        draw(display->backbuffer);      // 3D is drawn on both cores
        sr_display_present(display);
    }
}
```

With one of our boards:

```c
#include "sr_esp32_board.h"

void app_main(void)
{
    sr_display_t* display = sr_esp32_board_display_create(&sr_esp32_board_t_display_s3_amoled_touch, sr_display_rotation_90);
    if (display == NULL) { return; }

    uint32_t last_held = 0;
    while (true)
    {
        const uint32_t held = sr_esp32_board_read_buttons();
        if ((held & ~last_held & SR_ESP32_BUTTON_1) != 0) { pressed(); }
        last_held = held;

        sr_esp32_board_touch_t touch;
        sr_esp32_board_read_touch(&touch);
        for (uint32_t i = 0; i < touch.count; ++i)
        {
            if (touch.touches[i].type == SR_ESP32_TOUCH_DOWN) { tapped(touch.touches[i].x, touch.touches[i].y); }
        }
        sr_display_wait(display);
        draw(display->backbuffer);
        sr_display_present(display);
    }
}
```

With meshes and fonts from a pack in flash, which take no RAM for their bytes:

```c
sr_esp32_resources_t resources;
if (sr_esp32_resources_open("resources", &resources) == ESP_OK)
{
    uint32_t size;
    const void* data = sr_esp32_resources_find(&resources, "forest.pack", &size);
    if (data != NULL) { forest = sr_assets_load(data, size, sr_esp32_allocator()); }
}
```

## The API: `sr_esp32.h`

The whole public surface: 9 functions, 1 macro, 2 structs and 3 build switches.

```c
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <esp_err.h>
#include <esp_lcd_types.h>
#include "sr_backbuffer.h"

#ifdef __cplusplus
extern "C" {
#endif

/** How many rows a band has unless sr_esp32_display_args_t::band_rows says. 64 by default. */
#ifndef SR_ESP32_BAND_ROWS
#define SR_ESP32_BAND_ROWS 64
#endif

/** The worker thread's stack, in bytes, from internal RAM. 8192 by default. Set it for the whole build. */
#ifndef SR_ESP32_WORKER_STACK
#define SR_ESP32_WORKER_STACK 8192
#endif

/** The internal RAM that sr_esp32_allocator() leaves free for ESP-IDF, in bytes. 16384 by default. Set it for the whole build. */
#ifndef SR_ESP32_INTERNAL_RESERVE
#define SR_ESP32_INTERNAL_RESERVE 16384
#endif

/**
 *  sr_esp32_display_create()'s last argument and the optional ones after it, given by name. Those
 *  left out are 0.
 */
typedef struct
{
    uint16_t height;            ///< The panel's height in pixels: the last positional argument.
    uint16_t band_rows;         ///< How many rows are drawn and sent at a time. 0 for SR_ESP32_BAND_ROWS; height or more for a whole frame.
    bool one_core;              ///< True to start no worker thread: 3D is then drawn on the calling task alone.
    sr_allocator_t allocator;   ///< For the display and its recording. 0 for sr_esp32_allocator().
} sr_esp32_display_args_t;

/**
 *  Creates a display on a panel that esp_lcd drives. The panel must be started and turned on, with
 *  its rotation and gap set, and take pixels in the library's format (SR_PIXEL_RGB565_SWAPPED for
 *  one on SPI or a parallel bus). The display draws in bands from DMA-capable internal RAM and
 *  sends one while it draws the next.
 *
 *  Call it from the task that will draw, on the core that it stays on: the worker thread that
 *  shares 3D work is started on the other one.
 *  @param io       the panel's IO. The display takes over its on_color_trans_done callback.
 *  @param panel    the panel. It and io must stay valid until the display is destroyed, which
 *                  doesn't delete them.
 *  @param width    the panel's width in pixels, as it is turned.
 *  @param args     the height and the optional arguments (sr_esp32_display_args_t).
 *  @return the display, for sr_display_destroy(), or NULL without the memory for it, having logged
 *  what was missing. If only the worker can't be started, it logs that and draws on one core.
 */
sr_display_t* sr_esp32_display_create_with_args(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, uint16_t width, sr_esp32_display_args_t args);

/**
 *  Creates a display on a panel: sr_esp32_display_create_with_args() with the height last, then any
 *  optional arguments by name.
 *  @code
 *  sr_esp32_display_create(io, panel, 320, 170);
 *  sr_esp32_display_create(io, panel, 320, 170, .band_rows = 32, .one_core = true);
 *  @endcode
 */
#define sr_esp32_display_create(io, panel, width, ...) \
    sr_esp32_display_create_with_args(io, panel, width, SR_ARGS(sr_esp32_display_args_t){ .height = __VA_ARGS__ })

/**
 *  Returns the allocator for the libraries' own data: blocks of up to 4 KB come from internal RAM
 *  while that leaves SR_ESP32_INTERNAL_RESERVE free there, and the rest from PSRAM. Without PSRAM,
 *  every block is internal and nothing is held back. Any task can use it. sr_allocator_usage()
 *  tells what it holds.
 *  @return the allocator. Each call returns the same one.
 */
sr_allocator_t sr_esp32_allocator(void);

/**
 *  Returns the allocator for pixels that are sent to a panel: DMA-capable internal RAM, in blocks
 *  aligned to 16 bytes. Any task can use it. sr_allocator_usage() tells what it holds.
 *  @return the allocator. Each call returns the same one.
 */
sr_allocator_t sr_esp32_pixel_allocator(void);

/**
 *  Runs jobs on both cores, as an sr_run_parallel_t, and returns once they have all run. A
 *  display's run is this function. If jobs are already running, whether another task's or the one
 *  that calls this, the calling task runs all of the new ones itself. It also does so when there is
 *  no worker thread.
 *  @param job      the job.
 *  @param data     passed to every job.
 *  @param count    how many jobs to run.
 */
void sr_esp32_run_parallel(sr_job_t job, void* data, uint32_t count);

/**
 *  Returns how many threads sr_esp32_run_parallel() runs jobs on, the calling one included.
 *  @return 2 once a display has started the worker, otherwise 1.
 */
uint32_t sr_esp32_thread_count(void);

/**
 *  Returns the most of its stack that the worker has used, for choosing SR_ESP32_WORKER_STACK.
 *  @return the bytes used since it started, or 0 if there is no worker.
 */
uint32_t sr_esp32_worker_stack_used(void);

/** A resource pack mapped from flash: see sr_esp32_resources_open(). Its fields are internal. */
typedef struct
{
    const uint8_t* pack;
    uint32_t count;
    uint32_t size;
    uint32_t map;
} sr_esp32_resources_t;

/**
 *  Maps the resource pack in a partition, so that its files are read in place. It takes address
 *  space, which PSRAM shares, but no RAM. Open a pack once and keep it open.
 *  @param partition_label  the partition's label in the partition table.
 *  @param[out] resources   the pack. On failure it has no files, and closing it does nothing.
 *  @return ESP_OK; ESP_ERR_NOT_FOUND if there is no such partition or it holds no pack;
 *  ESP_ERR_INVALID_VERSION if the pack is of another version; ESP_ERR_INVALID_SIZE if it is damaged;
 *  or what esp_partition_mmap() returned.
 */
esp_err_t sr_esp32_resources_open(const char* partition_label, sr_esp32_resources_t* resources);

/**
 *  Finds a file in a pack by a binary search.
 *  @param resources    the pack.
 *  @param name         the file's path from the packed folder, with / between folders.
 *  @param[out] size    its size in bytes, or 0 if there is no such file.
 *  @return its bytes, 16-byte aligned, valid until the pack is closed. NULL if there is no such file.
 */
const void* sr_esp32_resources_find(const sr_esp32_resources_t* resources, const char* name, uint32_t* size);

/**
 *  Unmaps a pack. The bytes of its files can't be read afterwards. Closing it again does nothing.
 *  @param resources    the pack.
 */
void sr_esp32_resources_close(sr_esp32_resources_t* resources);

#ifdef __cplusplus
}
#endif
```

### How a frame reaches the panel

The user never calls `esp_lcd_panel_draw_bitmap()`: it is what the display's `send` is made of.

```
sr_display_present(display)
  draws a band, then display->send:     waits for the last band's semaphore, then
                                        esp_lcd_panel_draw_bitmap(panel, x, y, x + w, y + h, pixels)
                                          the panel's driver sets the window and queues the DMA
  draws the next band meanwhile
  the transfer ends, an interrupt:      on_color_trans_done gives the semaphore
```

That one call is why any panel works: every `esp_lcd` driver has it, ESP-IDF's own and the component
registry's. `sr_esp32_board` uses it for the T-Display-S3 alone. The RM67162 and SH8601 drivers have
a `send` of their own on ESP-IDF's SPI driver, as the SH8601's landscape needs column windows, which
`esp_lcd` can't send.

## The API: `sr_esp32_board.h`

The whole public surface: 9 functions, 1 macro, 4 boards, 7 structs and 3 enums. One board at a
time, as it is the board the program runs on.

```c
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"
#include "sr_esp32.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The most touches sr_esp32_board_read_touch() gives at once. */
#define SR_ESP32_BOARD_TOUCHES_MAX 6

/** A board's drivers: its panel, touch controller, buttons, motion sensor and power. Internal. */
typedef struct sr_esp32_board_drivers_t sr_esp32_board_drivers_t;

/** A board's buttons: bits of what sr_esp32_board_read_buttons() returns. */
typedef enum
{
    SR_ESP32_BUTTON_1 = 1 << 0,     ///< The first: BOOT on every board so far.
    SR_ESP32_BUTTON_2 = 1 << 1      ///< The second.
} sr_esp32_button_t;

/** A board: what a program may want to know of it. Use one of those declared below. */
typedef struct
{
    const char* name;                           ///< Its name.
    uint16_t width;                             ///< Its panel's width at sr_display_rotation_0, in pixels.
    uint16_t height;                            ///< Its height.
    uint8_t safe_inset;                         ///< How far in from every edge to keep content, out from under the rounded corners, in pixels.
    uint32_t buttons;                           ///< The buttons it has: sr_esp32_button_t bits.
    int8_t te_pin;                              ///< The GPIO that rises as each refresh of the panel ends, or -1 if it isn't wired.
    const sr_esp32_board_drivers_t* drivers;    ///< Internal.
} sr_esp32_board_t;

/** LilyGO's T-Display-S3: 170x320, two buttons. */
extern const sr_esp32_board_t sr_esp32_board_t_display_s3;
/** LilyGO's T-Display-S3-AMOLED without touch: 240x536, two buttons (one on V2). */
extern const sr_esp32_board_t sr_esp32_board_t_display_s3_amoled;
/** LilyGO's T-Display-S3-AMOLED with touch: 240x536, one button and a touch key. */
extern const sr_esp32_board_t sr_esp32_board_t_display_s3_amoled_touch;
/** Waveshare's ESP32-S3-Touch-AMOLED-1.8, V1 and V2: 368x448, touch, motion, one button. */
extern const sr_esp32_board_t sr_esp32_board_waveshare_s3_touch_amoled;

/**
 *  sr_esp32_board_display_create()'s last argument and the optional ones after it, given by name.
 *  Those left out are 0.
 */
typedef struct
{
    sr_display_rotation_t rotation; ///< How the panel is turned: the last positional argument. 90 and 270 are landscape on every board.
    bool rotatable;                 ///< True if sr_esp32_board_set_rotation() will turn it: the memory for its largest shape is then taken at once.
    uint16_t band_rows;             ///< How many rows are drawn and sent at a time, a multiple of 4. 0 for SR_ESP32_BAND_ROWS.
    bool one_core;                  ///< True to start no worker thread.
    uint16_t motion_rate;           ///< How many motion samples a second to take, or the nearest the sensor has. 0 leaves it off.
    sr_allocator_t allocator;       ///< For the display and its recording. 0 for sr_esp32_allocator().
} sr_esp32_board_args_t;

/**
 *  Starts a board: its panel, touch controller, buttons and power reading, and its motion sensor if
 *  asked. Call it once, from the task that will draw. Every other function here is for that task
 *  alone and needs the board started.
 *
 *  The board's I2C devices share one bus, on I2C_NUM_0, through ESP-IDF's i2c_master driver. The
 *  program can't use ESP-IDF's older I2C driver as well.
 *  @param board    the board. Only the drivers of boards that the program names are linked.
 *  @param args     the rotation and the optional arguments (sr_esp32_board_args_t).
 *  @return the display, or NULL if the panel can't be started or there isn't the memory, having
 *  logged which. A touch controller or sensor that doesn't answer is logged, then reads as absent.
 */
sr_display_t* sr_esp32_board_display_create_with_args(const sr_esp32_board_t* board, sr_esp32_board_args_t args);

/**
 *  Starts a board: sr_esp32_board_display_create_with_args() with the rotation last, then any
 *  optional arguments by name.
 *  @code
 *  sr_esp32_board_display_create(&sr_esp32_board_t_display_s3, sr_display_rotation_90);
 *  @endcode
 */
#define sr_esp32_board_display_create(board, ...) \
    sr_esp32_board_display_create_with_args(board, SR_ARGS(sr_esp32_board_args_t){ .rotation = __VA_ARGS__ })

/**
 *  Turns the display between frames. 90 and 270 exchange its backbuffer's width and height.
 *  @param display  the board's display.
 *  @param rotation the rotation.
 *  @return false without the memory for the new shape, which leaves the display as it was.
 */
bool sr_esp32_board_set_rotation(sr_display_t* display, sr_display_rotation_t rotation);

/**
 *  Turns the panel off or on between frames. Off, it draws next to no power: send no frames until
 *  it is on again.
 *  @param display  the board's display.
 *  @param on       true to turn it on.
 */
void sr_esp32_board_set_panel_on(sr_display_t* display, bool on);

/**
 *  Sets the panel's brightness between frames, while it is on. It lasts while the panel is off.
 *  @param display  the board's display.
 *  @param level    0, the darkest, to 255, or -1 for the panel's default.
 */
void sr_esp32_board_set_brightness(sr_display_t* display, int32_t level);

/**
 *  Reads the buttons. Call it once a frame and compare with the last call for those just pressed.
 *  @return the buttons held now: sr_esp32_button_t bits.
 */
uint32_t sr_esp32_board_read_buttons(void);

/** What a finger did. */
typedef enum
{
    SR_ESP32_TOUCH_DOWN,    ///< It touched the screen.
    SR_ESP32_TOUCH_MOVE,    ///< It moved.
    SR_ESP32_TOUCH_UP,      ///< It was lifted.
    SR_ESP32_TOUCH_CANCEL   ///< The controller lost it: ignore what it was doing.
} sr_esp32_touch_type_t;

/** Something a finger did, where it did it. */
typedef struct
{
    sr_esp32_touch_type_t type; ///< What it did.
    uint32_t finger;            ///< Which finger: the lowest number free when it went down, kept until it is lifted.
    int32_t x;                  ///< The column in the backbuffer, however the display is turned.
    int32_t y;                  ///< The row.
} sr_esp32_touch_t;

/** What fingers did since the last read, as sr_esp32_board_read_touch() gives it. */
typedef struct
{
    uint32_t count;                                         ///< How many touches follow.
    sr_esp32_touch_t touches[SR_ESP32_BOARD_TOUCHES_MAX];   ///< The touches, in order. A quick tap is a down and an up in one read.
    bool key;                                               ///< Whether the touch key is held: the circle below the T-Display-S3-AMOLED's screen. False on boards without one.
} sr_esp32_board_touch_t;

/**
 *  Reads the touch screen. Call it once a frame: it asks the controller only when there can be
 *  something new.
 *  @param[out] touch   what fingers did since the last call. Nothing on a board without touch.
 */
void sr_esp32_board_read_touch(sr_esp32_board_touch_t* touch);

/** A vector along the backbuffer's axes: x right, y down and z into the screen. */
typedef struct
{
    sr_fixed_t x;   ///< Positive to the right.
    sr_fixed_t y;   ///< Positive down.
    sr_fixed_t z;   ///< Positive away from the viewer.
} sr_esp32_axes_t;

/** The motion sensor's readings, as sr_esp32_board_read_motion() gives them. */
typedef struct
{
    sr_esp32_axes_t acceleration;   ///< In g. At rest it points down: 0, 1, 0 for a screen held upright.
    sr_esp32_axes_t rotation_rate;  ///< In degrees a second, positive clockwise looking along each axis.
    uint64_t micros;                ///< When the newest sample was taken, on esp_timer_get_time()'s clock.
    uint32_t sample_count;          ///< How many samples the readings are the mean of. 0 if there are none new: the readings are then the last ones.
} sr_esp32_motion_t;

/**
 *  Reads the mean of the motion samples since the last call, turned with the display. The
 *  gyroscope's bias is learnt while the board keeps still for a second, then taken out.
 *  @param[out] motion  the readings.
 *  @return false, leaving motion alone, if the board has no sensor or motion_rate was 0.
 */
bool sr_esp32_board_read_motion(sr_esp32_motion_t* motion);

/** Where a board's power comes from. */
typedef enum
{
    SR_ESP32_POWER_UNKNOWN,     ///< The board can't tell.
    SR_ESP32_POWER_BATTERY,     ///< Its battery.
    SR_ESP32_POWER_CHARGING,    ///< External power, which is charging the battery.
    SR_ESP32_POWER_EXTERNAL     ///< External power, without a battery that is charging.
} sr_esp32_power_source_t;

/** A board's power, as sr_esp32_board_read_power() gives it. */
typedef struct
{
    sr_esp32_power_source_t source; ///< Where it comes from.
    int8_t battery_percent;         ///< The battery's charge, 0 to 100, or -1 if the board can't tell.
    uint16_t battery_millivolts;    ///< Its voltage, or 0 if it isn't read.
} sr_esp32_power_t;

/**
 *  Reads the board's power. The hardware is read once a second at most: calls between give the last
 *  reading.
 *  @param[out] power   the power.
 *  @return false, leaving power alone, if it can't be read.
 */
bool sr_esp32_board_read_power(sr_esp32_power_t* power);

/**
 *  Returns the board that was started, such as for its safe_inset.
 *  @return the board, or NULL before sr_esp32_board_display_create().
 */
const sr_esp32_board_t* sr_esp32_board(void);

#ifdef __cplusplus
}
#endif
```

### What a board is made of

`sr_esp32_board_drivers_t` is private, in `platforms/esp32/lib/sr_esp32_board/`. It is a struct of
pointers to drivers, each a struct of functions, NULL for what the board lacks:

```
struct sr_esp32_board_drivers_t
{
    const panel_driver_t* panel;        // start, turn, send, wait, sleep, brightness
    const buttons_driver_t* buttons;    // start, read: from GPIOs on today's boards
    const touch_driver_t* touch[2];     // start, read: the first that answers
    const motion_driver_t* motion;
    const power_driver_t* power;
    // and the wiring: pins and how the touch controller and sensor are mounted
};
```

Naming a board links its drivers and no others. It is private so that it can change: a user with
other hardware uses `sr_esp32` with drivers of their own. Made public later, it would let them
describe a board.

Room for boards we don't have, none of it built until we do:

- **More buttons.** There are 32 bits. A board with d-pads adds named ones (`SR_ESP32_BUTTON_UP` and
  the rest, with a second set for a second pad), and `sr_esp32_board_t::buttons` says which a board
  has. A buttons driver can read an I2C expander or a shift register as well as GPIOs.
- **Sticks.** Analogue and Hall-effect ones are readings, as motion is, not presses: a function of
  their own, `sr_esp32_board_read_sticks()`, with each axis in fixed point from -1 to 1. Centring
  and the dead zone would be the driver's.
- **A second panel.** The functions for a panel take its display, so they needn't change. The create
  call would gain an optional argument for which panel, and a touch would say which it was on.

## What the platform keeps

| `platform.h` | Becomes |
|---|---|
| `platform_run_parallel`, `platform_thread_count` | a call to `sr_esp32` |
| `platform_stack` | `sr_esp32_worker_stack_used()` for the worker; its own for the app's thread |
| `platform_screen`, `platform_set_rotation`, `platform_set_brightness` | calls to `sr_esp32_board` |
| button events | made from `sr_esp32_board_read_buttons()` |
| touch events | made from `sr_esp32_board_read_touch()`, whose `key` stays the second button's event |
| `platform_motion`, `platform_power` | calls to `sr_esp32_board`, with the fields copied |
| `platform_file_*` for resources | calls to `sr_esp32_resources_*` |
| `platform_file_*` for data and cache, `platform_filesystem` | stay, `platform_file_write` with them |
| `platform_millis` and the other clocks, `platform_log`, `platform_memory` | stay |
| `platform_keep_screen_on`, idle, vsync, traces, snapshots, scripted input | stay |

Not packaged because ESP-IDF already has it: time (`esp_timer_get_time()`), logging (`ESP_LOGI`),
the heap's state (`heap_caps_*`) and writing files (its file systems). The probes are in
`sr_backbuffer.h`, so users have them; recording and showing a trace is ours.

Three things keep traces and snapshots working:

- The worker keeps its `pool_work` probe.
- Neither module defines `sr_probe_hook_begin()` and `sr_probe_hook_end()`, which are the program's.
- The platform passes an allocator of its own, which records each block and calls
  `sr_esp32_allocator()`. A snapshot replaces `display->send`, as now.

## Behaviour to get right

**Memory, at the defaults.** Internal RAM is what runs out:

| | T-Display-S3, 320x170 | T-Display-S3-AMOLED, 536x240 |
|---|---|---|
| Two bands of 64 rows | 80 KB | 134 KB |
| The worker's stack | 8 KB | 8 KB |

The worker is started straight after the bands are allocated: any later and small allocations can
have used the RAM that its stack needs. It is never stopped: destroying a display leaves it for the
next one, which `sr_esp32_display_create()`'s documentation says. Nothing is allocated per frame,
apart from the recording, which grows by doubling and is kept. The header says to try
`band_rows = 32` beside Wi-Fi.

**A transfer that fails.** `esp_lcd_panel_draw_bitmap()` can return an error, and then
`on_color_trans_done` never comes. The display must not wait for it: it logs the first failure and
carries on. The usual cause on a parallel bus is a `max_transfer_bytes` smaller than a band, which
the documentation names.

**A driver that splits a bitmap.** The display takes one `on_color_trans_done` as the end of a band.
A registry driver that sends one bitmap as several colour transfers would report the end too early,
and the band would be drawn over while it is being sent. To check in the drivers people use most
before the first release. If any do, the display counts transfers in a wrapper of the IO.

**Errors in release builds.** `NDEBUG` turns `ESP_ERROR_CHECK` into nothing, so no driver may rely
on it: each start-up step returns its failure to `..._create`, which logs it and returns NULL.

**The task watchdog.** A program that draws without ever blocking starves the idle task, and
ESP-IDF's watchdog fires after 5 seconds. On plain ESP-IDF `app_main` runs on core 0, whose idle
task is watched by default. The documentation says to call `vTaskDelay(1)` about once a second, and
the examples do. The platform's own `app_main` has the same gap.

**Panels without an IO.** RGB and MIPI-DSI panels have a frame buffer that `esp_lcd` refreshes. They
need another way to know when a band has been copied, so they are left out for now: `io` is
required.

**Other chips.** `sr_esp32` should build for every ESP32 with `esp_lcd`, with one thread on
single-core ones. CI builds it for the ESP32-S3 and the ESP32-C3. It is only run on the S3, and the
documentation says so.

## How it is packaged

One ESP-IDF component at the repository's root, `sr_backbuffer`, with the portable libraries, the
fonts and both modules. The linker leaves out what a program doesn't call.

- `CMakeLists.txt`, `idf_component.yml` and `Kconfig`, built for the portable libraries and the
  fonts: each module's step adds its files. Kconfig offers the two RGB565 formats alone, as
  `sr_esp32.h` refuses XRGB8888, which no panel takes. Nuklear is left out until it has examples that
  suit small displays.
- The portable libraries are compiled from the implementation files in `apps/shared/`, which our apps
  build too.
- `sr_backbuffer_create_resources_image(PARTITION FOLDER)`, a CMake function like ESP-IDF's
  `spiffs_create_partition_image()`: it packs a folder with `tools/pack_resources.py` and flashes it
  with the program. PlatformIO users get the same from a script that their `platformio.ini` names.
- `library.json` for PlatformIO, from the same files. Its build flags set the pixel format.
- Both modules are `.c` and `.cpp` files, not single headers: they include ESP-IDF's headers and have
  interrupt handlers. Each file is empty unless `ESP_PLATFORM` is defined, so that a PlatformIO
  project for a computer still builds.

### Where the files go

```
CMakeLists.txt, idf_component.yml, Kconfig      the component
project_include.cmake                           sr_backbuffer_create_resources_image()
library.json                                    the PlatformIO package
examples/                                       the package's examples
apps/shared/                                    the portable libraries' implementations and the fonts'
platforms/esp32/lib/sr_esp32/                   any esp_lcd panel, the worker, memory, resources
platforms/esp32/lib/sr_esp32_board/             our boards and their drivers
platforms/esp32/                                the script that packs a PlatformIO user's resources
```

- **The modules are in `platforms/esp32/lib/`**, not `lib/`, which is for the portable libraries:
  `tools/board.py --against-lib` swaps all of `lib/` for a revision's, and `tools/precommit.sh` runs
  the desktops' checks when it changes. The drivers there today all move into `sr_esp32_board`, so
  the folder ends up with the two modules alone. Neither includes `app.h` or `platform.h`.
- **The component is at the root** because the component manager copies only a component's own
  folder. ESP-IDF reads `project_include.cmake` there by itself, before any component's
  `CMakeLists.txt`, so a project can call the function without including anything.
- **`examples/` is for the package's users**, whose projects have no `app.h`, and is where the
  component registry looks. The examples in `apps/` are apps for our platforms.
- PlatformIO takes a `CMakeLists.txt` at the root for the project's when the framework is ESP-IDF, so
  our own `platformio.ini` stays on the Arduino framework, which doesn't read it.
- The modules' headers join the API documentation: their folders go in `backbuffer.dox`,
  `HEADER_FOLDERS` in `tools/docs/doxygen2md.py`, `DOCS` in `tools/ci_inputs.py` and the docs line
  of `tools/precommit.sh`.

Examples, each an ESP-IDF project that PlatformIO builds too:

- `examples/esp_lcd_panel/`: any panel, shown with the T-Display-S3's through ESP-IDF's own driver.
- `examples/board_touch/`: a board from `sr_esp32_board`, drawn on by finger.
- `examples/resources/`: a mesh from a pack in flash, on both cores.

**Reused from the branch `package_library`**, which isn't landed: `fonts.c` in `apps/shared/`,
`library.json` and most of `tools/check/package.py`. Dropped: the Arduino zip and its sketch, whose
panel code `esp_lcd_panel` replaces.

## Building it

Each step lands by itself, with every board working and `platform.h` unchanged.

1. **The worker and the allocators** move from `main_esp32.cpp` to
   `platforms/esp32/lib/sr_esp32/`. Built: the header has their declarations.
2. **The display on an `esp_lcd` panel**, with its example. The T-Display-S3's own driver then moves
   onto it: that panel is already sent to through `esp_lcd`, so one of our boards uses this path
   every day.
3. **The packages**, with CI. From here `sr_esp32` can be used by others. The ESP-IDF component is
   built, with the portable libraries and the fonts (`tools/check/esp_idf.sh`).
4. **Resources**: the pack's half of `files_esp32.cpp`, the CMake function and the example.
5. **The boards' panels**: each driver becomes a struct of functions in place of `lcd_*` functions
   chosen by `-DLCD_*`. Then `sr_esp32_board_display_create()`.
6. **The boards' input, motion and power**, and the example.

**Measured before and after steps 1, 2, 5 and 6**, on a board: the perf suite and Ruin Dash on the
T-Display-S3-AMOLED-touch, Ruin Dash on the Waveshare V2 and, for step 2, the T-Display-S3 too. No
result may be slower by more than the noise. No pixel loop changes, so `tools/check/codegen.py` must
report nothing, but code moves in flash, which alone shifts times: `PLACEMENT_PAD` tells the two
apart. A struct of drivers adds an indirect call or two a band, which shouldn't be measurable.

**Checked in CI**: the examples built with ESP-IDF in its Docker image, at the default pixel format
and at another; the same with PlatformIO; the example for any panel built for a single-core chip;
and that a program using `sr_esp32` alone links none of the board drivers or the I2C driver.

**On the boards, by hand**: each example once on its board. For step 6, `tools/board.py --input`
and `-DREPORT_INPUT=1` before and after must print the same events, and a person must try a tap, a
drag, two fingers and waking from idle.

## Decided

1. **Files: only resources are packaged.** Reading packs in place is what ESP-IDF doesn't have.
   Writing files needs LittleFS, a dependency from the component registry, for about 30 lines of
   ours: `platform_file_write()` stays in the platform.
2. **Buttons and touch are read separately**, as they come from different hardware. The touch key,
   which the touch controller reports, comes with the touches.
3. **The new API is a preview at first.** Both modules are called a preview in the first release that
   has them and promised for the rest of 1.x from the one after.
4. **One component**, with the portable libraries and both modules. Two would each need a version
   and a release.
