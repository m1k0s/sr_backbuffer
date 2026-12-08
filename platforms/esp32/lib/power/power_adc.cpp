#if defined(POWER_ADC)

// A battery read through a 1:2 divider on an ADC pin (the LilyGO T-Display-S3 and
// T-Display-S3-AMOLED's GPIO 4), with no charger status. LilyGO's notes say the pin reads the
// battery only while USB is unplugged: with USB in it reads the charger, above a battery's
// 4.2 V, and with no battery and no USB nothing could run the board. So well above 4.2 V, or
// below what a LiPo runs it on, is external power with the battery unknown; otherwise the
// board could be on its battery or charging it, and the charge is the voltage's on a LiPo's
// discharge curve.

#include <Arduino.h>
#include "power.h"

// Readings averaged a call, each about 20 us.
#define POWER_SAMPLES       16
// Above this, USB is in (a LiPo charges to 4.2 V); below the least, no battery runs the board.
#define POWER_EXTERNAL_MV   4400
#define POWER_LEAST_MV      2500
// A LiPo's voltage at rest at 0%, 5%, ... 100% charge.
static const uint16_t power_curve_mv[] =
{
    3300, 3610, 3690, 3710, 3730, 3750, 3770, 3790, 3800, 3820, 3840,
    3850, 3870, 3910, 3950, 3980, 4020, 4080, 4110, 4150, 4200
};
#define POWER_CURVE_STEPS   (sizeof(power_curve_mv) / sizeof(power_curve_mv[0]) - 1)

static int32_t power_pin = -1;
// The battery's voltage, smoothed over calls: 0 until the first. It moves a quarter of the way
// to each call's, as working hard drops it for a moment.
static uint32_t power_smoothed_mv = 0;

bool power_init(int32_t pin)
{
    if (pin < 0) { return false; }
    power_pin = pin;
    pinMode(pin, ANALOG);
    return true;
}

// The charge, 0 to 100, at a voltage on the curve.
static int32_t power_percent(uint32_t mv)
{
    if (mv <= power_curve_mv[0]) { return 0; }
    for (uint32_t step = 1; step <= POWER_CURVE_STEPS; ++step)
    {
        const uint32_t high = power_curve_mv[step];
        if (mv < high)
        {
            const uint32_t low = power_curve_mv[step - 1];
            return (int32_t)((step - 1) * 5 + ((mv - low) * 5 + (high - low) / 2) / (high - low));
        }
    }
    return 100;
}

bool power_read(power_reading_t* reading)
{
    if (power_pin < 0) { return false; }
    uint32_t sum = 0;
    for (uint32_t i = 0; i < POWER_SAMPLES; ++i)
    {
        sum += analogReadMilliVolts((uint8_t)power_pin);
    }
    // The divider halves it.
    const uint32_t mv = (sum * 2 + POWER_SAMPLES / 2) / POWER_SAMPLES;
    if (mv > POWER_EXTERNAL_MV || mv < POWER_LEAST_MV)
    {
        power_smoothed_mv = 0;
        reading->source = POWER_SOURCE_EXTERNAL;
        reading->percent = -1;
        reading->millivolts = 0;
        return true;
    }
    power_smoothed_mv = power_smoothed_mv == 0 ? mv : (power_smoothed_mv * 3 + mv + 2) / 4;
    reading->source = POWER_SOURCE_UNKNOWN;
    reading->percent = power_percent(power_smoothed_mv);
    reading->millivolts = power_smoothed_mv;
    return true;
}

#endif
