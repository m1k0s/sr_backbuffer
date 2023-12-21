#pragma once

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

typedef int32_t fixed_t;

#define FIXED_SHIFT 16
#define FIXED_MUL(a, b) ((fixed_t)(((int64_t)(a) * (int64_t)(b)) >> FIXED_SHIFT))
#define FIXED_DIV(a, b) ((fixed_t)(((int64_t)(a) << FIXED_SHIFT) / (int64_t)(b)))

#define INT32_TO_FIXED(n) ((fixed_t)((int32_t)(n) << FIXED_SHIFT))
#define FIXED_TO_INT32(n) ((int32_t)((fixed_t)(n) >> FIXED_SHIFT))
#define FIXED_TO_INT32_ROUND(n) FIXED_TO_INT32((n) + 0x8000)
#define FLOAT_TO_FIXED(n) ((fixed_t)((int32_t)((n) * (float)(1 << FIXED_SHIFT))))
#define FIXED_TO_FLOAT(n) ((float)((fixed_t)(n)) * (1.0f / (float)(1 << FIXED_SHIFT)))

#define FIXED_DOT3(a, b) (FIXED_MUL((a)[0], (b)[0]) + FIXED_MUL((a)[1], (b)[1]) + FIXED_MUL((a)[2], (b)[2]))

#define FIXED_MAX ((fixed_t)0x7fffffff)
#define FIXED_MIN ((fixed_t)0x00000001)
#define FIXED_1 INT32_TO_FIXED(1)
#define FIXED_HALF FLOAT_TO_FIXED(0.5f)
#define FIXED_180 INT32_TO_FIXED(180)
#define FIXED_255 INT32_TO_FIXED(255)
#define FIXED_360 INT32_TO_FIXED(360)
#define FIXED_PI FLOAT_TO_FIXED(3.1415926535f)
#define FIXED_TAU FLOAT_TO_FIXED(3.1415926535f * 2.0f)
#define FIXED_TO_RAD FLOAT_TO_FIXED(3.1415926535f / 180.0f)
#define FIXED_TO_DEG FLOAT_TO_FIXED(180.0f / 3.1415926535f)
#define FIXED_RECIPROCAL_SQRT_2 FLOAT_TO_FIXED(0.70711f)
#define FIXED_RECIPROCAL_SQRT_3 FLOAT_TO_FIXED(0.57735f)

void maths_trig(fixed_t a, fixed_t* sina, fixed_t* cosa);

fixed_t maths_reciprocal_sqrt(fixed_t n);

#ifdef  __cplusplus
}
#endif
