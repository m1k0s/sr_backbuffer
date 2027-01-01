#pragma once

// BOARD, the board an env builds for (sr_esp32_board.h), which platformio.ini names in the env's
// build_flags (-DBOARD_T_DISPLAY_S3, ...).
#if defined(BOARD_T_DISPLAY_S3)
#define BOARD                     sr_esp32_board_lilygo_t_display_s3
#elif defined(BOARD_T_DISPLAY_S3_AMOLED)
#define BOARD                     sr_esp32_board_lilygo_t_display_s3_amoled
#elif defined(BOARD_T_DISPLAY_S3_AMOLED_TOUCH)
#define BOARD                     sr_esp32_board_lilygo_t_display_s3_amoled_touch
#elif defined(BOARD_WAVESHARE_S3_TOUCH_AMOLED)
#define BOARD                     sr_esp32_board_waveshare_s3_touch_amoled_1_8
#elif defined(BOARD_QEMU)
#define BOARD                     sr_esp32_board_qemu
#else
#error "Name the board in the build_flags of the env (-DBOARD_T_DISPLAY_S3, ...)"
#endif
