// The program's start with PlatformIO's Arduino framework, whose own app_main() calls setup() and then
// loop() again and again. They are C++ functions, so they can't be in main.c. ESP-IDF doesn't compile
// this file (CMakeLists.txt).

#include <Arduino.h>

extern "C" bool start(void);
extern "C" void draw_frame(void);

void setup()
{
    // Without a display there is nothing to draw: this ends Arduino's task, so loop() is never called.
    if (!start()) { vTaskDelete(NULL); }
}

void loop()
{
    draw_frame();
}
