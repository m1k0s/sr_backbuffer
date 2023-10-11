#include "WString.h"
#include "backbuffer.h"

static void interpolate_line_XYRGB(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * FIXED_TO_INT32(y0);
    buffer += sizeof(pixel_t) * FIXED_TO_INT32(x0);

    fixed_t* v = i->v;
    for (; x0 <= x1; x0 += FIXED_1, buffer += sizeof(pixel_t), interpolator_step(i))
    {
        fixed_t r = v[0]; if (r < 0) r = 0; else if (r > FIXED_255) r = FIXED_255;
        fixed_t g = v[1]; if (g < 0) g = 0; else if (g > FIXED_255) g = FIXED_255;
        fixed_t b = v[2]; if (b < 0) b = 0; else if (b > FIXED_255) b = FIXED_255;
        *(pixel_t*)buffer = pack_pixel(FIXED_TO_INT32(r), FIXED_TO_INT32(g), FIXED_TO_INT32(b));
    }
}

static inline void TR(fixed_t* v, fixed_t tx, fixed_t ty, fixed_t sina, fixed_t cosa)
{
    fixed_t x = v[0];
    fixed_t y = v[1];
    v[0] = FIXED_MUL(x, cosa) - FIXED_MUL(y, sina) + tx;
    v[1] = FIXED_MUL(x, sina) + FIXED_MUL(y, cosa) + ty;
}

void test_interpolation(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    fixed_t w = INT32_TO_FIXED(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1);
    fixed_t h = INT32_TO_FIXED(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1);

    fixed_t d = w < h ? w : h;
    d /= 3;
    fixed_t d2 = FIXED_MUL(d, FLOAT_TO_FIXED(0.866f));
    fixed_t cx = w - d;
    fixed_t cy = h - d;

    fixed_t v0[] = {  0, -d2, FIXED_255, 0, 0 };
    fixed_t v1[] = {  d,  d2, 0, FIXED_255, 0 };
    fixed_t v2[] = { -d,  d2, 0, 0, FIXED_255 };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);
    TR(v2, cx, cy, sina, cosa);

    backbuffer_interpolate_triangle(backbuffer, sizeof(v0) / sizeof(v0[0]), v0, v1, v2, &interpolate_line_XYRGB, NULL);
}

void test_arcs(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    static fixed_t a_start = 0;
    
    uint16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1) / 2;
    uint16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1) / 2;
    backbuffer_fill_arc(backbuffer, cx, cy, 90, a_start, a_start + INT32_TO_FIXED(30), PIXEL_CYAN);
    backbuffer_draw_arc(backbuffer, cx, cy, 90, a_start - INT32_TO_FIXED(15), a_start + INT32_TO_FIXED(30 + 15), PIXEL_MAGENTA);
    a_start += FIXED_1;
    if (a_start == FIXED_360) a_start = 0;
}

void test_tris(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    fixed_t w = INT32_TO_FIXED(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1);
    fixed_t h = INT32_TO_FIXED(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1);

    fixed_t d = w < h ? w : h;
    d /= 3;
    fixed_t d2 = FIXED_MUL(d, FLOAT_TO_FIXED(0.866f));
    fixed_t cx = w / 2;
    fixed_t cy = h / 2;

    fixed_t v0[] = {  0, -d2 };
    fixed_t v1[] = {  d,  d2 };
    fixed_t v2[] = { -d,  d2 };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);
    TR(v2, cx, cy, sina, cosa);

    backbuffer_fill_triangle(backbuffer,
        FIXED_TO_INT32(v0[0]), FIXED_TO_INT32(v0[1]),
        FIXED_TO_INT32(v1[0]), FIXED_TO_INT32(v1[1]),
        FIXED_TO_INT32(v2[0]), FIXED_TO_INT32(v2[1]),
        PIXEL_BLUE);

    // const uint16_t NUM_TRIS = 100;
    // static pixel_t cols[NUM_TRIS];
    // static bool first_time = true;
    // if (first_time)
    // {
    //     first_time = false;
    //     for (int i = 0; i < NUM_TRIS; ++i)
    //     {
    //         cols[i] = pack_pixel(rand() % 256, rand() % 256, rand() % 256);
    //     }
    // }

    // v0[0] -= w / 2 - d;
    // v1[0] -= w / 2 - d;
    // v2[0] -= w / 2 - d;
    // for (int i = 0; i < NUM_TRIS; ++i)
    // {
    //     v0[0] += INT32_TO_FIXED(4);
    //     v1[0] += INT32_TO_FIXED(4);
    //     v2[0] += INT32_TO_FIXED(4);
    //     backbuffer_fill_triangle(backbuffer,
    //         FIXED_TO_INT32(v0[0]), FIXED_TO_INT32(v0[1]),
    //         FIXED_TO_INT32(v1[0]), FIXED_TO_INT32(v1[1]),
    //         FIXED_TO_INT32(v2[0]), FIXED_TO_INT32(v2[1]),
    //         cols[i]);
    // }
}

