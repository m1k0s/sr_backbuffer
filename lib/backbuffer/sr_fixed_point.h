#pragma once

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

typedef int32_t sr_fixed_t;

#define SR_FIXED_SHIFT 16
#define SR_FIXED_MUL(a, b) ((sr_fixed_t)(((int64_t)(a) * (int64_t)(b)) >> SR_FIXED_SHIFT))
#define SR_FIXED_DIV(a, b) ((sr_fixed_t)(((int64_t)(a) << SR_FIXED_SHIFT) / (int64_t)(b)))

#define SR_INT32_TO_FIXED(n) ((sr_fixed_t)((int32_t)(n) << SR_FIXED_SHIFT))
#define SR_FIXED_TO_INT32(n) ((int32_t)((sr_fixed_t)(n) >> SR_FIXED_SHIFT))
#define SR_FIXED_TO_INT32_ROUND(n) SR_FIXED_TO_INT32((n) + 0x8000)
#define SR_FLOAT_TO_FIXED(n) ((sr_fixed_t)((int32_t)((n) * (float)(1 << SR_FIXED_SHIFT))))
#define SR_FIXED_TO_FLOAT(n) ((float)((sr_fixed_t)(n)) * (1.0f / (float)(1 << SR_FIXED_SHIFT)))

#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

#define SR_FIXED_MAX ((sr_fixed_t)0x7fffffff)
#define SR_FIXED_MIN ((sr_fixed_t)0x00000001)
#define SR_FIXED_1 SR_INT32_TO_FIXED(1)
#define SR_FIXED_HALF SR_FLOAT_TO_FIXED(0.5f)
#define SR_FIXED_180 SR_INT32_TO_FIXED(180)
#define SR_FIXED_255 SR_INT32_TO_FIXED(255)
#define SR_FIXED_360 SR_INT32_TO_FIXED(360)
#define SR_FIXED_PI SR_FLOAT_TO_FIXED(3.1415926535f)
#define SR_FIXED_TAU SR_FLOAT_TO_FIXED(3.1415926535f * 2.0f)
#define SR_FIXED_TO_RAD SR_FLOAT_TO_FIXED(3.1415926535f / 180.0f)
#define SR_FIXED_TO_DEG SR_FLOAT_TO_FIXED(180.0f / 3.1415926535f)
#define SR_FIXED_RECIPROCAL_SQRT_2 SR_FLOAT_TO_FIXED(0.70711f)
#define SR_FIXED_RECIPROCAL_SQRT_3 SR_FLOAT_TO_FIXED(0.57735f)

void sr_maths_trig(sr_fixed_t a, sr_fixed_t* sina, sr_fixed_t* cosa);

sr_fixed_t sr_maths_reciprocal_sqrt(sr_fixed_t n);

#ifdef  __cplusplus
}
#endif
