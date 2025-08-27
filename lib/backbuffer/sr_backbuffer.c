#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include "sr_backbuffer.h"
#include "sr_fixed_point.h"
#include "sr_pixel.h"

const uint16_t SR_MAX_POLY_CORNERS = 64;

typedef struct
{
    sr_backbuffer_t* image;
    sr_pixel_t color;
} sr_image_interpolation_info_t;

typedef int32_t sr_fixed_28_4_t;

#if SR_INTERPOLATOR_MAX_SIZE <= 8
#define SR_DUFFS_INIT(n)
#define SR_DUFFS_PRE
#define SR_DUFFS_POST
#else
#define SR_DUFFS_INIT(n) int16_t c = ((n) + 7) >> 3
#define SR_DUFFS_PRE do {
#define SR_DUFFS_POST } while (--c > 0);
#endif

void sr_interpolator_fixed_initialize(sr_interpolator_fixed_t* i, uint16_t n, int16_t d, const sr_fixed_t* v0, const sr_fixed_t* v1)
{
    assert(i != NULL);
    assert(n > 0 && n <= SR_INTERPOLATOR_MAX_SIZE);
    i->n = n;

    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;

    assert(v0 != NULL);
    assert(v1 != NULL);

    assert(d != 0);
    SR_DUFFS_INIT(n);
    switch (n & 7)
    {
    case 0: SR_DUFFS_PRE *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 7:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 6:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 5:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 4:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 3:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 2:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d;
    case 1:              *v++ = *v0; *s++ = (*v1++ - *v0++) / d; SR_DUFFS_POST
    }
}

void sr_interpolator_fixed_step(sr_interpolator_fixed_t* i)
{
    assert(i != NULL);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;

    uint16_t n = i->n;
    assert(n > 0);
    SR_DUFFS_INIT(n);
    switch (n & 7)
    {
    case 0: SR_DUFFS_PRE *v++ += *s++;
    case 7:              *v++ += *s++;
    case 6:              *v++ += *s++;
    case 5:              *v++ += *s++;
    case 4:              *v++ += *s++;
    case 3:              *v++ += *s++;
    case 2:              *v++ += *s++;
    case 1:              *v++ += *s++; SR_DUFFS_POST
    }
}

static inline void sr_interpolator_fixed_long_step(sr_interpolator_fixed_t* i, int16_t l)
{
    assert(i != NULL);
    sr_fixed_t* v = i->v;
    sr_fixed_t* s = i->s;

    uint16_t n = i->n;
    assert(n > 0);
    SR_DUFFS_INIT(n);
    switch (n & 7)
    {
    case 0: SR_DUFFS_PRE *v++ += *s++ * l;
    case 7:              *v++ += *s++ * l;
    case 6:              *v++ += *s++ * l;
    case 5:              *v++ += *s++ * l;
    case 4:              *v++ += *s++ * l;
    case 3:              *v++ += *s++ * l;
    case 2:              *v++ += *s++ * l;
    case 1:              *v++ += *s++ * l; SR_DUFFS_POST
    }
}

static inline int32_t ceil_fixed28_4(sr_fixed_28_4_t n)
{
    int32_t numerator = n - 1 + (1 << 4);
    if (numerator >= 0)
    {
        return numerator >> 4;
    }

    numerator = -numerator;

    int32_t result = -(numerator >> 4);

    if (numerator & ((1 << 4) - 1))
    {
        --result;
    }

    return result;
}

static inline void floor_div_mod(int32_t numerator, int32_t denominator, int32_t* div, int32_t* mod)
{
    assert(denominator > 0);
    if (numerator >= 0)
    {
        *div = numerator / denominator;
        *mod = numerator % denominator;
    }
    else
    {
        numerator = -numerator;

        *div = -(numerator / denominator);
        *mod = numerator % denominator;

        if (*mod != 0)
        {
            --(*div);
            *mod = denominator - *mod;
        }
    }
}

void sr_interpolator_fixed_xy_initialize(sr_interpolator_fixed_xy_t* i, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1)
{
    assert(i != NULL);
    assert(n >= 2 && n <= SR_INTERPOLATOR_MAX_SIZE);
    n -= 2;
    i->i.n = n;

    sr_fixed_28_4_t x0 = (sr_fixed_28_4_t)(*v0++ >> (SR_FIXED_SHIFT - 4));
    sr_fixed_28_4_t y0 = (sr_fixed_28_4_t)(*v0++ >> (SR_FIXED_SHIFT - 4));
    sr_fixed_28_4_t x1 = (sr_fixed_28_4_t)(*v1++ >> (SR_FIXED_SHIFT - 4));
    sr_fixed_28_4_t y1 = (sr_fixed_28_4_t)(*v1++ >> (SR_FIXED_SHIFT - 4));

    int32_t y_start = ceil_fixed28_4(y0);
    int32_t y_end = ceil_fixed28_4(y1);
    int32_t h = y_end - y_start;

    sr_fixed_t* v = i->i.v;
    sr_fixed_t* s = i->i.s;

    v[1] = y_start; // y = y_start
    s[1] = h;       // height = h

    if (h == 0) { return; }

    sr_fixed_28_4_t dy = y1 - y0;
    sr_fixed_28_4_t dx = x1 - x0;
    int32_t dy4 = dy << 4;
    int32_t numerator = dx * (((sr_fixed_28_4_t)y_start << 4) - y0) + dy * x0 - 1 + dy4;

    floor_div_mod(numerator, dy4, &v[0], &i->error);    // x
    floor_div_mod(dx << 4, dy4, &s[0], &i->numerator);  // x_step
    i->denominator = dy4;

    if (n > 0)
    {
        sr_fixed_28_4_t x_prestep = (v[0] << 4) - x0;

        v += 2;
        s += 2;

        SR_DUFFS_INIT(n);
        if (x_prestep >> 4)
        {
            sr_fixed_t f = SR_FIXED_DIV(x_prestep << (SR_FIXED_SHIFT - 4), dx << (SR_FIXED_SHIFT - 4));
            if (f < 0) { f = -f; }

            sr_fixed_t a, b, d, fd;
            switch (n & 7)
            {
            case 0: SR_DUFFS_PRE a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 7:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 6:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 5:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 4:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 3:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 2:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h;
            case 1:              a = *v0++; b = *v1++; d = b - a; fd = SR_FIXED_MUL(f, d); *v++ = a + fd; *s++ = (d - fd) / h; SR_DUFFS_POST
            }
        }
        else
        {
            switch (n & 7)
            {
            case 0: SR_DUFFS_PRE *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 7:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 6:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 5:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 4:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 3:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 2:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h;
            case 1:              *v++ = *v0; *s++ = (*v1++ - *v0++) / h; SR_DUFFS_POST
            }
        }
    }
}

void sr_interpolator_fixed_xy_step(sr_interpolator_fixed_xy_t* i)
{
    assert(i != NULL);
    sr_fixed_t* v = i->i.v;
    sr_fixed_t* s = i->i.s;

    v[0] += s[0];   // x += x_step
    ++v[1];         // ++y
    // No need to maintain the height as nobody is using it during stepping
    // --s[1];         // --height

    i->error += i->numerator;
    if (i->error >= i->denominator)
    {
        ++v[0];     // ++x
        i->error -= i->denominator;
    }

    uint16_t n = i->i.n;
    if (n > 0)
    {
        v += 2;
        s += 2;

        SR_DUFFS_INIT(n);
        switch (n & 7)
        {
        case 0: SR_DUFFS_PRE *v++ += *s++;
        case 7:              *v++ += *s++;
        case 6:              *v++ += *s++;
        case 5:              *v++ += *s++;
        case 4:              *v++ += *s++;
        case 3:              *v++ += *s++;
        case 2:              *v++ += *s++;
        case 1:              *v++ += *s++; SR_DUFFS_POST
        }
    }
}

static inline void sr_interpolator_fixed_xy_long_step(sr_interpolator_fixed_xy_t* i, int16_t l)
{
    assert(i != NULL);
    sr_fixed_t* v = i->i.v;
    sr_fixed_t* s = i->i.s;

    v[0] += s[0] * l;   // x += x_step * l
    v[1] += l;          // y += l
    // No need to maintain the height as nobody is using it during stepping
    // s[1] -= l;          // height -= l

    i->error += i->numerator * l;
    if (i->error >= i->denominator)
    {
        int32_t d = i->error / i->denominator;
        v[0] += d;          // x += d
        i->error -= i->denominator * d;
    }

    uint16_t n = i->i.n;
    if (n > 0)
    {
        v += 2;
        s += 2;

        SR_DUFFS_INIT(n);
        switch (n & 7)
        {
        case 0: SR_DUFFS_PRE *v++ += *s++ * l;
        case 7:              *v++ += *s++ * l;
        case 6:              *v++ += *s++ * l;
        case 5:              *v++ += *s++ * l;
        case 4:              *v++ += *s++ * l;
        case 3:              *v++ += *s++ * l;
        case 2:              *v++ += *s++ * l;
        case 1:              *v++ += *s++ * l; SR_DUFFS_POST
        }
    }
}

sr_backbuffer_t* sr_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator)
{
    if (w == 0 || h == 0) { return NULL; }

    assert(allocator.allocate != NULL);
    sr_backbuffer_t* bitmap = (sr_backbuffer_t*)allocator.allocate(sizeof(sr_backbuffer_t));
    assert(bitmap != NULL);

    bitmap->width = w;
    bitmap->height = h;
    bitmap->pitch = (bitmap->width + 7) / 8;
    bitmap->type = sr_backbuffer_type_bitmap;
    bitmap->allocator = allocator;
    bitmap->backbuffer_allocator = backbuffer_allocator;

    if (bitmap_data != NULL)
    {
        bitmap->buffer = bitmap_data;
        bitmap->type |= sr_backbuffer_type_external;
    }
    else
    {
        assert(backbuffer_allocator.allocate != NULL);
        bitmap->buffer = (uint8_t*)backbuffer_allocator.allocate(bitmap->pitch * bitmap->height);
        assert(bitmap->buffer != NULL);
    }

    sr_scissor_reset(bitmap);

    return bitmap;
}

