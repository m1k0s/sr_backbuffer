#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// A battery read through a 1:2 divider on an ADC pin (the LilyGO T-Display-S3 and
// T-Display-S3-AMOLED's GPIO 4), with no charger status. LilyGO's notes say the pin reads the
// battery only while USB is unplugged: with USB in it reads the charger, above a battery's
// 4.2 V, and with no battery and no USB nothing could run the board. So well above 4.2 V, or
// below what a LiPo runs it on, is external power with the battery unknown; otherwise the
// board could be on its battery or charging it, and the charge is the voltage's on a LiPo's
// discharge curve.

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_oneshot.h>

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

// The pin's ADC unit and channel, read at 12 dB (to about 3.1 V) and calibrated by curve
// fitting, as the Arduino core's analogReadMilliVolts did.
static adc_oneshot_unit_handle_t power_unit;
static adc_channel_t power_channel;
static adc_cali_handle_t power_calibration;
// The battery's voltage, smoothed over calls: 0 until the first. It moves a quarter of the way
// to each call's, as working hard drops it for a moment.
static uint32_t power_smoothed_mv = 0;

static bool power_adc_start(const board_wiring_t* wiring)
{
    adc_unit_t unit;
    if (adc_oneshot_io_to_channel(wiring->battery_adc_pin, &unit, &power_channel) != ESP_OK)
    {
        return false;
    }
    adc_oneshot_unit_init_cfg_t unit_config = { 0 };
    unit_config.unit_id = unit;
    unit_config.ulp_mode = ADC_ULP_MODE_DISABLE;
    adc_oneshot_chan_cfg_t channel_config = { 0 };
    channel_config.atten = ADC_ATTEN_DB_12;
    channel_config.bitwidth = ADC_BITWIDTH_DEFAULT;
    adc_cali_curve_fitting_config_t calibration_config = { 0 };
    calibration_config.unit_id = unit;
    calibration_config.chan = power_channel;
    calibration_config.atten = channel_config.atten;
    calibration_config.bitwidth = channel_config.bitwidth;
    if (adc_oneshot_new_unit(&unit_config, &power_unit) != ESP_OK) { return false; }
    if (adc_oneshot_config_channel(power_unit, power_channel, &channel_config) != ESP_OK || adc_cali_create_scheme_curve_fitting(&calibration_config, &power_calibration) != ESP_OK)
    {
        adc_oneshot_del_unit(power_unit);
        return false;
    }
    return true;
}

// The charge, 0 to 100, at a voltage on the curve.
static int8_t power_adc_percent(uint32_t mv)
{
    if (mv <= power_curve_mv[0]) { return 0; }
    for (uint32_t step = 1; step <= POWER_CURVE_STEPS; ++step)
    {
        const uint32_t high = power_curve_mv[step];
        if (mv < high)
        {
            const uint32_t low = power_curve_mv[step - 1];
            return (int8_t)((step - 1) * 5 + ((mv - low) * 5 + (high - low) / 2) / (high - low));
        }
    }
    return 100;
}

static bool power_adc_read(sr_esp32_power_t* power)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < POWER_SAMPLES; ++i)
    {
        int raw;
        int mv;
        if (adc_oneshot_read(power_unit, power_channel, &raw) != ESP_OK || adc_cali_raw_to_voltage(power_calibration, raw, &mv) != ESP_OK)
        {
            return false;
        }
        sum += (uint32_t)mv;
    }
    // The divider halves it.
    const uint32_t mv = (sum * 2 + POWER_SAMPLES / 2) / POWER_SAMPLES;
    if (mv > POWER_EXTERNAL_MV || mv < POWER_LEAST_MV)
    {
        power_smoothed_mv = 0;
        power->source = SR_ESP32_POWER_EXTERNAL;
        power->battery_percent = -1;
        power->battery_millivolts = 0;
        return true;
    }
    power_smoothed_mv = power_smoothed_mv == 0 ? mv : (power_smoothed_mv * 3 + mv + 2) / 4;
    power->source = SR_ESP32_POWER_UNKNOWN;
    power->battery_percent = power_adc_percent(power_smoothed_mv);
    power->battery_millivolts = (uint16_t)power_smoothed_mv;
    return true;
}

const power_driver_t sr_esp32_power_adc =
{
    .start = &power_adc_start,
    .read = &power_adc_read,
};

#endif