void test_shapes(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    uint16_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    uint16_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;

    uint16_t dw = (1 << pixel_size_g) / 8;
    uint16_t dh = (1 << pixel_size_r) / 8;

    if (w < h) { uint16_t tmp = dh; dh = dw; dw = tmp; }

    uint16_t bw = w / dw;
    uint16_t bh = h / dh;

    int16_t gx = FIXED_TO_INT32(w * cosa) * 2 / 5;
    int16_t gy = FIXED_TO_INT32(h * sina) * 2 / 5;

    for (int by = 0; by < dh; ++by)
    {
        int r = 255 * by / dh;

        for (int bx = 0; bx < dw; ++bx)
        {
            int g = 255 * bx / dw;
            int16_t x = bx * bw + gx;
            int16_t y = by * bh + gy;
            pixel_t color = w < h ? pack_pixel(g, r, 0) : pack_pixel(r, g, 0);
            int16_t index = (by + (bx & 7)) & 7;
            switch(index)
            {
                case 0:
                case 1: {
                    ((index & 1) ? backbuffer_fill_rect : backbuffer_draw_rect)(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 2:
                case 3: {
                    ((index & 1) ? backbuffer_fill_circle : backbuffer_draw_circle)(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 4:
                case 5: {
                    ((index & 1) ? backbuffer_fill_triangle : backbuffer_draw_triangle)(backbuffer, x, y, x + bw - 2, y, x + bw - 2, y + bh - 2, color);
                } break;
                case 6:
                case 7: {
                    int16_t coords[] = {
                        (int16_t)(x + bw *  8 / 16), (int16_t)(y + bh *  0 / 16),
                        (int16_t)(x + bw * 13 / 16), (int16_t)(y + bh * 16 / 16),
                        (int16_t)(x + bw *  0 / 16), (int16_t)(y + bh *  6 / 16),
                        (int16_t)(x + bw * 16 / 16), (int16_t)(y + bh *  6 / 16),
                        (int16_t)(x + bw *  3 / 16), (int16_t)(y + bh * 16 / 16),
                        (int16_t)(x + bw *  8 / 16), (int16_t)(y + bh *  0 / 16),
                    };
                    ((index & 1) ? backbuffer_fill_polygon : backbuffer_draw_polygon)(backbuffer, coords, 12, color);
                } break;
            }
        }
    }

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = FIXED_TO_INT32(FIXED_MUL(400, sina));
    int16_t dy = FIXED_TO_INT32(FIXED_MUL(400, cosa));
    backbuffer_draw_line(backbuffer, cx - dx, cy - dy, cx + dx, cy + dy, PIXEL_YELLOW);
}

void test_text(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa, const font_t* const font)
{
    static String s("Hello World!\nSphinx of\nblack quartz\njudge my vow");
    static uint16_t s_width = 0;
    static uint16_t s_height = 0;
    if (s_width == 0)
    {
        font_text_bounds(font, s.length(), s.c_str(), &s_width, &s_height);
    }

    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, s_width, s_height, font, PIXEL_MAGENTA);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, s_width, s_height, font, PIXEL_MAGENTA);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = FIXED_TO_INT32(150 * sina) + (s_width + 1) / 2;
    int16_t dy = FIXED_TO_INT32(150 * cosa) + (s_height + 1) / 2;
    backbuffer_draw_text(backbuffer, s.length(), s.c_str(), cx - dx, cy - dy, s_width, s_height, font, PIXEL_MAGENTA);
    backbuffer_draw_rect(backbuffer, cx - dx - 1, cy - dy - font->baseline - 1, s_width + 2, s_height + 2, PIXEL_GREEN);
}

void test_bitmap(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa, backbuffer_t* bitmap)
{
    int16_t w = bitmap->width;
    int16_t h = bitmap->height;
    int16_t w2 = w / 2;
    int16_t h2 = h / 2;
    int16_t x = w2 + FIXED_TO_INT32(w2 * cosa);
    int16_t y = h2 + FIXED_TO_INT32(h2 * sina);
    backbuffer_scissor(bitmap, x, y, w - x, h - y);

    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, w, h, bitmap, PIXEL_WHITE);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, w, h, bitmap, PIXEL_WHITE);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = FIXED_TO_INT32(50 * sina) - w / 2;
    int16_t dy = FIXED_TO_INT32(50 * cosa) - h / 2;
    backbuffer_draw_bitmap(backbuffer, cx + dx, cy + dy, w, h, bitmap, PIXEL_WHITE);
}

void test_pixmap(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa, backbuffer_t* pixmap)
{
    int16_t w = pixmap->width;
    int16_t h = pixmap->height;
    int16_t w2 = w / 2;
    int16_t h2 = h / 2;
    int16_t x = w2 + FIXED_TO_INT32(w2 * cosa);
    int16_t y = h2 + FIXED_TO_INT32(h2 * sina);
    backbuffer_scissor(pixmap, x, y, w - x, h - y);

    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, w, h, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, w, h, pixmap);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = FIXED_TO_INT32(130 * sina) - w / 2;
    int16_t dy = FIXED_TO_INT32(130 * cosa) - h / 2;
    backbuffer_draw_pixmap(backbuffer, cx + dx, cy + dy, w, h, pixmap);
}
