#include <Arduino.h>
#include <stdlib.h>
#include "lcd_display.h"
#include "app.h"
#include "platform.h"
#include "config.h"

/* Arduino entry points and ESP32 platform layer for an app (app.h; src/app.cpp is the test
 * app). The display is the board's panel (lcd_display_create), which takes only the app's
 * rotation and allocator from its configuration. */

uint32_t platform_millis(void)
{
    return millis();
}

uint32_t platform_micros(void)
{
    return micros();
}

uint64_t platform_micros64(void)
{
    return (uint64_t)esp_timer_get_time();
}

void platform_log(const char* text)
{
    Serial.print(text);
}

// The worker platform_run_parallel runs jobs on besides the calling thread: a task on the
// other core, started on the first call (so its stack comes out of internal RAM after the
// frame buffer has). It waits on start, takes job indices from next until none are left,
// then gives done. The semaphores order the job's fields before the worker reads them and
// the worker's writes before platform_run_parallel returns.
static struct
{
    TaskHandle_t worker;
    SemaphoreHandle_t start;
    SemaphoreHandle_t done;
    sr_job_t job;
    void* data;
    uint32_t count;
    uint32_t next;
} pool;

static void pool_work(void)
{
    for (;;)
    {
        const uint32_t index = __atomic_fetch_add(&pool.next, 1u, __ATOMIC_RELAXED);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
}

static void pool_worker(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        xSemaphoreTake(pool.start, portMAX_DELAY);
        pool_work();
        xSemaphoreGive(pool.done);
    }
}

static bool pool_start(void)
{
    if (pool.worker != NULL) { return true; }
    if (portNUM_PROCESSORS < 2) { return false; }
    if (pool.start == NULL) { pool.start = xSemaphoreCreateBinary(); }
    if (pool.done == NULL) { pool.done = xSemaphoreCreateBinary(); }
    if (pool.start == NULL || pool.done == NULL) { return false; }
    // On the core the app's loop isn't on, at its priority. The deepest drawing path needs
    // about 3 KB of stack.
    const BaseType_t core = xPortGetCoreID() == 0 ? 1 : 0;
    return xTaskCreatePinnedToCore(&pool_worker, "sr_worker", 8192, NULL, uxTaskPriorityGet(NULL), &pool.worker, core) == pdPASS;
}

uint32_t platform_thread_count(void)
{
    return portNUM_PROCESSORS < 2 ? 1 : 2;
}

void platform_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    pool.job = job;
    pool.data = data;
    pool.count = count;
    __atomic_store_n(&pool.next, 0u, __ATOMIC_RELAXED);
    const bool woken = count > 1 && pool_start();
    if (woken) { xSemaphoreGive(pool.start); }
    pool_work();
    if (woken) { xSemaphoreTake(pool.done, portMAX_DELAY); }
}

// The panel's display (setup), for platform_screen.
static sr_display_t* panel_display = NULL;

void platform_screen(platform_screen_t* screen)
{
    assert(screen != NULL);
    screen->scale = 1.0f;
    screen->inset_left = PANEL_SAFE_INSET;
    screen->inset_top = PANEL_SAFE_INSET;
    screen->inset_right = PANEL_SAFE_INSET;
    screen->inset_bottom = PANEL_SAFE_INSET;
    screen->rotation = panel_display != NULL ? panel_display->rotation : sr_display_rotation_0;
}

// A board can't end itself.
void platform_quit(void)
{
}

void platform_clipboard_set(const char* text, uint32_t length)
{
    SR_UNUSED(text);
    SR_UNUSED(length);
}

const char* platform_clipboard_get(uint32_t* length)
{
    assert(length != NULL);
    *length = 0;
    return NULL;
}

// The display's allocator unless the app gives one.
static void* default_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void default_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

void setup()
{
    pinMode(PIN_BUTTON_1, INPUT_PULLUP);
    pinMode(PIN_BUTTON_2, INPUT_PULLUP);

    // For platform_log (the USB serial port). Add a delay to catch the first lines.
    Serial.begin(115200);
    // delay(3000);

    app_config_t config;
    config.title = "";
    config.width = 0;                   // the panel's
    config.height = 0;
    config.rotation = sr_display_rotation_0;
    config.band_rows = 0;               // LCD_BAND_ROWS
    config.pixel_size = 1;
    config.resize = APP_RESIZE_FIXED;
    config.vsync = true;
    config.allocator = { { NULL }, &default_allocate, &default_free };
    app_configure(&config);

    sr_display_t* display = lcd_display_create(config.rotation, config.allocator);
    assert(display != NULL);
    panel_display = display;
    app_init(display);
}

// The buttons, as key events when they change (APP_KEY_BUTTON_1 on): pressed is low.
static void poll_buttons(void)
{
    static const uint8_t pins[] = { PIN_BUTTON_1, PIN_BUTTON_2 };
    static bool down[sizeof(pins)];
    for (uint32_t i = 0; i < sizeof(pins); ++i)
    {
        const bool now = digitalRead(pins[i]) == LOW;
        if (now != down[i])
        {
            down[i] = now;
            app_event_t event;
            event.key.type = now ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP;
            event.key.key = (app_key_t)(APP_KEY_BUTTON_1 + i);
            event.key.repeat = false;
            app_event(&event);
        }
    }
}

void loop()
{
    poll_buttons();
    app_frame();
}
