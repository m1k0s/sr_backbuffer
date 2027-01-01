// What a board has besides its panel (sr_esp32_board.h): what its drivers read, made into what a
// program uses.
#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

#include <assert.h>
#include <stddef.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_log.h>
#include <esp_timer.h>

static const char TAG[] = "sr_esp32_board";

static const sr_esp32_board_drivers_t* board_drivers(void)
{
    assert(sr_esp32_board() != NULL);
    return sr_esp32_board()->drivers;
}

// The buttons.

static const buttons_driver_t* s_buttons;   // NULL until started

static void start_buttons(void)
{
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (drivers->buttons == NULL) { return; }
    if (!drivers->buttons->start(&drivers->wiring))
    {
        ESP_LOGE(TAG, "the buttons can't be read");
        return;
    }
    s_buttons = drivers->buttons;
}

uint32_t sr_esp32_board_read_buttons(void)
{
    return s_buttons != NULL ? s_buttons->read() : 0;
}

// The touch screen.

// A finger, by the controller's number for it.
typedef struct
{
    bool down;
    uint32_t finger;    // the number that a program knows it by
    int32_t x, y;       // where it was last, in the backbuffer
} touch_finger_t;

static const touch_driver_t* s_touch;       // the one whose controller answered, or NULL
static volatile bool s_touch_interrupt;     // the controller has something to report
static touch_finger_t s_touch_fingers[TOUCH_POINTS_MAX];
static uint32_t s_touch_fingers_used;       // a bit for each number that a finger has
static bool s_touch_key;                    // the key was held at the last read that said
static bool s_touch_too_many;               // the last read that worked was TOUCH_TOO_MANY
static uint32_t s_touch_answered_ms;        // when a read last worked

// What was held is let go once no read has worked for this long. A CST816 that has gone to sleep
// doesn't answer, so nothing touches it, though no read may have seen the finger lift.
#define TOUCH_LOST_MS       1000

static void IRAM_ATTR touch_isr(void* argument)
{
    SR_UNUSED(argument);
    s_touch_interrupt = true;
}

// Has the controller's interrupt, which pulls its pin low, set s_touch_interrupt.
static esp_err_t touch_start_interrupt(int32_t pin)
{
    gpio_config_t config = { 0 };
    config.pin_bit_mask = 1ull << pin;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    config.intr_type = GPIO_INTR_NEGEDGE;
    esp_err_t error = gpio_config(&config);
    if (error != ESP_OK) { return error; }
    // The program may have installed the service already.
    error = gpio_install_isr_service(0);
    if (error != ESP_OK && error != ESP_ERR_INVALID_STATE) { return error; }
    return gpio_isr_handler_add((gpio_num_t)pin, &touch_isr, NULL);
}

static void start_touch(void)
{
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (drivers->touch[0] == NULL) { return; }
    for (uint32_t i = 0; i < sizeof(drivers->touch) / sizeof(drivers->touch[0]) && s_touch == NULL; ++i)
    {
        const touch_driver_t* driver = drivers->touch[i];
        if (driver != NULL && driver->start(&drivers->wiring)) { s_touch = driver; }
    }
    if (s_touch == NULL)
    {
        ESP_LOGE(TAG, "the touch controller doesn't answer");
        return;
    }
    const esp_err_t error = touch_start_interrupt(drivers->wiring.touch_interrupt_pin);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "no interrupt from the touch controller, so no touches (%s)", esp_err_to_name(error));
    }
}

static void touch_add(sr_esp32_board_touch_t* touch, sr_esp32_touch_type_t type, const touch_finger_t* finger)
{
    assert(touch->count < SR_ESP32_BOARD_TOUCHES_MAX);
    sr_esp32_touch_t* added = &touch->touches[touch->count++];
    added->type = type;
    added->finger = finger->finger;
    added->x = finger->x;
    added->y = finger->y;
}

// A finger is no longer down, for the reason that type gives: its number is free.
static void touch_release(sr_esp32_board_touch_t* touch, sr_esp32_touch_type_t type, touch_finger_t* finger)
{
    finger->down = false;
    s_touch_fingers_used &= ~(1u << finger->finger);
    touch_add(touch, type, finger);
}

// A point in the controller's coordinates (the backbuffer's when the display is turned as the
// wiring's touch_rotation says) in the backbuffer's, within it.
static void touch_position(const touch_point_t* point, int32_t* x, int32_t* y)
{
    const sr_display_t* display = sr_esp32_board_display();
    const int32_t width = display->backbuffer->width;
    const int32_t height = display->backbuffer->height;
    const uint32_t turn = ((uint32_t)display->rotation + 360u - (uint32_t)board_drivers()->wiring.touch_rotation) % 360u;
    const bool exchanged = turn == 90 || turn == 270;
    const int32_t touch_width = exchanged ? height : width;
    const int32_t touch_height = exchanged ? width : height;
    const int32_t tx = point->x < touch_width ? point->x : touch_width - 1;
    const int32_t ty = point->y < touch_height ? point->y : touch_height - 1;
    switch (turn)
    {
    case 90: *x = ty; *y = touch_width - 1 - tx; break;
    case 180: *x = touch_width - 1 - tx; *y = touch_height - 1 - ty; break;
    case 270: *x = touch_height - 1 - ty; *y = tx; break;
    default: *x = tx; *y = ty; break;
    }
}

