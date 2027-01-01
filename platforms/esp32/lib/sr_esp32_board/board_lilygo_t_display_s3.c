#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_st7789,
    .buttons = &sr_esp32_buttons_gpio,
    .power = &sr_esp32_power_adc,
    .serial_port = serial_port_usb,
    .wiring =
    {
        .button_pins = { 0, 14 },   // BOOT and the key beside it.
        .battery_adc_pin = 4,
    },
};

const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3 =
{
    .name = "LilyGO T-Display-S3",
    .width = 170,
    .height = 320,
    .safe_inset = 16,  // Its IPS panel's corners are rounded too, if less than the AMOLED panels'.
    .te_pin = -1,
    .drivers = &drivers,
    .buttons = SR_ESP32_BUTTON_1 | SR_ESP32_BUTTON_2,
};

#endif
