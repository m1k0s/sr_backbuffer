#pragma once

// What a board has besides its panel: its motion sensor and power. It is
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
