#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <sdkconfig.h>
#include "sr_backbuffer.h"
#include "sr_esp32.h"

#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !defined(SR_PIXEL_RGB565_SWAPPED)
#error "sr_esp32_board.h is for boards with an ESP32-S3, whose panels take SR_PIXEL_RGB565_SWAPPED: build for that chip, in that pixel format"
#endif

/**
 *  @file sr_esp32_board.h
 *  Starts one of the boards that this library supports and makes a display on its panel, on
 *  ESP-IDF's APIs alone. For another board, start its panel with ESP-IDF's esp_lcd and use
 *  sr_esp32.h.
 *
 *  - **The boards:** #sr_esp32_board_lilygo_t_display_s3,
 *    #sr_esp32_board_lilygo_t_display_s3_amoled, #sr_esp32_board_lilygo_t_display_s3_amoled_touch
 *    and #sr_esp32_board_waveshare_s3_touch_amoled_1_8. sr_esp32_board() returns the one that was
 *    started.
 *  - **The display:** sr_esp32_board_display_create() starts the board and makes its display.
 *  - **The panel:** sr_esp32_board_set_rotation(), sr_esp32_board_set_panel_on() and
 *    sr_esp32_board_set_brightness().
 *
 *  A program runs on one board and has one display on it. Call every function here from the task
 *  that draws.
 */

