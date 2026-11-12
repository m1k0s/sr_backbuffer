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
void lcd_set_rotation(lcd_rotation_t r, uint16_t *width, uint16_t *height);
void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
void lcd_push_colors(uint16_t *data, uint32_t len);
void lcd_sleep(void);

#ifdef __cplusplus
}
#endif