sr_backbuffer_t* sr_pixmap_create(uint16_t w, uint16_t h, uint8_t* pixmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator)
{
    if (w == 0 || h == 0) { return NULL; }

    assert(allocator.allocate != NULL);
    sr_backbuffer_t* pixmap = (sr_backbuffer_t*)allocator.allocate(sizeof(sr_backbuffer_t));
    assert(pixmap != NULL);

    pixmap->width = w;
    pixmap->height = h;
    uint64_t pitch = sizeof(sr_pixel_t) * pixmap->width;
    // Allow for pitch values E [-32768, 32768] (enough for +-8K 32bit pixels)
    assert(pitch < (1 << (sizeof(int16_t) * 8 - 1)));
    pixmap->pitch = (uint16_t)pitch;
    pixmap->type = sr_backbuffer_type_pixmap;
    pixmap->allocator = allocator;
    pixmap->backbuffer_allocator = backbuffer_allocator;

    if (pixmap_data != NULL)
    {
        pixmap->buffer = pixmap_data;
        pixmap->type |= sr_backbuffer_type_external;
    }
    else
    {
        assert(backbuffer_allocator.allocate != NULL);
        pixmap->buffer = (uint8_t*)backbuffer_allocator.allocate(pixmap->pitch * pixmap->height);
        assert(pixmap->buffer != NULL);
    }

    sr_scissor_reset(pixmap);

    return pixmap;
}

void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);

    if ((backbuffer->type & sr_backbuffer_type_external) == 0)
    {
        assert(backbuffer->buffer != NULL);
        assert(backbuffer->backbuffer_allocator.free != NULL);
        backbuffer->backbuffer_allocator.free(backbuffer->buffer);
    }

    assert(backbuffer->allocator.free != NULL);
    backbuffer->allocator.free(backbuffer);
}

void sr_scissor_reset(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);

    backbuffer->scissor_x0 = 0;
    backbuffer->scissor_y0 = 0;
    backbuffer->scissor_x1 = backbuffer->width - 1;
    backbuffer->scissor_y1 = backbuffer->height - 1;
}

void sr_scissor(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    assert(backbuffer != NULL);

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x0 + w - 1;
    int16_t y1 = y0 + h - 1;
    int16_t w1 = backbuffer->width - 1;
    int16_t h1 = backbuffer->height - 1;

#define CLAMP(val, low, high) ((val) < (low) ? (low) : ((val) > (high) ? (high) : (val)))
    backbuffer->scissor_x0 = CLAMP(x0, 0, w1);
    backbuffer->scissor_y0 = CLAMP(y0, 0, h1);
    backbuffer->scissor_x1 = CLAMP(x1, 0, w1);
    backbuffer->scissor_y1 = CLAMP(y1, 0, h1);
#undef CLAMP
}

static inline void sr_draw_pixel_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y;
    buffer += sizeof(sr_pixel_t) * x;
    *(sr_pixel_t*)buffer = color;
}

static void sr_draw_pixel(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    if (x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1 && y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1)
    {
        sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x, y, color);
    }
}

static inline void sr_draw_line_horizontal_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 <= x1);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    sr_pixel_t* b = (sr_pixel_t*)buffer;
    int16_t dx = x1 - x0 + 1;
    int16_t n = (dx + 7) >> 3;
    switch (dx & 7)
    {
    case 0: do{ *b++ = color;
    case 7:     *b++ = color;
    case 6:     *b++ = color;
    case 5:     *b++ = color;
    case 4:     *b++ = color;
    case 3:     *b++ = color;
    case 2:     *b++ = color;
    case 1:     *b++ = color;
            } while (--n > 0);
    }
}

void sr_clear(sr_backbuffer_t* backbuffer, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    int16_t x0 = backbuffer->scissor_x0;
    int16_t y0 = backbuffer->scissor_y0;
    int16_t x1 = backbuffer->scissor_x1;
    int16_t y1 = backbuffer->scissor_y1;

    for (; y0 <= y1; ++y0)
    {
        sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
    }
}

static inline uint16_t sr_scissor_test_rect(sr_backbuffer_t* backbuffer, uint16_t* checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    assert(backbuffer != NULL);

    assert(x0 <= x1);
    assert(y0 <= y1);

    uint16_t clip = SR_CLIP_CHECKED_NONE;

    if ((*checked & SR_CLIP_CHECKED_LEFT) == 0)
    {
        if (x1 < backbuffer->scissor_x0) { return SR_CLIP_CHECKED_ALL; }
        if (x0 >= backbuffer->scissor_x0) { *checked |= SR_CLIP_CHECKED_LEFT; } else { clip |= SR_CLIP_CHECKED_LEFT; }
    }

    if ((*checked & SR_CLIP_CHECKED_TOP) == 0)
    {
        if (y1 < backbuffer->scissor_y0) { return SR_CLIP_CHECKED_ALL; }
        if (y0 >= backbuffer->scissor_y0) { *checked |= SR_CLIP_CHECKED_TOP; } else { clip |= SR_CLIP_CHECKED_TOP; }
    }

    if ((*checked & SR_CLIP_CHECKED_RIGHT) == 0)
    {
        if (x0 > backbuffer->scissor_x1) { return SR_CLIP_CHECKED_ALL; }
        if (x1 <= backbuffer->scissor_x1) { *checked |= SR_CLIP_CHECKED_RIGHT; } else { clip |= SR_CLIP_CHECKED_RIGHT; }
    }

    if ((*checked & SR_CLIP_CHECKED_BOTTOM) == 0)
    {
        if (y0 > backbuffer->scissor_y1) { return SR_CLIP_CHECKED_ALL; }
        if (y1 <= backbuffer->scissor_y1) { *checked |= SR_CLIP_CHECKED_BOTTOM; } else { clip |= SR_CLIP_CHECKED_BOTTOM; }
    }

    return clip;
}

uint16_t sr_scissor_check_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    assert(backbuffer != NULL);

    uint16_t checked = SR_CLIP_CHECKED_NONE;
    sr_scissor_test_rect(backbuffer, &checked, x, y, x + w - 1, y + h - 1);
    return checked;
}

static inline void sr_scissor_clip_rect(sr_backbuffer_t* backbuffer, uint16_t clip, int16_t* x0, int16_t* y0, int16_t* x1, int16_t* y1)
{
    assert(backbuffer != NULL);

    if ((clip & SR_CLIP_CHECKED_LEFT  ) != 0) { *x0 = backbuffer->scissor_x0; }
    if ((clip & SR_CLIP_CHECKED_TOP   ) != 0) { *y0 = backbuffer->scissor_y0; }
    if ((clip & SR_CLIP_CHECKED_RIGHT ) != 0) { *x1 = backbuffer->scissor_x1; }
    if ((clip & SR_CLIP_CHECKED_BOTTOM) != 0) { *y1 = backbuffer->scissor_y1; }
}

static inline void sr_scissor_clip_rect_rect(
    sr_backbuffer_t* backbuffer, uint16_t clip,
    int16_t* x0, int16_t* y0, int16_t* x1, int16_t* y1,
    int16_t* src_x0, int16_t* src_y0, int16_t* src_x1, int16_t* src_y1)
{
    assert(backbuffer != NULL);

    int16_t b;
    if ((clip & SR_CLIP_CHECKED_LEFT  ) != 0) { b = backbuffer->scissor_x0; *src_x0 += b - *x0; *x0 = b; }
    if ((clip & SR_CLIP_CHECKED_TOP   ) != 0) { b = backbuffer->scissor_y0; *src_y0 += b - *y0; *y0 = b; }
    if ((clip & SR_CLIP_CHECKED_RIGHT ) != 0) { b = backbuffer->scissor_x1; *src_x1 -= *x1 - b; *x1 = b; }
    if ((clip & SR_CLIP_CHECKED_BOTTOM) != 0) { b = backbuffer->scissor_y1; *src_y1 -= *y1 - b; *y1 = b; }
}

void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (x0 > x1) { int16_t tmp = x1; x1 = x0; x0 = tmp; }

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y0);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x1, &y0); }

    sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
}

static inline void sr_draw_line_vertical_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(y0 <= y1);
    assert(x0 >= backbuffer->scissor_x0 && x0 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;
    for (int16_t y = y0; y <= y1; ++y, buffer += pitch)
    {
        *(sr_pixel_t*)buffer = color;
    }
}

void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (y0 > y1) { int16_t tmp = y1; y1 = y0; y0 = tmp; }

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x0, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x0, &y1); }

    sr_draw_line_vertical_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, y1, color);
}

static bool sr_scissor_clip_line(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t* x0, int16_t* y0, int16_t* x1, int16_t* y1)
{
    assert(backbuffer != NULL);

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    // Cohen-Sutherland line clipping
    int clipcode0 = SR_CLIP_CHECKED_NONE;
    int clipcode1 = SR_CLIP_CHECKED_NONE;

    if ((checked & SR_CLIP_CHECKED_LEFT) == 0)
    {
        if (*x0 < x_min) { clipcode0 |= SR_CLIP_CHECKED_LEFT; }
        if (*x1 < x_min) { clipcode1 |= SR_CLIP_CHECKED_LEFT; }
    }

    if ((checked & SR_CLIP_CHECKED_TOP) == 0)
    {
        if (*y0 < y_min) { clipcode0 |= SR_CLIP_CHECKED_TOP; }
        if (*y1 < y_min) { clipcode1 |= SR_CLIP_CHECKED_TOP; }
    }

    if ((checked & SR_CLIP_CHECKED_RIGHT) == 0)
    {
        if (*x0 > x_max) { clipcode0 |= SR_CLIP_CHECKED_RIGHT; }
        if (*x1 > x_max) { clipcode1 |= SR_CLIP_CHECKED_RIGHT; }
    }

    if ((checked & SR_CLIP_CHECKED_BOTTOM) == 0)
    {
        if (*y0 > y_max) { clipcode0 |= SR_CLIP_CHECKED_BOTTOM; }
        if (*y1 > y_max) { clipcode1 |= SR_CLIP_CHECKED_BOTTOM; }
    }

    for (;;)
    {
        if (clipcode0 == SR_CLIP_CHECKED_NONE && clipcode1 == SR_CLIP_CHECKED_NONE)
        {
            // Trivial accept
            return false;
        }

        if ((clipcode0 & clipcode1) != SR_CLIP_CHECKED_NONE)
        {
            // Trivial reject
            return true;
        }

        int clipcode = clipcode0 != 0 ? clipcode0 : clipcode1;
        int new_clipcode = SR_CLIP_CHECKED_NONE;
        int16_t x, y;

        if (clipcode & SR_CLIP_CHECKED_LEFT)
        {
            y = *y0 + (*y1 - *y0) * (x_min - *x0) / (*x1 - *x0);
            if (y < y_min) { new_clipcode |= SR_CLIP_CHECKED_TOP; } else if (y > y_max) { new_clipcode |= SR_CLIP_CHECKED_BOTTOM; }
            x = x_min;
        }
        else if (clipcode & SR_CLIP_CHECKED_TOP)
        {
            x = *x0 + (*x1 - *x0) * (y_min - *y0) / (*y1 - *y0);
            if (x < x_min) { new_clipcode |= SR_CLIP_CHECKED_LEFT; } else if (x > x_max) { new_clipcode |= SR_CLIP_CHECKED_RIGHT; }
            y = y_min;
        }
        else if (clipcode & SR_CLIP_CHECKED_RIGHT)
        {
            y = *y0 + (*y1 - *y0) * (x_max - *x0) / (*x1 - *x0);
            if (y < y_min) { new_clipcode |= SR_CLIP_CHECKED_TOP; } else if (y > y_max) { new_clipcode |= SR_CLIP_CHECKED_BOTTOM; }
            x = x_max;
        }
        else if (clipcode & SR_CLIP_CHECKED_BOTTOM)
        {
            x = *x0 + (*x1 - *x0) * (y_max - *y0) / (*y1 - *y0);
            if (x < x_min) { new_clipcode |= SR_CLIP_CHECKED_LEFT; } else if (x > x_max) { new_clipcode |= SR_CLIP_CHECKED_RIGHT; }
            y = y_max;
        }
        else
        {
            // Unreachable; silence warning.
            x = *x0;
            y = *y0;
        }

        if (clipcode == clipcode0)
        {
            *x0 = x;
            *y0 = y;
            clipcode0 = new_clipcode;
        }
        else
        {
            *x1 = x;
            *y1 = y;
            clipcode1 = new_clipcode;
        }
    }

    return false;
}

