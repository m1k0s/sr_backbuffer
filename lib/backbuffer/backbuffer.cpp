#include <Arduino.h>
#include <string.h>
#include <assert.h>
#include "backbuffer.h"
#include "rm67162.h"

typedef void (*draw_line_horizontal_t)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, pixel_t);

backbuffer_t* backbuffer_create(backbuffer_rotation_t rotation)
{
    backbuffer_t* backbuffer = (backbuffer_t*)malloc(sizeof(backbuffer_t));
    assert(backbuffer != nullptr);

    rm67162_init();
    switch (rotation)
    {
        case backbuffer_rotation_90: lcd_set_rotation(1, &backbuffer->width, &backbuffer->height); break;
        case backbuffer_rotation_180: lcd_set_rotation(2, &backbuffer->width, &backbuffer->height); break;
        case backbuffer_rotation_270: lcd_set_rotation(3, &backbuffer->width, &backbuffer->height); break;
        default /* backbuffer_rotation_0 */: lcd_set_rotation(0, &backbuffer->width, &backbuffer->height); break;
    }

    backbuffer->pitch = sizeof(pixel_t) * backbuffer->width;
    backbuffer->buffer = (uint8_t*)ps_malloc(backbuffer->pitch * backbuffer->height);
    assert(backbuffer->buffer != nullptr);
    backbuffer->buffer_external = false;

    backbuffer_scissor_reset(backbuffer);

    return backbuffer;
}

void backbuffer_destroy(backbuffer_t* backbuffer)
{
    backbuffer_destroy((backbuffer_pixmap_t*)backbuffer);
    lcd_sleep();
}

void backbuffer_send(backbuffer_t* backbuffer)
{
    assert(backbuffer != nullptr);
    lcd_address_set(0, 0, backbuffer->width - 1, backbuffer->height - 1);
    lcd_push_colors((pixel_t*)backbuffer->buffer, backbuffer->width * backbuffer->height);
}

backbuffer_bitmap_t* backbuffer_create_bitmap(int16_t w, int16_t h, uint8_t* bitmap_data)
{
    if (w <= 0 || h <= 0)
    {
        return nullptr;
    }

    backbuffer_bitmap_t* bitmap = (backbuffer_bitmap_t*)malloc(sizeof(backbuffer_bitmap_t));
    assert(bitmap != nullptr);

    bitmap->width = w;
    bitmap->height = h;
    bitmap->pitch = (bitmap->width + 7) / 8;

    if (bitmap_data != nullptr)
    {
        bitmap->buffer = bitmap_data;
        bitmap->buffer_external = true;
    }
    else
    {
        bitmap->buffer = (uint8_t*)malloc(bitmap->pitch * bitmap->height);
        assert(bitmap->buffer != nullptr);
        bitmap->buffer_external = false;
    }

    backbuffer_scissor_reset(bitmap);

    return bitmap;
}

backbuffer_pixmap_t* backbuffer_create_pixmap(int16_t w, int16_t h, uint8_t* pixmap_data)
{
    if (w <= 0 || h <= 0)
    {
        return nullptr;
    }

    backbuffer_pixmap_t* pixmap = (backbuffer_pixmap_t*)malloc(sizeof(backbuffer_pixmap_t));
    assert(pixmap != nullptr);

    pixmap->width = w;
    pixmap->height = h;
    pixmap->pitch = sizeof(pixel_t) * pixmap->width;

    if (pixmap_data != nullptr)
    {
        pixmap->buffer = pixmap_data;
        pixmap->buffer_external = true;
    }
    else
    {
        pixmap->buffer = (uint8_t*)malloc(pixmap->pitch * pixmap->height);
        assert(pixmap->buffer != nullptr);
        pixmap->buffer_external = false;
    }

    backbuffer_scissor_reset(pixmap);

    return pixmap;
}

void backbuffer_destroy(backbuffer_base_t* backbuffer)
{
    assert(backbuffer != nullptr);
    if (!backbuffer->buffer_external)
    {
        assert(backbuffer->buffer != nullptr);
        free(backbuffer->buffer);
    }
    free(backbuffer);
}

void backbuffer_scissor_reset(backbuffer_base_t* backbuffer)
{
    backbuffer->scissor_x0 = 0;
    backbuffer->scissor_y0 = 0;
    backbuffer->scissor_x1 = backbuffer->width - 1;
    backbuffer->scissor_y1 = backbuffer->height - 1;
}

