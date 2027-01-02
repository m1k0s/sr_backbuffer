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
 *  Starts one of the boards that this library supports, makes a display on its panel, reads its
 *  buttons, touch screen, motion sensor and power and exchanges bytes with a computer. It uses only
 *  ESP-IDF's APIs, not Arduino's. For another board, start its panel with ESP-IDF's esp_lcd and use
 *  sr_esp32.h.
 *
 *  This header is a preview in version 1.2.0 of the library: it can still change in 1.3.0. Code
 *  written for it from then on compiles with every later 1.x release.
 *
 *  - **The boards:** #sr_esp32_board_lilygo_t_display_s3,
 *    #sr_esp32_board_lilygo_t_display_s3_amoled, #sr_esp32_board_lilygo_t_display_s3_amoled_touch
 *    and #sr_esp32_board_waveshare_s3_touch_amoled_1_8. #sr_esp32_board_qemu is Espressif's
 *    emulator, with a window for its panel. sr_esp32_board() returns the one that was started.
 *  - **The display:** sr_esp32_board_display_create() starts the board and makes its display.
 *  - **The panel:** sr_esp32_board_set_rotation(), sr_esp32_board_set_panel_on() and
 *    sr_esp32_board_set_brightness().
 *  - **Input:** sr_esp32_board_read_buttons(), sr_esp32_board_read_touch() and
 *    sr_esp32_board_read_motion(). What a board lacks, or what didn't answer when it was started,
 *    reads as nothing.
 *  - **Power:** sr_esp32_board_read_power().
 *  - **The serial port:** sr_esp32_board_start_serial(), sr_esp32_board_write_serial() and
 *    sr_esp32_board_read_serial().
 *
 *  A program runs on one board and has one display on it. Call every function here from the task
 *  that draws, apart from sr_esp32_board_write_serial(), which any task can call.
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
    uint32_t buttons;                           ///< The buttons that the board has, as #sr_esp32_button_t bits.
} sr_esp32_board_t;

/** LilyGO's T-Display-S3: a 170x320 IPS panel. */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3;

/**
 *  LilyGO's T-Display-S3-AMOLED without touch, V1 and V2: a 240x536 panel. The library can't tell
 *  the two apart, so sr_esp32_board_t::buttons has both buttons. V2's second button is a reset
 *  button, which restarts the board: #SR_ESP32_BUTTON_2 is never held there.
 */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled;

/** LilyGO's T-Display-S3-AMOLED with touch: a 240x536 panel. */
extern const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled_touch;

/** Waveshare's ESP32-S3-Touch-AMOLED-1.8, V1 and V2: a 368x448 panel. */
extern const sr_esp32_board_t sr_esp32_board_waveshare_s3_touch_amoled_1_8;

/**
 *  Espressif's QEMU, which emulates an ESP32-S3: a 240x536 window for a panel. It has no buttons,
 *  touch screen, motion sensor or power to read, and its brightness can't be set. A program for it
 *  runs only in the emulator.
 *  @note A PlatformIO project for it needs lib_archive = yes. Otherwise ESP-IDF's ADC driver is
 *  linked too, and waits for ever at start-up for an ADC that QEMU doesn't have.
 */
extern const sr_esp32_board_t sr_esp32_board_qemu;

/**
 *  The last argument of sr_esp32_board_display_create() and the optional ones after it, which are
 *  given by name. An argument that is left out is 0.
 */
