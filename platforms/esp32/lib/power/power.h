#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A board's power, picked by its POWER_* define as lib/touch's controllers are by TOUCH_*:
// POWER_ADC reads the battery's voltage through a 1:2 divider on an ADC pin, POWER_AXP2101 asks
// the AXP2101 power management chip on I2C. The board's wiring (config.h) gives the pins.
// Both are read on the thread that calls them, which for an I2C chip must be the one that
// reads the other devices on its bus.

// Where the power comes from, as platform_power_source_t says it.
typedef enum
{
    POWER_SOURCE_UNKNOWN,
    POWER_SOURCE_BATTERY,
    POWER_SOURCE_CHARGING,
    POWER_SOURCE_EXTERNAL
} power_source_t;

typedef struct
{
    power_source_t source;
    int32_t percent;        // the battery's charge, 0 to 100, or -1 if there is none or it can't tell
    uint32_t millivolts;    // the battery's voltage, or 0 if it isn't read
} power_reading_t;

#if defined(POWER_ADC)
// Sets up the ADC pin: false if it can't be read.
bool power_init(int32_t pin);
#elif defined(POWER_AXP2101)
// Starts the I2C bus on sda and scl (it can already be started, by the touch controller),
// checks the chip answers and turns on its battery voltage measurement and fuel gauge: false
// if it doesn't answer.
bool power_init(int32_t sda, int32_t scl);
#endif

// Reads the power now: false if it couldn't be read, and reading is left alone. Each call takes
// up to a millisecond: call it about once a second.
bool power_read(power_reading_t* reading);

#ifdef __cplusplus
}
#endif
