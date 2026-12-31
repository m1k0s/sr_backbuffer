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