void backbuffer_scissor(backbuffer_base_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1)
{
    if (x0 > x1) { int16_t tmp = x1; x1 = x0; x1 = tmp; }
    if (y0 > y1) { int16_t tmp = y1; y1 = y0; y1 = tmp; }

#define BACKBUFFER_CLAMP(val, low, high) ((val) < (low) ? (low) : ((val) > (high) ? (high) : (val)))
    int16_t w1 = backbuffer->width - 1;
    int16_t h1 = backbuffer->height - 1;
    backbuffer->scissor_x0 = BACKBUFFER_CLAMP(x0, 0, w1);
    backbuffer->scissor_y0 = BACKBUFFER_CLAMP(y0, 0, h1);
    backbuffer->scissor_x1 = BACKBUFFER_CLAMP(x1, 0, w1);
    backbuffer->scissor_y1 = BACKBUFFER_CLAMP(y1, 0, h1);
#undef BACKBUFFER_CLAMP
}

void backbuffer_clear(backbuffer_pixmap_t* backbuffer, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t x0 = backbuffer->scissor_x0;
    int16_t y0 = backbuffer->scissor_y0;
    int16_t x1 = backbuffer->scissor_x1;
    int16_t y1 = backbuffer->scissor_y1;

    backbuffer_fill_rect(backbuffer, x0, y0, x1 - x0 + 1, y1 - y0 + 1, color);
}

static inline void backbuffer_draw_pixel_fast(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y;
    buffer += sizeof(pixel_t) * x;
    *(pixel_t*)buffer = color;
}

static void backbuffer_draw_pixel(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1 && y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1)
    {
        backbuffer_draw_pixel_fast(backbuffer, x, y, color);
    }
}

static void backbuffer_draw_line_horizontal_fast(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(x0 <= x1);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    uint8_t* buffer = backbuffer->buffer;
    buffer += backbuffer->pitch * y0;
    buffer += sizeof(pixel_t) * x0;
    pixel_t* b = (pixel_t*)buffer;
    int16_t dx = x1 - x0 + 1;
    switch (dx & 7)
    {
    case 0: *b++ = color;
    case 7: *b++ = color;
    case 6: *b++ = color;
    case 5: *b++ = color;
    case 4: *b++ = color;
    case 3: *b++ = color;
    case 2: *b++ = color;
    case 1: *b++ = color;
    }
    int16_t n = (dx + 7) >> 3;
    while (--n > 0)
    {
        *b++ = color;
        *b++ = color;
        *b++ = color;
        *b++ = color;
        *b++ = color;
        *b++ = color;
        *b++ = color;
        *b++ = color;
    }
}

void backbuffer_draw_line_horizontal(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    if (x0 > x1) { int16_t tmp = x1; x1 = x0; x0 = tmp; }

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y0 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y0 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (x0 < x_min) x0 = x_min; else if (x1 > x_max) x1 = x_max;
    }

    backbuffer_draw_line_horizontal_fast(backbuffer, x0, y0, x1, color);
}

