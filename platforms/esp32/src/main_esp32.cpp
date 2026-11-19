#include <Arduino.h>
#include "lcd_display.h"
#include "platform.h"
#include "config.h"

/* Arduino entry points and ESP32 platform layer for the test app (src/app.cpp). */

void platform_init(void)
{
    pinMode(PIN_BUTTON_1, INPUT_PULLUP);
    pinMode(PIN_BUTTON_2, INPUT_PULLUP);

    // For platform_log (the USB serial port). Add a delay to catch the first lines.
    Serial.begin(115200);
    // delay(3000);
}

sr_display_t* platform_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator)
{
    return lcd_display_create(rotation, allocator);
}

uint32_t platform_millis(void)
{
    return millis();
}

uint32_t platform_micros(void)
{
    return micros();
}

void platform_log(const char* text)
{
    Serial.print(text);
}

bool platform_button_pressed(uint8_t button)
{
    assert(button < PLATFORM_BUTTON_COUNT);

    switch (button)
    {
    case 0:
        return digitalRead(PIN_BUTTON_1) == LOW;
    case 1:
        return digitalRead(PIN_BUTTON_2) == LOW;
    default:
        return false;
    }
}

void setup()
{
    app_setup();
}

void loop()
{
    app_loop();
}
