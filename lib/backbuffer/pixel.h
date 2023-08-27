#pragma once

#include <stdint.h>

typedef uint16_t pixel_t;
const uint32_t pixel_mask_r = 0b1111100000000000;
const uint32_t pixel_mask_g = 0b0000011111100000;
const uint32_t pixel_mask_b = 0b0000000000011111;
const uint32_t pixel_shift_r = 11;
const uint32_t pixel_shift_g = 5;
const uint32_t pixel_shift_b = 0;
const uint32_t pixel_size_r = 5;
const uint32_t pixel_size_g = 6;
const uint32_t pixel_size_b = 5;
const uint32_t pixel_bits = pixel_size_r + pixel_size_g + pixel_size_b;

static inline pixel_t pack_pixel(uint8_t r, uint8_t g, uint8_t b)
{
    pixel_t R = r >> (8 - pixel_size_r);
    pixel_t G = g >> (8 - pixel_size_g);
    pixel_t B = b >> (8 - pixel_size_b);
    pixel_t color = (R << pixel_shift_r) | (G << pixel_shift_g) | (B << pixel_shift_b);
    return __builtin_bswap16(color);
}

static inline void unpack_pixel(pixel_t p, uint8_t &r, uint8_t &g, uint8_t &b)
{
    pixel_t color = __builtin_bswap16(p);
    pixel_t R = (color & pixel_mask_r) >> pixel_shift_r;
    pixel_t G = (color & pixel_mask_g) >> pixel_shift_g;
    pixel_t B = (color & pixel_mask_b) >> pixel_shift_b;
    r = R << (8 - pixel_size_r);
    g = G << (8 - pixel_size_g);
    b = B << (8 - pixel_size_b);
}

const pixel_t pixel_black = pack_pixel(0, 0, 0);
const pixel_t pixel_red = pack_pixel(255, 0, 0);
const pixel_t pixel_green = pack_pixel(0, 255, 0);
const pixel_t pixel_blue = pack_pixel(0, 0, 255);
const pixel_t pixel_yellow = pack_pixel(255, 255, 0);
const pixel_t pixel_magenta = pack_pixel(255, 0, 255);
const pixel_t pixel_cyan = pack_pixel(0, 255, 255);
const pixel_t pixel_white = pack_pixel(255, 255, 255);
