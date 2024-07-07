#pragma once

/**
 *  @file
 *  Fixed-point definitions.
 */

#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  The fixed-point type.
 */
typedef int32_t sr_fixed_t;

/**
 *  The fixed-point shift constant.
 */
#define SR_FIXED_SHIFT 16

/**
 *  Fixed-point multiplication.
 *  @param a    the LHS side of the multiplication.
 *  @param b    the RHS side of the multiplication.
 *  @return the multiplication result.
 */
#define SR_FIXED_MUL(a, b) ((sr_fixed_t)(((int64_t)(a) * (int64_t)(b)) >> SR_FIXED_SHIFT))

/**
 *  Fixed-point division.
 *  @param a    the numerator.
 *  @param b    the denominator.
 *  @return the division result.
 */
#define SR_FIXED_DIV(a, b) ((sr_fixed_t)(((int64_t)(a) << SR_FIXED_SHIFT) / (int64_t)(b)))

/**
 *  Fixed-point rounding down.
 *  @param n    the fixed-point number.
 *  @return the rounded fixed-point number.
 */
#define SR_FIXED_FLOOR(n) ((n) & ~((1 << SR_FIXED_SHIFT) - 1))

/**
 *  Fixed-point rounding up.
 *  @param n    the fixed-point number.
 *  @return the rounded fixed-point number.
 */
#define SR_FIXED_CEILING(n) ((n) < 0 ? -SR_FIXED_FLOOR(-(n)) : SR_FIXED_FLOOR((n) + ((1 << SR_FIXED_SHIFT) - 1)))

/**
 *  Fixed-point rounding to nearest integer (towards zero).
 *  @param n    the fixed-point number.
 *  @return the rounded fixed-point number.
 */
#define SR_FIXED_TRUNCATE(n) ((n) < 0 ? -SR_FIXED_FLOOR(-(n)) : SR_FIXED_FLOOR(n))

/**
 *  Fixed-point rounding to nearest integer (away from zero).
 *  @param n    the fixed-point number.
 *  @return the rounded fixed-point number.
 */
#define SR_FIXED_ROUND(n) ((n) < 0 ? -SR_FIXED_FLOOR(-(n) + ((1 << SR_FIXED_SHIFT) - 1)) : SR_FIXED_FLOOR((n) + ((1 << SR_FIXED_SHIFT) - 1)))
  
/**
 *  Convert a 32-bit integer to fixed-point.
 *  @param n    the integer.
 *  @return the fixed-point result.
 */
#define SR_INT32_TO_FIXED(n) ((sr_fixed_t)((int32_t)(n) << SR_FIXED_SHIFT))

/**
 *  Convert a fixed-point number to a 32-bit integer (no rounding).
 *  @param n    the fixed-point number.
 *  @return the 32-bit integer result.
 */
#define SR_FIXED_TO_INT32(n) ((int32_t)((sr_fixed_t)(n) >> SR_FIXED_SHIFT))

/**
 *  Convert a single precision float to fixed-point.
 *  @param n    the float.
 *  @return the fixed-point result.
 */
#define SR_FLOAT_TO_FIXED(n) ((sr_fixed_t)((int32_t)((n) * (float)(1 << SR_FIXED_SHIFT))))

/**
 *  Convert a fixed-point number to a single precision float.
 *  @param n    the fixed-point number.
 *  @return the float result.
 */
#define SR_FIXED_TO_FLOAT(n) ((float)((sr_fixed_t)(n)) * (1.0f / (float)(1 << SR_FIXED_SHIFT)))

/**
 *  The largest fixed-point number.
 */
#define SR_FIXED_MAX ((sr_fixed_t)0x7fffffff)

/**
 *  The smallest fixed-point number.
 */
#define SR_FIXED_EPSILON ((sr_fixed_t)0x00000001)

/**
 *  The fixed-point value for 1.
 */
#define SR_FIXED_1 SR_INT32_TO_FIXED(1)

/**
 *  The fixed-point value for 0.5.
 */
#define SR_FIXED_HALF SR_FLOAT_TO_FIXED(0.5f)

/**
 *  The fixed-point value for 180.
 */
#define SR_FIXED_180 SR_INT32_TO_FIXED(180)

/**
 *  The fixed-point value for 255.
 */
#define SR_FIXED_255 SR_INT32_TO_FIXED(255)

/**
 *  The fixed-point value for 360.
 */
#define SR_FIXED_360 SR_INT32_TO_FIXED(360)

/**
 *  The fixed-point value for PI.
 */
#define SR_FIXED_PI SR_FLOAT_TO_FIXED(3.1415926535f)

/**
 *  The fixed-point value for TAU.
 */
#define SR_FIXED_TAU SR_FLOAT_TO_FIXED(3.1415926535f * 2.0f)

/**
 *  The fixed-point value for converting degrees to radians.
 */
#define SR_FIXED_TO_RAD SR_FLOAT_TO_FIXED(3.1415926535f / 180.0f)

/**
 *  The fixed-point value for converting radians to degrees.
 */
#define SR_FIXED_TO_DEG SR_FLOAT_TO_FIXED(180.0f / 3.1415926535f)

/**
 *  The fixed-point value for 1 / sqrt(2).
 */
#define SR_FIXED_RECIPROCAL_SQRT_2 SR_FLOAT_TO_FIXED(0.70711f)

/**
 *  The fixed-point value for 1 / sqrt(3).
 */
#define SR_FIXED_RECIPROCAL_SQRT_3 SR_FLOAT_TO_FIXED(0.57735f)

/**
 *  Calculate sin & cos for the supplied angle. This is calculated using tables and
 *  has a resolution of 1/64 of a degree.
 *  @param a    the angle (degrees); must E [0, 360).
 *  @param[out] sina   returns sin(a).
 *  @param[out] cosa   returns cos(a).
 */
void sr_maths_trig(sr_fixed_t a, sr_fixed_t* sina, sr_fixed_t* cosa);

/**
 *  Calculate the inverse square root of a fixed-point number.
 *  @param n    a fixed-point number.
 *  @return 1 / sqrt(n).
 */
sr_fixed_t sr_maths_reciprocal_sqrt(sr_fixed_t n);

#ifdef  __cplusplus
}
#endif
