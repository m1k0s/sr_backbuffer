#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A touch controller on I2C, its driver picked by its TOUCH_* define (TOUCH_CST816,
// TOUCH_FT3X68), as lib/lcd's drivers are by LCD_*. A build can take several, for a board that
// comes with either controller: touch_init uses the first that answers. The board's wiring
// (config.h) gives the pins; the caller handles the controller's interrupt.

// The most fingers any of the controllers can report at once (the FT3x68's registers; the
// boards' controllers report one).
#define TOUCH_MAX_POINTS 2

// A finger on the screen, in the controller's own coordinates.
typedef struct
{
    uint8_t id;         // the controller's number for the finger, below TOUCH_MAX_POINTS, kept while it's down
    uint16_t x;
    uint16_t y;
    bool lifted;        // it touched at x, y and lifted between two reads: a tap no read saw down
} touch_point_t;

// Starts the I2C bus on sda and scl and finds the controller: false if none answers.
bool touch_init(int32_t sda, int32_t scl);

// What touch_read returns when more fingers are down than the controller can place (a second
// on a CST816): it can't say where any of them is.
#define TOUCH_TOO_MANY -2

// Reads the fingers on the screen now into points (TOUCH_MAX_POINTS of them) and returns how
// many there are, -1 if the controller didn't answer (a CST816 asleep, say), or
// TOUCH_TOO_MANY. A point can be one already lifted, a tap between this read and the last
// (from a controller that recognises taps: the CST816). key is set to whether the
// controller's touch key is held (the CST816 on the T-Display-S3-AMOLED reports the circle
// below its screen as a point of its own); always false for controllers without one.
int32_t touch_read(touch_point_t* points, bool* key);

// Each driver's touch_init and touch_read, for touch.cpp.
bool touch_cst816_init(int32_t sda, int32_t scl);
int32_t touch_cst816_read(touch_point_t* points, bool* key);
bool touch_ft3x68_init(int32_t sda, int32_t scl);
int32_t touch_ft3x68_read(touch_point_t* points, bool* key);

#ifdef __cplusplus
}
#endif
