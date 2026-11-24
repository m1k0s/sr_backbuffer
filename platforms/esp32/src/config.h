#pragma once

// The board an env builds for, which platformio.ini names in its build_flags
// (-DBOARD_T_DISPLAY_S3, ...): its buttons and safe area. An env can override any of them in
// its build_flags (-DPIN_BUTTON_2=..., -DPANEL_SAFE_INSET=...). The panel's own pins (its bus,
// reset, power, backlight) are in its driver (lib/lcd), which is written for one board's
// wiring.
#if defined(BOARD_T_DISPLAY_S3)
// LilyGO T-Display-S3: BOOT, and the key beside it.
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        14
// Its IPS panel's corners are rounded too, if less than the AMOLED panels'.
#define BOARD_PANEL_SAFE_INSET    16
#elif defined(BOARD_T_DISPLAY_S3_AMOLED)
// LilyGO T-Display-S3-AMOLED: BOOT, and the key beside it.
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        21
#define BOARD_PANEL_SAFE_INSET    16
#elif defined(BOARD_WAVESHARE_S3_TOUCH_AMOLED)
// Waveshare ESP32-S3-Touch-AMOLED-1.8 (both revisions): BOOT. GPIO 21 as the second button is
// what it had before boards were named, unchecked: Waveshare's examples read no button on it,
// and the board's PWR button goes to its AXP2101 rather than to a GPIO.
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        21
#define BOARD_PANEL_SAFE_INSET    16
#else
#error "Name the board in the build_flags of the env (-DBOARD_T_DISPLAY_S3, ...)"
#endif

// The buttons (main_esp32.cpp sends them as APP_KEY_BUTTON_1 and _2): pressed is low.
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
