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
// It's read once a frame, so a tap can touch and lift between two reads. Register 0x01 holds
// the gesture it last recognised (0x05 a single tap), and 0x03 to 0x06 where the finger last
// was: a read that finds no finger and the tap there reports a lifted point, unless the last
// read found that gesture too (the register still holds it) or a read has found a finger since
// the last new gesture (0 is none) found with none: the tap is that finger's, seen down. The
// tap can come after a read has found the finger gone, at the interrupt that follows, hundreds
// of milliseconds later: taken for a missed tap, every tap was two. A finger found claims the
// next gesture for TOUCH_GESTURE_LATE_MS, so that a long press (its gesture found while held)
// hides a missed tap for no longer. The second of two missed taps in a row is still lost if
// the controller keeps the gesture until the next one.
//
// It sleeps after a few seconds without a touch, and doesn't answer on I2C until a touch
// wakes it (and pulls its interrupt low), so read it only after an interrupt or while a
// finger is down.

#include <Arduino.h>
#include <Wire.h>
#include "touch.h"

#define TOUCH_ADDRESS       0x15
#define TOUCH_I2C_HZ        400000

// From register 0x00: 0x01 the gesture, 0x02 the number of fingers (low 4 bits), 0x03 and
// 0x04 x (12 bits, the event in the top 2), 0x05 and 0x06 y (12 bits, the finger in the top 4).
#define TOUCH_REG_STATUS    0x00
#define TOUCH_READ_LENGTH   7
#define TOUCH_GESTURE_TAP   0x05

// Where the T-Display-S3-AMOLED's touch version reports the circle printed below its screen
// (LilyGO_AMOLED.cpp's setCenterButtonCoordinate), past the edge of the panel.
#define TOUCH_KEY_X         600
#define TOUCH_KEY_Y         120

#define TOUCH_QUIET_MS      500
#define TOUCH_GESTURE_LATE_MS 1000

// Since a report of two fingers, until TOUCH_QUIET_MS without one of any.
static bool s_too_many = false;
static uint32_t s_last_touched_ms = 0;
// The gesture the last read found.
static uint8_t s_last_gesture = 0;
// A read has found a finger since the last new gesture (not 0, none) found with none.
static bool s_gesture_claimed = false;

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
    const bool gesture_seen = data[1] == s_last_gesture;
    s_last_gesture = data[1];
    const bool claimed = s_gesture_claimed && now - s_last_touched_ms < TOUCH_GESTURE_LATE_MS;
    if (count == 0 && !gesture_seen && data[1] != 0)
    {
        s_gesture_claimed = false;
    }
    if (s_too_many && now - s_last_touched_ms >= TOUCH_QUIET_MS)
    {
        s_too_many = false;
    }
    if (count > 0)
    {
        s_last_touched_ms = now;
        s_gesture_claimed = true;
    }
    if (count > 1)
    {
        s_too_many = true;
    }
    if (s_too_many)
    {
        return TOUCH_TOO_MANY;
    }
    const bool missed_tap = count == 0 && data[2] != 0xFF && data[1] == TOUCH_GESTURE_TAP && !gesture_seen && !claimed;
    if (count == 0 && !missed_tap)
    {
        return 0;
    }
    const uint16_t x = (uint16_t)(((data[3] & 0x0F) << 8) | data[4]);
    const uint16_t y = (uint16_t)(((data[5] & 0x0F) << 8) | data[6]);
    if (x == TOUCH_KEY_X && y == TOUCH_KEY_Y)
    {
        // A missed tap on the key is left out: key says only whether it's held.
        *key = !missed_tap;
        return 0;
    }
    points[0].id = 0;
    points[0].x = x;
    points[0].y = y;
    points[0].lifted = missed_tap;
    return 1;
}

#endif
