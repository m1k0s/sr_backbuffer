#include <Arduino.h>
#include "backbuffer.h"
#include "config.h"
#include "fonts/free_mono_12pt_7b.h"
#include "bitmaps/gear.xbm"
#include "tests.h"

const backbuffer_rotation_t backbuffer_rotation = backbuffer_rotation_90;
static backbuffer_t* backbuffer = nullptr;
static backbuffer_bitmap_t* bitmap = nullptr;
static backbuffer_pixmap_t* pixmap = nullptr;
static float cosa = 1.0f;
static float sina = 0.0f;

void led_task(void *param);
void angle_task(void *param);

void setup()
{
    Serial.begin(115200);
    delay(3000);

    xTaskCreatePinnedToCore(led_task, "led_task", 1024, NULL, 1, NULL, 0);
    xTaskCreatePinnedToCore(angle_task, "angle_task", 1024, (void*)backbuffer_rotation, 1, NULL, 0);

    pinMode(PIN_BAT_VOLT, ANALOG);

    backbuffer = backbuffer_create(backbuffer_rotation);
    backbuffer_clear(backbuffer, pixel_black);
    backbuffer_scissor(backbuffer, 16, 16, backbuffer->width - 1 - 16, backbuffer->height - 1 - 16);

    bitmap = backbuffer_create_bitmap(gear_width, gear_height, (uint8_t*)gear_bits);

    pixmap = backbuffer_create_pixmap(gear_width + 4, gear_height + 4);
    backbuffer_clear(pixmap, pixel_cyan);
    backbuffer_draw_bitmap(pixmap, 2, 2, bitmap->width, bitmap->height, bitmap, pixel_magenta);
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

    test_shapes(backbuffer, sina, cosa);
    test_text(backbuffer, sina, cosa, &free_mono_12pt_7b);
    test_bitmap(backbuffer, sina, cosa, bitmap);
    test_pixmap(backbuffer, sina, cosa, pixmap);
    test_tris(backbuffer, sina, cosa);
    test_arcs(backbuffer, sina, cosa);

    {
        char buffer[4];
        snprintf(buffer, sizeof(buffer), "%2d", (int32_t)(fps + 0.5f));
        static int16_t s_width = 0;
        static int16_t s_height = 0;
        if (s_width == 0)
        {
            font_text_bounds(&free_mono_12pt_7b, 2, "30", s_width, s_height);
        }
        backbuffer_draw_text(backbuffer, 2, buffer, backbuffer->scissor_x1 - s_width, backbuffer->scissor_y0 + free_mono_12pt_7b.baseline, s_width, s_height, &free_mono_12pt_7b, pixel_white);
    }

    backbuffer_send(backbuffer);

    // Work out how long everything up till now took in this frame and delay appropriately
    uint32_t frameMillis = millis() - thisMillis;
    const uint32_t FRAME_TIME_CAP_MILLIS = 33;
    delay(FRAME_TIME_CAP_MILLIS > frameMillis ? FRAME_TIME_CAP_MILLIS - frameMillis : 1);
}

void led_task(void *param)
{
    pinMode(PIN_LED, OUTPUT);
    for (;;)
    {
        digitalWrite(PIN_LED, 1);
        delay(20);

        digitalWrite(PIN_LED, 0);
        delay(980);
    }
}

void angle_task(void *param)
{
    fixed_t a = INT32_TO_FIXED((int32_t)param);
    for (;;)
    {
        uint32_t startMillis = millis();

        maths_trig(a, sina, cosa);
        a += FIXED_1;
        if (a == FIXED_360) a = 0;

        // Work out how long everything up till now took in this frame and delay appropriately
        const uint32_t FRAME_TIME_CAP_MILLIS = 17;
        uint32_t elapsedMillis = millis() - startMillis;
        delay(FRAME_TIME_CAP_MILLIS > elapsedMillis ? FRAME_TIME_CAP_MILLIS - elapsedMillis : 1);
    }
}
