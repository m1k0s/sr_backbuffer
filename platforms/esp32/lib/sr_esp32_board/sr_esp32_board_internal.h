#pragma once

// What the boards of sr_esp32_board.h are made of, which its users don't see.

// 1 where the boards can be built: for the chip that they have, in the pixel format that their
// panels take. The files here are empty anywhere else, as a package compiles all of them for a
// program that may use sr_esp32.h alone.
#if defined(ESP_PLATFORM)
#include <sdkconfig.h>
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3) && !defined(SR_PIXEL_RGB565) && !defined(SR_PIXEL_XRGB8888)
#define SR_ESP32_BOARD_BUILT 1
#else
#define SR_ESP32_BOARD_BUILT 0
#endif

#if SR_ESP32_BOARD_BUILT

#include <stdbool.h>
#include <stdint.h>
#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include "sr_backbuffer.h"
#include "sr_esp32_board.h"

#ifdef __cplusplus
extern "C" {
#endif

// A board's panel, which sr_esp32_board.c makes a display of. Each driver is written for one board's
// wiring and keeps its own state, as a board has one panel. Call its functions from one task, the
// one that draws. Those that send the panel commands (all but create_display, send and wait) are for
// between frames, and wait for what is being sent.
typedef struct
{
    // Starts the panel, showing nothing in particular, at sr_display_rotation_0 and its default
    // brightness. If it was started before, turns it on again, at the brightness it had. landscape
    // is whether it will be turned by 90 or 270 degrees: the memory that takes is then allocated
    // now, and kept. Returns the first failure, having logged which step it was. What was started by
    // then is left so.
    esp_err_t (*start)(bool landscape);

    // Turns the panel's picture. Returns a failure having logged it, or ESP_ERR_NO_MEM without the
    // memory for landscape if start wasn't told of it: turn the panel back, as it may be part way.
    esp_err_t (*turn)(sr_display_rotation_t rotation);

    // Creates the display of a panel that esp_lcd drives, once it has started, with
    // sr_esp32_display_create, which does the sending and the waiting: send and wait are NULL. It
    // leaves the worker thread to sr_esp32_board.c. Returns NULL having logged why. NULL for a driver
    // with a send and a wait of its own, so that only the boards that use sr_esp32's display link it.
    sr_display_t* (*create_display)(uint16_t width, uint16_t height, uint16_t band_rows, sr_allocator_t allocator);

    // Starts sending w x h pixels, rows back to back, to x, y of the picture as it is turned, once
    // what was sent before has been. Returns while they are being sent by DMA from where they are,
    // so they are in DMA-capable memory, in the panel's byte order (SR_PIXEL_RGB565_SWAPPED), and
    // don't change until wait returns. A driver can write over them (the SH8601's does, in
    // landscape, where it takes bands of whole rows, a multiple of 4 of them).
    void (*send)(sr_pixel_t* pixels, uint16_t x, uint16_t y, uint16_t w, uint16_t h);

    // Waits until the pixels of the last send have been sent.
    void (*wait)(void);

    // Turns the picture off and puts the panel to sleep, or wakes it and turns the picture on. It
    // keeps its rotation and brightness, but not always its pixels.
    void (*set_on)(bool on);

    // Sets the brightness, from 0 (the darkest: a backlight is off) to 255, or the panel's default
    // for a negative level. Call it while the panel is on. It lasts while the panel is off.
    void (*set_brightness)(int32_t level);
} panel_driver_t;

extern const panel_driver_t sr_esp32_panel_qemu;    // The window of Espressif's QEMU.
extern const panel_driver_t sr_esp32_panel_rm67162; // LilyGO's T-Display-S3-AMOLED, with touch or without.
extern const panel_driver_t sr_esp32_panel_sh8601;  // Waveshare's ESP32-S3-Touch-AMOLED-1.8: V1's SH8601 and V2's CO5300.
extern const panel_driver_t sr_esp32_panel_st7789;  // LilyGO's T-Display-S3.

// How a board wires what the drivers below read. A board sets what its drivers take and no more.
typedef struct
{
    int8_t button_pins[2];      // the GPIO of each button in turn (sr_esp32_button_t), low while it is held, or -1 for none
    int8_t i2c_sda;             // the I2C bus, which all of a board's I2C devices share
    int8_t i2c_scl;
    int8_t touch_interrupt_pin; // the GPIO that the touch controller pulls low when it has something to report
    sr_display_rotation_t touch_rotation;   // how the display is turned when the touch controller's coordinates are the backbuffer's
    int8_t motion_axes[3];      // the motion sensor's axes along the backbuffer's x (right), y (down) and z (into the screen) at sr_display_rotation_0: 1, 2 or 3 for its x, y or z, negative for the opposite
    int8_t battery_adc_pin;     // the GPIO that reads the battery through a 1:2 divider
} board_wiring_t;

// The drivers below are called from the task that draws: start once, and read only if it returned
// true.

// A board's buttons.
typedef struct
{
    // Starts them. Returns false if they can't be read.
    bool (*start)(const board_wiring_t* wiring);

    // Returns those held now: sr_esp32_button_t bits.
    uint32_t (*read)(void);
} buttons_driver_t;

extern const buttons_driver_t sr_esp32_buttons_gpio;    // Each on a GPIO of its own.

// The most fingers that any of the touch controllers can report at once (the FT3x68's registers;
// the boards' controllers report one).
#define TOUCH_POINTS_MAX SR_ESP32_BOARD_FINGERS_MAX

// What a touch controller's read returns when more fingers are down than it can place (a second on a
// CST816): it can't say where any of them is.
#define TOUCH_TOO_MANY -2

// A finger on the screen, in the controller's own coordinates.
typedef struct
{
    uint8_t id;         // the controller's number for the finger, below TOUCH_POINTS_MAX, kept while it's down
    uint16_t x;
    uint16_t y;
    bool lifted;        // it touched at x, y and lifted between two reads: a tap no read saw down
} touch_point_t;

// A touch controller. sr_esp32_board_input.c handles its interrupt.
typedef struct
{
    // Starts it. Returns false if it doesn't answer.
    bool (*start)(const board_wiring_t* wiring);

    // Reads the fingers on the screen now into points (TOUCH_POINTS_MAX of them) and returns how
    // many there are, -1 if the controller didn't answer (a CST816 asleep, say), or
    // TOUCH_TOO_MANY. A point can be one already lifted, a tap between this read and the last
    // (from a controller that recognises taps: the CST816). key is set to whether the
    // controller's touch key is held (the CST816 on the T-Display-S3-AMOLED reports the circle
    // below its screen as a point of its own); always false for controllers without one.
    int32_t (*read)(touch_point_t* points, bool* key);
} touch_driver_t;

extern const touch_driver_t sr_esp32_touch_cst816;  // Hynitron's CST816 and CST820 on the I2C bus.
extern const touch_driver_t sr_esp32_touch_ft3x68;  // FocalTech's FT3168 on the I2C bus.

// The units of a motion sensor's readings: this many to a g and to a degree a second.
#define MOTION_PER_G        4096
#define MOTION_PER_DPS      16

// A motion sensor: an accelerometer and a gyroscope.
typedef struct
{
    // Starts it at the rate nearest to rate samples a second that it has, which goes in
    // *actual_rate. Returns false if it doesn't answer.
    bool (*start)(const board_wiring_t* wiring, uint32_t rate, uint32_t* actual_rate);

    // Reads the samples taken since the last read and adds them to acceleration and rotation_rate
    // (x, y and z each, along the sensor's axes, in MOTION_PER_G and MOTION_PER_DPS), which the
    // caller clears. Returns how many there were, or -1 if it didn't answer. A sample in
    // acceleration is what the sensor measures, the opposite of gravity at rest.
    int32_t (*read)(int32_t acceleration[3], int32_t rotation_rate[3]);
} motion_driver_t;

extern const motion_driver_t sr_esp32_motion_qmi8658;   // QST's QMI8658 on the I2C bus.

// What reads a board's power.
typedef struct
{
    // Starts it. Returns false if it doesn't answer.
    bool (*start)(const board_wiring_t* wiring);

    // Reads the power now, which takes up to a millisecond. Returns false, leaving power alone, if
    // it can't be read.
    bool (*read)(sr_esp32_power_t* power);
} power_driver_t;

extern const power_driver_t sr_esp32_power_adc;     // A battery's voltage on an ADC pin.
extern const power_driver_t sr_esp32_power_axp2101; // X-Powers' AXP2101 on the I2C bus.

// The bytes of its serial port that a driver holds until they are sent, and until they are read.
#define SERIAL_TX_BUFFER    SR_ESP32_BOARD_SERIAL_WRITE_MAX
#define SERIAL_RX_BUFFER    256

// A serial port. Unlike the other drivers', its write is called from any task.
typedef struct
{
    // Installs ESP-IDF's driver for the port.
    esp_err_t (*start)(void);

    // Writes byte_count bytes, from 1 to SR_ESP32_BOARD_SERIAL_WRITE_MAX, all or none, waiting up to
    // wait for room. Returns false if they weren't written.
    bool (*write)(const void* bytes, uint32_t byte_count, TickType_t wait);

    // Reads up to byte_count_max of the bytes that have come and returns how many it read.
    uint32_t (*read)(void* bytes, uint32_t byte_count_max);
} serial_driver_t;

extern const serial_driver_t sr_esp32_serial_uart;  // UART0.
extern const serial_driver_t sr_esp32_serial_usb;   // The ESP32-S3's USB Serial/JTAG port.

// Which serial port a board is flashed through. It is a value and not a driver, which every program
// that names the board would link: 4 KB of internal RAM for the code of ESP-IDF's ring buffer alone.
// sr_esp32_board_serial.c has the drivers, which a program that starts the port links, both of them.
typedef enum
{
    serial_port_usb,
    serial_port_uart
} serial_port_t;

// A board's drivers. Each board is in a file of its own (board_*.c), so that a program links the
// drivers of the boards that it names alone. The linker drops the code of a driver that nothing
// calls, but not ESP-IDF's I2C and ADC drivers, once anything it links refers to them: a check at
// start-up stops a program which uses ESP-IDF's older driver of the same kind as well.
// A driver is NULL where the board lacks what it reads.
struct sr_esp32_board_drivers_t
{
    const panel_driver_t* panel;
    const buttons_driver_t* buttons;
    const touch_driver_t* touch[2];     // for a board that comes with either of two: the first that answers is used
    const motion_driver_t* motion;
    const power_driver_t* power;
    serial_port_t serial_port;
    board_wiring_t wiring;
};

// The display of the board that was started (sr_esp32_board()), or NULL when it has none.
const sr_display_t* sr_esp32_board_display(void);

// Starts the board's buttons and touch screen, and its motion sensor unless motion_rate is 0. Called
// whenever a display has been created, it starts each once. Power starts at its first read.
void sr_esp32_board_start_input(uint16_t motion_rate);

#ifdef __cplusplus
}
#endif

#endif
