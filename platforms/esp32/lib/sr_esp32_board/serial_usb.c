#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// The ESP32-S3's USB Serial/JTAG port.

#include <driver/usb_serial_jtag.h>

static esp_err_t serial_usb_start(void)
{
    usb_serial_jtag_driver_config_t config =
    {
        .tx_buffer_size = SERIAL_TX_BUFFER,
        .rx_buffer_size = SERIAL_RX_BUFFER,
    };
    return usb_serial_jtag_driver_install(&config);
}

// The driver writes all or none.
static bool serial_usb_write(const void* bytes, uint32_t byte_count, TickType_t wait)
{
    return usb_serial_jtag_write_bytes(bytes, byte_count, wait) == (int)byte_count;
}

static uint32_t serial_usb_read(void* bytes, uint32_t byte_count_max)
{
    const int count = usb_serial_jtag_read_bytes(bytes, byte_count_max, 0);
    return count > 0 ? (uint32_t)count : 0;
}

const serial_driver_t sr_esp32_serial_usb =
{
    .start = &serial_usb_start,
    .write = &serial_usb_write,
    .read = &serial_usb_read,
};

#endif
