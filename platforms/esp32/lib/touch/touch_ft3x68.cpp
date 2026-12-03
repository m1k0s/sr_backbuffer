#if defined(TOUCH_FT3X68)

// FocalTech's FT3x68 (the FT3168 on the ESP32-S3-Touch-AMOLED-1.8's original board).
// Registers as Waveshare's Arduino_FT3x68 (Arduino_DriveBus) and FocalTech's other
// controllers lay them out, with room for two fingers; the FT3168 on that board reports one
// (the second's registers read 0xFF), and with two down it follows the newer one, its
// position jumping there with nothing to tell it from a quick swipe.
//
// Its reset is on the board's TCA9554 I/O expander (pin 2), whose pins start as inputs pulled
// high, so it's out of reset without touching the expander (pulsing the expander's pins kept
// the original board's panel dark).

#include <Arduino.h>
#include <Wire.h>
#include "touch.h"

#define TOUCH_ADDRESS       0x38
#define TOUCH_I2C_HZ        400000

// From register 0x02: the number of fingers (low 4 bits), then 6 bytes per finger from 0x03:
// x (12 bits, the event in the top 2: 0 down, 1 up, 2 contact, 3 none), y (12 bits, the
// finger in the top 4), weight and area.
#define TOUCH_REG_STATUS    0x02
#define TOUCH_POINT_LENGTH  6
#define TOUCH_READ_LENGTH   (1 + TOUCH_MAX_POINTS * TOUCH_POINT_LENGTH)
#define TOUCH_EVENT_UP      1
#define TOUCH_EVENT_NONE    3

bool touch_init(int32_t sda, int32_t scl)
{
    Wire.begin((int)sda, (int)scl, TOUCH_I2C_HZ);
    Wire.beginTransmission(TOUCH_ADDRESS);
    return Wire.endTransmission() == 0;
}

int32_t touch_read(touch_point_t* points, bool* key)
{
    *key = false;
    Wire.beginTransmission(TOUCH_ADDRESS);
    Wire.write(TOUCH_REG_STATUS);
    if (Wire.endTransmission(false) != 0)
    {
        return -1;
    }
    uint8_t data[TOUCH_READ_LENGTH];
    if (Wire.requestFrom((uint8_t)TOUCH_ADDRESS, (uint8_t)sizeof(data)) != sizeof(data))
    {
        return -1;
    }
    for (uint32_t i = 0; i < sizeof(data); ++i)
    {
        data[i] = (uint8_t)Wire.read();
    }

    uint32_t reported = data[0] & 0x0F;
    if (reported > TOUCH_MAX_POINTS)
    {
        reported = TOUCH_MAX_POINTS;
    }
    int32_t count = 0;
    for (uint32_t i = 0; i < reported; ++i)
    {
        const uint8_t* point = &data[1 + i * TOUCH_POINT_LENGTH];
        const uint32_t event = point[0] >> 6;
        const uint32_t id = point[2] >> 4;
        if (event == TOUCH_EVENT_UP || event == TOUCH_EVENT_NONE || id >= TOUCH_MAX_POINTS)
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

#endif