static void backbuffer_draw_line_vertical_fast(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(y0 <= y1);
    assert(x0 >= backbuffer->scissor_x0 && x0 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(pixel_t) * x0;
    for (int16_t y = y0; y <= y1; ++y, buffer += pitch)
    {
        *(pixel_t*)buffer = color;
    }
}

void backbuffer_draw_line_vertical(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t y1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    if (y0 > y1) { int16_t tmp = y1; y1 = y0; y0 = tmp; }

    if (x0 >= x_min && x0 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x0 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (y0 < y_min) y0 = y_min; else if (y1 > y_max) y1 = y_max;
    }

    backbuffer_draw_line_vertical_fast(backbuffer, x0, y0, y1, color);
}

static bool backbuffer_clip_line(backbuffer_pixmap_t* backbuffer, int16_t& x0, int16_t& y0, int16_t& x1, int16_t& y1)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    // Cohen-Sutherland line clipping
    enum
    {
        backbuffer_clip_none = 0,
        backbuffer_clip_left = 1,
        backbuffer_clip_right = 2,
        backbuffer_clip_bottom = 4,
        backbuffer_clip_top = 8
    };

    int clipcode0 = backbuffer_clip_none;
    if (x0 < x_min) clipcode0 |= backbuffer_clip_left; else if (x0 > x_max) clipcode0 |= backbuffer_clip_right;
    if (y0 < y_min) clipcode0 |= backbuffer_clip_top; else if (y0 > y_max) clipcode0 |= backbuffer_clip_bottom;

    int clipcode1 = backbuffer_clip_none;
    if (x1 < x_min) clipcode1 |= backbuffer_clip_left; else if (x1 > x_max) clipcode1 |= backbuffer_clip_right;
    if (y1 < y_min) clipcode1 |= backbuffer_clip_top; else if (y1 > y_max) clipcode1 |= backbuffer_clip_bottom;

    for (;;)
    {
        if (clipcode0 == backbuffer_clip_none && clipcode1 == backbuffer_clip_none)
        {
            // Trivial accept
            return false;
        }

        if ((clipcode0 & clipcode1) != backbuffer_clip_none)
        {
            // Trivial reject
            return true;
        }

        int clipcode = clipcode0 != 0 ? clipcode0 : clipcode1;
        int16_t x, y;

        if (clipcode & backbuffer_clip_left)
        {
            y = y0 + (y1 - y0) * (x_min - x0) / (x1 - x0);
            x = x_min;
        }
        else if (clipcode & backbuffer_clip_right)
        {
            y = y0 + (y1 - y0) * (x_max - x0) / (x1 - x0);
            x = x_max;
        }
        else if (clipcode & backbuffer_clip_top)
        {
            x = x0 + (x1 - x0) * (y_min - y0) / (y1 - y0);
            y = y_min;
        }
        else if (clipcode & backbuffer_clip_bottom)
        {
            x = x0 + (x1 - x0) * (y_max - y0) / (y1 - y0);
            y = y_max;
        }

        int new_clipcode = backbuffer_clip_none;
        if (x < x_min) new_clipcode |= backbuffer_clip_left; else if (x > x_max) new_clipcode |= backbuffer_clip_right;
        if (y < y_min) new_clipcode |= backbuffer_clip_top; else if (y > y_max) new_clipcode |= backbuffer_clip_bottom;

        if (clipcode == clipcode0)
        {
            x0 = x;
            y0 = y;
            clipcode0 = new_clipcode;
        }
        else
        {
            x1 = x;
            y1 = y;
            clipcode1 = new_clipcode;
        }
    }

    return false;
}

static void backbuffer_draw_line_fast(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t dy = y1 - y0;
    int16_t dx = x1 - x0;

    if (dy == 0)
    {
        if (dx == 0)
        {
            backbuffer_draw_pixel_fast(backbuffer, x0, y0, color);
            return;
        }

        if (dx < 0) { int16_t tmp = x1; x1 = x0; x0 = tmp; }
        backbuffer_draw_line_horizontal_fast(backbuffer, x0, y0, x1, color);
        return;
    }
    else if (dx == 0)
    {
        if (dy < 0) { int16_t tmp = y1; y1 = y0; y0 = tmp; }
        backbuffer_draw_line_vertical_fast(backbuffer, x0, y0, y1, color);
        return;
    }

    int16_t sy; if (dy < 0) { dy = -dy; sy = -1; } else { sy = 1; }
    int16_t sx; if (dx < 0) { dx = -dx; sx = -1; } else { sx = 1; }

    dy <<= 1;
    dx <<= 1;

    backbuffer_draw_pixel_fast(backbuffer, x0, y0, color);

    if (dx > dy)
    {
        int fraction = dy - (dx >> 1);

        while (x0 != x1)
        {
            if (fraction >= 0) { y0 += sy; fraction -= dx; }
            x0 += sx;
            fraction += dy;

            backbuffer_draw_pixel_fast(backbuffer, x0, y0, color);
        }
    }
    else
    {
        int fraction = dx - (dy >> 1);

        while (y0 != y1)
        {
            if (fraction >= 0) { x0 += sx; fraction -= dy; }
            y0 += sy;
            fraction += dx;

            backbuffer_draw_pixel_fast(backbuffer, x0, y0, color);
        }
    }
}

