#pragma once

// What a board has besides its panel: its power. It is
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