// The fingers that were down are lost, and cancelled rather than lifted, so that the program doesn't
// act on them.
static void touch_cancel_all(sr_esp32_board_touch_t* touch)
{
    for (uint32_t id = 0; id < TOUCH_POINTS_MAX; ++id)
    {
        if (s_touch_fingers[id].down) { touch_release(touch, SR_ESP32_TOUCH_CANCEL, &s_touch_fingers[id]); }
    }
}

// Asks the controller what is on the screen and adds what changed since it was last asked.
static void touch_update(sr_esp32_board_touch_t* touch)
{
    touch_point_t points[TOUCH_POINTS_MAX];
    bool key;
    const int32_t count = s_touch->read(points, &key);
    const uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    if (count < 0 && count != TOUCH_TOO_MANY)
    {
        // Asleep, or a failed read: what was held still is, for a while.
        if (now_ms - s_touch_answered_ms >= TOUCH_LOST_MS)
        {
            touch_cancel_all(touch);
            s_touch_key = false;
            s_touch_too_many = false;
        }
        return;
    }
    s_touch_answered_ms = now_ms;
    s_touch_too_many = count == TOUCH_TOO_MANY;
    if (count == TOUCH_TOO_MANY)
    {
        touch_cancel_all(touch);
        return;
    }
    s_touch_key = key;

    bool seen[TOUCH_POINTS_MAX] = { false };
    for (int32_t i = 0; i < count; ++i)
    {
        seen[points[i].id] = true;
    }
    for (uint32_t id = 0; id < TOUCH_POINTS_MAX; ++id)
    {
        if (s_touch_fingers[id].down && !seen[id]) { touch_release(touch, SR_ESP32_TOUCH_UP, &s_touch_fingers[id]); }
    }
    for (int32_t i = 0; i < count; ++i)
    {
        int32_t x;
        int32_t y;
        touch_position(&points[i], &x, &y);
        touch_finger_t* finger = &s_touch_fingers[points[i].id];
        const bool moved = x != finger->x || y != finger->y;
        finger->x = x;
        finger->y = y;
        if (!finger->down)
        {
            finger->down = true;
            finger->finger = 0;
            while ((s_touch_fingers_used & (1u << finger->finger)) != 0) { ++finger->finger; }
            s_touch_fingers_used |= 1u << finger->finger;
            touch_add(touch, SR_ESP32_TOUCH_DOWN, finger);
        }
        else if (moved)
        {
            touch_add(touch, SR_ESP32_TOUCH_MOVE, finger);
        }
        // A tap between two reads: down above and up here.
        if (points[i].lifted) { touch_release(touch, SR_ESP32_TOUCH_UP, finger); }
    }
}

static bool touch_held(void)
{
    return s_touch_key || s_touch_too_many || s_touch_fingers_used != 0;
}

void sr_esp32_board_read_touch(sr_esp32_board_touch_t* touch)
{
    assert(touch != NULL);
    touch->count = 0;
    if (s_touch != NULL && sr_esp32_board_display() != NULL && (s_touch_interrupt || touch_held()))
    {
        // Before the read: an interrupt during it is for the next one.
        s_touch_interrupt = false;
        touch_update(touch);
    }
    touch->key = s_touch_key;
    touch->held = touch_held();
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

static void start_motion(uint16_t rate)
{
    static uint16_t started_rate = 0;   // the one it was first asked for, even if it didn't answer
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (rate == 0 || drivers->motion == NULL) { return; }
    if (started_rate != 0)
    {
        if (rate != started_rate) { ESP_LOGW(TAG, "the motion sensor was started before: it keeps the rate nearest to %u", (unsigned)started_rate); }
        return;
    }
    started_rate = rate;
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

// Starts what reads the power at its first read, as the ADC's driver takes a whole unit, which a
// program that never reads the power may want.
static void start_power(void)
{
    static bool started = false;
    if (started || sr_esp32_board() == NULL) { return; }
    started = true;
    const sr_esp32_board_drivers_t* drivers = board_drivers();
    if (drivers->power == NULL) { return; }
    if (!drivers->power->start(&drivers->wiring))
    {
        ESP_LOGE(TAG, "the power can't be read");
        return;
    }
    s_power = drivers->power;
}

bool sr_esp32_board_read_power(sr_esp32_power_t* power)
{
    assert(power != NULL);
    start_power();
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

void sr_esp32_board_start_input(uint16_t motion_rate)
{
    static bool started = false;
    if (!started)
    {
        started = true;
        start_buttons();
        // Before a CST816 has been left untouched long enough to fall asleep.
        start_touch();
    }
    start_motion(motion_rate);
}

#endif
