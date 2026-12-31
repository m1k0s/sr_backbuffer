#pragma once

// The board an env builds for, which platformio.ini names in its build_flags
// (-DBOARD_T_DISPLAY_S3, ...): its panel's driver, buttons, safe area, and the wiring of its
// touch controller, motion sensor and battery. An env can override any of them in its build_flags
// (-DPIN_BUTTON_2=..., -DPANEL_SAFE_INSET=...). The panel's own pins (its bus, reset, power,
// backlight) are in its driver (lib/sr_esp32_board/panel_driver.h), which is written for one
// board's wiring, and the touch controller is picked by the env's TOUCH_* (lib/touch), the
// motion sensor by IMU_* (lib/imu) and the battery's reading by POWER_* (lib/power). A board
// that comes with either of two touch controllers takes both drivers (lib/touch).
#if defined(BOARD_T_DISPLAY_S3)
// LilyGO T-Display-S3: BOOT, and the key beside it.
#define BOARD_PANEL_DRIVER        sr_esp32_panel_st7789
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        14
// Its IPS panel's corners are rounded too, if less than the AMOLED panels'.
#define BOARD_PANEL_SAFE_INSET    16
// The battery, through a 1:2 divider.
#define BOARD_POWER_ADC_PIN       4
#elif defined(BOARD_T_DISPLAY_S3_AMOLED)
// LilyGO T-Display-S3-AMOLED without touch: BOOT and, on V1.0, the key beside it. V2.0 has RST
// there and no key on GPIO 21, which its pull-up keeps released: no second button.
#define BOARD_PANEL_DRIVER        sr_esp32_panel_rm67162
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        21
#define BOARD_PANEL_SAFE_INSET    16
#define BOARD_POWER_ADC_PIN       4
#elif defined(BOARD_T_DISPLAY_S3_AMOLED_TOUCH)
// LilyGO T-Display-S3-AMOLED's touch version: BOOT. GPIO 21 is the CST816T's interrupt, and
// the circle printed below the screen is a key the CST816T reports (main_esp32.cpp sends it
// as the second button, APP_KEY_BUTTON_1 + 1). The CST816T's coordinates are the panel's at
// 90 degrees (landscape, with the circle on the right).
#define BOARD_PANEL_DRIVER        sr_esp32_panel_rm67162
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        -1
#define BOARD_PANEL_SAFE_INSET    16
#define BOARD_TOUCH_SDA           3
#define BOARD_TOUCH_SCL           2
#define BOARD_TOUCH_IRQ           21
#define BOARD_TOUCH_ROTATION      90
#define BOARD_POWER_ADC_PIN       4
#elif defined(BOARD_WAVESHARE_S3_TOUCH_AMOLED)
// Waveshare ESP32-S3-Touch-AMOLED-1.8 (both revisions): BOOT. GPIO 21 is the touch
// controller's interrupt, and the board's PWR button goes to its AXP2101 rather than to a
// GPIO. The touch controller (V1's FT3168, V2's CST820) shares the I2C bus with the AXP2101,
// the TCA9554 I/O expander and the RTC; its coordinates are taken to be the panel's at 0
// degrees (portrait). The panel's driver finds out which revision it is.
#define BOARD_PANEL_DRIVER        sr_esp32_panel_sh8601
#define BOARD_PIN_BUTTON_1        0
#define BOARD_PIN_BUTTON_2        -1
#define BOARD_PANEL_SAFE_INSET    16
#define BOARD_TOUCH_SDA           15
#define BOARD_TOUCH_SCL           14
#define BOARD_TOUCH_IRQ           21
#define BOARD_TOUCH_ROTATION      0
// Its QMI8658 is on the same bus, its z axis into the screen. Its axes, as the panel shows
// them at 0 degrees (see IMU_X), were checked by holding the board on each edge.
#define BOARD_IMU_SDA             15
#define BOARD_IMU_SCL             14
#define BOARD_IMU_X               2
#define BOARD_IMU_Y               -1
#define BOARD_IMU_Z               3
// Its AXP2101 is on the same bus.
#define BOARD_POWER_SDA           15
#define BOARD_POWER_SCL           14
#else
#error "Name the board in the build_flags of the env (-DBOARD_T_DISPLAY_S3, ...)"
#endif

// The panel's driver, a panel_driver_t: only the one named here is linked.
#ifndef PANEL_DRIVER
#define PANEL_DRIVER              BOARD_PANEL_DRIVER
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

// The motion sensor's wiring, for an env with an IMU_* driver: its I2C bus (which can be the
// touch controller's), and how it is mounted. IMU_X, IMU_Y and IMU_Z are the chip's axes
// along the backbuffer's x (right), y (down) and z (into the screen) at 0 degrees: 1, 2 or 3
// for the chip's x, y or z, negative for its opposite.
#if defined(IMU_QMI8658)
#define HAS_IMU                   1
#ifndef IMU_SDA
#define IMU_SDA                   BOARD_IMU_SDA
#endif
#ifndef IMU_SCL
#define IMU_SCL                   BOARD_IMU_SCL
#endif
#ifndef IMU_X
#define IMU_X                     BOARD_IMU_X
#endif
#ifndef IMU_Y
#define IMU_Y                     BOARD_IMU_Y
#endif
#ifndef IMU_Z
#define IMU_Z                     BOARD_IMU_Z
#endif
#else
#define HAS_IMU                   0
#endif

// The power's wiring, for an env with a POWER_* driver (lib/power): POWER_ADC's ADC pin, or
// POWER_AXP2101's I2C bus (which can be the touch controller's).
#if defined(POWER_ADC)
#define HAS_POWER                 1
#ifndef POWER_ADC_PIN
#define POWER_ADC_PIN             BOARD_POWER_ADC_PIN
#endif
#elif defined(POWER_AXP2101)
#define HAS_POWER                 1
#ifndef POWER_SDA
#define POWER_SDA                 BOARD_POWER_SDA
#endif
#ifndef POWER_SCL
#define POWER_SCL                 BOARD_POWER_SCL
#endif
#else
#define HAS_POWER                 0
#endif
