#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// X-Powers' AXP2101 (on the ESP32-S3-Touch-AMOLED-1.8), as its datasheet and Lewis He's
// XPowersLib (in Waveshare's examples) read it: whether USB power and a battery are there,
// which way the battery's current flows, its voltage from the chip's ADC and its charge from
// the chip's fuel gauge. Three I2C reads a call.

#include "sr_esp32_board_i2c.h"

#define POWER_ADDRESS           0x34
#define POWER_I2C_HZ            400000

#define POWER_REG_STATUS1       0x00    // bit 5: VBUS (USB) is good; bit 3: a battery is connected
#define POWER_REG_STATUS2       0x01    // bits 6:5: the battery's current: 0 none, 1 charging, 2 discharging
#define POWER_REG_CHIP_ID       0x03
#define POWER_CHIP_ID           0x4A
#define POWER_REG_GAUGE_CTRL    0x18    // bit 3 enables the fuel gauge
#define POWER_REG_ADC_CTRL      0x30    // bit 0 enables the battery voltage's measurement
#define POWER_REG_BATTERY_MV    0x34    // 2 bytes: the voltage in mV: 5 bits of the first, then 8
#define POWER_REG_PERCENT       0xA4    // the fuel gauge's charge, 0 to 100

static i2c_master_dev_handle_t power_device;

// Sets a register's bit, leaving the others as they are.
static bool axp2101_set_bit(uint8_t reg, uint32_t bit)
{
    uint8_t value;
    return sr_esp32_board_i2c_read(power_device, reg, &value, 1) && sr_esp32_board_i2c_write(power_device, reg, (uint8_t)(value | (1u << bit)));
}

static bool axp2101_start(const board_wiring_t* wiring)
{
    uint8_t id;
    return sr_esp32_board_i2c_add(wiring->i2c_sda, wiring->i2c_scl, POWER_ADDRESS, POWER_I2C_HZ, &power_device)
        && sr_esp32_board_i2c_read(power_device, POWER_REG_CHIP_ID, &id, 1) && id == POWER_CHIP_ID
        && axp2101_set_bit(POWER_REG_ADC_CTRL, 0) && axp2101_set_bit(POWER_REG_GAUGE_CTRL, 3);
}

static bool axp2101_read(sr_esp32_power_t* power)
{
    uint8_t status[2];
    if (!sr_esp32_board_i2c_read(power_device, POWER_REG_STATUS1, status, sizeof(status))) { return false; }
    const bool usb = (status[0] & (1u << 5)) != 0;
    const bool battery = (status[0] & (1u << 3)) != 0;
    const uint32_t current = (status[1] >> 5) & 3u;
    int8_t percent = -1;
    uint16_t mv = 0;
    if (battery)
    {
        uint8_t data[2];
        if (!sr_esp32_board_i2c_read(power_device, POWER_REG_PERCENT, data, 1)) { return false; }
        percent = data[0] <= 100 ? (int8_t)data[0] : -1;
        if (!sr_esp32_board_i2c_read(power_device, POWER_REG_BATTERY_MV, data, 2)) { return false; }
        mv = (uint16_t)(((data[0] & 0x1F) << 8) | data[1]);
    }
    if (battery && current == 1)
    {
        power->source = SR_ESP32_POWER_CHARGING;
    }
    else if (usb)
    {
        power->source = SR_ESP32_POWER_EXTERNAL;
    }
    else
    {
        power->source = battery ? SR_ESP32_POWER_BATTERY : SR_ESP32_POWER_UNKNOWN;
    }
    power->battery_percent = percent;
    power->battery_millivolts = mv;
    return true;
}

const power_driver_t sr_esp32_power_axp2101 =
{
    .start = &axp2101_start,
    .read = &axp2101_read,
};

#endif
