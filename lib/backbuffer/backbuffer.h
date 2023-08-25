#pragma once

#include "pixel.h"

typedef enum
{
    backbuffer_rotation_0 = 0,
    backbuffer_rotation_90 = 1,
    backbuffer_rotation_180 = 2,
    backbuffer_rotation_270 = 3
} backbuffer_rotation_t;

struct backbuffer_t
{
    uint8_t* buffer;

    uint16_t width;
    uint16_t height;
    uint16_t stride_bytes;
    uint16_t size_bytes;

    uint16_t scissor_x0;
    uint16_t scissor_y0;
    uint16_t scissor_x1;
    uint16_t scissor_y1;
};

backbuffer_t* backbuffer_create(backbuffer_rotation_t rotation);
void backbuffer_destroy(backbuffer_t* backbuffer);
void backbuffer_send(backbuffer_t* backbuffer);

void backbuffer_scissor_reset(backbuffer_t* backbuffer);
void backbuffer_scissor(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

void backbuffer_clear(backbuffer_t* backbuffer, pixel_t color);

void backbuffer_draw_line(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color);
void backbuffer_draw_line_horizontal(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color);
void backbuffer_draw_line_vertical(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color);

void backbuffer_draw_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color);
void backbuffer_fill_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color);

void backbuffer_draw_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color);
void backbuffer_fill_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color);

void backbuffer_draw_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, int16_t a_min, int16_t a_max, pixel_t color);
void backbuffer_fill_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, int16_t a_min, int16_t a_max, pixel_t color);

void backbuffer_draw_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);
void backbuffer_fill_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);

void backbuffer_draw_polygon(backbuffer_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_fill_polygon(backbuffer_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color);
