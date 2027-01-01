// The program's start with PlatformIO's Arduino framework, whose own app_main() adds PSRAM to the heap and
// then calls setup() and loop(). They are C++ functions, so they can't be in main.c. ESP-IDF doesn't
// compile this file (CMakeLists.txt).

#include <Arduino.h>

extern "C" void start_drawing(void);

void setup()
{
    start_drawing();
}

void loop()
{
    vTaskDelete(NULL);
}
