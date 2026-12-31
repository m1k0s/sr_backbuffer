#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <driver/i2c_master.h>

#ifdef __cplusplus
extern "C" {
#endif

// The board's I2C bus, which its touch controller, motion sensor and power chip share (lib/touch,
// lib/imu, lib/power): ESP-IDF's i2c_master driver, which allows one image no other I2C driver.
// The first device added starts the bus on its pins; every device is then on the same pins.
// Transfers wait up to 50 ms for a device, and block the calling task until they end.

// Whether a device answers at address on the bus on sda and scl, starting the bus if it isn't
// yet: false also if the bus can't be started or is on other pins.
bool sr_esp32_board_i2c_probe(int32_t sda, int32_t scl, uint8_t address);

// Adds the device at address, clocked at hz, to the bus on sda and scl, starting the bus if it
// isn't yet, into *device: false if the bus can't be started, is on other pins, or nothing
// answers at address.
bool sr_esp32_board_i2c_add(int32_t sda, int32_t scl, uint8_t address, uint32_t hz, i2c_master_dev_handle_t* device);

// Writes value to the device's register reg: false if it doesn't answer.
bool sr_esp32_board_i2c_write(i2c_master_dev_handle_t device, uint8_t reg, uint8_t value);

// Reads length bytes from the device's registers from reg on (reg written, then read after a
// repeated start): false if it doesn't answer.
bool sr_esp32_board_i2c_read(i2c_master_dev_handle_t device, uint8_t reg, uint8_t* data, uint32_t length);

#ifdef __cplusplus
}
#endif
