#pragma once

#include <stdint.h>
#include "fixed_point.h"
#include "pixel.h"
#include "font.h"

#ifdef  __cplusplus
extern "C" {
#endif

typedef enum
{
    backbuffer_type_pixmap = 1 << 0,
    backbuffer_type_bitmap = 1 << 1,
    backbuffer_type_external = 1 << 7
} backbuffer_type_t;

typedef struct
{
    uint8_t* buffer;

    uint16_t width;
    uint16_t height;
    uint16_t pitch;

    int16_t scissor_x0;
    int16_t scissor_y0;
    int16_t scissor_x1;
    int16_t scissor_y1;

    backbuffer_type_t type;
} backbuffer_t;

#include "backbuffer_interpolators.h"

backbuffer_t* backbuffer_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data);
backbuffer_t* backbuffer_pixmap_create(uint16_t w, uint16_t h, uint8_t* pixmap_data);
void backbuffer_destroy(backbuffer_t* backbuffer);

void backbuffer_scissor_reset(backbuffer_t* backbuffer);
void backbuffer_scissor(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h);

void backbuffer_clear(backbuffer_t* backbuffer, pixel_t color);

void backbuffer_draw_line(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color);
void backbuffer_draw_line_horizontal(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color);
void backbuffer_draw_line_vertical(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color);

void backbuffer_draw_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_rect_multi_color(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_argb_t tl, pixel_argb_t tr, pixel_argb_t bl, pixel_argb_t br);

void backbuffer_draw_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);

void backbuffer_draw_rect_rounded(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, pixel_t color);
void backbuffer_fill_rect_rounded(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, pixel_t color);

void backbuffer_draw_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);
void backbuffer_draw_arc_closed(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);
void backbuffer_fill_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);

void backbuffer_draw_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);
void backbuffer_fill_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);
void backbuffer_interpolate_triangle(backbuffer_t* backbuffer, uint16_t n, fixed_t* v0, fixed_t* v1, fixed_t* v2, interpolate_scanline_t interpolate_scanline, void* data);

void backbuffer_draw_curve(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, pixel_t color);
void backbuffer_draw_polyline(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_draw_polygon(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_fill_polygon(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);

void backbuffer_draw_image(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, backbuffer_t* image, pixel_t color);

void backbuffer_draw_text(backbuffer_t* backbuffer, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const font_t* const font, pixel_t color);

#ifdef  __cplusplus
}
#endif
