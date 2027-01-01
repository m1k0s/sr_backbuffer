// The board's serial port (sr_esp32_board.h), in a file of its own so that only a program that uses it
// links its drivers.
#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

#include <assert.h>
#include <stddef.h>
#include <esp_log.h>

static const char TAG[] = "sr_esp32_board";

static const serial_driver_t* s_serial;     // NULL until started

bool sr_esp32_board_start_serial(const sr_esp32_board_t* board)
{
    assert(board != NULL);
    if (s_serial != NULL) { return true; }
    const serial_driver_t* serial = board->drivers->serial_port == serial_port_uart ? &sr_esp32_serial_uart : &sr_esp32_serial_usb;
    const esp_err_t error = serial->start();
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "%s: the serial port can't be started (%s)", board->name, esp_err_to_name(error));
        return false;
    }
    s_serial = serial;
    return true;
}

bool sr_esp32_board_write_serial(const void* bytes, uint32_t byte_count, uint32_t wait_ms)
{
    assert(bytes != NULL || byte_count == 0);
    if (s_serial == NULL || byte_count > SR_ESP32_BOARD_SERIAL_WRITE_MAX) { return false; }
    // ESP-IDF's USB driver logs an error for no bytes.
    if (byte_count == 0) { return true; }
    // Rounded up, so that a wait shorter than a tick is still one: a tick is 10 ms by default.
    const TickType_t wait = wait_ms / portTICK_PERIOD_MS + (wait_ms % portTICK_PERIOD_MS != 0);
    return s_serial->write(bytes, byte_count, wait);
}

uint32_t sr_esp32_board_read_serial(void* bytes, uint32_t byte_count_max)
{
    assert(bytes != NULL || byte_count_max == 0);
    if (s_serial == NULL || byte_count_max == 0) { return 0; }
    return s_serial->read(bytes, byte_count_max);
}

#endif
