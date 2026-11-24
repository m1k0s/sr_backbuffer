#pragma once

#define PIN_LED               38

#define PIN_BUTTON_1          0
#if defined(LCD_ST7789)
// The T-Display-S3
#define PIN_BUTTON_2          14
#else
#define PIN_BUTTON_2          21
#endif
#define PIN_BAT_VOLT          4

// The safe area (platform_screen): how far in from each edge of the panel an app's content
// should keep, in pixels, to stay out from under the AMOLED panels' rounded corners (the
// T-Display-S3's corners are rounded too, if less). A board's env can set its own in
// platformio.ini (-DPANEL_SAFE_INSET=...).
#ifndef PANEL_SAFE_INSET
#define PANEL_SAFE_INSET      16
#endif
