#pragma once

// What a board has besides its panel: its buttons, touch screen, motion sensor and power. It is
// private, for the platform (main_esp32.cpp): sr_esp32_board.h has nothing of it.
//
// Each has a function that starts it and one that reads it. Start each once, when
// sr_esp32_board_display_create() has started the board, and read it from the task that draws, as
// most of them share the board's I2C bus. What the board lacks reads as nothing, and so does what
// doesn't answer when it is started, which is logged.

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef __cplusplus
extern "C" {
#endif

// A board's buttons: bits of what sr_esp32_board_read_buttons returns.
typedef enum
{
    SR_ESP32_BUTTON_1 = 1 << 0,     // BOOT on every board
    SR_ESP32_BUTTON_2 = 1 << 1
} sr_esp32_button_t;

void sr_esp32_board_start_buttons(void);

// Returns the buttons held now: sr_esp32_button_t bits.
uint32_t sr_esp32_board_read_buttons(void);

// What a finger did.
typedef enum
{
    SR_ESP32_TOUCH_DOWN,    // it touched the screen
    SR_ESP32_TOUCH_MOVE,    // it moved
    SR_ESP32_TOUCH_UP,      // it was lifted
    SR_ESP32_TOUCH_CANCEL   // the controller lost it: ignore what it was doing
} sr_esp32_touch_type_t;

// Something a finger did, where it did it.
typedef struct
{
    sr_esp32_touch_type_t type;
    uint32_t finger;            // which finger: the lowest number free when it went down, kept until it is lifted or lost
    int32_t x;                  // the column in the backbuffer, however the display is turned
    int32_t y;                  // the row
} sr_esp32_touch_t;

// The most fingers that are down at once, and so what a finger's number is below.
#define SR_ESP32_BOARD_FINGERS_MAX 2
// The most that they do between two reads: each goes down and is lifted.
#define SR_ESP32_BOARD_TOUCHES_MAX (2 * SR_ESP32_BOARD_FINGERS_MAX)

// What fingers did since the last read.
typedef struct
{
    uint32_t count;             // how many touches follow
    sr_esp32_touch_t touches[SR_ESP32_BOARD_TOUCHES_MAX];   // in order: a quick tap is a down and an up in one read
    bool key;                   // the touch key is held: the circle below the T-Display-S3-AMOLED's screen
    bool held;                  // the screen or the key is touched, even by more fingers than the controller can place, which are in no touch
} sr_esp32_board_touch_t;

void sr_esp32_board_start_touch(void);

// Reads the touch screen. Call it once a frame: it asks the controller only once the controller has
// interrupted, and while the screen is held, as a controller needn't interrupt when the last finger
// is lifted, nor while one keeps still.
void sr_esp32_board_read_touch(sr_esp32_board_touch_t* touch);

// A vector along the backbuffer's axes: x right, y down and z into the screen.
typedef struct
{
    sr_fixed_t x;
    sr_fixed_t y;
    sr_fixed_t z;
} sr_esp32_axes_t;

// The motion sensor's readings.
typedef struct
{
    sr_esp32_axes_t acceleration;   // in g. At rest it points down: 0, 1, 0 for a screen held upright
    sr_esp32_axes_t rotation_rate;  // in degrees a second, positive clockwise looking along each axis
    uint64_t micros;                // when the newest sample was read, on esp_timer_get_time()'s clock
    uint32_t sample_count;          // how many samples the readings are the mean of, or 0 if there are none new: the readings are then the last ones
} sr_esp32_motion_t;

// Starts the motion sensor at the rate nearest to this many samples a second that it has. 0 leaves
// it off.
void sr_esp32_board_start_motion(uint32_t rate);

// Reads the mean of the samples since the last call, turned with the display. The gyroscope's bias
// is learnt while the board keeps still for a second, then taken out. Returns false, leaving motion
// alone, if the sensor is off or the board has none.
bool sr_esp32_board_read_motion(sr_esp32_motion_t* motion);

// Where a board's power comes from.
typedef enum
{
    SR_ESP32_POWER_UNKNOWN,     // the board can't tell
    SR_ESP32_POWER_BATTERY,     // its battery
    SR_ESP32_POWER_CHARGING,    // external power, which is charging the battery
    SR_ESP32_POWER_EXTERNAL     // external power, without a battery that is charging
} sr_esp32_power_source_t;

// A board's power.
typedef struct
{
    sr_esp32_power_source_t source;
    int8_t battery_percent;         // the battery's charge, 0 to 100, or -1 if the board can't tell
    uint16_t battery_millivolts;    // its voltage, or 0 if it isn't read
} sr_esp32_power_t;

void sr_esp32_board_start_power(void);

// Reads the board's power. The hardware is read once a second at most, which takes up to a
// millisecond: calls between give the last reading. Returns false, leaving power alone, if it can't
// be read.
bool sr_esp32_board_read_power(sr_esp32_power_t* power);

#ifdef __cplusplus
}
#endif
