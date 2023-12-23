#pragma once

#include <stdint.h>
#include "fixed_point.h"

#ifdef  __cplusplus
extern "C" {
#endif

// #define PIXEL_888
// #define PIXEL_565
#define PIXEL_565_SWAP16

typedef uint32_t pixel_argb_t;

#if defined(PIXEL_888)
typedef uint32_t pixel_t;
#elif defined(PIXEL_565) || defined(PIXEL_565_SWAP16)
typedef uint16_t pixel_t;
#else
#error Define a pixel format
#endif

enum {
#if defined(PIXEL_888)
	pixel_mask_r = 0b111111110000000000000000u,
	pixel_mask_g = 0b000000001111111100000000u,
	pixel_mask_b = 0b000000000000000011111111u,
	pixel_shift_r = 16,
	pixel_shift_g = 8,
	pixel_shift_b = 0,
	pixel_size_r = 8,
	pixel_size_g = 8,
	pixel_size_b = 8,
#elif defined(PIXEL_565) || defined(PIXEL_565_SWAP16)
    pixel_mask_r = 0b1111100000000000u,
    pixel_mask_g = 0b0000011111100000u,
    pixel_mask_b = 0b0000000000011111u,
    pixel_shift_r = 11,
    pixel_shift_g = 5,
    pixel_shift_b = 0,
    pixel_size_r = 5,
    pixel_size_g = 6,
    pixel_size_b = 5,
#endif
    pixel_bits = pixel_size_r + pixel_size_g + pixel_size_b,
};

static inline pixel_t pack_pixel(uint8_t r, uint8_t g, uint8_t b)
{
    pixel_t R = r >> (8 - pixel_size_r);
    pixel_t G = g >> (8 - pixel_size_g);
    pixel_t B = b >> (8 - pixel_size_b);
    pixel_t color = (R << pixel_shift_r) | (G << pixel_shift_g) | (B << pixel_shift_b);
#if defined(PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

static inline void unpack_pixel(pixel_t p, uint8_t* r, uint8_t* g, uint8_t* b)
{
#if defined(PIXEL_565_SWAP16)
    pixel_t color = __builtin_bswap16(p);
#else
    pixel_t color = p;
#endif
    pixel_t R = (color & pixel_mask_r) >> pixel_shift_r;
    pixel_t G = (color & pixel_mask_g) >> pixel_shift_g;
    pixel_t B = (color & pixel_mask_b) >> pixel_shift_b;
    *r = R << (8 - pixel_size_r);
    *g = G << (8 - pixel_size_g);
    *b = B << (8 - pixel_size_b);
}

static inline pixel_t pack_pixel_fixed(fixed_t r, fixed_t g, fixed_t b)
{
    pixel_t R = r >> (FIXED_SHIFT + 8 - pixel_size_r);
    pixel_t G = g >> (FIXED_SHIFT + 8 - pixel_size_g);
    pixel_t B = b >> (FIXED_SHIFT + 8 - pixel_size_b);
    pixel_t color = (R << pixel_shift_r) | (G << pixel_shift_g) | (B << pixel_shift_b);
#if defined(PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

static inline pixel_t pack_pixel_fixed_blend_premult_alpha(fixed_t r_a, fixed_t g_a, fixed_t b_a, fixed_t inv_a, pixel_t src)
{
    uint8_t src_r;
    uint8_t src_g;
    uint8_t src_b;
    unpack_pixel(src, &src_r, &src_g, &src_b);
    pixel_t inv_A = FIXED_TO_INT32(inv_a);
    pixel_t R = FIXED_TO_INT32(r_a); R += (((pixel_t)src_r * inv_A) >> 8); R >>= 8 - pixel_size_r;
    pixel_t G = FIXED_TO_INT32(g_a); G += (((pixel_t)src_g * inv_A) >> 8); G >>= 8 - pixel_size_g;
    pixel_t B = FIXED_TO_INT32(b_a); B += (((pixel_t)src_b * inv_A) >> 8); B >>= 8 - pixel_size_b;
    pixel_t color = (R << pixel_shift_r) | (G << pixel_shift_g) | (B << pixel_shift_b);
#if defined(PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

#define PIXEL_BLACK pack_pixel(0, 0, 0)
#define PIXEL_RED pack_pixel(255, 0, 0)
#define PIXEL_GREEN pack_pixel(0, 255, 0)
#define PIXEL_BLUE pack_pixel(0, 0, 255)
#define PIXEL_YELLOW pack_pixel(255, 255, 0)
#define PIXEL_MAGENTA pack_pixel(255, 0, 255)
#define PIXEL_CYAN pack_pixel(0, 255, 255)
#define PIXEL_WHITE pack_pixel(255, 255, 255)

#ifdef  __cplusplus
}
#endif
