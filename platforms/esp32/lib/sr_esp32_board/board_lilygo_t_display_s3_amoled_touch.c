#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_rm67162,
    .buttons = &sr_esp32_buttons_gpio,
    .touch = { &sr_esp32_touch_cst816 },
    .power = &sr_esp32_power_adc,
    .serial_port = serial_port_usb,
    .wiring =
    {
        .button_pins = { 0, -1 },   // BOOT.
        .i2c_sda = 3,
        .i2c_scl = 2,
        .touch_interrupt_pin = 21,
        .touch_rotation = sr_display_rotation_90,   // Landscape, with the touch key's circle on the right.
        .battery_adc_pin = 4,
    },
};

const sr_esp32_board_t sr_esp32_board_lilygo_t_display_s3_amoled_touch =
{
    .name = "LilyGO T-Display-S3-AMOLED with touch",
    .width = 240,
    .height = 536,
    .safe_inset = 16,
    .te_pin = 9,
    .drivers = &drivers,
    .buttons = SR_ESP32_BUTTON_1,
};

#endif
