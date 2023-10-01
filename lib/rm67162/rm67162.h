#pragma once

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

void rm67162_init(void);

void lcd_set_rotation(uint8_t r, uint16_t* width, uint16_t* height);
void lcd_draw_point(uint16_t x, uint16_t y, uint16_t color);
void lcd_address_set(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2);
void lcd_push_colors(uint16_t *data, uint32_t len);
void lcd_sleep();

#ifdef  __cplusplus
}
#endif
