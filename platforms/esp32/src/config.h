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

#define SCREEN_BORDER         16