static void sr_draw_line_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    int16_t dy = y1 - y0;
    int16_t dx = x1 - x0;

    if (dy == 0)
    {
        if (dx < 0) { int16_t tmp = x1; x1 = x0; x0 = tmp; }
        sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
        return;
    }

    if (dx == 0)
    {
        if (dy < 0) { int16_t tmp = y1; y1 = y0; y0 = tmp; }
        sr_draw_line_vertical_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, y1, color);
        return;
    }

    int16_t sy; if (dy < 0) { dy = -dy; sy = -1; } else { sy = 1; }
    int16_t sx; if (dx < 0) { dx = -dx; sx = -1; } else { sx = 1; }

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;
    int16_t pitch = backbuffer->pitch * sy;
    int16_t pixel = sizeof(sr_pixel_t) * sx;

    *(sr_pixel_t*)buffer = color;

    if (dx == dy)
    {
        pitch += pixel;
        while (x0 != x1)
        {
            x0 += sx;
            buffer += pitch;
            *(sr_pixel_t*)buffer = color;
        }
        return;
    }

    dy <<= 1;
    dx <<= 1;

    if (dx > dy)
    {
        int fraction = dy - (dx >> 1);

        while (x0 != x1)
        {
            if (fraction >= 0)
            {
                buffer += pitch;
                fraction -= dx;
            }
            x0 += sx;
            buffer += pixel;
            fraction += dy;

            *(sr_pixel_t*)buffer = color;
        }
    }
    else
    {
        int fraction = dx - (dy >> 1);

        while (y0 != y1)
        {
            if (fraction >= 0)
            {
                buffer += pixel;
                fraction -= dy;
            }
            y0 += sy;
            buffer += pitch;
            fraction += dx;

            *(sr_pixel_t*)buffer = color;
        }
    }
}

static void sr_draw_aa_line_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, const sr_aa_pixel_t* aa_color)
{
    assert(backbuffer != NULL);
    assert(aa_color != NULL);

    sr_pixel_t color = aa_color->color;

    int16_t dy = y1 - y0;
    int16_t dx = x1 - x0;

    if (dy == 0)
    {
        if (dx < 0) { int16_t tmp = x1; x1 = x0; x0 = tmp; }
        sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
        return;
    }

    if (dx == 0)
    {
        if (dy < 0) { int16_t tmp = y1; y1 = y0; y0 = tmp; }
        sr_draw_line_vertical_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, y1, color);
        return;
    }

    int16_t sy; if (dy < 0) { dy = -dy; sy = -1; } else { sy = 1; }
    int16_t sx; if (dx < 0) { dx = -dx; sx = -1; } else { sx = 1; }

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;
    int16_t pitch = backbuffer->pitch * sy;
    int16_t pixel = sizeof(sr_pixel_t) * sx;

    *(sr_pixel_t*)buffer = color;

    if (dx == dy)
    {
        pitch += pixel;
        while (x0 != x1)
        {
            x0 += sx;
            buffer += pitch;
            *(sr_pixel_t*)buffer = color;
        }
        return;
    }

    sr_fixed_t error = 0;

    if (dx > dy)
    {
        sr_fixed_t adjust = SR_INT32_TO_FIXED(dy) / dx;

        while (x0 != x1)
        {
            error += adjust;
            if (error >= SR_FIXED_1)
            {
                buffer += pitch;
                error -= SR_FIXED_1;
            }
            x0 += sx;
            buffer += pixel;

            assert(error > -SR_FIXED_1 && error < SR_FIXED_1);
            uint32_t e1 = ((error & (SR_FIXED_1 - 1)) * SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS) >> SR_FIXED_SHIFT;
            uint32_t e0 = SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1 - e1;
            *(sr_pixel_t*)buffer = sr_pack_aa_pixel_blend(aa_color, e0, *(sr_pixel_t*)buffer);
            *(sr_pixel_t*)(buffer + pitch) = sr_pack_aa_pixel_blend(aa_color, e1, *(sr_pixel_t*)(buffer + pitch));
        }
    }
    else
    {
        sr_fixed_t adjust = SR_INT32_TO_FIXED(dx) / dy;

        while (y0 != y1)
        {
            error += adjust;
            if (error >= SR_FIXED_1)
            {
                buffer += pixel;
                error -= SR_FIXED_1;
            }
            y0 += sy;
            buffer += pitch;

            assert(error > -SR_FIXED_1 && error < SR_FIXED_1);
            uint32_t e1 = ((error & (SR_FIXED_1 - 1)) * SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS) >> SR_FIXED_SHIFT;
            uint32_t e0 = SR_ANTIALIASED_PIXEL_INTENSITY_LEVELS - 1 - e1;
            *(sr_pixel_t*)buffer = sr_pack_aa_pixel_blend(aa_color, e0, *(sr_pixel_t*)buffer);
            *(sr_pixel_t*)(buffer + pixel) = sr_pack_aa_pixel_blend(aa_color, e1, *(sr_pixel_t*)(buffer + pixel));
        }
    }
}

void sr_draw_line(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (sr_scissor_clip_line(backbuffer, checked, &x0, &y0, &x1, &y1)) { return; }

    sr_draw_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, color);
}

void sr_draw_aa_line(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, const sr_aa_pixel_t* aa_color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (sr_scissor_clip_line(backbuffer, checked, &x0, &y0, &x1, &y1)) { return; }

    sr_draw_aa_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, aa_color);
}

void sr_draw_rect(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w == 0 || h == 0) { return; }
    assert(w < 0x8000);
    assert(h < 0x8000);

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    void (*draw_line_vertical)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal;
        draw_line_vertical = &sr_draw_line_vertical;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
        draw_line_vertical = &sr_draw_line_vertical_noclip;
    }

    draw_line_horizontal(backbuffer, checked, x0, y0, x1, color);
    draw_line_horizontal(backbuffer, checked, x0, y1, x1, color);

    ++y0;
    --y1;

    if (y0 <= y1)
    {
        draw_line_vertical(backbuffer, checked, x0, y0, y1, color);
        draw_line_vertical(backbuffer, checked, x1, y0, y1, color);
    }
}

void sr_fill_rect(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w == 0 || h == 0) { return; }
    assert(w < 0x8000);
    assert(h < 0x8000);

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x1, &y1); }

    for (; y0 <= y1; ++y0)
    {
        sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
    }
}

void sr_draw_circle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w <= 2 || h <= 2)
    {
        sr_fill_rect(backbuffer, checked, x, y, w, h, color);
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_pixel)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_pixel = &sr_draw_pixel;
    }
    else
    {
        draw_pixel = &sr_draw_pixel_noclip;
    }

    int16_t a = w / 2;
    assert(a >= 1);
    int16_t b = h / 2;
    assert(b >= 1);

    int16_t cx0 = x0 + a;
    int16_t cx1 = x1 - a;
    int16_t cy0 = y0 + b;
    int16_t cy1 = y1 - b;

    int32_t a2 = a * a;
    int32_t b2 = b * b;
    int32_t four_a2 = 4 * a2;
    int32_t four_b2 = 4 * b2;

    int32_t s = 2 * b2 + a2 * (1 - 2 * b);
    for (int16_t x = 0, y = b; b2 * x <= a2 * y; ++x)
    {
        int16_t _x0 = cx0 - x;
        int16_t _x1 = cx1 + x;
        int16_t _y0 = cy0 - y;
        int16_t _y1 = cy1 + y;
        draw_pixel(backbuffer, checked, _x0, _y0, color);
        draw_pixel(backbuffer, checked, _x1, _y0, color);
        draw_pixel(backbuffer, checked, _x0, _y1, color);
        draw_pixel(backbuffer, checked, _x1, _y1, color);
        if (s >= 0) { s += four_a2 * (1 - y); --y; }
        s += b2 * (4 * x + 6);
    }

    s = 2 * a2 + b2 * (1 - 2 * a);
    for (int16_t x = a, y = 0; a2 * y <= b2 * x; ++y)
    {
        int16_t _x0 = cx0 - x;
        int16_t _x1 = cx1 + x;
        int16_t _y0 = cy0 - y;
        int16_t _y1 = cy1 + y;
        draw_pixel(backbuffer, checked, _x0, _y0, color);
        draw_pixel(backbuffer, checked, _x1, _y0, color);
        draw_pixel(backbuffer, checked, _x0, _y1, color);
        draw_pixel(backbuffer, checked, _x1, _y1, color);
        if (s >= 0) { s += four_b2 * (1 - x); --x; }
        s += a2 * (4 * y + 6);
    }
}