void backbuffer_draw_line(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (backbuffer_clip_line(backbuffer, x0, y0, x1, y1))
    {
        // Trivial reject
        return;
    }

    backbuffer_draw_line_fast(backbuffer, x0, y0, x1, y1, color);
}

void backbuffer_draw_rect(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    void (*draw_line_horizontal)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, pixel_t);
    void (*draw_line_vertical)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, pixel_t);

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
        draw_line_horizontal = &backbuffer_draw_line_horizontal_fast;
        draw_line_vertical = &backbuffer_draw_line_vertical_fast;
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_line_horizontal = &backbuffer_draw_line_horizontal;
        draw_line_vertical = &backbuffer_draw_line_vertical;
    }

    if (x1 - x0 > 1)
    {
        draw_line_horizontal(backbuffer, x0, y0, x1, color);
        if (y1 > y0)
        {
            draw_line_horizontal(backbuffer, x0, y1, x1, color);

            ++y0;
            --y1;

            if (y1 >= y0)
            {
                draw_line_vertical(backbuffer, x0, y0, y1, color);
                if (x1 > x0)
                {
                    draw_line_vertical(backbuffer, x1, y0, y1, color);
                }
            }
        }
    }
    else if (y1 >= y0)
    {
        draw_line_vertical(backbuffer, x0, y0, y1, color);
        if (x1 > x0)
        {
            draw_line_vertical(backbuffer, x1, y0, y1, color);
        }
    }
}

void backbuffer_fill_rect(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (x0 < x_min) x0 = x_min; else if (x1 > x_max) x1 = x_max;
        if (y0 < y_min) y0 = y_min; else if (y1 > y_max) y1 = y_max;
    }

    for (; y0 <= y1; ++y0)
    {
        backbuffer_draw_line_horizontal_fast(backbuffer, x0, y0, x1, color);
    }
}

void backbuffer_draw_circle(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t a = (w + 1) / 2;
    int16_t b = (h + 1) / 2;
    int16_t cx = x + a;
    int16_t cy = y + b;

    int16_t x0 = cx - a;
    int16_t y0 = cy - b;
    int16_t x1 = cx + a;
    int16_t y1 = cy + b;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    void (*draw_pixel)(backbuffer_pixmap_t*, int16_t, int16_t, pixel_t);

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
        draw_pixel = &backbuffer_draw_pixel_fast;
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_pixel = &backbuffer_draw_pixel;
    }

    int32_t a2 = a * a;
    int32_t b2 = b * b;
    int32_t fa2 = 4 * a2;
    int32_t fb2 = 4 * b2;

    int32_t s = 2 * b2 + a2 * (1 - 2 * b);
    for (int16_t x = 0, y = b; b2 * x <= a2 * y; ++x)
    {
        draw_pixel(backbuffer, cx - x, cy - y, color);
        draw_pixel(backbuffer, cx + x, cy - y, color);
        draw_pixel(backbuffer, cx - x, cy + y, color);
        draw_pixel(backbuffer, cx + x, cy + y, color);
        if (s >= 0) s += fa2 * (1 - y--);
        s += b2 * (4 * x + 6);
    }

    s = 2 * a2 + b2 * (1 - 2 * a);
    for (int16_t x = a, y = 0; a2 * y <= b2 * x; ++y)
    {
        draw_pixel(backbuffer, cx - x, cy - y, color);
        draw_pixel(backbuffer, cx + x, cy - y, color);
        draw_pixel(backbuffer, cx - x, cy + y, color);
        draw_pixel(backbuffer, cx + x, cy + y, color);
        if (s >= 0) s += fb2 * (1 - x--);
        s += a2 * (4 * y + 6);
    }
}