#ifdef __cplusplus
extern "C" {
#endif

/** A board's drivers. Internal. */
typedef struct sr_esp32_board_drivers_t sr_esp32_board_drivers_t;

/** A board: what a program may want to know of it. Use one of those declared below. */
typedef struct
{
    const char* name;                           ///< The board's name.
    uint16_t width;                             ///< The panel's width at sr_display_rotation_0, in pixels.
    uint16_t height;                            ///< The panel's height at sr_display_rotation_0, in pixels.
    uint8_t safe_inset;                         ///< How far in from every edge to keep content, out from under the panel's rounded corners, in pixels.
    int8_t te_pin;                              ///< The GPIO that rises as each refresh of the panel ends, or -1 if the board doesn't wire that signal.
    const sr_esp32_board_drivers_t* drivers;    ///< Internal.
} sr_esp32_board_t;

/** LilyGO's T-Display-S3: a 170x320 IPS panel. */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3;

/** LilyGO's T-Display-S3-AMOLED without touch, V1 and V2: a 240x536 panel. */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled;

/** LilyGO's T-Display-S3-AMOLED with touch: a 240x536 panel. */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled_touch;

/** Waveshare's ESP32-S3-Touch-AMOLED-1.8, V1 and V2: a 368x448 panel. */
extern const sr_esp32_board_t sr_esp32_board_waveshare_s3_touch_amoled_1_8;

/**
 *  The last argument of sr_esp32_board_display_create() and the optional ones after it, which are
 *  given by name. An argument that is left out is 0.
 */
typedef struct
{
    sr_display_rotation_t rotation; ///< How the panel is turned: the last positional argument. 90 and 270 are landscape on every board.
    bool rotatable;                 ///< True if sr_esp32_board_set_rotation() will turn the display, which then takes the memory for its largest shape from the start.
    uint16_t band_rows;             ///< How many rows are drawn and sent at a time, a multiple of 4. 0 for SR_ESP32_BAND_ROWS; the panel's longer side or more for a whole frame.
    bool one_core;                  ///< True to start no worker thread: 3D is then drawn on the calling task alone.
    sr_allocator_t allocator;       ///< The allocator for the display and its recording. 0 for sr_esp32_allocator().
} sr_esp32_board_args_t;

/**
 *  Starts a board and creates the display on its panel. sr_display_present() then sends each frame
 *  to the panel. Call this function from the task that will draw, which must stay on one core: the
 *  worker thread, which shares the work of drawing 3D, starts on the other one.
 *
 *  Starting the panel blocks the calling task for up to a second. The panel can show anything until
 *  the first frame is sent.
 *
 *  The display takes two bands of band_rows rows from sr_esp32_pixel_allocator(). In landscape, at
 *  the default 64 rows, they take 80 KB on the T-Display-S3, 134 KB on the T-Display-S3-AMOLED and
 *  112 KB on Waveshare's board. A program that uses Wi-Fi as well may need band_rows = 32 to leave
 *  enough internal RAM. The Waveshare board's panel takes 10 KB more for landscape, which is kept
 *  after the display is destroyed.
 *
 *  Destroying the display turns the panel off. The same board can then be started again, and has
 *  the brightness that it had.
 *
 *  A program that draws without a pause should call vTaskDelay(1) about once a second. Otherwise
 *  ESP-IDF's idle task may never run, and its watchdog logs an error every 5 seconds.
 *  @note Name the board that the program runs on. Another board's panel usually stays dark, with
 *  nothing logged, as most of these panels are only written to.
 *  @note Waveshare's board is started through its I2C bus, which takes I2C_NUM_0 and ESP-IDF's
 *  i2c_master driver. A program for that board or for LilyGO's T-Display-S3-AMOLED with touch, which
 *  links the same driver, can't use ESP-IDF's older I2C driver as well.
 *  @note LilyGO's boards link ESP-IDF's adc_oneshot driver, which reads their battery. A program for
 *  one of them can't use ESP-IDF's older ADC driver (driver/adc.h) as well: it stops at start-up.
 *  @param board    the board. Only the drivers of the boards that a program names are linked.
 *  @param args     the rotation and the optional arguments (sr_esp32_board_args_t).
 *  @return the display, which sr_display_destroy() destroys. NULL, with the reason logged, if the
 *  panel can't be started, if there isn't enough memory, if band_rows isn't a multiple of 4, if the
 *  board has a display already or if the program has started another board. If only the worker
 *  thread can't be started, that is logged and the display draws 3D on one core.
 */
sr_display_t* sr_esp32_board_display_create_with_args(const sr_esp32_board_t* board, sr_esp32_board_args_t args);

/**
 *  Starts a board and creates its display by calling sr_esp32_board_display_create_with_args(). The
 *  rotation is the last positional argument, and any optional arguments follow it by name.
 *  @code
 *  sr_esp32_board_display_create(&sr_esp32_board_lilygo_t_display_s3, sr_display_rotation_90);
 *  sr_esp32_board_display_create(&sr_esp32_board_lilygo_t_display_s3, sr_display_rotation_0, .rotatable = true, .band_rows = 32);
 *  @endcode
 */
#define sr_esp32_board_display_create(board, ...) \
    sr_esp32_board_display_create_with_args(board, SR_ARGS(sr_esp32_board_args_t){ .rotation = __VA_ARGS__ })

/**
 *  Turns the display between frames. Turning it between portrait and landscape exchanges its
 *  backbuffer's width and height. The next frame is sent whole.
 *
 *  A display that was created with rotatable set always has the memory for this. Another one needs
 *  larger bands for a wider shape, and there may not be enough internal RAM for them.
 *  @param display  the board's display.
 *  @param rotation the rotation.
 *  @return false if there isn't enough memory for the new shape or the panel can't be turned, which
 *  leaves the display as it was.
 */
bool sr_esp32_board_set_rotation(sr_display_t* display, sr_display_rotation_t rotation);

/**
 *  Turns the panel off or on between frames. While it is off, the panel shows nothing and uses next
 *  to no power, and an AMOLED panel's pixels don't wear. Send no frames until it is on again, when
 *  the next frame is sent whole. Turning it on blocks the calling task for up to a second. Nothing
 *  happens if the panel is already as asked.
 *  @param display  the board's display.
 *  @param on       true to turn the panel on, false to turn it off.
 */
void sr_esp32_board_set_panel_on(sr_display_t* display, bool on);

/**
 *  Sets the panel's brightness between frames. The panel keeps it while it is off. If the panel is
 *  off now, the brightness is set when it is turned on.
 *  @param display  the board's display.
 *  @param level    the brightness, from 0, the darkest, at which a backlight is off, to 255, the
 *                  brightest. A negative level is the panel's default.
 */
void sr_esp32_board_set_brightness(sr_display_t* display, int32_t level);

/**
 *  Returns the board that was started, such as for its safe_inset.
 *  @return the board, or NULL if none has been. It is still returned once its display is destroyed.
 */
const sr_esp32_board_t* sr_esp32_board(void);

#ifdef __cplusplus
}
#endif