void sr_fill_circle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w <= 2 || h <= 2)
    {
        sr_fill_rect(backbuffer, checked, x, y, w, h, color);
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
    }

    int16_t a = w / 2;
    assert(a >= 1);
    int16_t b = h / 2;
    assert(b >= 1);

    int16_t cx0 = x0 + a;
    int16_t cx1 = x1 - a;
    int16_t cy0 = y0 + b;
    int16_t cy1 = y1 - b;

    int32_t a2 = a * a;
    int32_t b2 = b * b;
    int32_t four_a2 = 4 * a2;
    int32_t four_b2 = 4 * b2;

    int32_t s = 2 * b2 + a2 * (1 - 2 * b);
    {
        int16_t y_last = b;
        int16_t x, x_1, y;
        for (x = 0, x_1 = x - 1, y = b; b2 * x <= a2 * y; ++x, ++x_1)
        {
            if (y < y_last)
            {
                // In this part of the circle (both upper & lower octants) it is
                // very likely to have multiple steps in x before advancing y.
                // Only draw the segment when y changes. Note x increments in
                // every iteration so it is sufficient to just use x-1.
                int16_t _x0 = cx0 - x_1;
                int16_t _x1 = cx1 + x_1;
                draw_line_horizontal(backbuffer, checked, _x0, cy0 - y_last, _x1, color);
                draw_line_horizontal(backbuffer, checked, _x0, cy1 + y_last, _x1, color);
                y_last = y;
            }
            if (s >= 0) { s += four_a2 * (1 - y); --y; }
            s += b2 * (4 * x + 6);
        }

        if (y < y_last)
        {
            // Draw the last segment if the loop exited and y advanced.
            int16_t _x0 = cx0 - x_1;
            int16_t _x1 = cx1 + x_1;
            if (_x0 <= _x1)
            {
                draw_line_horizontal(backbuffer, checked, _x0, cy0 - y_last, _x1, color);
                draw_line_horizontal(backbuffer, checked, _x0, cy1 + y_last, _x1, color);
            }
        }
    }

    s = 2 * a2 + b2 * (1 - 2 * a);
    for (int16_t x = a, y = 0; a2 * y <= b2 * x; ++y)
    {
        int16_t _x0 = cx0 - x;
        int16_t _x1 = cx1 + x;
        int16_t _y0 = cy0 - y;
        int16_t _y1 = cy1 + y;
        draw_line_horizontal(backbuffer, checked, _x0, _y0, _x1, color);
        if (_y1 > _y0)
        {
            draw_line_horizontal(backbuffer, checked, _x0, _y1, _x1, color);
        }
        if (s >= 0) { s += four_b2 * (1 - x); --x; }
        s += a2 * (4 * y + 6);
    }
}

void sr_draw_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w == 0 || h == 0) { return; }
    assert(w < 0x8000);
    assert(h < 0x8000);

    uint16_t size = w < h ? w : h;

    if (radius * 2 > size) { radius = size / 2; }

    if (radius == 0)
    {
        sr_draw_rect(backbuffer, checked, x, y, w, h, color);
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    void (*draw_line_vertical)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    void (*draw_pixel)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal;
        draw_line_vertical = &sr_draw_line_vertical;
        draw_pixel = &sr_draw_pixel;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
        draw_line_vertical = &sr_draw_line_vertical_noclip;
        draw_pixel = &sr_draw_pixel_noclip;
    }

    ++radius;
    int16_t _x0 = x0 + radius;
    int16_t _y0 = y0 + radius;
    int16_t _x1 = x1 - radius;
    int16_t _y1 = y1 - radius;
    --radius;

    if (_x0 <= _x1)
    {
        draw_line_horizontal(backbuffer, checked, _x0, y0, _x1, color);
        draw_line_horizontal(backbuffer, checked, _x0, y1, _x1, color);
    }
    if (_y0 <= _y1)
    {
        draw_line_vertical(backbuffer, checked, x0, _y0, _y1, color);
        draw_line_vertical(backbuffer, checked, x1, _y0, _y1, color);
    }

    --_x0;
    --_y0;
    ++_x1;
    ++_y1;

    int16_t dec = 3 - 2 * radius;
    for (x = 0, y = radius; x <= y; ++x)
    {
        int16_t line = _y0 - y;
        draw_pixel(backbuffer, checked, _x0 - x, line, color);
        draw_pixel(backbuffer, checked, _x1 + x, line, color);

        line = _y1 + y;
        draw_pixel(backbuffer, checked, _x0 - x, line, color);
        draw_pixel(backbuffer, checked, _x1 + x, line, color);

        line = _y0 - x;
        draw_pixel(backbuffer, checked, _x0 - y, line, color);
        draw_pixel(backbuffer, checked, _x1 + y, line, color);

        line = _y1 + x;
        draw_pixel(backbuffer, checked, _x0 - y, line, color);
        draw_pixel(backbuffer, checked, _x1 + y, line, color);

        if (dec >= 0) { dec += 4 - 4 * (y--); }
        dec += 4 * x + 6;
    }
}

void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t radius, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (w == 0 || h == 0) { return; }
    assert(w < 0x8000);
    assert(h < 0x8000);

    uint16_t s = w < h ? w : h;

    if (radius * 2 > s) { radius = s / 2; }

    if (radius == 0)
    {
        sr_fill_rect(backbuffer, checked, x, y, w, h, color);
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
    }

    ++radius;
    int16_t _x0 = x0 + radius;
    int16_t _y0 = y0 + radius;
    int16_t _x1 = x1 - radius;
    int16_t _y1 = y1 - radius;
    --radius;

    if (_x0 <= _x1)
    {
        for (; y < _y0; ++y) { draw_line_horizontal(backbuffer, checked, _x0, y, _x1, color); }
        for (; y <= _y1; ++y) { draw_line_horizontal(backbuffer, checked, x0, y, x1, color); }
        for (; y <= y1; ++y) { draw_line_horizontal(backbuffer, checked, _x0, y, _x1, color); }
    }
    else
    {
        for (y = _y0; y <= _y1; ++y) { draw_line_horizontal(backbuffer, checked, x0, y, x1, color); }
    }

    --_x0;
    --_y0;
    ++_x1;
    ++_y1;

    int16_t y_last = radius;
    int16_t line;

    int16_t dec = 3 - 2 * radius;
    int16_t x_1;
    for (x = 0, x_1 = x - 1, y = radius; x <= y; ++x, ++x_1)
    {
        if (y < y_last)
        {
            // In this part of the circle (both upper & lower octants) it is
            // very likely to have multiple steps in x before advancing y.
            // Only draw the segment when y changes. Note x increments in
            // every iteration so it is sufficient to just use x-1.
            line = _y0 - y_last;
            draw_line_horizontal(backbuffer, checked, _x0 - x_1, line, _x0, color);
            draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + x_1, color);
            line = _y1 + y_last;
            draw_line_horizontal(backbuffer, checked, _x0 - x_1, line, _x0, color);
            draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + x_1, color);
            y_last = y;
        }

        line = _y0 - x;
        draw_line_horizontal(backbuffer, checked, _x0 - y, line, _x0, color);
        draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + y, color);

        line = _y1 + x;
        draw_line_horizontal(backbuffer, checked, _x0 - y, line, _x0, color);
        draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + y, color);

        if (dec >= 0) { dec += 4 - 4 * (y--); }
        dec += 4 * x + 6;
    }

    if (y < y_last)
    {
        // Draw the last segment if the loop exited and y advanced.
        line = _y0 - y_last;
        draw_line_horizontal(backbuffer, checked, _x0 - x_1, line, _x0, color);
        draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + x_1, color);

        line = _y1 + y_last;
        draw_line_horizontal(backbuffer, checked, _x0 - x_1, line, _x0, color);
        draw_line_horizontal(backbuffer, checked, _x1, line, _x1 + x_1, color);
    }
}

static uint16_t sr_compute_arc_polygon(int16_t coords[SR_MAX_POLY_CORNERS << 1], int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, bool close)
{
    a_min = a_min % SR_FIXED_360; if (a_min < 0) { a_min += SR_FIXED_360; }
    a_max = a_max % SR_FIXED_360; if (a_max < 0) { a_max += SR_FIXED_360; }
    if (a_max == a_min) { a_max -= 1; }
    if (a_max < a_min) { a_max += SR_FIXED_360; }

    sr_fixed_t arc = a_max - a_min;
    sr_fixed_t arc_rad = SR_FIXED_MUL(arc, SR_FIXED_TO_RAD);
    sr_fixed_t arc_length_pixels = arc_rad * radius;

    const uint16_t min_arc_length_pixels = 3;
    int16_t pixels_per_step = SR_FIXED_TO_INT32(arc_length_pixels / (SR_MAX_POLY_CORNERS - 2));
    if (pixels_per_step < min_arc_length_pixels) { pixels_per_step = min_arc_length_pixels; }
    int16_t steps = SR_FIXED_TO_INT32(arc_length_pixels / pixels_per_step);
    if (steps == 0) { return 0; }
    if (steps > SR_MAX_POLY_CORNERS - 4) { steps = SR_MAX_POLY_CORNERS - 4; }

    uint16_t count = 0;
    int16_t* c = coords;

    sr_fixed_t a = a_min;
    sr_fixed_t a_step =  arc / steps;

    sr_fixed_t sina;
    sr_fixed_t cosa;

    sr_maths_trig(a, &sina, &cosa);
    *c++ = cx + (int16_t)SR_FIXED_TO_INT32(radius * cosa);
    *c++ = cy + (int16_t)SR_FIXED_TO_INT32(radius * sina);
    a += a_step;
    ++count;

    for (; a < a_max; a += a_step, ++count)
    {
        sr_maths_trig((a >= SR_FIXED_360) ? a - SR_FIXED_360 : a, &sina, &cosa);
        *c++ = cx + (int16_t)SR_FIXED_TO_INT32(radius * cosa);
        *c++ = cy + (int16_t)SR_FIXED_TO_INT32(radius * sina);
    }

    sr_maths_trig((a_max >= SR_FIXED_360) ? a_max - SR_FIXED_360 : a_max, &sina, &cosa);
    *c++ = cx + (int16_t)SR_FIXED_TO_INT32(radius * cosa);
    *c++ = cy + (int16_t)SR_FIXED_TO_INT32(radius * sina);
    ++count;

    if (close)
    {
        *c++ = cx;
        *c++ = cy;
        ++count;
        *c++ = coords[0];
        *c++ = coords[1];
        ++count;
    }

    return count;
}

static void sr_draw_path(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color, bool close)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    assert(coords != NULL);
    if (count < 4) { return; }

    // Calculate bounding rect
    const int16_t *c = coords;
    int16_t left = *c++;
    int16_t top = *c++;
    int16_t right = left;
    int16_t bottom = top;
    for (uint16_t index = 2; index < count; index += 2)
    {
        int16_t x = *c++;
        int16_t y = *c++;
        if (x < left) { left = x; }
        if (y < top) { top = y; }
        if (x > right) { right = x; }
        if (y > bottom) { bottom = y; }
    }

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, left, top, right, bottom);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_line)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, int16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line = &sr_draw_line;
    }
    else
    {
        draw_line = &sr_draw_line_noclip;
    }

    int16_t first_x0 = *coords++;
    int16_t first_y0 = *coords++;

    int16_t x0 = first_x0;
    int16_t y0 = first_y0;
    for (uint16_t index = 2; index < count; index += 2)
    {
        int16_t x1 = *coords++;
        int16_t y1 = *coords++;
        draw_line(backbuffer, checked, x0, y0, x1, y1, color);
        x0 = x1;
        y0 = y1;
    }

    if (close)
    {
        draw_line(backbuffer, checked, x0, y0, first_x0, first_y0, color);
    }
}