void backbuffer_fill_circle(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t a = (w + 1) / 2;
    int16_t b = (h + 1) / 2;
    int16_t cx = x + a;
    int16_t cy = y + b;

    int16_t x0 = cx - a;
    int16_t y0 = cy - b;
    int16_t x1 = cx + a;
    int16_t y1 = cy + b;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    void (*draw_line_horizontal)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, pixel_t);

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
        draw_line_horizontal = &backbuffer_draw_line_horizontal_fast;
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_line_horizontal = &backbuffer_draw_line_horizontal;
    }

    int32_t a2 = a * a;
    int32_t b2 = b * b;
    int32_t fa2 = 4 * a2;
    int32_t fb2 = 4 * b2;

    int32_t s = 2 * b2 + a2 * (1 - 2 * b);
    for (int16_t x = 0, y = b; b2 * x <= a2 * y; ++x)
    {
        int16_t _x0 = cx - x;
        int16_t _x1 = cx + x;
        draw_line_horizontal(backbuffer, _x0, cy - y, _x1, color);
        draw_line_horizontal(backbuffer, _x0, cy + y, _x1, color);
        if (s >= 0) s += fa2 * (1 - y--);
        s += b2 * (4 * x + 6);
    }

    s = 2 * a2 + b2 * (1 - 2 * a);
    for (int16_t x = a, y = 0; a2 * y <= b2 * x; ++y)
    {
        int16_t _x0 = cx - x;
        int16_t _x1 = cx + x;
        draw_line_horizontal(backbuffer, _x0, cy - y, _x1, color);
        draw_line_horizontal(backbuffer, _x0, cy + y, _x1, color);
        if (s >= 0) s += fb2 * (1 - x--);
        s += a2 * (4 * y + 6);
    }
}

void backbuffer_draw_arc(backbuffer_pixmap_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, int16_t a_min, int16_t a_max, pixel_t color)
{
}

void backbuffer_fill_arc(backbuffer_pixmap_t* backbuffer, int16_t cx, int16_t cy, uint16_t radius, int16_t a_min, int16_t a_max, pixel_t color)
{
}

void backbuffer_draw_triangle(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color)
{
    int16_t coords[] = {
        x0, y0,
        x1, y1,
        x2, y2,
        x0, y0
    };
    backbuffer_draw_polygon(backbuffer, coords, sizeof(coords) / sizeof(coords[0]), color);
}

struct edge_t
{
    const uint16_t fixed_shift = 8;
    typedef int32_t fixed_t;

    fixed_t x_fixed;
    fixed_t x_fixed_step;
    int16_t y;
    int16_t height;

    edge_t(int16_t* coords, uint16_t top, uint16_t bottom)
    {
        y = coords[top + 1];
        height = coords[bottom + 1] - y;
        int16_t width = coords[bottom] - coords[top];
        x_fixed = coords[top] << fixed_shift;
        x_fixed_step = (height != 0) ? (width << fixed_shift) / height : 0;
   }

    inline void step()
    {
        x_fixed += x_fixed_step;
        ++y;
    }

    inline int16_t x()
    {
        return (int16_t)(x_fixed >> fixed_shift);
        // return (int16_t)((x_fixed + 0x00001000) >> fixed_shift);
    }
};

