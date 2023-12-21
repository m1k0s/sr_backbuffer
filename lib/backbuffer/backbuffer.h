#pragma once

#include <stdbool.h>
#include "fixed_point.h"
#include "pixel.h"
#include "font.h"

#ifdef  __cplusplus
extern "C" {
#endif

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

    bool buffer_external;
} backbuffer_t;

backbuffer_t* backbuffer_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data);
backbuffer_t* backbuffer_pixmap_create(uint16_t w, uint16_t h, uint8_t* pixmap_data);
void backbuffer_destroy(backbuffer_t* backbuffer);

void backbuffer_scissor_reset(backbuffer_t* backbuffer);
void backbuffer_scissor(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

void backbuffer_clear(backbuffer_t* backbuffer, pixel_t color);

void backbuffer_draw_line(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color);
void backbuffer_draw_line_horizontal(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color);
void backbuffer_draw_line_vertical(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color);

void backbuffer_draw_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_rect(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_rect_multi_color(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, uint32_t tl, uint32_t tr, uint32_t bl, uint32_t br);

void backbuffer_draw_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_circle(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);

void backbuffer_draw_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);
void backbuffer_fill_arc(backbuffer_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);

void backbuffer_draw_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);
void backbuffer_fill_triangle(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);

void backbuffer_draw_curve(backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, pixel_t color);
void backbuffer_draw_polyline(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_draw_polygon(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_fill_polygon(backbuffer_t* backbuffer, const int16_t* coords, uint16_t count, pixel_t color);

void backbuffer_draw_bitmap(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, backbuffer_t* bitmap, pixel_t color);
void backbuffer_draw_pixmap(backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, backbuffer_t* pixmap);

void backbuffer_draw_text(backbuffer_t* backbuffer, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const font_t* const font, pixel_t color);

#ifndef INTERPOLATOR_MAX_SIZE
#define INTERPOLATOR_MAX_SIZE 8
#endif

typedef struct
{
    fixed_t v[INTERPOLATOR_MAX_SIZE];
    fixed_t s[INTERPOLATOR_MAX_SIZE];
    uint16_t n;
} interpolator_fixed_t;

void interpolator_initialize(interpolator_fixed_t* interpolator, uint16_t n, fixed_t d, fixed_t* v0, fixed_t* v1);
void interpolator_step(interpolator_fixed_t* interpolator);
void interpolator_long_step(interpolator_fixed_t* interpolator, fixed_t l);

static inline void interpolator_step2(interpolator_fixed_t* i)
{
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step3(interpolator_fixed_t* i)
{
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step4(interpolator_fixed_t* i)
{
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step5(interpolator_fixed_t* i)
{
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step6(interpolator_fixed_t* i)
{
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

typedef void (*interpolate_scanline_t)(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data);

void backbuffer_interpolate_triangle(backbuffer_t* backbuffer, uint16_t n, fixed_t* v0, fixed_t* v1, fixed_t* v2, interpolate_scanline_t interpolate_scanline, void* data);

#ifdef  __cplusplus
}
#endif