void sr_draw_arc(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (radius == 0) { return; }
    assert(radius < 0x8000);

    int16_t coords[SR_MAX_POLY_CORNERS << 1];
    uint16_t count = sr_compute_arc_polygon(coords, cx, cy, radius, a_min, a_max, false);

    sr_draw_path(backbuffer, checked, coords, count << 1, color, false);
}

void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (radius == 0) { return; }
    assert(radius < 0x8000);

    int16_t coords[SR_MAX_POLY_CORNERS << 1];
    uint16_t count = sr_compute_arc_polygon(coords, cx, cy, radius, a_min, a_max, false);

    count <<= 1;
    coords[count++] = cx;
    coords[count++] = cy;

    sr_draw_path(backbuffer, checked, coords, count, color, true);
}

void sr_draw_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    int16_t coords[] = {
        x0, y0,
        x1, y1,
        x2, y2
    };
    sr_draw_path(backbuffer, checked, coords, sizeof(coords) / sizeof(coords[0]), color, true);
}

static inline void sr_fixed_midpoint(sr_fixed_t ax, sr_fixed_t ay, sr_fixed_t bx, sr_fixed_t by, sr_fixed_t* mx, sr_fixed_t* my)
{
    *mx = (ax + bx) >> 1;
    *my = (ay + by) >> 1;
}

static void sr_compute_bezier_step(sr_fixed_t* p, uint16_t i0, uint16_t i1, uint16_t i2, uint16_t i3)
{
    // Stop recursion when the indices are adjacent
    if (i0 + 2 == i1) { return; }

    uint16_t i01 = (i0 + i1) >> 1;
    sr_fixed_midpoint(p[i0 + 0], p[i0 + 1], p[i1 + 0], p[i1 + 1], &p[i01 + 0], &p[i01 + 1]);
    uint16_t i23 = (i2 + i3) >> 1;
    sr_fixed_midpoint(p[i2 + 0], p[i2 + 1], p[i3 + 0], p[i3 + 1], &p[i23 + 0], &p[i23 + 1]);

    sr_fixed_t x12;
    sr_fixed_t y12;
    sr_fixed_midpoint(p[i1 + 0], p[i1 + 1], p[i2 + 0], p[i2 + 1], &x12, &y12);

    sr_fixed_midpoint(p[i01 + 0], p[i01 + 1], x12, y12, &p[i1 + 0], &p[i1 + 1]);
    sr_fixed_midpoint(x12, y12, p[i23 + 0], p[i23 + 1], &p[i2 + 0], &p[i2 + 1]);

    uint16_t i12 = (i1 + i2) >> 1;
    sr_fixed_midpoint(p[i1 + 0], p[i1 + 1], p[i2 + 0], p[i2 + 1], &p[i12 + 0], &p[i12 + 1]);

    sr_compute_bezier_step(p, i0, i01, i1, i12);
    sr_compute_bezier_step(p, i12, i2, i23, i3);
}

void sr_draw_curve(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color)
{
    const uint16_t count = 25;
    sr_fixed_t points[count * 2];
    sr_fixed_t* p = points;

    const uint16_t i0 = 0 * 2;
    points[i0 + 0] = SR_INT32_TO_FIXED(x0);
    points[i0 + 1] = SR_INT32_TO_FIXED(y0);

    const uint16_t i1 = 8 * 2;
    points[i1 + 0] = SR_INT32_TO_FIXED(x1);
    points[i1 + 1] = SR_INT32_TO_FIXED(y1);

    const uint16_t i2 = 16 * 2;
    points[i2 + 0] = SR_INT32_TO_FIXED(x2);
    points[i2 + 1] = SR_INT32_TO_FIXED(y2);

    const uint16_t i3 = 24 * 2;
    points[i3 + 0] = SR_INT32_TO_FIXED(x3);
    points[i3 + 1] = SR_INT32_TO_FIXED(y3);

    sr_compute_bezier_step(points, i0, i1, i2, i3);

    int16_t coords[count * 2];
    int16_t* c = coords;

    for (uint16_t i = 0; i < count; ++i)
    {
        *c++ = SR_FIXED_TO_INT32(*p++);
        *c++ = SR_FIXED_TO_INT32(*p++);
    }

    sr_draw_path(backbuffer, checked, coords, count * 2, color, false);
}

void sr_draw_polyline(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    sr_draw_path(backbuffer, checked, coords, count, color, false);
}

void sr_draw_polygon(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    sr_draw_path(backbuffer, checked, coords, count, color, true);
}

void sr_fill_arc(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t cx, int16_t cy, uint16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (radius == 0) { return; }
    assert(radius < 0x8000);

    int16_t coords[SR_MAX_POLY_CORNERS << 1];
    uint16_t count = sr_compute_arc_polygon(coords, cx, cy, radius, a_min, a_max, true);

    sr_fill_polygon(backbuffer, checked, coords, count << 1, color);
}

static void sr_interpolate_line_XY_color(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    assert(backbuffer != NULL);

    int16_t dx = x1 - x0;
    assert(dx >= 0);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    sr_pixel_t color = (sr_pixel_t)(size_t)data;

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    sr_pixel_t* b = (sr_pixel_t*)buffer;
    int16_t n = (dx + 7) >> 3;
    switch (dx & 7)
    {
    case 0: do{ *b++ = color;
    case 7:     *b++ = color;
    case 6:     *b++ = color;
    case 5:     *b++ = color;
    case 4:     *b++ = color;
    case 3:     *b++ = color;
    case 2:     *b++ = color;
    case 1:     *b++ = color;
            } while (--n > 0);
    }
}

void sr_fill_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    sr_fixed_t v0[2] = { SR_INT32_TO_FIXED(x0), SR_INT32_TO_FIXED(y0) };
    sr_fixed_t v1[2] = { SR_INT32_TO_FIXED(x1), SR_INT32_TO_FIXED(y1) };
    sr_fixed_t v2[2] = { SR_INT32_TO_FIXED(x2), SR_INT32_TO_FIXED(y2) };
    sr_interpolate_triangle(backbuffer, checked, 2, v0, v1, v2, &sr_interpolate_line_XY_color, (void*)(size_t)color);
}

static int16_t sr_interpolate_fixed_xy_pair_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t height, sr_interpolator_fixed_xy_t* i0, sr_interpolator_fixed_xy_t* i1, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    if (height <= 0) { return 0; }

    uint16_t n = i0->i.n;
    if (n > 0)
    {
        sr_fixed_t* v0 = &i0->i.v[2];
        sr_fixed_t* v1 = &i1->i.v[2];
        for (; height--; sr_interpolator_fixed_xy_step(i0), sr_interpolator_fixed_xy_step(i1))
        {
            int16_t x0 = (int16_t)i0->i.v[0];
            int16_t x1 = (int16_t)i1->i.v[0];
            if (x0 == x1) { continue; }

            sr_interpolator_fixed_t i; sr_interpolator_fixed_initialize(&i, n, x1 - x0, v0, v1);

            assert(x0 >= backbuffer->scissor_x0 && x1 - 1 <= backbuffer->scissor_x1);
            assert(i0->i.v[1] == i1->i.v[1]);
            int16_t y = (int16_t)i0->i.v[1];
            assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
            interpolate_scanline(backbuffer, x0, y, x1 - 1, &i, data);
        }
    }
    else
    {
        for (; height--; sr_interpolator_fixed_xy_step(i0), sr_interpolator_fixed_xy_step(i1))
        {
            int16_t x0 = (int16_t)i0->i.v[0];
            int16_t x1 = (int16_t)i1->i.v[0];
            if (x0 == x1) { continue; }

            assert(x0 >= backbuffer->scissor_x0 && x1 - 1 <= backbuffer->scissor_x1);
            assert(i0->i.v[1] == i1->i.v[1]);
            int16_t y = (int16_t)i0->i.v[1];
            assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
            interpolate_scanline(backbuffer, x0, y, x1, NULL, data);
        }
    }

    return 0;
}

static int16_t sr_interpolate_fixed_xy_pair(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t height, sr_interpolator_fixed_xy_t* i0, sr_interpolator_fixed_xy_t* i1, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    if (height <= 0) { return 0; }

    int16_t y0 = (int16_t)i0->i.v[1];
    int16_t y1 = y0 + height - 1;

    int16_t dy;
    int16_t clip_step = 0;

    // Clip top
    int16_t y_min = backbuffer->scissor_y0;
    if ((dy = y_min - y0) > 0)
    {
        height -= dy;
        if (height <= 0) { return dy + height; }
        y0 = y_min;
        clip_step = dy;
    }

    // Clip bottom
    int16_t y_max = backbuffer->scissor_y1;
    if ((dy = y1 - y_max) > 0)
    {
        height -= dy;
        if (height <= 0) { return 0; }
        y1 = y_max;
    }

    if (clip_step)
    {
        sr_interpolator_fixed_xy_long_step(i0, clip_step);
        sr_interpolator_fixed_xy_long_step(i1, clip_step);
    }

    assert(y0 <= y1);

    assert(i0->i.n >= 2 && i1->i.n >= 2);
    uint16_t n = i0->i.n;
    sr_fixed_t* v0 = &i0->i.v[2];
    sr_fixed_t* v1 = &i1->i.v[2];

    int16_t x_min = backbuffer->scissor_x0;
    int16_t x_max = backbuffer->scissor_x1;

    for (int16_t y = y0; y <= y1; ++y, sr_interpolator_fixed_xy_step(i0), sr_interpolator_fixed_xy_step(i1))
    {
        int16_t x0 = (int16_t)i0->i.v[0];     if (x0 > x_max) { continue; }
        int16_t x1 = (int16_t)i1->i.v[0] - 1; if (x1 < x_min) { continue; }
        if (x0 > x1) { continue; }

        sr_interpolator_fixed_t i; sr_interpolator_fixed_initialize(&i, n, x1 - x0 + 1, v0, v1);

        int16_t dx;

        // Clip left
        if ((dx = x_min - x0) > 0)
        {
            x0 = x_min;
            sr_interpolator_fixed_long_step(&i, dx);
        }

        // Clip right
        if (x1 > x_max)
        {
            x1 = x_max;
        }

        assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
        assert(i0->i.v[1] == i1->i.v[1]);
        assert(y == (int16_t)i0->i.v[1]);
        assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
        interpolate_scanline(backbuffer, x0, y, x1, &i, data);
    }

    return 0;
}