void backbuffer_fill_triangle(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t coords[] = {
        x0, y0,
        x1, y1,
        x2, y2
    };
    // backbuffer_fill_polygon(backbuffer, coords, sizeof(coords) / sizeof(coords[0]), color);

    uint16_t top_index, middle_index, bottom_index;
    bool middle_is_left;

    if (y0 < y1)
    {
        if (y2 < y0)
        {
            top_index = 2 << 1; middle_index = 0 << 1; bottom_index = 1 << 1;
            middle_is_left = true;
        }
        else
        {
            top_index = 0 << 1;
            if (y1 < y2)
            {
                middle_index = 1 << 1; bottom_index = 2 << 1;
                middle_is_left = true;
            }
            else
            {
                middle_index = 2 << 1; bottom_index = 1 << 1;
                middle_is_left = false;
            }
        }
    }
    else
    {
        if (y2 < y1)
        {
            top_index = 2 << 1; middle_index = 1 << 1; bottom_index = 0 << 1;
            middle_is_left = false;
        }
        else
        {
            top_index = 1 << 1;
            if (y0 < y2)
            {
                middle_index = 0 << 1; bottom_index = 2 << 1;
                middle_is_left = false;
            }
            else
            {
                middle_index = 2 << 1; bottom_index = 0 << 1;
                middle_is_left = true;
            }
        }
    }

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    // Calculate bounding rect
    int16_t left = x0;
    int16_t top = coords[top_index + 1];
    int16_t right = x0;
    int16_t bottom = coords[bottom_index + 1];
    if (x1 < left) left = x1; else if (x1 > right) right = x1;
    if (x2 < left) left = x2; else if (x2 > right) right = x2;

    draw_line_horizontal_t draw_line_horizontal;

    if (left >= x_min && right <= x_max && top >= y_min && bottom <= y_max)
    {
        // Trivial accept
        draw_line_horizontal = &backbuffer_draw_line_horizontal_fast;
    }
    else
    {
        if (left > x_max || right < x_min || top > y_max || bottom < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_line_horizontal = &backbuffer_draw_line_horizontal;
    }

    edge_t top_bottom(coords, top_index, bottom_index);
    edge_t top_middle(coords, top_index, middle_index);
    edge_t middle_bottom(coords, middle_index, bottom_index);
    edge_t* left_edge;
    edge_t* right_edge;

    if (middle_is_left) { left_edge = &top_bottom; right_edge = &top_middle; }
    else { left_edge = &top_middle; right_edge = &top_bottom; }

    
    for (int16_t height = top_middle.height; height > 0; --height, top_middle.step(), top_bottom.step())
    {
        int16_t x0 = left_edge->x();
        int16_t y0 = left_edge->y;
        int16_t x1 = right_edge->x();
        draw_line_horizontal(backbuffer, x0, y0, x1, color);
    }

    if (middle_is_left) { left_edge = &top_bottom; right_edge = &middle_bottom; }
    else { left_edge = &middle_bottom; right_edge = &top_bottom; }

    for (int16_t height = middle_bottom.height; height > 0; --height, middle_bottom.step(), top_bottom.step())
    {
        int16_t x0 = left_edge->x();
        int16_t y0 = left_edge->y;
        int16_t x1 = right_edge->x();
        draw_line_horizontal(backbuffer, x0, y0, x1, color);
    }
}

void backbuffer_draw_polygon(backbuffer_pixmap_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(coords != nullptr);
    if (count < 4)
    {
        return;
    }

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    // Calculate bounding rect
    int16_t left = 0x7fff;
    int16_t top = 0x7fff;
    int16_t right = 0x8000;
    int16_t bottom = 0x8000;
    int16_t *c = coords;
    for (uint16_t index = 0; index < count; index += 2)
    {
        int16_t x = *c++;
        int16_t y = *c++;
        if (x < left) left = x; else if (x > right) right = x;
        if (y < top) top = y; else if (y > bottom) bottom = y;
    }

    void (*draw_line)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, int16_t, pixel_t);

    if (left >= x_min && right <= x_max && top >= y_min && bottom <= y_max)
    {
        // Trivial accept
        draw_line = &backbuffer_draw_line_fast;
    }
    else
    {
        if (left > x_max || right < x_min || top > y_max || bottom < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_line = &backbuffer_draw_line;
    }

    int16_t x0 = *coords++;
    int16_t y0 = *coords++;
    for (uint16_t index = 2; index < count; index += 2)
    {
        int16_t x1 = *coords++;
        int16_t y1 = *coords++;
        draw_line(backbuffer, x0, y0, x1, y1, color);
        x0 = x1;
        y0 = y1;
    }
}

void backbuffer_fill_polygon(backbuffer_pixmap_t* backbuffer, int16_t* coords, uint16_t count, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(coords != nullptr);
    if (count < 4)
    {
        return;
    }

    const uint16_t MAX_POLY_CORNERS = 64;
    if (count > MAX_POLY_CORNERS)
    {
        count = MAX_POLY_CORNERS;
    }
    uint16_t polyCorners = count >> 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    // Calculate bounding rect
    int16_t left = 0x7fff;
    int16_t top = 0x7fff;
    int16_t right = 0x8000;
    int16_t bottom = 0x8000;
    int16_t *c = coords;
    for (uint16_t index = 0; index < count; index += 2)
    {
        int16_t x = *c++;
        int16_t y = *c++;
        if (x < left) left = x; else if (x > right) right = x;
        if (y < top) top = y; else if (y > bottom) bottom = y;
    }

    if (left >= x_min && right <= x_max && top >= y_min && bottom <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (left > x_max || right < x_min || top > y_max || bottom < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (top < y_min) top = y_min;
        if (bottom > y_max) bottom = y_max;
    }

    ++right;
    ++bottom;

    // Public-domain code by Darel Rex Finley, 2007
    int16_t nodeX[MAX_POLY_CORNERS];

    //  Loop through the rows of the pixmap.
    for (int16_t pixelY = top; pixelY < bottom; pixelY++)
    {
        //  Build a list of nodes.
        uint16_t nodes = 0;
        for (uint16_t i = 0, j = polyCorners - 1; i < polyCorners; ++i)
        {
            int16_t polyY_i = coords[(i << 1) + 1];
            int16_t polyY_j = coords[(j << 1) + 1];
            if (polyY_i < pixelY && polyY_j >= pixelY || polyY_j < pixelY && polyY_i >= pixelY)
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
                if (i) --i;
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
                if (nodeX[i] < x_min) nodeX[i] = x_min;
                if (nodeX[i + 1] > x_max) nodeX[i + 1] = x_max;
                backbuffer_draw_line_horizontal_fast(backbuffer, nodeX[i], pixelY, nodeX[i + 1], color);
            }
        }
    }
}

void backbuffer_draw_bitmap(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, backbuffer_bitmap_t* bitmap, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    assert(bitmap != nullptr);
    int16_t bitmap_x0 = bitmap->scissor_x0;
    int16_t bitmap_y0 = bitmap->scissor_y0;
    int16_t bitmap_x1 = bitmap->scissor_x1;
    int16_t bitmap_y1 = bitmap->scissor_y1;

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (x0 < x_min) { bitmap_x0 += x_min - x0; x0 = x_min; } else if (x1 > x_max) { bitmap_x1 -= x1 - x_max; x1 = x_max; }
        if (y0 < y_min) { bitmap_y0 += y_min - y0; y0 = y_min; } else if (y1 > y_max) { bitmap_y1 -= y1 - y_max; y1 = y_max; }

        if (bitmap_x1 < bitmap_x0 || bitmap_y1 < bitmap_y0)
        {
            // Trivial reject
            return;
        }
    }

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(pixel_t) * x0;

    uint16_t src_pitch = bitmap->pitch;
    const uint8_t* src = bitmap->buffer;
    src += src_pitch * bitmap_y0;
    src += bitmap_x0 >> 3;
    uint8_t src_start_block_mask = 1 << (bitmap_x0 & 0x7);

    for(int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        pixel_t* d = (pixel_t*)buffer;
        const uint8_t* s = src;
        uint8_t src_block = *s;
        uint8_t src_block_mask = src_start_block_mask;
        for(int16_t dst_x = x0; dst_x <= x1; ++dst_x, ++d, src_block_mask <<= 1)
        {
            if (src_block_mask == 0)
            {
                src_block = *++s;
                src_block_mask = 1;
            }
            if (src_block & src_block_mask)
            {
                *d = color;
            }
        }
    }
}

