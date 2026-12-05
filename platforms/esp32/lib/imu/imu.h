#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// A motion sensor (accelerometer and gyroscope) on I2C, picked by its IMU_* define
// (IMU_QMI8658), as lib/touch's controllers are by TOUCH_*. The board's wiring (config.h) gives
// the pins and how the chip is mounted; the caller turns the chip's axes into the screen's.

// The readings' units: imu_read's sums are in these per g and per degree a second.
#define IMU_PER_G           4096
#define IMU_PER_DPS         16

// Starts the I2C bus on sda and scl (it can already be started, by the touch controller),
// checks the sensor answers and starts it at the rate nearest rate_hz it has, which goes in
// *actual_hz: false if it doesn't answer.
bool imu_init(int32_t sda, int32_t scl, uint32_t rate_hz, uint32_t* actual_hz);

// Reads the samples taken since the last read and adds them to acceleration and rotation_rate
// (x, y and z each, along the chip's axes, in IMU_PER_G and IMU_PER_DPS), which the caller
// clears: returns how many, 0 if none, or -1 if the sensor didn't answer. A sample in
// acceleration is what the chip measures, the opposite of gravity at rest.
int32_t imu_read(int32_t acceleration[3], int32_t rotation_rate[3]);

#ifdef __cplusplus
}
#endif
