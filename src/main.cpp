#include <Arduino.h>
#include "backbuffer.h"
#include "config.h"
#include "fonts/free_mono_12pt_7b.h"
#include "bitmaps/gear.xbm"

static backbuffer_t* backbuffer = nullptr;
static backbuffer_bitmap_t* bitmap = nullptr;

void led_task(void *param);

void setup()
{
    Serial.begin(9600);
    // Serial.begin(115200);
    delay(3000);

    xTaskCreatePinnedToCore(led_task, "led_task", 1024, NULL, 1, NULL, 0);

    pinMode(PIN_BAT_VOLT, ANALOG);

    backbuffer = backbuffer_create(backbuffer_rotation_270);
    backbuffer_clear(backbuffer, pixel_black);
    backbuffer_scissor(backbuffer, 16, 16, backbuffer->width - 1 - 16, backbuffer->height - 1 - 16);

    bitmap = backbuffer_create_bitmap(gear_width, gear_height, (uint8_t*)gear_bits);
}

void loop()
{
    static uint32_t lastMillis = 0;
    uint32_t thisMillis = millis();
    uint32_t deltaMillis = thisMillis - lastMillis;
    lastMillis = thisMillis;

    static float fps = 0.0f;
    if(deltaMillis > 0)
    {
        fps = fps * 0.9f + (1000.0f / deltaMillis) * 0.1f;
    }

    backbuffer_clear(backbuffer, pixel_black);

    static int16_t a = 270;
    float cosa = cosf(a * M_PI / 180.0f);
    float sina = sinf(a * M_PI / 180.0f);
    if (++a == 360) a = 0;

    uint16_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1;
    uint16_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1;

    {
        int16_t gx = 200 * cosa;
        int16_t gy = 100 * sina;

        uint16_t dw = (1 << pixel_size_g) / 4;
        uint16_t dh = (1 << pixel_size_r) / 4;
        uint16_t bw = w / dw;
        uint16_t bh = h / dh;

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
    }

    int16_t cx = backbuffer->scissor_x0 + (w + 1) / 2;
    int16_t cy = backbuffer->scissor_y0 + (h + 1) / 2;

    {
        int16_t dx = 400 * sina;
        int16_t dy = 400 * cosa;
        backbuffer_draw_line(backbuffer, cx - dx, cy - dy, cx + dx, cy + dy, pixel_yellow);
    }

    {
        static String s("Hello World!\nSphinx of\nblack quartz\njudge my vow");
        static int16_t s_width = 0;
        static int16_t s_height = 0;
        if (s_width == 0)
        {
            font_text_bounds(s.length(), s.c_str(), &free_mono_12pt_7b, s_width, s_height);
        }

        int16_t dx = 150 * sina + (s_width + 1) / 2;
        int16_t dy = 150 * cosa + (s_height + 1) / 2;
        backbuffer_draw_text(backbuffer, s.length(), s.c_str(), cx - dx, cy - dy, s_width, s_height, &free_mono_12pt_7b, pixel_magenta);
        backbuffer_draw_rect(backbuffer, cx - dx - 1, cy - dy - free_mono_12pt_7b.baseline - 1, s_width + 2, s_height + 2, pixel_green);
    }

    {
        int16_t dx = 150 * sina - (bitmap->width + 1) / 2;
        int16_t dy = 150 * cosa - (bitmap->height + 1) / 2;
        backbuffer_draw_bitmap(backbuffer, cx + dx, cy + dy, bitmap->width, bitmap->height, bitmap, pixel_white);
    }

    {
        char buffer[4];
        snprintf(buffer, sizeof(buffer), "%2d", (int32_t)(fps + 0.5f));
        static int16_t s_width = 0;
        static int16_t s_height = 0;
        if (s_width == 0)
        {
            font_text_bounds(2, "30", &free_mono_12pt_7b, s_width, s_height);
        }
        backbuffer_draw_text(backbuffer, 2, buffer, backbuffer->scissor_x1 - s_width, backbuffer->scissor_y0 + free_mono_12pt_7b.baseline, s_width, s_height, &free_mono_12pt_7b, pixel_white);
    }

    backbuffer_send(backbuffer);

    const uint32_t FRAME_TIME_CAP_MILLIS = 33;
    // Work out how long everything up till now took in this frame and delay appropriately
    uint32_t frameMillis = millis() - thisMillis;
    if (frameMillis < FRAME_TIME_CAP_MILLIS)
    {
        delay(FRAME_TIME_CAP_MILLIS - frameMillis);
    }
}

void led_task(void *param)
{
    pinMode(PIN_LED, OUTPUT);
    while (1) {
        digitalWrite(PIN_LED, 1);
        delay(20);

        digitalWrite(PIN_LED, 0);
        delay(980);
    }
}
