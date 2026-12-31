#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// FocalTech's FT3x68 (the FT3168 on the ESP32-S3-Touch-AMOLED-1.8's original board).
// Registers as Waveshare's Arduino_FT3x68 (Arduino_DriveBus) and FocalTech's other
// controllers lay them out, with room for two fingers; the FT3168 on that board reports one
// (the second's registers read 0xFF), and with two down it follows the newer one, its
// position jumping there with nothing to tell it from a quick swipe.
//
// Its reset is on the board's TCA9554 I/O expander (pin 2), whose pins start as inputs pulled
// high, so it's out of reset without touching the expander (pulsing the expander's pins kept
// the original board's panel dark).

#include "sr_esp32_board_i2c.h"

#define TOUCH_ADDRESS       0x38
#define TOUCH_I2C_HZ        400000

// From register 0x02: the number of fingers (low 4 bits), then 6 bytes per finger from 0x03:
// x (12 bits, the event in the top 2: 0 down, 1 up, 2 contact, 3 none), y (12 bits, the
// finger in the top 4), weight and area.
#define TOUCH_REG_STATUS    0x02
#define TOUCH_POINT_LENGTH  6
#define TOUCH_READ_LENGTH   (1 + TOUCH_POINTS_MAX * TOUCH_POINT_LENGTH)
#define TOUCH_EVENT_UP      1
#define TOUCH_EVENT_NONE    3

static i2c_master_dev_handle_t touch_device;

static bool ft3x68_start(const board_wiring_t* wiring)
{
    return sr_esp32_board_i2c_add(wiring->i2c_sda, wiring->i2c_scl, TOUCH_ADDRESS, TOUCH_I2C_HZ, &touch_device);
}

static int32_t ft3x68_read(touch_point_t* points, bool* key)
{
    *key = false;
    uint8_t data[TOUCH_READ_LENGTH];
    if (!sr_esp32_board_i2c_read(touch_device, TOUCH_REG_STATUS, data, sizeof(data)))
    {
        return -1;
    }

    uint32_t reported = data[0] & 0x0F;
    if (reported > TOUCH_POINTS_MAX)
    {
        reported = TOUCH_POINTS_MAX;
    }
    int32_t count = 0;
    for (uint32_t i = 0; i < reported; ++i)
    {
        const uint8_t* point = &data[1 + i * TOUCH_POINT_LENGTH];
        const uint32_t event = point[0] >> 6;
        const uint32_t id = point[2] >> 4;
        if (event == TOUCH_EVENT_UP || event == TOUCH_EVENT_NONE || id >= TOUCH_POINTS_MAX)
        {
            continue;
        }
        points[count].id = (uint8_t)id;
        points[count].x = (uint16_t)(((point[0] & 0x0F) << 8) | point[1]);
        points[count].y = (uint16_t)(((point[2] & 0x0F) << 8) | point[3]);
        points[count].lifted = false;
        ++count;
    }
    return count;
}

const touch_driver_t sr_esp32_touch_ft3x68 =
{
    .start = &ft3x68_start,
    .read = &ft3x68_read,
};

#endif
