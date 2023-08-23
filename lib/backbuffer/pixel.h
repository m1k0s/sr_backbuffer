#pragma once

#include "stdint.h"

typedef uint16_t pixel_t;
const uint32_t pixel_shift_r = 11;
const uint32_t pixel_shift_g = 5;
const uint32_t pixel_shift_b = 0;
const uint32_t pixel_size_r = 5;
const uint32_t pixel_size_g = 6;
const uint32_t pixel_size_b = 5;
const uint32_t pixel_bits = pixel_size_r + pixel_size_g + pixel_size_b;

static inline pixel_t make_pixel(uint8_t r, uint8_t g, uint8_t b)
{
    pixel_t R = r >> (8 - pixel_size_r);
    pixel_t G = g >> (8 - pixel_size_g);
    pixel_t B = b >> (8 - pixel_size_b);
    pixel_t color = (R << pixel_shift_r) | (G << pixel_shift_g) | (B << pixel_shift_b);
    return __builtin_bswap16(color);
}

const pixel_t pixel_black = make_pixel(0, 0, 0);
const pixel_t pixel_red = make_pixel(255, 0, 0);
const pixel_t pixel_green = make_pixel(0, 255, 0);
const pixel_t pixel_blue = make_pixel(0, 0, 255);
const pixel_t pixel_yellow = make_pixel(255, 255, 0);
const pixel_t pixel_magenta = make_pixel(255, 0, 255);
const pixel_t pixel_cyan = make_pixel(0, 255, 255);
const pixel_t pixel_white = make_pixel(255, 255, 255);
