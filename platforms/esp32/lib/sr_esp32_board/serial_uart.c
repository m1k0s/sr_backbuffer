#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// UART0, at the rate and on the pins that ESP-IDF's start-up left it with.

#include <driver/uart.h>
#include <freertos/task.h>

// The driver's ring buffer takes no more than half of itself in one piece, less its own headers, so
// it is larger than twice the longest write, which then always fits once the buffer empties.
#define UART_TX_BUFFER (4 * SERIAL_TX_BUFFER)

static esp_err_t serial_uart_start(void)
{
    return uart_driver_install(UART_NUM_0, SERIAL_RX_BUFFER, UART_TX_BUFFER, 0, NULL, 0);
}

// The driver's own write has no limit to its wait, and keeps the core busy while its buffer is full,
// so this waits for the room first. If another task takes that room in between, the driver waits.
static bool serial_uart_write(const void* bytes, uint32_t byte_count, TickType_t wait)
{
    const TickType_t started = xTaskGetTickCount();
    for (;;)
    {
        size_t room = 0;
        if (uart_get_tx_buffer_free_size(UART_NUM_0, &room) != ESP_OK) { return false; }
        if (room >= byte_count) { break; }
        if (xTaskGetTickCount() - started >= wait) { return false; }
        vTaskDelay(1);
    }
    return uart_write_bytes(UART_NUM_0, bytes, byte_count) == (int)byte_count;
}

static uint32_t serial_uart_read(void* bytes, uint32_t byte_count_max)
{
    const int count = uart_read_bytes(UART_NUM_0, bytes, byte_count_max, 0);
    return count > 0 ? (uint32_t)count : 0;
}

const serial_driver_t sr_esp32_serial_uart =
{
    .start = &serial_uart_start,
    .write = &serial_uart_write,
    .read = &serial_uart_read,
};

#endif
