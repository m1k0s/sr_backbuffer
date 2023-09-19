#include "WString.h"
#include "backbuffer.h"

void interpolate_line_XYRGB(backbuffer_pixmap_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t& i, void* data)
{
    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * FIXED_TO_INT32(y0);
    buffer += sizeof(pixel_t) * FIXED_TO_INT32(x0);

    for (; x0 <= x1; x0 += FIXED_1, buffer += sizeof(pixel_t), i.step())
    {
        *(pixel_t*)buffer = pack_pixel_fixed(i.v[0], i.v[1], i.v[2]);
    }
}

static inline void TR(fixed_t* v, fixed_t tx, fixed_t ty, fixed_t sina, fixed_t cosa)
{
    fixed_t x = v[0];
    fixed_t y = v[1];
    v[0] = FIXED_MUL(x, cosa) - FIXED_MUL(y, sina) + tx;
    v[1] = FIXED_MUL(x, sina) + FIXED_MUL(y, cosa) + ty;
}

void test_interpolation(backbuffer_pixmap_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    int16_t x = backbuffer->scissor_x0;
    int16_t y = backbuffer->scissor_y0;
    fixed_t w = INT32_TO_FIXED(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1);
    fixed_t h = INT32_TO_FIXED(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1);

    fixed_t d = w < h ? w : h;
    d /= 3;
    fixed_t d2 = FIXED_MUL(d, FLOAT_TO_FIXED(0.866f));
    fixed_t cx = w - d;
    fixed_t cy = h - d;

    fixed_t v0[] = {  0, -d2, FIXED_1, 0, 0 };
    fixed_t v1[] = {  d,  d2, 0, FIXED_1, 0 };
    fixed_t v2[] = { -d,  d2, 0, 0, FIXED_1 };

    TR(v0, cx, cy, sina, cosa);
    TR(v1, cx, cy, sina, cosa);
    TR(v2, cx, cy, sina, cosa);

    backbuffer_interpolate_triangle(backbuffer, sizeof(v0) / sizeof(v0[0]), v0, v1, v2, &interpolate_line_XYRGB, nullptr);
}

void test_arcs(backbuffer_pixmap_t* backbuffer, float sina, float cosa)
{
    static fixed_t a_start = 0;
    
    uint16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1) / 2;
    uint16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1) / 2;
    backbuffer_fill_arc(backbuffer, cx, cy, 90, a_start, a_start + INT32_TO_FIXED(30), pixel_cyan);
    backbuffer_draw_arc(backbuffer, cx, cy, 90, a_start - INT32_TO_FIXED(15), a_start + INT32_TO_FIXED(30 + 15), pixel_magenta);
    a_start += FIXED_1;
    if (a_start == FIXED_360) a_start = 0;
}

void test_tris(backbuffer_pixmap_t* backbuffer, float sina, float cosa)
{
    int16_t x = backbuffer->scissor_x0;
    int16_t y = backbuffer->scissor_y0;
    uint16_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    uint16_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;

    int16_t cx = w / 2;
    int16_t cy = h / 2;
    int16_t d = (w < h ? w : h) / 3;

    int16_t x0 = 0;
    int16_t y0 = -d * .866f;
    int16_t x1 = d;
    int16_t y1 = d * .866f;
    int16_t x2 = -d;
    int16_t y2 = d * .866f;

    backbuffer_fill_triangle(backbuffer,
        cx + x0 * cosa - y0 * sina, cy + x0 * sina + y0 * cosa,
        cx + x1 * cosa - y1 * sina, cy + x1 * sina + y1 * cosa,
        cx + x2 * cosa - y2 * sina, cy + x2 * sina + y2 * cosa,
        pixel_blue);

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

    // cx -= w / 2 - d;
    // for (int i = 0; i < NUM_TRIS; ++i)
    // {
    //     cx += 4;
    //     backbuffer_fill_triangle(backbuffer, cx + x0, cy + y0, cx + x1, cy + y1, cx + x2, cy + y2, cols[i]);
    // }
}

