#pragma once

/**
 *  @file
 *  Native pixel definitions & conversion.
 */

#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include "sr_fixed_point.h"

#ifdef  __cplusplus
extern "C" {
#endif

// #define SR_PIXEL_888
// #define SR_PIXEL_565
#define SR_PIXEL_565_SWAP16

/**
 *	The packed ARGB pixel type.
 */
typedef uint32_t sr_pixel_argb_t;

/**
 *	Pack 8-bits per channel R, G, B, A values into a single sr_pixel_argb_t value.
 *  @param r    the R component.
 *  @param g    the G component.
 *  @param b    the B component.
 *  @param a    the A component.
 *  @return the packed ARGB value.
 */
static inline sr_pixel_argb_t sr_pack_pixel_argb(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((sr_pixel_argb_t)a << 24) | ((sr_pixel_argb_t)r << 16) | ((sr_pixel_argb_t)g << 8) | ((sr_pixel_argb_t)b << 0);
}

/**
 *	Unpack a single sr_pixel_argb_t value into individual 8-bits per channel R, G, B, A values.
 *  @param p    the packed ARGB value.
 *  @param[out] r   returns the unpacked R component.
 *  @param[out] g   returns the unpacked G component.
 *  @param[out] b   returns the unpacked B component.
 *  @param[out] a   returns the unpacked A component.
 */
static inline void sr_unpack_pixel_argb(sr_pixel_argb_t p, uint8_t* r, uint8_t* g, uint8_t* b, uint8_t* a)
{
    assert(a != NULL);
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    *a = (p & 0xff000000) >> 24;
    *r = (p & 0x00ff0000) >> 16;
    *g = (p & 0x0000ff00) >> 8;
    *b = (p & 0x000000ff) >> 0;
}

/**
 *	Unpack a single sr_pixel_argb_t value into individual fixed-point R, G, B, A values.
 *  @param p    the packed ARGB value.
 *  @param[out] r   returns the unpacked R component.
 *  @param[out] g   returns the unpacked G component.
 *  @param[out] b   returns the unpacked B component.
 *  @param[out] a   returns the unpacked A component.
 */
static inline void sr_unpack_pixel_argb_fixed(sr_pixel_argb_t p, sr_fixed_t* r, sr_fixed_t* g, sr_fixed_t* b, sr_fixed_t* a)
{
    assert(a != NULL);
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    *a = SR_INT32_TO_FIXED((p & 0xff000000) >> 24);
    *r = SR_INT32_TO_FIXED((p & 0x00ff0000) >> 16);
    *g = SR_INT32_TO_FIXED((p & 0x0000ff00) >> 8);
    *b = SR_INT32_TO_FIXED((p & 0x000000ff) >> 0);
}

/**
 *	The display backbuffer native pixel type.
 */
#if defined(SR_PIXEL_888)
typedef uint32_t sr_pixel_t;
#elif defined(SR_PIXEL_565) || defined(SR_PIXEL_565_SWAP16)
typedef uint16_t sr_pixel_t;
#else
#error Define a pixel format
#endif

/**
 *	The display backbuffer native pixel type related constants.
 */
enum {
#if defined(SR_PIXEL_888)
	sr_pixel_mask_r = 0b111111110000000000000000u,  ///< The native pixel red mask.
	sr_pixel_mask_g = 0b000000001111111100000000u,  ///< The native pixel green mask.
	sr_pixel_mask_b = 0b000000000000000011111111u,  ///< The native pixel blue mask.
	sr_pixel_shift_r = 16,                          ///< The native pixel red channel shift constant.
	sr_pixel_shift_g = 8,                           ///< The native pixel green channel shift constant.
	sr_pixel_shift_b = 0,                           ///< The native pixel blue channel shift constant.
	sr_pixel_size_r = 8,                            ///< The native pixel red channel size in bits.
	sr_pixel_size_g = 8,                            ///< The native pixel green channel size in bits.
	sr_pixel_size_b = 8,                            ///< The native pixel blue channel size in bits.
#elif defined(SR_PIXEL_565) || defined(SR_PIXEL_565_SWAP16)
    sr_pixel_mask_r = 0b1111100000000000u,  ///< The native pixel red mask.
    sr_pixel_mask_g = 0b0000011111100000u,  ///< The native pixel green mask.
    sr_pixel_mask_b = 0b0000000000011111u,  ///< The native pixel blue mask.
    sr_pixel_shift_r = 11,                  ///< The native pixel red channel shift constant.
    sr_pixel_shift_g = 5,                   ///< The native pixel green channel shift constant.
    sr_pixel_shift_b = 0,                   ///< The native pixel blue channel shift constant.
    sr_pixel_size_r = 5,                    ///< The native pixel red channel size in bits.
    sr_pixel_size_g = 6,                    ///< The native pixel green channel size in bits.
    sr_pixel_size_b = 5,                    ///< The native pixel blue channel size in bits.
#endif
    sr_pixel_bits = sr_pixel_size_r + sr_pixel_size_g + sr_pixel_size_b ///< The native pixel size in bits.
};

/**
 *	Pack 8-bits per channel R, G, B values into a single sr_pixel_t value.
 *  @param r    the R component.
 *  @param g    the G component.
 *  @param b    the B component.
 *  @return the packed pixel value.
 */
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

/**
 *	Unpack a single sr_pixel_t value into individual 8-bits per channel R, G, B values.
 *  @param p    the packed pixel value.
 *  @param[out] r   returns the unpacked R component.
 *  @param[out] g   returns the unpacked G component.
 *  @param[out] b   returns the unpacked B component.
 */
static inline void sr_unpack_pixel(sr_pixel_t p, uint8_t* r, uint8_t* g, uint8_t* b)
{
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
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

/**
 *	Pack fixed-point R, G, B values into a single sr_pixel_t value.
 *  @param r    the R component.
 *  @param g    the G component.
 *  @param b    the B component.
 *  @return the packed pixel value.
 */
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

/**
 *    Unpack a single sr_pixel_t value into individual fixed-point R, G, B values.
 *  @param p    the packed pixel value.
 *  @param[out] r   returns the unpacked R component.
 *  @param[out] g   returns the unpacked G component.
 *  @param[out] b   returns the unpacked B component.
 */
static inline void sr_unpack_pixel_fixed(sr_pixel_t p, sr_fixed_t* r, sr_fixed_t* g, sr_fixed_t* b)
{
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
#if defined(SR_PIXEL_565_SWAP16)
    sr_pixel_t color = __builtin_bswap16(p);
#else
    sr_pixel_t color = p;
#endif
    sr_pixel_t R = (color & sr_pixel_mask_r) >> sr_pixel_shift_r;
    sr_pixel_t G = (color & sr_pixel_mask_g) >> sr_pixel_shift_g;
    sr_pixel_t B = (color & sr_pixel_mask_b) >> sr_pixel_shift_b;
    *r = (sr_fixed_t)R << (SR_FIXED_SHIFT + 8 - sr_pixel_size_r);
    *g = (sr_fixed_t)G << (SR_FIXED_SHIFT + 8 - sr_pixel_size_g);
    *b = (sr_fixed_t)B << (SR_FIXED_SHIFT + 8 - sr_pixel_size_b);
}

/**
 *	Perform premultiplied-alpha blending between R*A, G*A, B*A and an existing pixel value
 *  packing the result back into a pixel value.
 *  @param r_a      the premultiplied-alpha R component.
 *  @param g_a      the premultiplied-alpha G component.
 *  @param b_a      the premultiplied-alpha B component.
 *  @param inv_a    one minus alpha.
 *  @param src      the "source" pixel.
 *  @return the packed pixel value.
 */
static inline sr_pixel_t sr_pack_pixel_fixed_blend_premult_alpha(sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src)
{
    uint8_t src_r;
    uint8_t src_g;
    uint8_t src_b;
    sr_unpack_pixel(src, &src_r, &src_g, &src_b);
    uint32_t inv_A = SR_FIXED_TO_INT32(inv_a);
    uint32_t src_R = ((uint32_t)src_r * inv_A) >> 8;
    uint32_t src_G = ((uint32_t)src_g * inv_A) >> 8;
    uint32_t src_B = ((uint32_t)src_b * inv_A) >> 8;
    sr_pixel_t R = (sr_pixel_t)SR_FIXED_TO_INT32(r_a);
    sr_pixel_t G = (sr_pixel_t)SR_FIXED_TO_INT32(g_a);
    sr_pixel_t B = (sr_pixel_t)SR_FIXED_TO_INT32(b_a);
    R += (sr_pixel_t)src_R;
    G += (sr_pixel_t)src_G;
    B += (sr_pixel_t)src_B;
    R >>= 8 - sr_pixel_size_r;
    G >>= 8 - sr_pixel_size_g;
    B >>= 8 - sr_pixel_size_b;
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
#if defined(SR_PIXEL_565_SWAP16)
    return __builtin_bswap16(color);
#else
    return color;
#endif
}

 /**
  *  Number of intensity level bits for antialiased pixels.
  *  Results into 2^bits intensity levels.
  */
#define SR_ANTIALIASED_PIXEL_INTENSITY_BITS 3

/**
 *  Number of intensity levels for antialiased pixels.
 */
#define SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS ((1 << SR_ANTIALIASED_PIXEL_INTENSITY_BITS) + 1)

/**
 *  Antialiased pixel precomputed color information.
 */
typedef struct
{
    sr_pixel_t color;
    sr_fixed_t r_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS];
    sr_fixed_t g_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS];
    sr_fixed_t b_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS];
    sr_fixed_t inv_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS];
} sr_aa_pixel_t;

