#pragma once

/**
 *  @file
 *  Scanline interpolator initialization & stepping functionality.
 */

#include <stdint.h>
#include <stdlib.h>
#include <assert.h>
#include "sr_fixed_point.h"
#include "sr_pixel.h"
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Default interpolated vector size.
 */
#ifndef SR_INTERPOLATOR_MAX_SIZE
#define SR_INTERPOLATOR_MAX_SIZE 8
#endif

/**
 *  Interpolator type.
 */
typedef struct
{
    sr_fixed_t v[SR_INTERPOLATOR_MAX_SIZE]; ///< The current vector data.
    sr_fixed_t s[SR_INTERPOLATOR_MAX_SIZE]; ///< The interpolation step data.
    uint16_t n;                             ///< The vector size.
} sr_interpolator_fixed_t;

/**
 *  Initialize an interpolator from two endpoints.
 *  @param interpolator the interpolator.
 *  @param n    the interpolator vector size.
 *  @param d    the distance measure to use for the step calculation.
 *  @param v0   the first interpolation vector.
 *  @param v1   the second interpolation vector.
 */
void sr_interpolator_fixed_initialize(sr_interpolator_fixed_t* interpolator, uint16_t n, int16_t d, const sr_fixed_t* v0, const sr_fixed_t* v1);

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is the general form; if the interpolator exact size is known in advance
 *  it is always faster to use one of the stepN specializations.
 *  @param interpolator the interpolator.
 */
void sr_interpolator_fixed_step(sr_interpolator_fixed_t* interpolator);

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 1.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step1(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 1);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 2.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step2(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 2);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 3.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step3(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 3);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 4.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step4(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 4);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 5.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step5(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 5);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 6.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step6(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 6);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 7.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step7(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 7);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Step an interpolator (increment each vector element by the step size).
 *  This is typically invoked per pixel during scanline rasterization.
 *  @note This is a specialization for interpolators known to be of size 8.
 *  @param i    the interpolator.
 */
static inline void sr_interpolator_fixed_step8(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    assert(i->n >= 8);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

/**
 *  Specialized integer x, y Interpolator type.
 */
typedef struct
{
    sr_interpolator_fixed_t i;  ///< The base inteprolator data.
    int32_t numerator;          ///< The DDA numerator.
    int32_t denominator;        ///< The DDA denominator.
    int32_t error;              ///< The DDA error term.
} sr_interpolator_fixed_xy_t;

/**
 *  Initialize an interpolator from two endpoints with specialized semantics.
 *  v[0] - x coordinate (stored as 28.4)
 *  s[0] - x coordinate step (stored as 28.4)
 *  v[1] - y coordinate (stored as int)
 *  s[1] - height (stored as int)
 *  v[?] - other interpolant values
 *  s[?] - other interpolant steps
 *  @param interpolator the interpolator.
 *  @param n    the interpolator vector size (must be >= 2).
 *  @param v0   the first interpolation vector.
 *  @param v1   the second interpolation vector.
 */
void sr_interpolator_fixed_xy_initialize(sr_interpolator_fixed_xy_t* interpolator, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1);

/**
 *  Step an xy DDA interpolator.
 *  @note Stepping no longer decrements s[1] (the height) as it is not used in inner loops.
 *  @param interpolator the interpolator.
 */
void sr_interpolator_fixed_xy_step(sr_interpolator_fixed_xy_t* interpolator);

/**
 *  Scanline function pointer definition.
 *  @param backbuffer   the backbuffer.
 *  @param x0   the scanline left x coordinate.
 *  @param y0   the scanline y coordinate.
 *  @param x1   the scanline right x coordinate.
 *  @param i    the interpolator.
 *  @param data the scanline function internal data pointer.
 */
typedef void (*sr_interpolate_scanline_t)(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data);

/**
 *  Scanline function for interpolating RGBA (pre-multiplied alpha) fixed-point color data while alpha blending with the backbuffer.
 *  @param backbuffer   the backbuffer.
 *  @param x0   the scanline left x coordinate.
 *  @param y0   the scanline y coordinate.
 *  @param x1   the scanline right x coordinate.
 *  @param i    the interpolator.
 *  @param data the scanline function internal data pointer.
 */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
static void sr_interpolate_line_XYRGBA_premult(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    assert(backbuffer != NULL);
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    assert(i != NULL);
    sr_fixed_t* v = i->v;
    for (; x0 <= x1; ++x0, buffer += sizeof(sr_pixel_t), sr_interpolator_fixed_step4(i))
    {
        *(sr_pixel_t*)buffer = sr_pack_pixel_fixed_blend_premult_alpha(v[0], v[1], v[2], v[3], *(sr_pixel_t*)buffer);
    }
}
#pragma clang diagnostic pop

/**
 *  Scanline function for interpolating RGB fixed-point color data to the backbuffer.
 *  @param backbuffer   the backbuffer.
 *  @param x0   the scanline left x coordinate.
 *  @param y0   the scanline y coordinate.
 *  @param x1   the scanline right x coordinate.
 *  @param i    the interpolator.
 *  @param data the scanline function internal data pointer.
 */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
static void sr_interpolate_line_XYRGB(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    assert(backbuffer != NULL);
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    assert(i != NULL);
    sr_fixed_t* v = i->v;
    for (; x0 <= x1; ++x0, buffer += sizeof(sr_pixel_t), sr_interpolator_fixed_step3(i))
    {
        *(sr_pixel_t*)buffer = sr_pack_pixel_fixed(v[0], v[1], v[2]);
    }
}
#pragma clang diagnostic pop

#ifdef  __cplusplus
}
#endif