void test_shapes(backbuffer_pixmap_t* backbuffer, float sina, float cosa)
{
    uint16_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    uint16_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;

    uint16_t dw = (1 << pixel_size_g) / 8;
    uint16_t dh = (1 << pixel_size_r) / 8;

    if (w < h) { uint16_t tmp = dh; dh = dw; dw = tmp; }

    uint16_t bw = w / dw;
    uint16_t bh = h / dh;

    int16_t gx = 0.4f * w * cosa;
    int16_t gy = 0.4f * h * sina;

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
    int16_t dx = 400 * sina;
    int16_t dy = 400 * cosa;
    backbuffer_draw_line(backbuffer, cx - dx, cy - dy, cx + dx, cy + dy, pixel_yellow);
}

void test_text(backbuffer_pixmap_t* backbuffer, float sina, float cosa, const font_t* const font)
{
    static String s("Hello World!\nSphinx of\nblack quartz\njudge my vow");
    static int16_t s_width = 0;
    static int16_t s_height = 0;
    if (s_width == 0)
    {
        font_text_bounds(font, s.length(), s.c_str(), s_width, s_height);
    }

    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, s_width, s_height, font, pixel_magenta);
    // backbuffer_draw_text(backbuffer, s.length(), s.c_str(), backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, s_width, s_height, font, pixel_magenta);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = 150 * sina + (s_width + 1) / 2;
    int16_t dy = 150 * cosa + (s_height + 1) / 2;
    backbuffer_draw_text(backbuffer, s.length(), s.c_str(), cx - dx, cy - dy, s_width, s_height, font, pixel_magenta);
    backbuffer_draw_rect(backbuffer, cx - dx - 1, cy - dy - font->baseline - 1, s_width + 2, s_height + 2, pixel_green);
}

void test_bitmap(backbuffer_pixmap_t* backbuffer, float sina, float cosa, backbuffer_bitmap_t* bitmap)
{
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, bitmap->width, bitmap->height, bitmap, pixel_white);
    // backbuffer_draw_bitmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, bitmap->width, bitmap->height, bitmap, pixel_white);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = 50 * sina - (bitmap->width + 1) / 2;
    int16_t dy = 50 * cosa - (bitmap->height + 1) / 2;
    backbuffer_draw_bitmap(backbuffer, cx + dx, cy + dy, bitmap->width, bitmap->height, bitmap, pixel_white);
}

void test_pixmap(backbuffer_pixmap_t* backbuffer, float sina, float cosa, backbuffer_pixmap_t* pixmap)
{
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 0, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 0, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 0, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 105, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 105, backbuffer->scissor_y0 + 105, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 210, backbuffer->scissor_y0 + 105, pixmap->width, pixmap->height, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 315, backbuffer->scissor_y0 + 105, pixmap->width, pixmap->height, pixmap);

    int16_t w2 = pixmap->width / 2;
    int16_t x = w2 + w2 * cosa;
    int16_t h2 = pixmap->width / 2;
    int16_t y = h2 + h2 * sina;
    backbuffer_scissor(pixmap, x, y, pixmap->width - x, pixmap->height - y);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 0, 150, 80, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 155, backbuffer->scissor_y0 + 0, 150, 80, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 310, backbuffer->scissor_y0 + 0, 150, 80, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 465, backbuffer->scissor_y0 + 0, 150, 80, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 0, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 75, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 150, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 225, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 300, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 375, backbuffer->scissor_y0 + 85, 70, 130, pixmap);
    // backbuffer_draw_pixmap(backbuffer, backbuffer->scissor_x0 + 450, backbuffer->scissor_y0 + 85, 70, 130, pixmap);

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    uint16_t w = pixmap->width * 3 / 2;
    uint16_t h = pixmap->height * 2 / 3;
    int16_t dx = 130 * sina - w / 2;
    int16_t dy = 130 * cosa - h / 2;
    backbuffer_draw_pixmap(backbuffer, cx + dx, cy + dy, w, h, pixmap);
}
