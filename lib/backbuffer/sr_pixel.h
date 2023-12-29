#pragma once

#include <stdint.h>
#include "sr_fixed_point.h"

#ifdef  __cplusplus
extern "C" {
#endif

// #define SR_PIXEL_888
#define SR_PIXEL_565
// #define SR_PIXEL_565_SWAP16

typedef uint32_t sr_pixel_argb_t;

static inline sr_pixel_argb_t sr_pack_pixel_argb(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((sr_pixel_argb_t)a << 24) | ((sr_pixel_argb_t)r << 16) | ((sr_pixel_argb_t)g << 8) | ((sr_pixel_argb_t)b << 0);
}

static inline void sr_unpack_pixel_argb(sr_pixel_argb_t p, uint8_t* r, uint8_t* g, uint8_t* b, uint8_t* a)
{
    *a = (p & 0xff000000) >> 24;
    *r = (p & 0x00ff0000) >> 16;
    *g = (p & 0x0000ff00) >> 8;
    *b = (p & 0x000000ff) >> 0;
}

static inline void sr_unpack_pixel_argb_fixed(sr_pixel_argb_t p, sr_fixed_t* r, sr_fixed_t* g, sr_fixed_t* b, sr_fixed_t* a)
{
    *a = (p & 0xff000000) >> (24 - SR_FIXED_SHIFT);
    *r = (p & 0x00ff0000) << (SR_FIXED_SHIFT - 16);
    *g = (p & 0x0000ff00) << (SR_FIXED_SHIFT - 8);
    *b = (p & 0x000000ff) << (SR_FIXED_SHIFT - 0);
}

#if defined(SR_PIXEL_888)
typedef uint32_t sr_pixel_t;
#elif defined(SR_PIXEL_565) || defined(SR_PIXEL_565_SWAP16)
typedef uint16_t sr_pixel_t;
#else
#error Define a pixel format
#endif

enum {
#if defined(SR_PIXEL_888)
	sr_pixel_mask_r = 0b111111110000000000000000u,
	sr_pixel_mask_g = 0b000000001111111100000000u,
	sr_pixel_mask_b = 0b000000000000000011111111u,
	sr_pixel_shift_r = 16,
	sr_pixel_shift_g = 8,
	sr_pixel_shift_b = 0,
	sr_pixel_size_r = 8,
	sr_pixel_size_g = 8,
	sr_pixel_size_b = 8,
#elif defined(SR_PIXEL_565) || defined(SR_PIXEL_565_SWAP16)
    sr_pixel_mask_r = 0b1111100000000000u,
    sr_pixel_mask_g = 0b0000011111100000u,
    sr_pixel_mask_b = 0b0000000000011111u,
    sr_pixel_shift_r = 11,
    sr_pixel_shift_g = 5,
    sr_pixel_shift_b = 0,
    sr_pixel_size_r = 5,
    sr_pixel_size_g = 6,
    sr_pixel_size_b = 5,
#endif
    sr_pixel_bits = sr_pixel_size_r + sr_pixel_size_g + sr_pixel_size_b,
};

static inline sr_pixel_t sr_pack_pixel(uint8_t r, uint8_t g, uint8_t b)
{
    sr_pixel_t R = r >> (8 - sr_pixel_size_r);
    sr_pixel_t G = g >> (8 - sr_pixel_size_g);
    sr_pixel_t B = b >> (8 - sr_pixel_size_b);
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
#if defined(SR_PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

static inline void sr_unpack_pixel(sr_pixel_t p, uint8_t* r, uint8_t* g, uint8_t* b)
{
#if defined(SR_PIXEL_565_SWAP16)
    sr_pixel_t color = __builtin_bswap16(p);
#else
    sr_pixel_t color = p;
#endif
    sr_pixel_t R = (color & sr_pixel_mask_r) >> sr_pixel_shift_r;
    sr_pixel_t G = (color & sr_pixel_mask_g) >> sr_pixel_shift_g;
    sr_pixel_t B = (color & sr_pixel_mask_b) >> sr_pixel_shift_b;
    *r = R << (8 - sr_pixel_size_r);
    *g = G << (8 - sr_pixel_size_g);
    *b = B << (8 - sr_pixel_size_b);
}

static inline sr_pixel_t sr_pack_pixel_fixed(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b)
{
    sr_pixel_t R = r >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_r);
    sr_pixel_t G = g >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_g);
    sr_pixel_t B = b >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_b);
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
#if defined(SR_PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

static inline sr_pixel_t sr_pack_pixel_fixed_blend_premult_alpha(sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src)
{
    uint8_t src_r;
    uint8_t src_g;
    uint8_t src_b;
    sr_unpack_pixel(src, &src_r, &src_g, &src_b);
    sr_pixel_t inv_A = SR_FIXED_TO_INT32(inv_a);
    sr_pixel_t R = SR_FIXED_TO_INT32(r_a); R += (((sr_pixel_t)src_r * inv_A) >> 8); R >>= 8 - sr_pixel_size_r;
    sr_pixel_t G = SR_FIXED_TO_INT32(g_a); G += (((sr_pixel_t)src_g * inv_A) >> 8); G >>= 8 - sr_pixel_size_g;
    sr_pixel_t B = SR_FIXED_TO_INT32(b_a); B += (((sr_pixel_t)src_b * inv_A) >> 8); B >>= 8 - sr_pixel_size_b;
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
#if defined(SR_PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

#define SR_PIXEL_BLACK sr_pack_pixel(0, 0, 0)
#define SR_PIXEL_RED sr_pack_pixel(255, 0, 0)
#define SR_PIXEL_GREEN sr_pack_pixel(0, 255, 0)
#define SR_PIXEL_BLUE sr_pack_pixel(0, 0, 255)
#define SR_PIXEL_YELLOW sr_pack_pixel(255, 255, 0)
#define SR_PIXEL_MAGENTA sr_pack_pixel(255, 0, 255)
#define SR_PIXEL_CYAN sr_pack_pixel(0, 255, 255)
#define SR_PIXEL_WHITE sr_pack_pixel(255, 255, 255)

#ifdef  __cplusplus
}
#endif
