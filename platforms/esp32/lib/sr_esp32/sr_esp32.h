#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <esp_err.h>
#include <esp_lcd_types.h>
#include "sr_backbuffer.h"

#if defined(SR_PIXEL_XRGB8888)
#error "sr_esp32.h needs 16-bit pixels, as panels do: build with SR_PIXEL_RGB565_SWAPPED or SR_PIXEL_RGB565"
#endif

/**
 *  @file sr_esp32.h
 *  Describes what an ESP32 program needs around sr_backbuffer.h. It uses only ESP-IDF's APIs, not
 *  Arduino's. It has been run on the ESP32-S3 and is built for the ESP32-C3 too.
 *
 *  This header is a preview in version 1.2.0 of the library: it can still change in 1.3.0. Code
 *  written for it from then on compiles with every later 1.x release.
 *
 *  - **A display:** sr_esp32_display_create() makes one on any panel that ESP-IDF's esp_lcd drives
 *    through an IO, such as one on SPI, QSPI or a parallel bus.
 *  - **Memory:** sr_esp32_allocator() for the libraries' own data and sr_esp32_pixel_allocator()
 *    for pixels that are sent to a panel.
 *  - **The second core:** sr_esp32_run_parallel() runs jobs on both cores.
 *    sr_esp32_thread_count() and sr_esp32_worker_stack_used() describe the worker thread it uses.
 *  - **Files in flash:** sr_esp32_resources_open() maps a pack of files, such as meshes, images and
 *    fonts, and sr_esp32_resources_find() gives a file's bytes, which are read in place.
 */

