#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_rm67162,
    .power = &sr_esp32_power_adc,
    .wiring =
    {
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
};

#endif
