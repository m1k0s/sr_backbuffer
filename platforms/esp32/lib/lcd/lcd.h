#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LCD_ROTATION_0 = 0,
    LCD_ROTATION_90 = 1,
    LCD_ROTATION_180 = 2,
    LCD_ROTATION_270 = 3,
} lcd_rotation_t;

void lcd_init(void);
// Turns the panel's picture by r, or the nearest the panel can (see the driver), and returns
// the rotation it gave, with the picture's size in width and height (either can be NULL).
lcd_rotation_t lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height);
// Sets the window (inclusive) the next pixels go to. Push exactly its pixels before the next
// window: a driver may carry on from where the last window's pixels stopped.
void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
void lcd_push_colors(uint16_t *data, uint32_t len);
// Starts sending the pixels and returns while they are still being sent from data, which
// must not change until lcd_wait returns. A driver that can't send in the background sends
// them before it returns.
void lcd_push_colors_async(uint16_t *data, uint32_t len);
// Waits until the pixels of the last lcd_push_colors_async (or lcd_columns_push) have been
// sent.
void lcd_wait(void);
// Turns the panel's picture off and puts it to sleep, which keeps its settings: call
// lcd_wait first, and in column windows, lcd_columns_end.
void lcd_sleep(void);
// Wakes the panel lcd_sleep put to sleep and turns its picture on: the last pixels it was
// sent, until new ones come.
void lcd_wake(void);
// Sets the panel's brightness, from 0 (the darkest: a backlight is off) to 255, or the panel's
// own default for a negative level, which lcd_init sets. It lasts across lcd_sleep and
// lcd_wake. Call it while the panel is awake, and in column windows, between lcd_columns_end
// and lcd_columns_begin.
void lcd_set_brightness(int32_t level);
// The GPIO the panel's TE (tearing effect) signal reaches, which rises at the start of each
// refresh's vertical blank once lcd_init has run, or -1 where the board doesn't wire it.
int32_t lcd_te_pin(void);

// Column windows, for a panel that can't exchange rows and columns (lcd_set_rotation gives 0
// or 180 for 90 or 270): a picture turned by 90 degrees goes to the panel a few columns at a
// time, each window filled top to bottom. Between lcd_columns_begin and lcd_columns_end, send
// pixels only with lcd_columns_buffer and lcd_columns_push, and don't call lcd_set_rotation.
// How many columns a window takes, or 0 for a driver without column windows, which must not
// be asked for them.
uint16_t lcd_column_window_width(void);
void lcd_columns_begin(void);
void lcd_columns_end(void);
// A buffer for the next window's pixels: lcd_column_window_width of them a row, for every row
// of the panel, top to bottom. It is free once the window that last used it has been sent,
// which this waits for.
uint16_t *lcd_columns_buffer(void);
// Sends the buffer lcd_columns_buffer last gave to the window of lcd_column_window_width
// columns from x, every row. It goes a few windows at a time: lcd_wait sends what is left.
void lcd_columns_push(uint16_t x);

#ifdef __cplusplus
}
#endif