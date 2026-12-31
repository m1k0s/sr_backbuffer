#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// Buttons that each pull a GPIO low while held, which its pull-up otherwise keeps high.

#include <driver/gpio.h>

static const board_wiring_t* buttons_wiring;

static bool buttons_gpio_start(const board_wiring_t* wiring)
{
    buttons_wiring = wiring;
    gpio_config_t config = { 0 };
    for (uint32_t i = 0; i < sizeof(wiring->button_pins); ++i)
    {
        if (wiring->button_pins[i] >= 0) { config.pin_bit_mask |= 1ull << wiring->button_pins[i]; }
    }
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    config.intr_type = GPIO_INTR_DISABLE;
    return gpio_config(&config) == ESP_OK;
}

static uint32_t buttons_gpio_read(void)
{
    uint32_t held = 0;
    for (uint32_t i = 0; i < sizeof(buttons_wiring->button_pins); ++i)
    {
        const int8_t pin = buttons_wiring->button_pins[i];
        if (pin >= 0 && gpio_get_level((gpio_num_t)pin) == 0) { held |= 1u << i; }
    }
    return held;
}

const buttons_driver_t sr_esp32_buttons_gpio =
{
    .start = &buttons_gpio_start,
    .read = &buttons_gpio_read,
};

#endif
