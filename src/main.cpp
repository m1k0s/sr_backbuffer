#include <Arduino.h>
#include "rm67162_display.h"
#include "backbuffer.h"
#include "config.h"
#include "free_mono_12pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "tests_3d.h"

const display_rotation_t display_rotation = display_rotation_90;
static display_t* display = nullptr;
static backbuffer_t* backbuffer = nullptr;
static backbuffer_t* bitmap = nullptr;
static backbuffer_t* pixmap = nullptr;
static fixed_t cosa = 1.0f;
static fixed_t sina = 0.0f;

void led_task(void *param);
void angle_task(void *param);

static void button_init()
{
    pinMode(PIN_BUTTON_1, INPUT_PULLUP);
    pinMode(PIN_BUTTON_2, INPUT_PULLUP);
}

void setup()
{
    // Serial.begin(115200);
    // delay(3000);

    xTaskCreatePinnedToCore(led_task, "led_task", 1024, NULL, 1, NULL, 0);
    xTaskCreatePinnedToCore(angle_task, "angle_task", 1024, (void*)display_rotation, 1, NULL, 0);
    button_init();

    display = rm67162_display_create(display_rotation);
    assert(display != NULL);
    backbuffer = display->backbuffer;

    backbuffer_clear(backbuffer, PIXEL_BLACK);
    backbuffer_scissor(backbuffer, 16, 16, backbuffer->width - 1 - 16, backbuffer->height - 1 - 16);

    bitmap = backbuffer_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits);

    pixmap = backbuffer_pixmap_create(gear_width + 4, gear_height + 4, NULL);
    backbuffer_clear(pixmap, PIXEL_CYAN);
    backbuffer_draw_bitmap(pixmap, 2, 2, bitmap->width, bitmap->height, bitmap, PIXEL_MAGENTA);
}

void loop()
{
    static uint32_t lastMillis = millis();
    uint32_t thisMillis = millis();
    uint32_t deltaMillis = thisMillis - lastMillis;
    lastMillis = thisMillis;

    static float fps = 0.0f;
    if(deltaMillis > 0)
    {
        fps = fps * 0.9f + (1000.0f / deltaMillis) * 0.1f;
    }

    backbuffer_clear(backbuffer, PIXEL_BLACK);

    test_shapes(backbuffer, sina, cosa);
    test_text(backbuffer, sina, cosa, &free_mono_12pt_7b);
    test_bitmap(backbuffer, sina, cosa, bitmap);
    test_pixmap(backbuffer, sina, cosa, pixmap);
    test_tris(backbuffer, sina, cosa);
    test_arcs(backbuffer, sina, cosa);
    test_interpolation(backbuffer, sina, cosa);
    test_cube(backbuffer, sina, cosa);

    {
        char buffer[5];
        snprintf(buffer, sizeof(buffer), "%4d", (int32_t)(fps + 0.5f));
        static uint16_t s_width = 0;
        static uint16_t s_height = 0;
        if (s_width == 0)
        {
            font_text_bounds(&free_mono_12pt_7b, 4, buffer, &s_width, &s_height);
        }
        backbuffer_draw_text(backbuffer, 4, buffer, backbuffer->scissor_x1 - s_width, backbuffer->scissor_y0 + free_mono_12pt_7b.baseline, s_width, s_height, &free_mono_12pt_7b, PIXEL_YELLOW);
    }

    display_present(display);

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
    bool auto_rotate = true;

    enum toggle_state_t {
        toggle_state_none,
        toggle_state_pressed,
        toggle_state_released
    };
    toggle_state_t toggle_state = toggle_state_none;

    for (;;)
    {
        uint32_t startMillis = millis();

        bool button1 = digitalRead(PIN_BUTTON_1) == LOW;
        bool button2 = digitalRead(PIN_BUTTON_2) == LOW;

        switch (toggle_state)
        {
        case toggle_state_none:
            if (button1 && button2)
            {
                toggle_state = toggle_state_pressed;
            }
            break;
        case toggle_state_pressed:
            if (button1 && button2)
            {
                // While both buttons are down do nothing
            }
            else
            {
                toggle_state = toggle_state_released;
            }
            break;
        case toggle_state_released:
            auto_rotate = !auto_rotate;
            toggle_state = toggle_state_none;
            break;
        }

        if (auto_rotate)
        {
            a += FIXED_1;
        }
        else
        {
            if (button1) a += FIXED_1;
            if (button2) a -= FIXED_1;
        }

        a = a % FIXED_360;
        if (a < 0) a += FIXED_360;

        maths_trig(a, &sina, &cosa);

        // Work out how long everything up till now took in this frame and delay appropriately
        const uint32_t FRAME_TIME_CAP_MILLIS = 17;
        uint32_t elapsedMillis = millis() - startMillis;
        delay(FRAME_TIME_CAP_MILLIS > elapsedMillis ? FRAME_TIME_CAP_MILLIS - elapsedMillis : 1);
    }
}
