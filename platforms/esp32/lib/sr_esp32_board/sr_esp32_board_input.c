// What a board has besides its panel (sr_esp32_board_input.h): what its drivers read, made into what
// a program uses.
#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

#include <assert.h>
#include <stddef.h>
#include <esp_log.h>
#include <esp_timer.h>

static const char TAG[] = "sr_esp32_board";

static const sr_esp32_board_drivers_t* board_drivers(void)
{
    assert(sr_esp32_board() != NULL);
    return sr_esp32_board()->drivers;
}

// The motion sensor.

static const motion_driver_t* s_motion;     // NULL until started
static sr_esp32_motion_t s_motion_last;     // the last readings, which a call with no new samples gives again

// The gyroscope's bias, which it reads at rest (12 degrees a second on one board), learnt while
// the board keeps still and taken out of every reading: in MOTION_PER_DPS units, 0 until learnt.
// Still is a second in which no call's mean rotation rate on any axis moves more than
// MOTION_STILL_DPS and no mean acceleration more than MOTION_STILL_MG; the second's mean rate is
// then the bias, which each still second after moves a quarter of the way.
#define MOTION_STILL_US     1000000
#define MOTION_STILL_DPS    3
#define MOTION_STILL_MG     30
static struct
{
    int32_t bias[3];
    bool learnt;
    uint64_t start_us;              // when the second began
    int64_t sum[3];                 // its samples' rotation rates
    int32_t count;                  // and how many
    int32_t low[6], high[6];        // the least and most of each call's mean: rotation rate x, y, z, then acceleration
} s_motion_still;

// Adds a call's samples to the second (sums of count samples, along the chip's axes) and
// learns the bias when it was still.
static void motion_learn_bias(const int32_t acceleration[3], const int32_t rotation_rate[3], int32_t count, uint64_t now_us)
{
    int32_t mean[6];
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        mean[axis] = rotation_rate[axis] / count;
        mean[3 + axis] = acceleration[axis] / count;
    }
    bool still = s_motion_still.count > 0;
    for (uint32_t i = 0; i < 6 && still; ++i)
    {
        if (mean[i] < s_motion_still.low[i]) { s_motion_still.low[i] = mean[i]; }
        if (mean[i] > s_motion_still.high[i]) { s_motion_still.high[i] = mean[i]; }
        const int32_t limit = i < 3 ? MOTION_STILL_DPS * MOTION_PER_DPS : MOTION_STILL_MG * MOTION_PER_G / 1000;
        still = s_motion_still.high[i] - s_motion_still.low[i] <= limit;
    }
    if (still && now_us - s_motion_still.start_us >= MOTION_STILL_US)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            const int32_t second = (int32_t)(s_motion_still.sum[axis] / s_motion_still.count);
            s_motion_still.bias[axis] = s_motion_still.learnt ? s_motion_still.bias[axis] + (second - s_motion_still.bias[axis]) / 4 : second;
        }
        s_motion_still.learnt = true;
        still = false;
    }
    if (!still)
    {
        // A new second, from this call.
        s_motion_still.start_us = now_us;
        s_motion_still.count = 0;
        for (uint32_t i = 0; i < 6; ++i)
        {
            s_motion_still.low[i] = mean[i];
            s_motion_still.high[i] = mean[i];
        }
        for (uint32_t axis = 0; axis < 3; ++axis) { s_motion_still.sum[axis] = 0; }
    }
    for (uint32_t axis = 0; axis < 3; ++axis) { s_motion_still.sum[axis] += rotation_rate[axis]; }
    s_motion_still.count += count;
}

// A reading along one of the chip's axes, numbered as the wiring's motion_axes are.
static int32_t motion_axis(const int32_t reading[3], int32_t axis)
{
    return axis < 0 ? -reading[-axis - 1] : reading[axis - 1];
}

