// A user's ESP-IDF program for one of our boards (BOARD), for tools/check/esp_idf.sh, which checks
// what is linked into it and doesn't run it.
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "sr_esp32_board.h"

void app_main(void)
{
    sr_esp32_board_start_serial(&BOARD);
    sr_display_t* display = sr_esp32_board_display_create(&BOARD, sr_display_rotation_90, .rotatable = true, .motion_rate = 100);
    if (display == NULL) { return; }
    sr_esp32_board_set_brightness(display, 128);
    const int16_t inset = sr_esp32_board()->safe_inset;
    for (int32_t frame = 0; ; ++frame)
    {
        if (frame % 60 == 0) { sr_esp32_board_set_rotation(display, frame % 120 == 0 ? sr_display_rotation_0 : sr_display_rotation_90); }
        sr_display_wait(display);
        sr_clear(display->backbuffer, SR_PIXEL_BLACK);
        sr_fill_rect(display->backbuffer, SR_CLIP_CHECKED_NONE, inset, inset, 32, 32, SR_PIXEL_YELLOW);
        sr_display_present(display);
        sr_esp32_board_touch_t touch;
        sr_esp32_board_read_touch(&touch);
        sr_esp32_motion_t motion;
        sr_esp32_power_t power;
        const bool read = sr_esp32_board_read_motion(&motion) && sr_esp32_board_read_power(&power);
        if (read || touch.held || sr_esp32_board_read_buttons() != 0) { sr_esp32_board_set_brightness(display, 255); }
        uint8_t bytes[16];
        const uint32_t count = sr_esp32_board_read_serial(bytes, sizeof(bytes));
        sr_esp32_board_write_serial(bytes, count, 100);
        vTaskDelay(1);
    }
}
