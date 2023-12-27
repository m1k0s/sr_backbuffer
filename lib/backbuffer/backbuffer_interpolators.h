#pragma once

#include <stdint.h>
#include <assert.h>
#include "fixed_point.h"
#include "pixel.h"
#include "backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

#ifndef INTERPOLATOR_MAX_SIZE
#define INTERPOLATOR_MAX_SIZE 8
#endif

typedef struct
{
    fixed_t v[INTERPOLATOR_MAX_SIZE];
    fixed_t s[INTERPOLATOR_MAX_SIZE];
    uint16_t n;
} interpolator_fixed_t;

void interpolator_initialize(interpolator_fixed_t* interpolator, uint16_t n, fixed_t d, fixed_t* v0, fixed_t* v1);
void interpolator_step(interpolator_fixed_t* interpolator);

static inline void interpolator_step1(interpolator_fixed_t* i)
{
    assert(i->n >= 1);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v   += *s;
}

static inline void interpolator_step2(interpolator_fixed_t* i)
{
    assert(i->n >= 2);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step3(interpolator_fixed_t* i)
{
    assert(i->n >= 3);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step4(interpolator_fixed_t* i)
{
    assert(i->n >= 4);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step5(interpolator_fixed_t* i)
{
    assert(i->n >= 5);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step6(interpolator_fixed_t* i)
{
    assert(i->n >= 6);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step7(interpolator_fixed_t* i)
{
    assert(i->n >= 7);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void interpolator_step8(interpolator_fixed_t* i)
{
    assert(i->n >= 8);
    fixed_t* v = i->v;
    fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

typedef void (*interpolate_scanline_t)(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data);

static inline void interpolate_line_XYRGBA_premult(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * FIXED_TO_INT32(y0);
    buffer += sizeof(pixel_t) * FIXED_TO_INT32(x0);

    fixed_t* v = i->v;
    for (; x0 <= x1; x0 += FIXED_1, buffer += sizeof(pixel_t), interpolator_step4(i))
    {
        *(pixel_t*)buffer = pack_pixel_fixed_blend_premult_alpha(v[0], v[1], v[2], v[3], *(pixel_t*)buffer);
    }
}

static inline void interpolate_line_XYRGB(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * FIXED_TO_INT32(y0);
    buffer += sizeof(pixel_t) * FIXED_TO_INT32(x0);

    fixed_t* v = i->v;
    for (; x0 <= x1; x0 += FIXED_1, buffer += sizeof(pixel_t), interpolator_step3(i))
    {
        *(pixel_t*)buffer = pack_pixel_fixed(v[0], v[1], v[2]);
    }
}

#ifdef  __cplusplus
}
#endif