void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    int16_t (*interpolate_pair)(sr_backbuffer_t*, uint16_t, int16_t, sr_interpolator_fixed_xy_t*, sr_interpolator_fixed_xy_t*, sr_interpolate_scanline_t, void*);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        interpolate_pair = &sr_interpolate_fixed_xy_pair;
    }
    else
    {
        interpolate_pair = &sr_interpolate_fixed_xy_pair_noclip;
    }

    sr_fixed_t _x0 = SR_INT32_TO_FIXED(x0);
    sr_fixed_t _y0 = SR_INT32_TO_FIXED(y0);
    sr_fixed_t _x1 = SR_INT32_TO_FIXED(x1 + 1);
    sr_fixed_t _y1 = SR_INT32_TO_FIXED(y1 + 1);

    sr_fixed_t left0[6] =  { _x0, _y0 };
    sr_fixed_t left1[6] =  { _x0, _y1 };
    sr_fixed_t right0[6] = { _x1, _y0 };
    sr_fixed_t right1[6] = { _x1, _y1 };

    sr_unpack_pixel_argb_fixed(tl, &left0[2], &left0[3], &left0[4], &left0[5]);
    sr_unpack_pixel_argb_fixed(bl, &left1[2], &left1[3], &left1[4], &left1[5]);
    sr_unpack_pixel_argb_fixed(tr, &right0[2], &right0[3], &right0[4], &right0[5]);
    sr_unpack_pixel_argb_fixed(br, &right1[2], &right1[3], &right1[4], &right1[5]);

    sr_interpolate_scanline_t interpolate;
    uint16_t n;

    if ((tl & tr & bl & br & 0xff000000) != 0xff000000)
    {
        // Premultiplied alpha.
        // Rather than interpolating R, G, B, A
        // interpolate R * A, G * A, B * A, 255 - A
        // Means when we come to blend we do 3 less multiplies
        // and one less addition per pixel.
        #define PREPARE_FIXED_PREMULT_ALPHA(r, g, b, a) do { uint32_t _a = SR_FIXED_TO_INT32(a); r = ((r) * _a) >> 8; g = ((g) * _a) >> 8; b = ((b) * _a) >> 8; a = SR_FIXED_255 - a; } while (false)
        PREPARE_FIXED_PREMULT_ALPHA(left0[2], left0[3], left0[4], left0[5]);
        PREPARE_FIXED_PREMULT_ALPHA(left1[2], left1[3], left1[4], left1[5]);
        PREPARE_FIXED_PREMULT_ALPHA(right0[2], right0[3], right0[4], right0[5]);
        PREPARE_FIXED_PREMULT_ALPHA(right1[2], right1[3], right1[4], right1[5]);
        #undef PREPARE_FIXED_PREMULT_ALPHA

        interpolate = &sr_interpolate_line_XYRGBA_premult;
        n = 6;
    }
    else
    {
        interpolate = &sr_interpolate_line_XYRGB;
        n = 5;
    }

    sr_interpolator_fixed_xy_t left; sr_interpolator_fixed_xy_initialize(&left, n, left0, left1);
    sr_interpolator_fixed_xy_t right; sr_interpolator_fixed_xy_initialize(&right, n, right0, right1);
    interpolate_pair(backbuffer, checked, h, &left, &right, interpolate, NULL);
}

static void sr_interpolate_edge_intersect(sr_fixed_t* v, const sr_fixed_t* v0, const sr_fixed_t* v1, sr_fixed_t b0, sr_fixed_t b1, uint16_t n)
{
    assert(v != NULL);
    assert(v0 != NULL);
    assert(v1 != NULL);

    sr_fixed_t d = b1 - b0;
    assert(d != 0);

    b0 = SR_FIXED_DIV(b0, d);
    b1 = SR_FIXED_DIV(b1, d);

    SR_DUFFS_INIT(n);
    switch (n & 7)
    {
    case 0: SR_DUFFS_PRE *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 7:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 6:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 5:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 4:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 3:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 2:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0);
    case 1:              *v++ = SR_FIXED_MUL(*v0++, b1) - SR_FIXED_MUL(*v1++, b0); SR_DUFFS_POST
    }
}

static bool sr_interpolate_triangle_clip(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_fixed_t b0, sr_fixed_t b1, sr_fixed_t b2, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    // From measurements this is faster than Sutherland-Hodgman despite the recursion.
    // Most likely because we avoid a lot of copying of vertices.
    const sr_fixed_t* _v0;
    const sr_fixed_t* _v1;
    const sr_fixed_t* _v2;
    sr_fixed_t _b0;
    sr_fixed_t _b1;
    sr_fixed_t _b2;

    switch (((b2 > 0) << 2) | ((b1 > 0) << 1) | ((b0 > 0) << 0))
    {
    case 0: return false; // Trivial accept.
    case 1: case 6: _v0 = v0; _v1 = v1; _v2 = v2; _b0 = b0; _b1 = b1; _b2 = b2; break;
    case 2: case 5: _v0 = v1; _v1 = v2; _v2 = v0; _b0 = b1; _b1 = b2; _b2 = b0; break;
    case 3: case 4: _v0 = v2; _v1 = v0; _v2 = v1; _b0 = b2; _b1 = b0; _b2 = b1; break;
    default: return true; // Trivial reject.
    }

    sr_fixed_t v01[n];
    sr_interpolate_edge_intersect(v01, _v0, _v1, _b0, _b1, n);

    sr_fixed_t v02[n];
    sr_interpolate_edge_intersect(v02, _v0, _v2, _b0, _b2, n);

    if (_b0 <= 0)
    {
        sr_interpolate_triangle(backbuffer, checked, n, _v0, v01, v02, interpolate_scanline, data);
    }
    else
    {
        sr_interpolate_triangle(backbuffer, checked, n, v01, _v1, _v2, interpolate_scanline, data);
        sr_interpolate_triangle(backbuffer, checked, n, v01, _v2, v02, interpolate_scanline, data);
    }

    // Stop further processing.
    return true;
}

static void sr_interpolate_triangle_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(v0[0] >= backbuffer->scissor_x0 && v0[0] <= backbuffer->scissor_x1);
    assert(v0[1] >= backbuffer->scissor_y0 && v0[1] <= backbuffer->scissor_y1);
    assert(v1[0] >= backbuffer->scissor_x0 && v1[0] <= backbuffer->scissor_x1);
    assert(v1[1] >= backbuffer->scissor_y0 && v1[1] <= backbuffer->scissor_y1);
    assert(v2[0] >= backbuffer->scissor_x0 && v2[0] <= backbuffer->scissor_x1);
    assert(v2[1] >= backbuffer->scissor_y0 && v2[1] <= backbuffer->scissor_y1);

    int16_t x0 = ceil_fixed28_4(v0[0] >> (SR_FIXED_SHIFT - 4));
    int16_t y0 = ceil_fixed28_4(v0[1] >> (SR_FIXED_SHIFT - 4));
    int16_t x1 = ceil_fixed28_4(v1[0] >> (SR_FIXED_SHIFT - 4));
    int16_t y1 = ceil_fixed28_4(v1[1] >> (SR_FIXED_SHIFT - 4));
    int16_t x2 = ceil_fixed28_4(v2[0] >> (SR_FIXED_SHIFT - 4));
    int16_t y2 = ceil_fixed28_4(v2[1] >> (SR_FIXED_SHIFT - 4));
    bool ccw = (x0 - x1) * (y2 - y1) - (y0 - y1) * (x2 - x1) <= 0;

    const sr_fixed_t* top;
    const sr_fixed_t* middle;
    const sr_fixed_t* bottom;
    bool middle_is_left;

    // Sort verts vertically (Chris Hecker style)
    if (y0 < y1)
    {
        if (y2 < y0) // y2 < y0 < y1
        { top = v2; middle = v0; bottom = v1; middle_is_left = !ccw; }
        else // y0 < y2
        {
            if (y1 < y2) // y0 < y1 < y2
            { top = v0; middle = v1; bottom = v2; middle_is_left = !ccw; }
            else // y0 < y2 < y1
            { top = v0; middle = v2; bottom = v1; middle_is_left = ccw; }
        }
    }
    else // y1 < y0
    {
        if (y2 < y1) // y2 < y1 < y0
        { top = v2; middle = v1; bottom = v0; middle_is_left = ccw; }
        else // y1 < y2
        {
            if (y0 < y2) // y1 < y0 < y2
            { top = v1; middle = v0; bottom = v2; middle_is_left = ccw; }
            else // y1 < y2 < y0
            { top = v1; middle = v2; bottom = v0; middle_is_left = !ccw; }
        }
    }

    sr_interpolator_fixed_xy_t top_bottom; sr_interpolator_fixed_xy_initialize(&top_bottom, n, top, bottom);
    sr_interpolator_fixed_xy_t top_middle; sr_interpolator_fixed_xy_initialize(&top_middle, n, top, middle);
    sr_interpolator_fixed_xy_t middle_bottom; sr_interpolator_fixed_xy_initialize(&middle_bottom, n, middle, bottom);
    sr_interpolator_fixed_xy_t* left;
    sr_interpolator_fixed_xy_t* right;

    if (middle_is_left)
    { left = &top_middle; right = &top_bottom; }
    else
    { left = &top_bottom; right = &top_middle; }

    sr_interpolate_fixed_xy_pair_noclip(backbuffer, SR_CLIP_CHECKED_ALL, top_middle.i.s[1], left, right, interpolate_scanline, data);

    if (middle_is_left)
    { left = &middle_bottom; right = &top_bottom; }
    else
    { left = &top_bottom; right = &middle_bottom; }

    sr_interpolate_fixed_xy_pair_noclip(backbuffer, SR_CLIP_CHECKED_ALL, middle_bottom.i.s[1], left, right, interpolate_scanline, data);

#if 0
    // For debugging - draw the triangle outline
    if (x0 > backbuffer->scissor_x1) x0 = backbuffer->scissor_x1;
    if (x1 > backbuffer->scissor_x1) x1 = backbuffer->scissor_x1;
    if (x2 > backbuffer->scissor_x1) x2 = backbuffer->scissor_x1;
    if (y0 > backbuffer->scissor_y1) y0 = backbuffer->scissor_y1;
    if (y1 > backbuffer->scissor_y1) y1 = backbuffer->scissor_y1;
    if (y2 > backbuffer->scissor_y1) y2 = backbuffer->scissor_y1;
    sr_draw_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, SR_PIXEL_CYAN);
    sr_draw_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x1, y1, x2, y2, SR_PIXEL_CYAN);
    sr_draw_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x2, y2, x0, y0, SR_PIXEL_CYAN);
