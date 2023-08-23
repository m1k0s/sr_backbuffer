#include <Arduino.h>
#include "backbuffer.h"
#include "config.h"

static backbuffer_t* backbuffer = nullptr;

void led_task(void *param);

void setup()
{
    Serial.begin(9600);
    // Serial.begin(115200);
    delay(3000);

    xTaskCreatePinnedToCore(led_task, "led_task", 1024, NULL, 1, NULL, 0);

    pinMode(PIN_BAT_VOLT, ANALOG);

    backbuffer = backbuffer_create(backbuffer_rotation_270);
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

    uint16_t w = backbuffer->width;
    uint16_t h = backbuffer->height;
    uint16_t dw = (1 << pixel_size_g);
    uint16_t dh = (1 << pixel_size_r);
    uint16_t bw = w / dw;
    uint16_t bh = h / dh;

    for (int by = 0; by < dh; ++by)
    {
        int r = 255 * by / dh;

        for (int bx = 0; bx < dw; ++bx)
        {
            int g = 255 * bx / dw;
            backbuffer_fill_rect(backbuffer, bx * bw, by * bh, bw - 1, bh - 1, make_pixel(r, g, 0));
        }
    }

    static int x = 0;
    static int y = 0;
    static int horiz = 1;
    if (horiz)
    {
        backbuffer_draw_line(backbuffer, x, 0, w - 1 - x, h - 1, pixel_yellow);
        x += 10;
        if (x >= w) { x = 0; horiz = 0; }
    }
    else
    {
        backbuffer_draw_line(backbuffer, 0, h - 1 - y, w - 1, y, pixel_yellow);
        y += 10;
        if (y >= h) { y = 0; horiz = 1; }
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