// A sum of count readings along the chip's axes, in units per a unit (MOTION_PER_G or
// MOTION_PER_DPS), as the mean along the backbuffer's, as the display is turned now. negate
// gives the opposite.
static void motion_axes(const int32_t sum[3], int32_t count, int32_t per, bool negate, sr_esp32_axes_t* axes)
{
    // Along the backbuffer's axes at 0 degrees, then turned as touch_position turns points.
    const int8_t* mounted = board_drivers()->wiring.motion_axes;
    const int32_t v[3] = { motion_axis(sum, mounted[0]), motion_axis(sum, mounted[1]), motion_axis(sum, mounted[2]) };
    int32_t x = v[0];
    int32_t y = v[1];
    switch (sr_esp32_board_display()->rotation)
    {
    case sr_display_rotation_90: x = v[1]; y = -v[0]; break;
    case sr_display_rotation_180: x = -v[0]; y = -v[1]; break;
    case sr_display_rotation_270: x = -v[1]; y = v[0]; break;
    default: break;
    }
    const int64_t scale = (int64_t)count * per * (negate ? -1 : 1);
    axes->x = (sr_fixed_t)((int64_t)x * SR_FIXED_1 / scale);
    axes->y = (sr_fixed_t)((int64_t)y * SR_FIXED_1 / scale);
    axes->z = (sr_fixed_t)((int64_t)v[2] * SR_FIXED_1 / scale);
}

void sr_esp32_board_start_motion(uint32_t rate)
{
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (rate == 0 || drivers->motion == NULL) { return; }
    uint32_t actual;
    if (!drivers->motion->start(&drivers->wiring, rate, &actual))
    {
        ESP_LOGE(TAG, "the motion sensor doesn't answer");
        return;
    }
    s_motion = drivers->motion;
    ESP_LOGI(TAG, "%u motion samples a second", (unsigned)actual);
}

bool sr_esp32_board_read_motion(sr_esp32_motion_t* motion)
{
    assert(motion != NULL);
    if (s_motion == NULL || sr_esp32_board_display() == NULL) { return false; }
    int32_t acceleration[3] = { 0, 0, 0 };
    int32_t rotation_rate[3] = { 0, 0, 0 };
    const int32_t count = s_motion->read(acceleration, rotation_rate);
    s_motion_last.sample_count = count > 0 ? (uint32_t)count : 0;
    if (count > 0)
    {
        const uint64_t now_us = (uint64_t)esp_timer_get_time();
        motion_learn_bias(acceleration, rotation_rate, count, now_us);
        for (uint32_t axis = 0; axis < 3; ++axis) { rotation_rate[axis] -= s_motion_still.bias[axis] * count; }
        // The chip measures the opposite of gravity: acceleration points down at rest.
        motion_axes(acceleration, count, MOTION_PER_G, true, &s_motion_last.acceleration);
        motion_axes(rotation_rate, count, MOTION_PER_DPS, false, &s_motion_last.rotation_rate);
        s_motion_last.micros = now_us;
    }
    *motion = s_motion_last;
    return true;
}

// The power.

// How often the hardware is read, at most.
#define POWER_READ_MS       1000
static const power_driver_t* s_power;   // NULL until started
static bool s_power_known;              // s_power_last holds a reading
static uint32_t s_power_read_ms;        // when it was last read, even if that failed
static sr_esp32_power_t s_power_last;

void sr_esp32_board_start_power(void)
{
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (drivers->power == NULL) { return; }
    if (!drivers->power->start(&drivers->wiring))
    {
        ESP_LOGE(TAG, "the battery can't be read");
        return;
    }
    s_power = drivers->power;
}

bool sr_esp32_board_read_power(sr_esp32_power_t* power)
{
    assert(power != NULL);
    if (s_power == NULL) { return false; }
    const uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    if (!s_power_known || now_ms - s_power_read_ms >= POWER_READ_MS)
    {
        s_power_read_ms = now_ms;
        s_power_known = s_power->read(&s_power_last) || s_power_known;
    }
    if (!s_power_known) { return false; }
    *power = s_power_last;
    return true;
}

#endif