void backbuffer_draw_pixmap(backbuffer_pixmap_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h, backbuffer_pixmap_t* pixmap)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);
    assert(backbuffer != pixmap);

    if (w <= 0 || h <= 0)
    {
        return;
    }

    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x + w - 1;
    int16_t y1 = y + h - 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    assert(pixmap != nullptr);
    int16_t pixmap_x0 = pixmap->scissor_x0;
    int16_t pixmap_y0 = pixmap->scissor_y0;
    int16_t pixmap_x1 = pixmap->scissor_x1;
    int16_t pixmap_y1 = pixmap->scissor_y1;

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (x0 < x_min) { pixmap_x0 += x_min - x0; x0 = x_min; } else if (x1 > x_max) { pixmap_x1 -= x1 - x_max; x1 = x_max; }
        if (y0 < y_min) { pixmap_y0 += y_min - y0; y0 = y_min; } else if (y1 > y_max) { pixmap_y1 -= y1 - y_max; y1 = y_max; }

        if (pixmap_x1 < pixmap_x0 || pixmap_y1 < pixmap_y0)
        {
            // Trivial reject
            return;
        }
    }

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(pixel_t) * x0;

    uint16_t src_pitch = pixmap->pitch;
    uint8_t* src = pixmap->buffer;
    src += src_pitch * pixmap_y0;
    src += sizeof(pixel_t) * pixmap_x0;

    uint16_t dx = x1 - x0 + 1;

    for (int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        pixel_t* d = (pixel_t*)buffer;
        pixel_t* s = (pixel_t*)src;
        switch (dx & 7)
        {
        case 0: *d++ = *s++;
        case 7: *d++ = *s++;
        case 6: *d++ = *s++;
        case 5: *d++ = *s++;
        case 4: *d++ = *s++;
        case 3: *d++ = *s++;
        case 2: *d++ = *s++;
        case 1: *d++ = *s++;
        }
        int16_t n = (dx + 7) >> 3;
        while (--n > 0)
        {
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
            *d++ = *s++;
        }
    }
}

