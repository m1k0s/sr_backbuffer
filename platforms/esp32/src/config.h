#pragma once

// The board an env builds for, which platformio.ini names in its build_flags
// (-DBOARD_T_DISPLAY_S3, ...): its buttons, safe area and touch controller's wiring. An env can
// override any of them in its build_flags (-DPIN_BUTTON_2=..., -DPANEL_SAFE_INSET=...). The
// panel's own pins (its bus, reset, power, backlight) are in its driver (lib/lcd), which is
// written for one board's wiring, and the touch controller is picked by the env's TOUCH_*
// (lib/touch).
#if defined(BOARD_T_DISPLAY_S3)
// LilyGO T-Display-S3: BOOT, and the key beside it.
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        14
// Its IPS panel's corners are rounded too, if less than the AMOLED panels'.
#define BOARD_PANEL_SAFE_INSET    16
#elif defined(BOARD_T_DISPLAY_S3_AMOLED)
// LilyGO T-Display-S3-AMOLED without touch: BOOT, and the key beside it.
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        21
#define BOARD_PANEL_SAFE_INSET    16
#elif defined(BOARD_T_DISPLAY_S3_AMOLED_TOUCH)
// LilyGO T-Display-S3-AMOLED's touch version: BOOT. GPIO 21 is the CST816T's interrupt, and
// the circle printed below the screen is a key the CST816T reports (main_esp32.cpp sends it
// as the second button, APP_KEY_BUTTON_1 + 1). The CST816T's coordinates are the panel's at
// 90 degrees (landscape, with the circle on the right).
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        -1
#define BOARD_PANEL_SAFE_INSET    16
#define BOARD_TOUCH_SDA           3
#define BOARD_TOUCH_SCL           2
#define BOARD_TOUCH_IRQ           21
#define BOARD_TOUCH_ROTATION      90
#elif defined(BOARD_WAVESHARE_S3_TOUCH_AMOLED)
// Waveshare ESP32-S3-Touch-AMOLED-1.8 (both revisions): BOOT. GPIO 21 is the touch
// controller's interrupt, and the board's PWR button goes to its AXP2101 rather than to a
// GPIO. The touch controller (V1's FT3168, V2's CST820) shares the I2C bus with the AXP2101,
// the TCA9554 I/O expander and the RTC; its coordinates are taken to be the panel's at 0
// degrees (portrait).
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        -1
#define BOARD_PANEL_SAFE_INSET    16
#define BOARD_TOUCH_SDA           15
#define BOARD_TOUCH_SCL           14
#define BOARD_TOUCH_IRQ           21
#define BOARD_TOUCH_ROTATION      0
#else
#error "Name the board in the build_flags of the env (-DBOARD_T_DISPLAY_S3, ...)"
#endif

// The buttons (main_esp32.cpp sends them as APP_KEY_BUTTON_1 and _2): pressed is low; -1
// for none.
#ifndef PIN_BUTTON_1
#define PIN_BUTTON_1              BOARD_PIN_BUTTON_1
#endif
#ifndef PIN_BUTTON_2
#define PIN_BUTTON_2              BOARD_PIN_BUTTON_2
#endif

// The safe area (platform_screen): how far in from each edge of the panel an app's content
// should keep, in pixels, to stay out from under its rounded corners.
#ifndef PANEL_SAFE_INSET
#define PANEL_SAFE_INSET          BOARD_PANEL_SAFE_INSET
#endif

// The touch controller's wiring, for an env with a TOUCH_* driver: its I2C bus, its interrupt
// (low when it has something to report), and the display rotation at which its coordinates
// are the backbuffer's.
#if defined(TOUCH_CST816) || defined(TOUCH_FT3X68)
#define HAS_TOUCH                 1
#ifndef TOUCH_SDA
#define TOUCH_SDA                 BOARD_TOUCH_SDA
#endif
#ifndef TOUCH_SCL
#define TOUCH_SCL                 BOARD_TOUCH_SCL
#endif
#ifndef TOUCH_IRQ
#define TOUCH_IRQ                 BOARD_TOUCH_IRQ
#endif
#ifndef TOUCH_ROTATION
#define TOUCH_ROTATION            BOARD_TOUCH_ROTATION
#endif
#else
#define HAS_TOUCH                 0
#endif
