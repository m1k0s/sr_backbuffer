#pragma once

#include <stdint.h>
#include "sr_fixed_point.h"
#include "sr_pixel.h"
#include "sr_font.h"

#ifdef  __cplusplus
extern "C" {
#endif

typedef enum
{
    sr_backbuffer_type_pixmap = 1 << 0,
    sr_backbuffer_type_bitmap = 1 << 1,
    sr_backbuffer_type_external = 1 << 7
} sr_backbuffer_type_t;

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

    sr_backbuffer_type_t type;
} sr_backbuffer_t;

sr_backbuffer_t* sr_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data);
sr_backbuffer_t* sr_pixmap_create(uint16_t w, uint16_t h, uint8_t* pixmap_data);
void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer);

void sr_scissor_reset(sr_backbuffer_t* backbuffer);
void sr_scissor(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h);

void sr_clear(sr_backbuffer_t* backbuffer, sr_pixel_t color);

void sr_draw_line(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color);
void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color);
void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color);

void sr_draw_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);
void sr_fill_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);
void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br);

void sr_draw_circle(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);
void sr_fill_circle(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color);

void sr_draw_rect_rounded(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color);
void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color);

void sr_draw_arc(sr_backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);
void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);
void sr_fill_arc(sr_backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

void sr_draw_triangle(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);
void sr_fill_triangle(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);

void sr_draw_curve(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color);
void sr_draw_polyline(sr_backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, sr_pixel_t color);
void sr_draw_polygon(sr_backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, sr_pixel_t color);
void sr_fill_polygon(sr_backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, sr_pixel_t color);

void sr_draw_image(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_backbuffer_t* image, sr_pixel_t color);

void sr_draw_text(sr_backbuffer_t* backbuffer, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const sr_font_t* const font, sr_pixel_t color);

#include "sr_backbuffer_interpolators.h"

void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, uint16_t n, sr_fixed_t* v0, sr_fixed_t* v1, sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, void* data);

#ifdef  __cplusplus
}
#endif
