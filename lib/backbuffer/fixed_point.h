#pragma once

#include <stdint.h>
#include <math.h>
#include "pixel.h"

typedef int32_t fixed_t;

#define FIXED_SHIFT 16
#define FIXED_MUL(a, b) ((fixed_t)(((int64_t)(a) * (int64_t)(b)) >> FIXED_SHIFT))
#define FIXED_DIV(a, b) ((fixed_t)(((int64_t)(a) << FIXED_SHIFT) / (int64_t)(b)))

#define INT32_TO_FIXED(n) ((fixed_t)((int32_t)(n) << FIXED_SHIFT))
#define FIXED_TO_INT32(n) ((int32_t)((fixed_t)(n) >> FIXED_SHIFT))
#define FLOAT_TO_FIXED(n) ((fixed_t)((int32_t)((n) * (float)(1 << FIXED_SHIFT))))
#define FIXED_TO_FLOAT(n) ((float)((fixed_t)(n)) * (1.0f / (float)(1 << FIXED_SHIFT)))

const fixed_t FIXED_1 = INT32_TO_FIXED(1);
const fixed_t FIXED_HALF = FLOAT_TO_FIXED(0.5f);
const fixed_t FIXED_180 = INT32_TO_FIXED(180);
const fixed_t FIXED_360 = INT32_TO_FIXED(360);
const fixed_t FIXED_PI = FLOAT_TO_FIXED(M_PI);
const fixed_t FIXED_TAU = FLOAT_TO_FIXED(M_TWOPI);
const fixed_t FIXED_TO_RAD = FLOAT_TO_FIXED(M_PI / 180.0f);

void maths_trig(fixed_t a, fixed_t& sina, fixed_t& cosa);
void maths_trig(fixed_t a, float& sina, float& cosa);

static inline pixel_t pack_pixel_fixed(fixed_t r, fixed_t g, fixed_t b)
{
    uint8_t R = FIXED_TO_INT32(255 * r);
    uint8_t G = FIXED_TO_INT32(255 * g);
    uint8_t B = FIXED_TO_INT32(255 * b);
    return pack_pixel(R, G, B);
}

static inline void unpack_pixel_fixed(pixel_t p, fixed_t &r, fixed_t &g, fixed_t &b)
{
    uint8_t R, G, B;
    unpack_pixel(p, R, G, B);
    r = INT32_TO_FIXED(r) / 255;
    g = INT32_TO_FIXED(g) / 255;
    b = INT32_TO_FIXED(b) / 255;
}