/**
 *	Initialize an antialiased pixel struct for a specific color.
 *  Caches premultiplied alpha color data at various intensity levels.
 *  @param aa_color the antialiased pixel to initialize.
 *  @param color    the color value to cache antialiased pixel data for.
 */
static inline void sr_aa_pixel_initialize(sr_aa_pixel_t* aa_color, sr_pixel_t color)
{
    assert(aa_color != NULL);
    sr_fixed_t r, g, b;
    sr_unpack_pixel_fixed(color, &r, &g, &b);
    aa_color->color = color;
    aa_color->r_a[0] = 0;
    aa_color->g_a[0] = 0;
    aa_color->b_a[0] = 0;
    aa_color->inv_a[0] = SR_FIXED_255;
    for (uint16_t i = 1; i < SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1; ++i)
    {
        sr_fixed_t a = (i * (1 << 8)) >> SR_ANTIALIASED_PIXEL_INTENSITY_BITS;
        aa_color->r_a[i] = ((r + (1 << 8) - 1) >> 8) * a;
        aa_color->g_a[i] = ((g + (1 << 8) - 1) >> 8) * a;
        aa_color->b_a[i] = ((b + (1 << 8) - 1) >> 8) * a;
        aa_color->inv_a[i] = SR_INT32_TO_FIXED(256 - a);
    }
    aa_color->r_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1] = r;
    aa_color->g_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1] = g;
    aa_color->b_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1] = b;
    aa_color->inv_a[SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1] = 0;
}

