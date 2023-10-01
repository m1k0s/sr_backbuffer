#pragma once

#include <stdint.h>
#include <math.h>
#include "pixel.h"

#ifdef  __cplusplus
extern "C" {
#endif

typedef int32_t fixed_t;

#define FIXED_SHIFT 16
#define FIXED_MUL(a, b) ((fixed_t)(((int64_t)(a) * (int64_t)(b)) >> FIXED_SHIFT))
#define FIXED_DIV(a, b) ((fixed_t)(((int64_t)(a) << FIXED_SHIFT) / (int64_t)(b)))

#define INT32_TO_FIXED(n) ((fixed_t)((int32_t)(n) << FIXED_SHIFT))
#define FIXED_TO_INT32(n) ((int32_t)((fixed_t)(n) >> FIXED_SHIFT))
#define FLOAT_TO_FIXED(n) ((fixed_t)((int32_t)((n) * (float)(1 << FIXED_SHIFT))))
#define FIXED_TO_FLOAT(n) ((float)((fixed_t)(n)) * (1.0f / (float)(1 << FIXED_SHIFT)))

static const fixed_t FIXED_MAX = (fixed_t)0x7fffffff;
static const fixed_t FIXED_MIN = (fixed_t)0x00000001;
static const fixed_t FIXED_1 = INT32_TO_FIXED(1);
static const fixed_t FIXED_HALF = FLOAT_TO_FIXED(0.5f);
static const fixed_t FIXED_180 = INT32_TO_FIXED(180);
static const fixed_t FIXED_255 = INT32_TO_FIXED(255);
static const fixed_t FIXED_360 = INT32_TO_FIXED(360);
static const fixed_t FIXED_PI = FLOAT_TO_FIXED(M_PI);
static const fixed_t FIXED_TAU = FLOAT_TO_FIXED(M_TWOPI);
static const fixed_t FIXED_TO_RAD = FLOAT_TO_FIXED(M_PI / 180.0f);
static const fixed_t FIXED_RECIPROCAL_SQRT_2 = FLOAT_TO_FIXED(0.70711f);
static const fixed_t FIXED_RECIPROCAL_SQRT_3 = FLOAT_TO_FIXED(0.57735f);

void maths_trig(fixed_t a, fixed_t* sina, fixed_t* cosa);

fixed_t maths_reciprocal_sqrt(fixed_t n);

#ifdef  __cplusplus
}
#endif
