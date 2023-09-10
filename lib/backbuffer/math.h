#pragma once

#include <stdint.h>

typedef int32_t fixed_t;
#define FIXED_SHIFT 16
#define INT32_TO_FIXED(n) ((fixed_t)((int32_t)(n) << FIXED_SHIFT))
#define FIXED_TO_INT32(n) ((int32_t)((fixed_t)(n) >> FIXED_SHIFT))
#define FLOAT_TO_FIXED(n) ((fixed_t)((int32_t)((n) * (float)(1 << FIXED_SHIFT))))
#define FIXED_TO_FLOAT(n) ((float)((fixed_t)(n)) * (1.0f / (float)(1 << FIXED_SHIFT)))

void maths_trig(int16_t a, fixed_t& sina, fixed_t& cosa);
void maths_trig(int16_t a, float& sina, float& cosa);
