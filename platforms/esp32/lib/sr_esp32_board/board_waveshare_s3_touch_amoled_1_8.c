#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_sh8601,
    .power = &sr_esp32_power_axp2101,
    .wiring =
    {
        .i2c_sda = 15,
        .i2c_scl = 14,
    },
};

const sr_esp32_board_t sr_esp32_board_waveshare_s3_touch_amoled_1_8 =
{
    .name = "Waveshare ESP32-S3-Touch-AMOLED-1.8",
    .width = 368,
    .height = 448,
    .safe_inset = 16,
    .te_pin = -1,   // Neither version wires the TE signal that the panel's driver turns on.
    .drivers = &drivers,
};

#endif
