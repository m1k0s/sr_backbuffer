#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_rm67162,
    .buttons = &sr_esp32_buttons_gpio,
    .power = &sr_esp32_power_adc,
    .serial_port = serial_port_usb,
    .wiring =
    {
        // BOOT and, on V1, the key beside it. V2 has RST there and nothing on GPIO 21, which its
        // pull-up keeps high: no second button.
        .button_pins = { 0, 21 },
        .battery_adc_pin = 4,
    },
};

const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled =
{
    .name = "LilyGO T-Display-S3-AMOLED",
    .width = 240,
    .height = 536,
    .safe_inset = 16,
    .te_pin = 9,
    .drivers = &drivers,
    .buttons = SR_ESP32_BUTTON_1 | SR_ESP32_BUTTON_2,
};

#endif
