#pragma once

#include <stdint.h>
#include <assert.h>
#include "sr_fixed_point.h"
#include "sr_pixel.h"
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

#ifndef SR_INTERPOLATOR_MAX_SIZE
#define SR_INTERPOLATOR_MAX_SIZE 8
#endif

typedef struct
{
    sr_fixed_t v[SR_INTERPOLATOR_MAX_SIZE];
    sr_fixed_t s[SR_INTERPOLATOR_MAX_SIZE];
    uint16_t n;
} sr_interpolator_fixed_t;

void sr_interpolator_initialize(sr_interpolator_fixed_t* interpolator, uint16_t n, sr_fixed_t d, sr_fixed_t* v0, sr_fixed_t* v1);
void sr_interpolator_step(sr_interpolator_fixed_t* interpolator);

static inline void sr_interpolator_step1(sr_interpolator_fixed_t* i)
{
    assert(i->n >= 1);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v   += *s;
}

static inline void sr_interpolator_step2(sr_interpolator_fixed_t* i)
{
    assert(i->n >= 2);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v   += *s;
}

static inline void sr_interpolator_step3(sr_interpolator_fixed_t* i)
{
    assert(i->n >= 3);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void sr_interpolator_step4(sr_interpolator_fixed_t* i)
{
    assert(i->n >= 4);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void sr_interpolator_step5(sr_interpolator_fixed_t* i)
{
    assert(i->n >= 5);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v++ += *s++;
    *v   += *s;
}

static inline void sr_interpolator_step6(sr_interpolator_fixed_t* i)
{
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

static inline void sr_interpolator_step7(sr_interpolator_fixed_t* i)
{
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

static inline void sr_interpolator_step8(sr_interpolator_fixed_t* i)
{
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

typedef void (*sr_interpolate_scanline_t)(sr_backbuffer_t* backbuffer, sr_fixed_t x0, sr_fixed_t y0, sr_fixed_t x1, sr_interpolator_fixed_t* i, void* data);

static inline void sr_interpolate_line_XYRGBA_premult(sr_backbuffer_t* backbuffer, sr_fixed_t x0, sr_fixed_t y0, sr_fixed_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * SR_FIXED_TO_INT32(y0);
    buffer += sizeof(sr_pixel_t) * SR_FIXED_TO_INT32(x0);

    sr_fixed_t* v = i->v;
    for (; x0 <= x1; x0 += SR_FIXED_1, buffer += sizeof(sr_pixel_t), sr_interpolator_step4(i))
    {
        *(sr_pixel_t*)buffer = sr_pack_pixel_fixed_blend_premult_alpha(v[0], v[1], v[2], v[3], *(sr_pixel_t*)buffer);
    }
}

static inline void sr_interpolate_line_XYRGB(sr_backbuffer_t* backbuffer, sr_fixed_t x0, sr_fixed_t y0, sr_fixed_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * SR_FIXED_TO_INT32(y0);
    buffer += sizeof(sr_pixel_t) * SR_FIXED_TO_INT32(x0);

    sr_fixed_t* v = i->v;
    for (; x0 <= x1; x0 += SR_FIXED_1, buffer += sizeof(sr_pixel_t), sr_interpolator_step3(i))
    {
        *(sr_pixel_t*)buffer = sr_pack_pixel_fixed(v[0], v[1], v[2]);
    }
}

#ifdef  __cplusplus
}
#endif
