#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

#include <esp_log.h>
#include "sr_esp32_board_i2c.h"

// As the Arduino core's Wire library set the bus up and timed its transfers out, which the
// drivers were written against.
#define I2C_BUS_PORT        I2C_NUM_0
#define I2C_BUS_TIMEOUT_MS  50

// The bus, once started, and its pins.
static i2c_master_bus_handle_t i2c_bus = NULL;
static int32_t i2c_bus_sda = -1;
static int32_t i2c_bus_scl = -1;

// Starts the bus on sda and scl if it isn't yet: false if it can't be, or is on other pins.
static bool i2c_bus_start(int32_t sda, int32_t scl)
{
    if (i2c_bus == NULL)
    {
        i2c_master_bus_config_t config = { 0 };
        config.i2c_port = I2C_BUS_PORT;
        config.sda_io_num = (gpio_num_t)sda;
        config.scl_io_num = (gpio_num_t)scl;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = 1;
        if (i2c_new_master_bus(&config, &i2c_bus) != ESP_OK)
        {
            i2c_bus = NULL;
            return false;
        }
        i2c_bus_sda = sda;
        i2c_bus_scl = scl;
        // The driver logs every transfer a device doesn't answer, as a CST816 asleep doesn't:
        // the caller sees the failure (and the Wire library turned these logs off too).
        esp_log_level_set("i2c.master", ESP_LOG_NONE);
    }
    return sda == i2c_bus_sda && scl == i2c_bus_scl;
}

bool sr_esp32_board_i2c_probe(int32_t sda, int32_t scl, uint8_t address)
{
    return i2c_bus_start(sda, scl) && i2c_master_probe(i2c_bus, address, I2C_BUS_TIMEOUT_MS) == ESP_OK;
}

bool sr_esp32_board_i2c_add(int32_t sda, int32_t scl, uint8_t address, uint32_t hz, i2c_master_dev_handle_t* device)
{
    if (!sr_esp32_board_i2c_probe(sda, scl, address))
    {
        return false;
    }
    i2c_device_config_t config = { 0 };
    config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    config.device_address = address;
    config.scl_speed_hz = hz;
    return i2c_master_bus_add_device(i2c_bus, &config, device) == ESP_OK;
}

bool sr_esp32_board_i2c_write(i2c_master_dev_handle_t device, uint8_t reg, uint8_t value)
{
    const uint8_t data[2] = { reg, value };
    return i2c_master_transmit(device, data, sizeof(data), I2C_BUS_TIMEOUT_MS) == ESP_OK;
}

bool sr_esp32_board_i2c_read(i2c_master_dev_handle_t device, uint8_t reg, uint8_t* data, uint32_t length)
{
    return i2c_master_transmit_receive(device, &reg, 1, data, length, I2C_BUS_TIMEOUT_MS) == ESP_OK;
}

#endif