#ifdef __cplusplus
extern "C" {
#endif

// 64 rows: a band is sent while the next is drawn, and an unchanged band is neither drawn nor sent,
// so it pays even where a whole frame fits in internal RAM. On the T-Display-S3-AMOLED the test scene
// ran at 113 rather than 85 fps and a still UI at 412 rather than 125, against 28 rather than 30 for
// the full-screen 3D scene, which draws more than it sends. 32 rows only did better for a still UI;
// 112 left too few bands to share between the cores.
/** How many rows a display's bands have unless its band_rows argument says. 64 by default. Set it for the whole build. */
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
 *  The last argument of sr_esp32_display_create() and the optional ones after it, which are given
 *  by name. An argument that is left out is 0.
 */
typedef struct
{
    uint16_t height;            ///< The panel's height in pixels, as it is turned: the last positional argument.
    uint16_t band_rows;         ///< How many rows are drawn and sent at a time. 0 for SR_ESP32_BAND_ROWS; height or more for a whole frame.
    bool one_core;              ///< True to start no worker thread: 3D is then drawn only on the calling task.
    sr_allocator_t allocator;   ///< The allocator for the display and its recording. 0 for sr_esp32_allocator().
} sr_esp32_display_args_t;

/**
 *  Creates a display on a panel that esp_lcd drives, whether the panel's driver is ESP-IDF's own or
 *  comes from the component registry. sr_display_present() then sends each frame to the panel with
 *  esp_lcd_panel_draw_bitmap().
 *
 *  Start the panel first: reset it, initialise it and set its rotation and its gap. Let any bitmap
 *  that was sent to it finish. Then call this function from the task that will draw, which must
 *  stay on one core: the worker thread, which shares the work of drawing 3D, starts on the other
 *  one. Destroying a display leaves the worker running, for the next display.
 *
 *  The display takes two bands of width * band_rows pixels from sr_esp32_pixel_allocator(), 80 KB
 *  at 320x170. A program that uses Wi-Fi as well may need band_rows = 32 to leave enough internal
 *  RAM.
 *
 *  What the panel and its bus need:
 *  - **The transfer size:** a parallel bus's max_transfer_bytes must be at least a band's bytes,
 *    width * band_rows * sizeof(sr_pixel_t). ESP-IDF stops the program with an assertion if it is
 *    less, or sends garbage if assertions are turned off. An SPI bus's max_transfer_sz should be as
 *    large: with less, each band is sent in several parts, and drawing may have to wait for them.
 *  - **The pixels:** the panel must take 16-bit colour pixels, so a monochrome one such as the
 *    SSD1306 can't be used. With SR_PIXEL_RGB565_SWAPPED, the default, the high byte of each pixel
 *    is sent first, as most panels expect. With SR_PIXEL_RGB565, the bus or the panel must swap the
 *    bytes, as a parallel bus does if its IO's swap_color_bytes is set. A panel that shows the
 *    right shapes in the wrong colours may be getting the bytes in the wrong order.
 *  - **Even rows:** some panels only take bitmaps that start on an even row. Keep band_rows even.
 *  - **Skipped bands:** the driver of the AXS15231B on QSPI can't say which row a bitmap starts at.
 *    Call sr_display_invalidate() before each sr_display_present(), so that no band is skipped.
 *
 *  If a bitmap can't be sent, the display carries on with the next band. Some panel drivers don't
 *  report that a bitmap wasn't sent, so the display waits at most 2 seconds for a bitmap's end and
 *  then carries on as well. Only the first of these failures is logged.
 *
 *  A transfer that starts and never ends hangs the program all the same. ESP-IDF's IOs wait for it,
 *  with no time limit, before they send the next bitmap or any other command to the panel, and
 *  before they are deleted. The program has to restart the chip to recover.
 *
 *  A program that draws without a pause should call vTaskDelay(1) about once a second. Otherwise
 *  ESP-IDF's idle task may never run, and its watchdog logs an error every 5 seconds.
 *  @param io       the panel's IO. The display takes over its on_color_trans_done callback. RGB and
 *                  MIPI-DSI panels have no such IO, so they aren't supported.
 *  @param panel    the panel. The panel and its IO must stay valid until the display is destroyed,
 *                  which doesn't delete them. Send commands to the panel between frames, from the
 *                  task that draws, but no bitmaps.
 *  @param width    the panel's width in pixels, as it is turned.
 *  @param args     the height and the optional arguments (sr_esp32_display_args_t).
 *  @return the display, which sr_display_destroy() destroys. NULL if there isn't enough memory for
 *  it, or if the IO can't report the end of a transfer: the reason is logged. If only the worker
 *  thread can't be started, that is logged and the display draws 3D on one core.
 */
sr_display_t* sr_esp32_display_create_with_args(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, uint16_t width, sr_esp32_display_args_t args);

/**
 *  Creates a display on a panel by calling sr_esp32_display_create_with_args(). The height is the
 *  last positional argument, and any optional arguments follow it by name.
 *  @code
 *  sr_esp32_display_create(io, panel, 320, 170);
 *  sr_esp32_display_create(io, panel, 320, 170, .band_rows = 32, .one_core = true);
 *  @endcode
 */
#define sr_esp32_display_create(io, panel, width, ...) \
    sr_esp32_display_create_with_args(io, panel, width, SR_ARGS(sr_esp32_display_args_t){ .height = __VA_ARGS__ })

/**
 *  Returns the allocator for the libraries' own data: blocks of up to 4 KB come from internal RAM
 *  while that leaves SR_ESP32_INTERNAL_RESERVE free there, and the rest from PSRAM. A PSRAM block
 *  of more than 4 KB is aligned to 64 bytes, so that it starts on a line of the data cache. Without
 *  PSRAM, every block is internal and nothing is held back. Any task can use it.
 *  sr_allocator_usage() tells what it holds.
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
 *  Runs jobs on both cores, as an sr_run_parallel_t, and returns once they have all run. It is the
 *  run function of a display that sr_esp32_display_create() made with a worker thread. If jobs are
 *  already running, whether another task's or the one that calls this, the calling task runs all of
 *  the new ones itself. It also does so when there is no worker thread.
 *  @param job      the job.
 *  @param data     passed to every job.
 *  @param count    how many jobs to run.
 */
void sr_esp32_run_parallel(sr_job_t job, void* data, uint32_t count);

/**
 *  Returns how many threads sr_esp32_run_parallel() runs jobs on, the calling one included.
 *  @return 2 once a display has started the worker thread, otherwise 1.
 */
uint32_t sr_esp32_thread_count(void);

/**
 *  Returns the most of its stack that the worker thread has used, for choosing
 *  SR_ESP32_WORKER_STACK.
 *  @return the bytes used since it started, or 0 if there is no worker thread.
 */
uint32_t sr_esp32_worker_stack_used(void);

/** A resource pack mapped from flash: see sr_esp32_resources_open(). Its fields are internal. */
typedef struct
{
    const uint8_t* pack;    ///< The pack's bytes. NULL if no pack is open.
    uint32_t count;         ///< How many files the pack has.
    uint32_t size;          ///< The pack's size in bytes.
    uint32_t map;           ///< ESP-IDF's handle for the mapping.
} sr_esp32_resources_t;

/**
 *  Opens the resource pack in a flash partition, so that its files can be read in place. A pack
 *  holds the files of a folder. The build makes the pack and flashes it with the program once the
 *  project names a data partition, of any subtype, and the folder. In ESP-IDF, the CMakeLists.txt
 *  of a component names them, after idf_component_register():
 *  @code
 *  sr_backbuffer_create_resources_image(resources ../resources)
 *  @endcode
 *  In PlatformIO, platformio.ini names them, with one pack on each line:
 *  @code
 *  custom_sr_backbuffer_resources = resources resources
 *  @endcode
 *  The pack has every file in the folder and in the folders inside it, apart from those whose names
 *  start with a dot. It also has manifest.txt, which lists the files' names, one on each line. The
 *  folder can't have a manifest.txt of its own.
 *
 *  The pack's bytes take no RAM. They take address space, in pages of 64 KB, which PSRAM shares.
 *  Opening a pack checks every file's name and place in it, so open it once and keep it open. The
 *  files' contents aren't checked. Don't write to the partition while the pack is open.
 *  @code
 *  static sr_esp32_resources_t resources;
 *  if (sr_esp32_resources_open("resources", &resources) == ESP_OK)
 *  {
 *      uint32_t size;
 *      const void* data = sr_esp32_resources_find(&resources, "forest.srpack", &size);
 *      if (data != NULL) { forest = sr_assets_load(data, size, sr_esp32_allocator()); }
 *  }
 *  @endcode
 *  @param partition_label  the partition's label in the partition table.
 *  @param[out] resources   the pack. If it can't be opened, it has no files, and closing it does
 *                          nothing.
 *  @return ESP_OK if the pack is open. ESP_ERR_NOT_FOUND if there is no such partition or it holds
 *  no pack. ESP_ERR_INVALID_VERSION if the pack was made by another version of the tool.
 *  ESP_ERR_INVALID_SIZE if the pack is damaged. Otherwise, the error with which ESP-IDF failed to
 *  read or map the partition.
 */
esp_err_t sr_esp32_resources_open(const char* partition_label, sr_esp32_resources_t* resources);

/**
 *  Finds a file in a resource pack. Any task can call it while the pack is open.
 *  @param resources    the pack.
 *  @param name         the file's path in the folder that was packed, in UTF-8, with / between
 *                      folders. Upper and lower case differ.
 *  @param[out] size    the file's size in bytes, or 0 if there is no such file.
 *  @return the file's bytes, aligned to 16 bytes and valid until the pack is closed. It isn't NULL
 *  for an empty file. NULL if there is no such file. No 0 byte follows a text file's bytes.
 */
const void* sr_esp32_resources_find(const sr_esp32_resources_t* resources, const char* name, uint32_t* size);

/**
 *  Closes a resource pack, after which the bytes of its files can't be read. First unload whatever
 *  reads them in place, such as the assets that sr_assets_load() returned. Closing a pack again
 *  does nothing.
 *  @param resources    the pack, which sr_esp32_resources_open() has filled in.
 */
void sr_esp32_resources_close(sr_esp32_resources_t* resources);

#ifdef __cplusplus
}
#endif