#endif
}

void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if ((checked & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL)
    {
        if ((checked & SR_CLIP_CHECKED_LEFT) == 0)
        {
            checked |= SR_CLIP_CHECKED_LEFT;
            sr_fixed_t b = SR_INT32_TO_FIXED(backbuffer->scissor_x0), b0 = b - v0[0], b1 = b - v1[0], b2 = b - v2[0];
            if (sr_interpolate_triangle_clip(backbuffer, checked, n, v0, v1, v2, b0, b1, b2, interpolate_scanline, data)) { return; }
        }
        if ((checked & SR_CLIP_CHECKED_TOP) == 0)
        {
            checked |= SR_CLIP_CHECKED_TOP;
            sr_fixed_t b = SR_INT32_TO_FIXED(backbuffer->scissor_y0), b0 = b - v0[1], b1 = b - v1[1], b2 = b - v2[1];
            if (sr_interpolate_triangle_clip(backbuffer, checked, n, v0, v1, v2, b0, b1, b2, interpolate_scanline, data)) { return; }
        }
        if ((checked & SR_CLIP_CHECKED_RIGHT) == 0)
        {
            checked |= SR_CLIP_CHECKED_RIGHT;
            sr_fixed_t b = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 1) - 1, b0 = v0[0] - b, b1 = v1[0] - b, b2 = v2[0] - b;
            if (sr_interpolate_triangle_clip(backbuffer, checked, n, v0, v1, v2, b0, b1, b2, interpolate_scanline, data)) { return; }
        }
        if ((checked & SR_CLIP_CHECKED_BOTTOM) == 0)
        {
            checked |= SR_CLIP_CHECKED_BOTTOM;
            sr_fixed_t b = SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 1) - 1, b0 = v0[1] - b, b1 = v1[1] - b, b2 = v2[1] - b;
            if (sr_interpolate_triangle_clip(backbuffer, checked, n, v0, v1, v2, b0, b1, b2, interpolate_scanline, data)) { return; }
        }
    }

    sr_interpolate_triangle_noclip(backbuffer, checked, n, v0, v1, v2, interpolate_scanline, data);
}

void sr_fill_polygon(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    assert(coords != NULL);
    if (count < 4) { return; }
    if (count > SR_MAX_POLY_CORNERS << 1) { count = SR_MAX_POLY_CORNERS << 1; }
    uint16_t polyCorners = count >> 1;

    // Calculate bounding rect
    const int16_t *c = coords;
    int16_t left = *c++;
    int16_t top = *c++;
    int16_t right = left;
    int16_t bottom = top;
    for (uint16_t index = 2; index < count; index += 2)
    {
        int16_t x = *c++;
        int16_t y = *c++;
        if (x < left) { left = x; }
        if (y < top) { top = y; }
        if (x > right) { right = x; }
        if (y > bottom) { bottom = y; }
    }

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, left, top, right, bottom);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &left, &top, &right, &bottom); }

    ++right;
    ++bottom;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t x_max = backbuffer->scissor_x1;

    // Public-domain code by Darel Rex Finley, 2007
    int16_t nodeX[SR_MAX_POLY_CORNERS];

    //  Loop through the rows of the pixmap.
    for (int16_t pixelY = top; pixelY < bottom; pixelY++)
    {
        //  Build a list of nodes.
        uint16_t nodes = 0;
        for (uint16_t i = 0, j = polyCorners - 1; i < polyCorners; ++i)
        {
            int16_t polyY_i = coords[(i << 1) + 1];
            int16_t polyY_j = coords[(j << 1) + 1];
            if ((polyY_i < pixelY && polyY_j >= pixelY) || (polyY_j < pixelY && polyY_i >= pixelY))
            {
                int16_t polyX_i = coords[i << 1];
                int16_t polyX_j = coords[j << 1];
                nodeX[nodes++] = polyX_i + (pixelY - polyY_i) * (polyX_j - polyX_i) / (polyY_j - polyY_i);
            }

            j = i;
        }

        //  Sort the nodes, via a simple “Bubble” sort.
        for (uint16_t i = 0; i < nodes - 1;)
        {
            if (nodeX[i] > nodeX[i + 1])
            {
                int16_t tmp = nodeX[i];
                nodeX[i] = nodeX[i + 1];
                nodeX[i + 1] = tmp;
                if (i) { --i; }
            }
            else
            {
                ++i;
            }
        }

        //  Fill the pixels between node pairs.
        for (uint16_t i = 0; i < nodes; i += 2)
        {
            if (nodeX[i] > x_max)
            {
                break;
            }
            if (nodeX[i + 1] > x_min)
            {
                if (nodeX[i] < x_min) { nodeX[i] = x_min; }
                if (nodeX[i + 1] > x_max) { nodeX[i + 1] = x_max; }
                sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, nodeX[i], pixelY, nodeX[i + 1], color);
            }
        }
    }
}

static void sr_interpolate_line_XYUV_bitmap(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data;
    sr_backbuffer_t* bitmap = (sr_backbuffer_t*)info->image;
    sr_pixel_t color = info->color;
    uint16_t src_pitch = bitmap->pitch;
    uint8_t* src = bitmap->buffer;

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line
    src += src_pitch * SR_FIXED_TO_INT32(i->v[1]);

    // Dont step the interpolator directly; we are just after U
    // in pixmap coords so only step U; saves an add per pixel.
    sr_fixed_t sx = i->v[0];
    sr_fixed_t sx_step = i->s[0];

    for (; x0 <= x1; ++x0, buffer += sizeof(sr_pixel_t), sx += sx_step)
    {
        int16_t src_x = SR_FIXED_TO_INT32(sx);
        uint8_t src_block_mask = 1 << (src_x & 0x7);
        if (*(src + (src_x >> 3)) & src_block_mask)
        {
            *(sr_pixel_t*)buffer = color;
        }
    }
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
static void sr_interpolate_line_XYUV_pixmap(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data;
    sr_backbuffer_t* pixmap = (sr_backbuffer_t*)info->image;
    uint16_t src_pitch = pixmap->pitch;
    uint8_t* src = pixmap->buffer;

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line
    src += src_pitch * SR_FIXED_TO_INT32(i->v[1]);

    // Dont step the interpolator directly; we are just after U
    // in pixmap coords so only step U; saves an add per pixel.
    sr_fixed_t sx = i->v[0];
    sr_fixed_t sx_step = i->s[0];

    for (; x0 <= x1; ++x0, buffer += sizeof(sr_pixel_t), sx += sx_step)
    {
        *(sr_pixel_t*)buffer = *(sr_pixel_t*)(src + sizeof(sr_pixel_t) * SR_FIXED_TO_INT32(sx));
    }
}

static void sr_interpolate_line_XYUV_pixmap_bilinear(sr_backbuffer_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data;
    sr_backbuffer_t* pixmap = (sr_backbuffer_t*)info->image;
    uint16_t src_pitch = pixmap->pitch;
    uint8_t* src0 = pixmap->buffer;

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line
    sr_fixed_t sy = i->v[1];
    uint16_t sy0 = SR_FIXED_TO_INT32(sy);
    src0 += src_pitch * sy0;
    uint8_t* src1 = src0; if (sy0 < pixmap->scissor_y1) { src1 += src_pitch; }

    uint16_t v0 = (sy >> 8) & 0xff;
    uint16_t v1 = 0xff - v0;

    // Dont step the interpolator directly; we are just after U
    // in pixmap coords so only step U; saves an add per pixel.
    sr_fixed_t sx = i->v[0];
    sr_fixed_t sx_step = i->s[0];

    for (; x0 <= x1; ++x0, buffer += sizeof(sr_pixel_t), sx += sx_step)
    {
        uint16_t sx0 = SR_FIXED_TO_INT32(sx);
        uint16_t sx1 = sx0; if (sx1 < pixmap->scissor_x1) { ++sx1; }

        uint8_t r[4], g[4], b[4];
        sr_unpack_pixel(*(sr_pixel_t*)(src0 + sizeof(sr_pixel_t) * sx0), &r[0], &g[0], &b[0]);
        sr_unpack_pixel(*(sr_pixel_t*)(src0 + sizeof(sr_pixel_t) * sx1), &r[1], &g[1], &b[1]);
        sr_unpack_pixel(*(sr_pixel_t*)(src1 + sizeof(sr_pixel_t) * sx0), &r[2], &g[2], &b[2]);
        sr_unpack_pixel(*(sr_pixel_t*)(src1 + sizeof(sr_pixel_t) * sx1), &r[3], &g[3], &b[3]);

        uint16_t h0 = (sx >> 8) & 0xff;
        uint16_t h1 = 0xff - h0;

        uint32_t h0v1 = h0 * v1;
        uint32_t h0v0 = h0 * v0;
        uint32_t h1v1 = h1 * v1;
        uint32_t h1v0 = h1 * v0;

        uint8_t _r = (uint8_t)(((uint32_t)r[0] * h1v1 + (uint32_t)r[1] * h0v1 + (uint32_t)r[2] * h1v0 + (uint32_t)r[3] * h0v0) >> 16);
        uint8_t _g = (uint8_t)(((uint32_t)g[0] * h1v1 + (uint32_t)g[1] * h0v1 + (uint32_t)g[2] * h1v0 + (uint32_t)g[3] * h0v0) >> 16);
        uint8_t _b = (uint8_t)(((uint32_t)b[0] * h1v1 + (uint32_t)b[1] * h0v1 + (uint32_t)b[2] * h1v0 + (uint32_t)b[3] * h0v0) >> 16);

        *(sr_pixel_t*)buffer = sr_pack_pixel(_r, _g, _b);
    }
}
#pragma clang diagnostic pop

static void sr_interpolate_image(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_interpolate_scanline_t interpolate_scanline, sr_image_interpolation_info_t* info)
{
    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    int16_t (*interpolate_pair)(sr_backbuffer_t*, uint16_t, int16_t, sr_interpolator_fixed_xy_t*, sr_interpolator_fixed_xy_t*, sr_interpolate_scanline_t, void*);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        interpolate_pair = &sr_interpolate_fixed_xy_pair;
    }
    else
    {
        interpolate_pair = &sr_interpolate_fixed_xy_pair_noclip;
    }

    sr_backbuffer_t* image = info->image;
    sr_fixed_t _src_x0 = SR_INT32_TO_FIXED(image->scissor_x0);
    sr_fixed_t _src_y0 = SR_INT32_TO_FIXED(image->scissor_y0);
    sr_fixed_t _src_x1 = SR_INT32_TO_FIXED(image->scissor_x1);
    sr_fixed_t _src_y1 = SR_INT32_TO_FIXED(image->scissor_y1);

    sr_fixed_t _x0 = SR_INT32_TO_FIXED(x0);
    sr_fixed_t _y0 = SR_INT32_TO_FIXED(y0);
    sr_fixed_t _x1 = SR_INT32_TO_FIXED(x1);
    sr_fixed_t _y1 = SR_INT32_TO_FIXED(y1);

    sr_fixed_t left0[] = { _x0, _y0, _src_x0, _src_y0 };
    sr_fixed_t left1[] = { _x0, _y1, _src_x0, _src_y1 };
    sr_fixed_t right0[] = { _x1, _y0, _src_x1, _src_y0 };
    sr_fixed_t right1[] = { _x1, _y1, _src_x1, _src_y1 };

    sr_interpolator_fixed_xy_t left; sr_interpolator_fixed_xy_initialize(&left, sizeof(left0) / sizeof(left0[0]), left0, left1);
    sr_interpolator_fixed_xy_t right; sr_interpolator_fixed_xy_initialize(&right, sizeof(right0) / sizeof(right0[0]), right0, right1);

    interpolate_pair(backbuffer, checked, left.i.s[1], &left, &right, interpolate_scanline, info);
}