/**
 *	Perform premultiplied-alpha blending between a precomputed antialiased pixel struct and an existing pixel value
 *  packing the result back into a pixel value.
 *  @param aa_color the precomputed antialiased pixel color.
 *  @param level    the intensity level (E [0, SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS)).
 *  @param src      the "source" pixel.
 *  @return the packed pixel value.
 */
static inline sr_pixel_t sr_pack_aa_pixel_blend(const sr_aa_pixel_t* aa_color, uint16_t level, sr_pixel_t src)
{
    assert(aa_color != NULL);
    assert(level < SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS);
    sr_fixed_t r_a = aa_color->r_a[level];
    sr_fixed_t g_a = aa_color->g_a[level];
    sr_fixed_t b_a = aa_color->b_a[level];
    sr_fixed_t inv_a = aa_color->inv_a[level];
    return sr_pack_pixel_fixed_blend_premult_alpha(r_a, g_a, b_a, inv_a, src);
}

/**
 *	Black as a packed pixel.
 */
#define SR_PIXEL_BLACK sr_pack_pixel(0, 0, 0)

/**
 *	Red as a packed pixel.
 */
#define SR_PIXEL_RED sr_pack_pixel(255, 0, 0)

/**
 *	Green as a packed pixel.
 */
#define SR_PIXEL_GREEN sr_pack_pixel(0, 255, 0)

/**
 *	Blue as a packed pixel.
 */
#define SR_PIXEL_BLUE sr_pack_pixel(0, 0, 255)

/**
 *	Yellow as a packed pixel.
 */
#define SR_PIXEL_YELLOW sr_pack_pixel(255, 255, 0)

/**
 *	Magenta as a packed pixel.
 */
#define SR_PIXEL_MAGENTA sr_pack_pixel(255, 0, 255)

/**
 *	Cyan as a packed pixel.
 */
#define SR_PIXEL_CYAN sr_pack_pixel(0, 255, 255)

/**
 *	White as a packed pixel.
 */
#define SR_PIXEL_WHITE sr_pack_pixel(255, 255, 255)

#ifdef  __cplusplus
}
#endif
