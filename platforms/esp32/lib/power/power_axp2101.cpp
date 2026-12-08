#if defined(POWER_AXP2101)

// X-Powers' AXP2101 (on the ESP32-S3-Touch-AMOLED-1.8), as its datasheet and Lewis He's
// XPowersLib (in Waveshare's examples) read it: whether USB power and a battery are there,
// which way the battery's current flows, its voltage from the chip's ADC and its charge from
// the chip's fuel gauge. Three I2C reads a call.

#include <Arduino.h>
#include <Wire.h>
#include "power.h"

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

static bool power_ready = false;

static bool power_write(uint8_t reg, uint8_t value)
{
    Wire.beginTransmission(POWER_ADDRESS);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

static bool power_read_bytes(uint8_t reg, uint8_t* data, uint32_t length)
{
    Wire.beginTransmission(POWER_ADDRESS);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) { return false; }
    if (Wire.requestFrom((uint8_t)POWER_ADDRESS, (uint8_t)length) != length) { return false; }
    for (uint32_t i = 0; i < length; ++i)
    {
        data[i] = (uint8_t)Wire.read();
    }
    return true;
}

// Sets a register's bit, leaving the others as they are.
static bool power_set_bit(uint8_t reg, uint32_t bit)
{
    uint8_t value;
    return power_read_bytes(reg, &value, 1) && power_write(reg, (uint8_t)(value | (1u << bit)));
}

bool power_init(int32_t sda, int32_t scl)
{
    Wire.begin((int)sda, (int)scl, POWER_I2C_HZ);
    uint8_t id;
    power_ready = power_read_bytes(POWER_REG_CHIP_ID, &id, 1) && id == POWER_CHIP_ID
        && power_set_bit(POWER_REG_ADC_CTRL, 0) && power_set_bit(POWER_REG_GAUGE_CTRL, 3);
    return power_ready;
}

bool power_read(power_reading_t* reading)
{
    if (!power_ready) { return false; }
    uint8_t status[2];
    if (!power_read_bytes(POWER_REG_STATUS1, status, sizeof(status))) { return false; }
    const bool usb = (status[0] & (1u << 5)) != 0;
    const bool battery = (status[0] & (1u << 3)) != 0;
    const uint32_t current = (status[1] >> 5) & 3u;
    int32_t percent = -1;
    uint32_t mv = 0;
    if (battery)
    {
        uint8_t data[2];
        if (!power_read_bytes(POWER_REG_PERCENT, data, 1)) { return false; }
        percent = data[0] <= 100 ? data[0] : -1;
        if (!power_read_bytes(POWER_REG_BATTERY_MV, data, 2)) { return false; }
        mv = ((uint32_t)(data[0] & 0x1F) << 8) | data[1];
    }
    if (battery && current == 1)
    {
        reading->source = POWER_SOURCE_CHARGING;
    }
    else if (usb)
    {
        reading->source = POWER_SOURCE_EXTERNAL;
    }
    else
    {
        reading->source = battery ? POWER_SOURCE_BATTERY : POWER_SOURCE_UNKNOWN;
    }
    reading->percent = percent;
    reading->millivolts = mv;
    return true;
}

#endif