static inline void sr_bit_blit_line_noclip(sr_pixel_t* dst, uint16_t dst_w, uint8_t* src, uint8_t src8_start_mask, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);

    uint8_t src8 = *src;
    uint8_t src8_mask = src8_start_mask;
    int16_t n = (dst_w + 7) >> 3;
    switch (dst_w & 7)
    {
    case 0: do { if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 7:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 6:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 5:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 4:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 3:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 2:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
    case 1:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask <<= 1;
            } while (--n > 0);
    }
}

static inline void sr_blit_line_noclip(sr_pixel_t* dst, uint16_t dst_w, sr_pixel_t* src, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);

    int16_t n = (dst_w + 7) >> 3;
    switch (dst_w & 7)
    {
    case 0: do { *dst++ = *src++;
    case 7:      *dst++ = *src++;
    case 6:      *dst++ = *src++;
    case 5:      *dst++ = *src++;
    case 4:      *dst++ = *src++;
    case 3:      *dst++ = *src++;
    case 2:      *dst++ = *src++;
    case 1:      *dst++ = *src++;
            } while (--n > 0);
    }
}

void sr_draw_image(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, uint16_t w, uint16_t h, sr_backbuffer_t* image, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (backbuffer == image)
    {
        assert(backbuffer != image);
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    assert(image != NULL);
    int16_t src_x0 = image->scissor_x0;
    int16_t src_y0 = image->scissor_y0;
    int16_t src_x1 = image->scissor_x1;
    int16_t src_y1 = image->scissor_y1;

    uint16_t src_w = src_x1 - src_x0 + 1;
    uint16_t src_h = src_y1 - src_y0 + 1;

    if (w == src_w && h == src_h)
    {
        uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
        if (clip == SR_CLIP_CHECKED_ALL) { return; }
        if (clip != SR_CLIP_CHECKED_NONE)
        {
            sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &src_x0, &src_y0, &src_x1, &src_y1);
        }

        assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
        assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

        uint16_t pitch = backbuffer->pitch;
        uint8_t* buffer = backbuffer->buffer;
        buffer += pitch * y0;
        buffer += sizeof(sr_pixel_t) * x0;

        uint16_t src_pitch = image->pitch;
        uint8_t* src = image->buffer;

        if ((image->type & sr_backbuffer_type_pixmap) != 0)
        {
            src += src_pitch * src_y0;
            src += sizeof(sr_pixel_t) * src_x0;

            uint16_t dx = x1 - x0 + 1;
            for (int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
            {
                sr_blit_line_noclip((sr_pixel_t*)buffer, dx, (sr_pixel_t*)src, color);
            }
        }
        else
        {
            src += src_x0 >> 3;
            uint8_t src8_mask = 1 << (src_x0 & 0x7);

            uint16_t dx = x1 - x0 + 1;
            for (int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
            {
                sr_bit_blit_line_noclip((sr_pixel_t*)buffer, dx, src, src8_mask, color);
            }
        }

        return;
    }

    void (*interpolate_line)(sr_backbuffer_t*, int16_t, int16_t, int16_t, sr_interpolator_fixed_t*, void*) = (image->type & sr_backbuffer_type_pixmap) != 0 ? &sr_interpolate_line_XYUV_pixmap : &sr_interpolate_line_XYUV_bitmap;
    sr_image_interpolation_info_t info = { image, color };
    sr_interpolate_image(backbuffer, checked, x0, y0, x1 + 1, y1 + 1, interpolate_line, &info);
}

static inline void sr_bit_blit_glyph_line_noclip(sr_pixel_t* dst, uint16_t dst_w, const uint8_t* src, uint8_t src8_start_mask, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);

    uint8_t src8 = *src;
    uint8_t src8_mask = src8_start_mask;
    int16_t n = (dst_w + 7) >> 3;
    switch (dst_w & 7)
    {
    case 0: do { if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 7:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 6:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 5:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 4:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 3:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 2:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
    case 1:      if (src8_mask == 0) { src8 = *++src; src8_mask = 1 << 7; } if (src8 & src8_mask) { *dst = color; } ++dst; src8_mask >>= 1;
            } while (--n > 0);
    }
}

static void sr_draw_glyph_concat_bitmaps_noclip(
    sr_backbuffer_t* backbuffer, uint16_t checked,
    int16_t x0, int16_t y0, int16_t x1, int16_t y1,
    int16_t glyph_x0, int16_t glyph_y0, int16_t glyph_x1, int16_t glyph_y1,
    const uint8_t* const glyph_src, uint16_t glyph_src_pitch,
    sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(sr_pixel_t) * x0;

    uint16_t dst_w = x1 - x0 + 1;
    uint16_t src_y_offset = glyph_y0 * glyph_src_pitch;

    for (int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src_y_offset += glyph_src_pitch)
    {
        uint16_t src_offset = src_y_offset + glyph_x0;
        const uint8_t* src = glyph_src + (src_offset >> 3);
        uint8_t src8_start_mask = 1 << (7 - (src_offset & 0x7));
        sr_bit_blit_glyph_line_noclip((sr_pixel_t*)buffer, dst_w, src, src8_start_mask, color);
    }
}

static void sr_draw_glyph_concat_bitmaps(
    sr_backbuffer_t* backbuffer, uint16_t checked,
    int16_t x0, int16_t y0, int16_t x1, int16_t y1,
    int16_t glyph_x0, int16_t glyph_y0, int16_t glyph_x1, int16_t glyph_y1,
    const uint8_t* const src, uint16_t src_pitch,
    sr_pixel_t color)
{
    assert(backbuffer != NULL);
    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &glyph_x0, &glyph_y0, &glyph_x1, &glyph_y1);
    }

    sr_draw_glyph_concat_bitmaps_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, glyph_x0, glyph_y0, glyph_x1, glyph_y1, src, src_pitch, color);
}

void sr_draw_text(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t length, const char* text, int16_t x, int16_t y, uint16_t w, uint16_t h, const sr_font_t* const font, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    assert(font != NULL);
    assert(font->format == sr_font_concact_bitmaps);

    if (length == 0) { return; }

    uint16_t w_actual;
    uint16_t h_actual;
    sr_font_text_size(font, length, text, &w_actual, &h_actual);
    if (w == 0) { w = w_actual; }
    if (h == 0) { h = h_actual; }

    bool restore_scissor = false;
    int16_t scissor_x0;
    int16_t scissor_y0;
    int16_t scissor_x1;
    int16_t scissor_y1;

    int16_t x0 = x;
    int16_t y0 = y - font->baseline;

    if (w < w_actual || h < h_actual)
    {
        scissor_x0 = backbuffer->scissor_x0;
        scissor_y0 = backbuffer->scissor_y0;
        scissor_x1 = backbuffer->scissor_x1;
        scissor_y1 = backbuffer->scissor_y1;

        int16_t _x1 = x0 + w - 1;
        int16_t _y1 = y0 + h - 1;

        // Shrink the scissor rect to respect the requested text rect.
        if (x0 > scissor_x1 || _x1 < scissor_x0 || y0 > scissor_y1 || _y1 < scissor_y0)
        {
            // Trivial reject; just return
            return;
        }

        restore_scissor = true;

        backbuffer->scissor_x0 = x0 < scissor_x0 ? scissor_x0 : x0;
        backbuffer->scissor_y0 = y0 < scissor_y0 ? scissor_y0 : y0;
        backbuffer->scissor_x1 = _x1 > scissor_x1 ? scissor_x1 : _x1;
        backbuffer->scissor_y1 = _y1 > scissor_y1 ? scissor_y1 : _y1;
    }

    assert(text != NULL);

    int16_t x_start = x0;
    int16_t x1 = x0 + w_actual - 1;
    int16_t y1 = y0 + h_actual - 1;

    uint16_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_CHECKED_ALL) { return; }

    void (*draw_glyph)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, int16_t, const uint8_t* const, uint16_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_glyph = &sr_draw_glyph_concat_bitmaps;
    }
    else
    {
        draw_glyph = &sr_draw_glyph_concat_bitmaps_noclip;
    }

    for (uint16_t i = 0; i < length; ++i, ++text)
    {
        char c = *text;
        if (c == '\n')
        {
            y += font->y_advance;
            x = x_start;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        assert(c >= font->first && c <= font->last);
        const sr_glyph_t* glyph = &font->glyphs[c - font->first];
        int16_t glyph_x0 = 0;
        int16_t glyph_y0 = 0;
        int16_t glyph_x1 = glyph->width - 1;
        int16_t glyph_y1 = glyph->height - 1;
        x0 = x + glyph->x_offset;
        y0 = y + glyph->y_offset;
        x1 = x0 + glyph_x1;
        y1 = y0 + glyph_y1;
        draw_glyph(backbuffer, checked, x0, y0, x1, y1, glyph_x0, glyph_y0, glyph_x1, glyph_y1, font->data + glyph->offset, glyph->width, color);
        x += glyph->x_advance;
    }

done:
    if (restore_scissor)
    {
// If restore_scissor is true, scissor_* have definitely been initialized; silence warning
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wconditional-uninitialized"
        backbuffer->scissor_x0 = scissor_x0;
        backbuffer->scissor_y0 = scissor_y0;
        backbuffer->scissor_x1 = scissor_x1;
        backbuffer->scissor_y1 = scissor_y1;
#pragma clang diagnostic pop
    }
}
