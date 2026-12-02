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
// Waits until the pixels of the last lcd_push_colors_async have been sent.
void lcd_wait(void);
void lcd_sleep(void);

#ifdef __cplusplus
}
#endif