#pragma once

#include "pixel.h"
#include "font.h"
#include "fixed_point.h"

typedef enum
{
    backbuffer_rotation_0 = 0,
    backbuffer_rotation_90 = 90,
    backbuffer_rotation_180 = 180,
    backbuffer_rotation_270 = 270
} backbuffer_rotation_t;

struct backbuffer_base_t
{
    uint8_t* buffer;

    uint16_t width;
    uint16_t height;
    uint16_t pitch;

    uint16_t scissor_x0;
    uint16_t scissor_y0;
    uint16_t scissor_x1;
    uint16_t scissor_y1;

    bool buffer_external;
};

struct backbuffer_bitmap_t : backbuffer_base_t
{
};

struct backbuffer_pixmap_t : backbuffer_base_t
{
};

struct backbuffer_t : backbuffer_pixmap_t
{
};

struct interpolator_fixed_t
{
    static const uint16_t MAX_ATTRIB = 12;

    fixed_t v[MAX_ATTRIB];
    fixed_t s[MAX_ATTRIB];
    uint16_t n;

    interpolator_fixed_t(uint16_t n, fixed_t d, fixed_t* v0, fixed_t* v1)
    {
        this->n = n;

        // d is typically screen space; a very "high" epsilon here
        // means 1 / d will be relatively small (e.g. 1/0.125 = 8)
        // leaving us more of the fixed point range to play with
        const fixed_t EPSILON = FLOAT_TO_FIXED(0.125f);
        if (-EPSILON < d && d < EPSILON)
        {
            for (uint16_t i = 0; i < n; ++i) { v[i] = v0[i]; s[i] = 0; }
        }
        else
        {
            for (uint16_t i = 0; i < n; ++i) { v[i] = v0[i]; s[i] = FIXED_DIV(v1[i] - v0[i], d); }
        }
    }

    inline void step()
    {
        for (uint16_t i = 0; i < n; ++i) { v[i] += s[i]; }
    }

    inline void step(fixed_t l)
    {
        for (uint16_t i = 0; i < n; ++i) { v[i] += FIXED_MUL(s[i], l); }
    }
};

typedef void (*interpolate_scanline_t)(backbuffer_pixmap_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t& i, void* data);

backbuffer_t* backbuffer_create(backbuffer_rotation_t rotation);
void backbuffer_destroy(backbuffer_t* backbuffer);
void backbuffer_send(backbuffer_t* backbuffer);

backbuffer_bitmap_t* backbuffer_create_bitmap(uint16_t w, uint16_t h, uint8_t* bitmap_data = nullptr);
backbuffer_pixmap_t* backbuffer_create_pixmap(uint16_t w, uint16_t h, uint8_t* pixmap_data = nullptr);
void backbuffer_destroy(backbuffer_base_t* backbuffer);

void backbuffer_scissor_reset(backbuffer_base_t* backbuffer);
void backbuffer_scissor(backbuffer_base_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1);

void backbuffer_clear(backbuffer_pixmap_t* backbuffer, pixel_t color);

void backbuffer_draw_line(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color);
void backbuffer_draw_line_horizontal(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color);
void backbuffer_draw_line_vertical(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color);

void backbuffer_draw_rect(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_rect(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);

void backbuffer_draw_circle(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);
void backbuffer_fill_circle(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, pixel_t color);

void backbuffer_draw_arc(backbuffer_pixmap_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);
void backbuffer_fill_arc(backbuffer_pixmap_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, fixed_t a_min, fixed_t a_max, pixel_t color);

void backbuffer_draw_triangle(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);
void backbuffer_fill_triangle(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color);

void backbuffer_interpolate_triangle(backbuffer_pixmap_t* backbuffer, uint16_t n, fixed_t* v0, fixed_t* v1, fixed_t* v2, interpolate_scanline_t interpolate_scanline, void* data);

void backbuffer_draw_polygon(backbuffer_pixmap_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color);
void backbuffer_fill_polygon(backbuffer_pixmap_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color);

void backbuffer_draw_bitmap(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, backbuffer_bitmap_t* bitmap, pixel_t color);
void backbuffer_draw_pixmap(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h, backbuffer_pixmap_t* pixmap);

void backbuffer_draw_text(backbuffer_pixmap_t* backbuffer, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const font_t* const font, pixel_t color);