static void backbuffer_draw_glyph_concat_bitmaps_fast(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, const glyph_t* const glyph, int16_t glyph_x0, int16_t glyph_y0, const uint8_t* const bitmap_data, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y0;
    buffer += sizeof(pixel_t) * x0;

    assert(bitmap_data != nullptr);
    const uint8_t* src = bitmap_data + glyph->offset;
    uint16_t src_pitch = glyph->width;
    uint16_t src_y_offset = glyph_y0 * src_pitch;

    for(int16_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src_y_offset += src_pitch)
    {
        pixel_t* d = (pixel_t*)buffer;
        uint16_t src_offset = src_y_offset + glyph_x0;
        uint8_t src_block = src[src_offset >> 3];
        uint8_t src_block_mask = 1 << (7 - (src_offset & 0x7));
        for(int16_t dst_x = x0; dst_x <= x1; ++dst_x, ++d, ++src_offset, src_block_mask >>= 1)
        {
            if (src_block_mask == 0)
            {
                src_block = src[src_offset >> 3];
                src_block_mask = 1 << 7;
            }
            if (src_block & src_block_mask)
            {
                *d = color;
            }
        }
    }
}

static void backbuffer_draw_glyph_concat_bitmaps(backbuffer_pixmap_t* backbuffer, int16_t x0, int16_t y0, int16_t x1, int16_t y1, const glyph_t* const glyph, int16_t glyph_x0, int16_t glyph_y0, const uint8_t* const bitmap_data, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        if (x0 < x_min) { glyph_x0 += x_min - x0; x0 = x_min; } else if (x1 > x_max) x1 = x_max;
        if (y0 < y_min) { glyph_y0 += y_min - y0; y0 = y_min; } else if (y1 > y_max) y1 = y_max;
    }

    backbuffer_draw_glyph_concat_bitmaps_fast(backbuffer, x0, y0, x1, y1, glyph, glyph_x0, glyph_y0, bitmap_data, color);
}

void backbuffer_draw_text(backbuffer_pixmap_t* backbuffer, uint16_t length, const char* text, int16_t x, int16_t y, int16_t w, int16_t h, const font_t* const font, pixel_t color)
{
    assert(backbuffer != nullptr);
    assert(!backbuffer->buffer_external);

    assert(font != nullptr);
    assert(font->format == font_concact_bitmaps);

    y -= font->baseline;
    int16_t x0 = x;
    int16_t y0 = y;
    int16_t x1 = x0 + w - 1;
    int16_t y1 = y0 + h - 1;

    int16_t x_min = backbuffer->scissor_x0;
    int16_t y_min = backbuffer->scissor_y0;
    int16_t x_max = backbuffer->scissor_x1;
    int16_t y_max = backbuffer->scissor_y1;

    void (*draw_glyph)(backbuffer_pixmap_t*, int16_t, int16_t, int16_t, int16_t, const glyph_t* const, int16_t, int16_t, const uint8_t* const, pixel_t);

    if (x0 >= x_min && x1 <= x_max && y0 >= y_min && y1 <= y_max)
    {
        // Trivial accept
        draw_glyph = &backbuffer_draw_glyph_concat_bitmaps_fast;
    }
    else
    {
        if (x0 > x_max || x1 < x_min || y0 > y_max || y1 < y_min)
        {
            // Trivial reject
            return;
        }

        // Clip
        draw_glyph = &backbuffer_draw_glyph_concat_bitmaps;
    }

    y += font->baseline;
    int16_t x_start = x0;
    for(uint16_t i = 0; i < length; ++i, ++text)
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
        const glyph_t& glyph = font->glyphs[c - font->first];
        x0 = x + glyph.x_offset;
        y0 = y + glyph.y_offset;
        x1 = x0 + glyph.width - 1;
        y1 = y0 + glyph.height - 1;
        draw_glyph(backbuffer, x0, y0, x1, y1, &glyph, 0, 0, font->data, color);
        x += glyph.x_advance;
    }
}
