#include "WString.h"
#include "backbuffer.h"

void test_shapes(backbuffer_pixmap_t* backbuffer, float sina, float cosa)
{
    uint16_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    uint16_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;

    uint16_t dw = (1 << pixel_size_g) / 4;
    uint16_t dh = (1 << pixel_size_r) / 4;
    uint16_t bw = w / dw;
    uint16_t bh = h / dh;

    int16_t gx = 200 * cosa;
    int16_t gy = 100 * sina;

    for (int by = 0; by < dh; ++by)
    {
        int r = 255 * by / dh;

        for (int bx = 0; bx < dw; ++bx)
        {
            int g = 255 * bx / dw;
            int16_t x = bx * bw + gx;
            int16_t y = by * bh + gy;
            pixel_t color = pack_pixel(r, g, 0);
            switch(((by + (bx & 7)) & 7))
            {
                case 0: {
                    backbuffer_draw_rect(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 1: {
                    backbuffer_fill_rect(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 2: {
                    backbuffer_draw_circle(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 3: {
                    backbuffer_fill_circle(backbuffer, x, y, bw - 2, bh - 2, color);
                } break;
                case 4: {
                    backbuffer_draw_triangle(backbuffer, x, y, x + bw - 2, y + bh - 2, x + bw - 2, y, color);
                } break;
                case 5: {
                    backbuffer_fill_triangle(backbuffer, x, y, x + bw - 2, y + bh - 2, x + bw - 2, y, color);
                } break;
                case 6: {
                    int16_t coords[] = {
                        x + bw * 8 / 16, y + bh * 0 / 16,
                        x + bw * 13 / 16, y + bh * 16 / 16,
                        x + bw * 0 / 16, y + bh * 6 / 16,
                        x + bw * 16 / 16, y + bh * 6 / 16,
                        x + bw * 3 / 16, y + bh * 16 / 16,
                        x + bw * 8 / 16, y + bh * 0 / 16,
                    };
                    backbuffer_draw_polygon(backbuffer, coords, 12, color);
                } break;
                case 7: {
                    int16_t coords[] = {
                        x + bw * 8 / 16, y + bh * 0 / 16,
                        x + bw * 13 / 16, y + bh * 16 / 16,
                        x + bw * 0 / 16, y + bh * 6 / 16,
                        x + bw * 16 / 16, y + bh * 6 / 16,
                        x + bw * 3 / 16, y + bh * 16 / 16,
                        x + bw * 8 / 16, y + bh * 0 / 16,
                    };
                    backbuffer_fill_polygon(backbuffer, coords, 12, color);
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

    int16_t cx = (backbuffer->scissor_x0 + backbuffer->scissor_x1 + 1) / 2;
    int16_t cy = (backbuffer->scissor_y0 + backbuffer->scissor_y1 + 1) / 2;
    int16_t dx = 150 * sina - (pixmap->width + 1) / 2;
    int16_t dy = 150 * cosa - (pixmap->height + 1) / 2;
    backbuffer_draw_pixmap(backbuffer, cx + dx, cy + dy, pixmap->width, pixmap->height, pixmap);
}
