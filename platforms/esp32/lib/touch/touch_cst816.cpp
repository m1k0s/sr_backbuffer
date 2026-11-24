#if defined(TOUCH_CST816)

// Hynitron's CST816 family (the CST816T on the T-Display-S3-AMOLED's touch version, the CST820
// on the ESP32-S3-Touch-AMOLED-1.8 V2): one finger. Registers as LilyGO's SensorLib reads them
// (TouchDrvCST816.cpp, MIT License, Copyright (c) 2023 lewis he).
//
// It places one finger. When a second lands it reports two for about 100 ms (with the first
// one's position), then reports them lifted although they aren't; while they move it reports
// one finger or the other, or somewhere neither is, lifting them again now and then (up to
// 250 ms apart in a log of it), and while they keep still, none. So from a report of two
// fingers until it has reported none for TOUCH_QUIET_MS (read every frame meanwhile),
// touch_read returns TOUCH_TOO_MANY: the touch is cancelled, and the next starts when one
// finger is left or touches again. Two fingers held still for longer than that and then
// moved can still be reported as one.
//
// It sleeps after a few seconds without a touch, and doesn't answer on I2C until a touch
// wakes it (and pulls its interrupt low), so read it only after an interrupt or while a
// finger is down.

#include <Arduino.h>
#include <Wire.h>
#include "touch.h"

#define TOUCH_ADDRESS       0x15
#define TOUCH_I2C_HZ        400000

// From register 0x00: 0x02 the number of fingers (low 4 bits), 0x03 and 0x04 x (12 bits,
// the event in the top 2), 0x05 and 0x06 y (12 bits, the finger in the top 4).
#define TOUCH_REG_STATUS    0x00
#define TOUCH_READ_LENGTH   7

// Where the T-Display-S3-AMOLED's touch version reports the circle printed below its screen
// (LilyGO_AMOLED.cpp's setCenterButtonCoordinate), past the edge of the panel.
#define TOUCH_KEY_X         600
#define TOUCH_KEY_Y         120

#define TOUCH_QUIET_MS      500

// Since a report of two fingers, until TOUCH_QUIET_MS without one of any.
static bool s_too_many = false;
static uint32_t s_last_touched_ms = 0;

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

    // Some CST816Ts read all 0xFF while they wake.
    const uint32_t count = data[2] == 0xFF ? 0 : data[2] & 0x0F;
    const uint32_t now = millis();
    if (s_too_many && now - s_last_touched_ms >= TOUCH_QUIET_MS)
    {
        s_too_many = false;
    }
    if (count > 0)
    {
        s_last_touched_ms = now;
    }
    if (count > 1)
    {
        s_too_many = true;
    }
    if (s_too_many)
    {
        return TOUCH_TOO_MANY;
    }
    if (count == 0)
    {
        return 0;
    }
    const uint16_t x = (uint16_t)(((data[3] & 0x0F) << 8) | data[4]);
    const uint16_t y = (uint16_t)(((data[5] & 0x0F) << 8) | data[6]);
    if (x == TOUCH_KEY_X && y == TOUCH_KEY_Y)
    {
        *key = true;
        return 0;
    }
    points[0].id = 0;
    points[0].x = x;
    points[0].y = y;
    return 1;
}

#endif