typedef struct
{
    sr_display_rotation_t rotation; ///< How the panel is turned: the last positional argument. 90 and 270 are landscape on every board.
    bool rotatable;                 ///< True if sr_esp32_board_set_rotation() will turn the display, which then takes the memory for its largest shape from the start.
    uint16_t band_rows;             ///< How many rows are drawn and sent at a time, a multiple of 4. 0 for SR_ESP32_BAND_ROWS; the panel's longer side or more for a whole frame.
    bool one_core;                  ///< True to start no worker thread: 3D is then drawn only on the calling task.
    sr_allocator_t allocator;       ///< The allocator for the display and its recording. 0 for sr_esp32_allocator().
    uint16_t motion_rate;           ///< How many samples a second the motion sensor takes, or the nearest rate that it has. 0 leaves it off.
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
 *  The board's buttons and touch screen are started too, and its motion sensor if motion_rate isn't
 *  0. If one of them doesn't answer, that is logged and the display is still created. Each is started
 *  once and stays on when the display is destroyed. The motion sensor keeps the first rate that it
 *  was given.
 *
 *  A program that draws without a pause should call vTaskDelay(1) about once a second. Otherwise
 *  ESP-IDF's idle task may never run, and its watchdog logs an error every 5 seconds.
 *  @note Name the board that the program runs on. Another board's panel usually stays dark, with
 *  nothing logged, as most of these panels are only written to.
 *  @note On Waveshare's board and on LilyGO's T-Display-S3-AMOLED with touch, the board's I2C bus
 *  takes I2C_NUM_0 and ESP-IDF's i2c_master driver, whose own logs are turned off. A program for one
 *  of them can't use ESP-IDF's older I2C driver as well.
 *  @note On the same two boards, the touch screen installs ESP-IDF's GPIO interrupt service, unless
 *  the program has. If the program calls gpio_install_isr_service() later, it returns
 *  ESP_ERR_INVALID_STATE. That isn't a failure, as the service is there to use.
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

/** A board's buttons: bits of what sr_esp32_board_read_buttons() returns. */
typedef enum
{
    SR_ESP32_BUTTON_1 = 1 << 0, ///< The first button: BOOT on every board so far.
    SR_ESP32_BUTTON_2 = 1 << 1  ///< The second button.
} sr_esp32_button_t;

/**
 *  Reads the board's buttons. Call this function once a frame, and compare what it returns with the
 *  last call's to find the buttons that were just pressed. A button's contacts can bounce, so calls
 *  less than about 10 ms apart may see one press as several.
 *  @return the buttons that are held now, as #sr_esp32_button_t bits. 0 before a display has been
 *  created.
 */
uint32_t sr_esp32_board_read_buttons(void);

/** The most fingers that can be down at once. A finger's number is below this. */
#define SR_ESP32_BOARD_FINGERS_MAX 2

/** The most touches in one read: each finger goes down and is lifted. */
#define SR_ESP32_BOARD_TOUCHES_MAX (2 * SR_ESP32_BOARD_FINGERS_MAX)

/** What a finger did. */
typedef enum
{
    SR_ESP32_TOUCH_DOWN,    ///< The finger touched the screen.
    SR_ESP32_TOUCH_MOVE,    ///< The finger moved.
    SR_ESP32_TOUCH_UP,      ///< The finger was lifted.
    SR_ESP32_TOUCH_CANCEL   ///< The controller lost the finger: ignore what it was doing.
} sr_esp32_touch_type_t;

/** Something that a finger did, and where. */
typedef struct
{
    sr_esp32_touch_type_t type; ///< What the finger did.
    uint32_t finger;            ///< Which finger it was: the lowest number that was free when it went down, kept until it is lifted or cancelled.
    int32_t x;                  ///< The column in the backbuffer, however the display is turned.
    int32_t y;                  ///< The row in the backbuffer.
} sr_esp32_touch_t;

/** What fingers did since the last read, as sr_esp32_board_read_touch() gives it. */
typedef struct
{
    uint32_t count;                                         ///< How many touches there are.
    sr_esp32_touch_t touches[SR_ESP32_BOARD_TOUCHES_MAX];   ///< The touches, in order. A quick tap is a down and an up in one read.
    bool key;                                               ///< Whether the touch key is held: the circle below the screen of the T-Display-S3-AMOLED with touch. False on the other boards.
    bool held;                                              ///< Whether the screen or the touch key is being touched, even by more fingers than the controller can place, which are in no touch.
} sr_esp32_board_touch_t;

/**
 *  Reads the touch screen. Call this function once a frame. It asks the touch controller only when
 *  there can be something new, which takes less than a millisecond.
 *
 *  The controllers of today's boards place one finger. A second finger on a CST816 or CST820 (the
 *  T-Display-S3-AMOLED's and the Waveshare V2's) cancels the first, and nothing but held is given
 *  until one finger is left. On the Waveshare V1's FT3168, the touch jumps to the newer finger.
 *
 *  The screen can also be read while the panel is off, such as to turn it on at a touch.
 *  @param[out] touch   what fingers did since the last call. It has no touches on a board without a
 *                      touch screen, or while there is no display.
 */
void sr_esp32_board_read_touch(sr_esp32_board_touch_t* touch);

/** A vector along the backbuffer's axes: x points right, y down and z into the screen. */
typedef struct
{
    sr_fixed_t x;   ///< Positive to the right.
    sr_fixed_t y;   ///< Positive down.
    sr_fixed_t z;   ///< Positive away from the viewer.
} sr_esp32_axes_t;

/** The motion sensor's readings, as sr_esp32_board_read_motion() gives them. */
typedef struct
{
    sr_esp32_axes_t acceleration;   ///< The acceleration in g. At rest it points down: 0, 1, 0 for a screen that is held upright.
    sr_esp32_axes_t rotation_rate;  ///< The rotation rate in degrees a second, positive clockwise when looking along each axis.
    uint64_t micros;                ///< When the newest sample was read, on the clock of esp_timer_get_time().
    uint32_t sample_count;          ///< How many samples the readings are the mean of. 0 if there are no new ones: the readings are then the last ones.
} sr_esp32_motion_t;

/**
 *  Reads the mean of the motion sensor's samples since the last call, turned with the display. The
 *  gyroscope's bias is learnt whenever the board keeps still for a second, then taken out.
 *
 *  The sensor keeps its last 16 samples, so a call that comes later than that misses the older ones.
 *  Reading all 16 takes about 4 ms. For the first 100 ms or so the sensor settles, and sample_count
 *  is 0 with readings of 0.
 *  @param[out] motion  the readings.
 *  @return false, without changing motion, if the board has no sensor, if the sensor didn't answer when
 *  it was started, if sr_esp32_board_args_t::motion_rate was 0 or if there is no display.
 */
bool sr_esp32_board_read_motion(sr_esp32_motion_t* motion);

/** Where a board's power comes from. */
typedef enum
{
    SR_ESP32_POWER_UNKNOWN,     ///< The board can't tell. LilyGO's boards can't tell a battery from one that is charging.
    SR_ESP32_POWER_BATTERY,     ///< The battery.
    SR_ESP32_POWER_CHARGING,    ///< External power, which is charging the battery.
    SR_ESP32_POWER_EXTERNAL     ///< External power, without a battery that is charging.
} sr_esp32_power_source_t;

/** A board's power, as sr_esp32_board_read_power() gives it. */
typedef struct
{
    sr_esp32_power_source_t source; ///< Where the power comes from.
    int8_t battery_percent;         ///< The battery's charge, from 0 to 100, or -1 if the board can't tell.
    uint16_t battery_millivolts;    ///< The battery's voltage, or 0 if it can't be read.
} sr_esp32_power_t;

/**
 *  Reads the board's power. The hardware is read once a second at most, which takes up to a
 *  millisecond. Calls in between give the last reading.
 *
 *  The first call starts what reads the power. On LilyGO's boards that takes ESP-IDF's ADC unit 1
 *  (ADC_UNIT_1) for good: a program that reads that unit itself can't call this function as well.
 *  @param[out] power   the power.
 *  @return false, without changing power, if the power can't be read or no display has been created.
 */
bool sr_esp32_board_read_power(sr_esp32_power_t* power);

/** The most bytes that one call of sr_esp32_board_write_serial() can write. */
#define SR_ESP32_BOARD_SERIAL_WRITE_MAX 1024

/**
 *  Starts the serial port that a board is flashed through: the ESP32-S3's USB Serial/JTAG port, or
 *  UART0 in QEMU. This function can be called before the display is created. The port stays started,
 *  and another call changes nothing.
 *
 *  The port is the program's own until this function is called. Afterwards the program can't install
 *  ESP-IDF's driver for the port or use Arduino's Serial on it. What printf() and ESP-IDF's log print
 *  can still go to the same port, in the middle of what the program writes.
 *
 *  The port's buffers take about 1.3 KB of internal RAM, or 4.3 KB in QEMU. On a board, only a program
 *  that calls this function links ESP-IDF's driver for the port, whose code takes another 4 KB of
 *  internal RAM.
 *  @param board    the board that the program runs on.
 *  @return false, with the reason logged, if the port can't be started, such as when the program has
 *  installed ESP-IDF's driver for it.
 */
bool sr_esp32_board_start_serial(const sr_esp32_board_t* board);

/**
 *  Writes bytes to the serial port, all of them or none. They are sent after the call returns. Any
 *  task can call this function, but not an interrupt.
 *  @param bytes        the bytes, which are copied.
 *  @param byte_count   how many bytes there are, up to #SR_ESP32_BOARD_SERIAL_WRITE_MAX.
 *  @param wait_ms      how long to wait for room in the port's buffer, in milliseconds. With 0 the
 *                      call never waits, so a computer that isn't reading can't stall the program.
 *  @return false if nothing was written: there was no room in that time, there were too many bytes
 *  or the port isn't started.
 */
bool sr_esp32_board_write_serial(const void* bytes, uint32_t byte_count, uint32_t wait_ms);

/**
 *  Reads bytes that the computer has sent, without waiting for any. Call this function once a frame,
 *  until it returns 0: the port holds 256 bytes, and what comes while it is full can be lost.
 *  @param[out] bytes       the bytes.
 *  @param byte_count_max   the most bytes to read.
 *  @return how many bytes were read, which can be fewer than there are. 0 if there are none or the
 *  port isn't started.
 */
uint32_t sr_esp32_board_read_serial(void* bytes, uint32_t byte_count_max);

#ifdef __cplusplus
}
#endif
