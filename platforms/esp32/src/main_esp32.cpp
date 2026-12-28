#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <driver/gpio.h>
#include <driver/usb_serial_jtag.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <heap_memory_layout.h>
#include <soc/rtc.h>
#include "lcd_display.h"
#include "lcd.h"
#include "app.h"
#include "platform.h"
#include "config.h"
#include "files_esp32.h"
#if HAS_TOUCH
#include "touch.h"
#endif
#if HAS_IMU
#include "imu.h"
#endif
#if HAS_POWER
#include "power.h"
#endif

/* The ESP32 platform layer for an app (app.h; apps/demo/app.c is the test app), on ESP-IDF's
 * APIs alone: esp32_start starts it and esp32_frame runs a frame, called by Arduino's setup and
 * loop under PlatformIO's Arduino framework, or by app_main on plain ESP-IDF. The display is the
 * board's panel (lcd_display_create), which takes only the app's rotation, whether it turns and
 * its allocator from its configuration. With the app's vsync, each frame waits for its time,
 * VSYNC_FPS a second (refresh_wait). Input is the board's buttons and, with a TOUCH_* driver
 * (lib/touch), its touch screen; with an IMU_* driver (lib/imu), its motion sensor is read in
 * platform_motion, and with a POWER_* driver (lib/power), its battery in platform_power. Files
 * are files_esp32.cpp's. */

// 1 to print the loop task's and the worker's stack use (their high-water marks) on the USB
// serial port every 2 seconds, as "stack: loop used N of N bytes, worker used N of N bytes". It
// can also be set from the build flags (tools/board.py ENV --flags "-DREPORT_STACK=1" --grep
// '^stack:').
#ifndef REPORT_STACK
#define REPORT_STACK 0
#endif

// 1 to print the frame rate over the last 2 seconds (app_frame calls a second) on the USB serial
// port every 2 seconds, as "fps: N.N", for any app. It can also be set from the build flags
// (tools/board.py ENV --fps --app APP, which also turns vsync off).
#ifndef REPORT_FPS
#define REPORT_FPS 0
#endif

// Milliseconds the app's clock (platform_millis and the rest) moves on with each app_frame, from 1
// to 1000, however long the frame takes: every build of an app that plays itself then draws the
// same frames, so that their times compare (tools/board.py ENV --fps --step MS). REPORT_FPS then
// reports as often as the app's clock moves on 2 seconds, after the same frames in each build, and
// numbers the last: "fps: N.N (to frame N)". 0 is the board's clock. An app that waits for the
// clock to move within a frame, as the perf suite does, never returns.
#ifndef CLOCK_STEP_MS
#define CLOCK_STEP_MS 0
#endif
#if CLOCK_STEP_MS < 0 || CLOCK_STEP_MS > 1000
#error "CLOCK_STEP_MS goes from 1 to 1000, or is 0 for the board's clock"
#endif

// 1 to print internal DMA capable RAM (what the frame buffer or band pixmaps come out of, and
// IRAM code shrinks) every 2 seconds, before and after the display was created and now, as
// "memory: internal DMA before display free N largest N, after free N largest N, now free N
// largest N". It can also be set from the build flags (tools/board.py ENV --flags
// "-DREPORT_MEMORY=1" --grep '^memory:').
#ifndef REPORT_MEMORY
#define REPORT_MEMORY 0
#endif

// 1 to print every event the app is given, as it is given it, on the USB serial port: buttons,
// touches, resizes and the rest, as "input: key down button1", "input: touch down 0 120 80" and
// so on (report_input.h), for any app. It can also be set from the build flags (tools/board.py
// ENV --flags "-DREPORT_INPUT=1" --grep '^input:', with --input to press keys from the host).
#ifndef REPORT_INPUT
#define REPORT_INPUT 0
#endif
#include "report_input.h"

// 1 to send a frame to the host when it asks (see snapshot), with the polling for commands and
// the wrapper around the display's send that takes, and to take input from the host
// (poll_commands): tools/board.py ENV --snap FILE and --input build with it. Off in other builds: the code never runs while the perf suite times, but moving the rest
// in flash moved some timings by up to 12%.
#ifndef REPORT_SNAPSHOT
#define REPORT_SNAPSHOT 0
#endif

// 1 to record the probes (SR_PROBE_BEGIN) of a few frames, and what the default allocator
// allocates and frees in them, when the host asks, and send them to it as a timeline of both
// cores (see trace): tools/board.py ENV --trace FILE.json builds with it, and with the two
// switches it needs, SR_PROBE_HOOKS and REPORT_SNAPSHOT (for poll_commands).
#ifndef REPORT_TRACE
#define REPORT_TRACE 0
#endif
#if REPORT_TRACE && !(SR_PROBE_HOOKS && REPORT_SNAPSHOT)
#error "REPORT_TRACE needs SR_PROBE_HOOKS=1 and REPORT_SNAPSHOT=1"
#endif

// The most events a trace holds for each core, 8 bytes each, in PSRAM: a run of a probe is two,
// a block allocated or freed one. A trace ends with the last whole frame that fits.
#ifndef TRACE_EVENTS
#define TRACE_EVENTS 8192
#endif

// How many seconds the board waits with no input (its buttons, its touch screen) before it turns
// its panel off and suspends the app (APP_EVENT_SUSPENDED), so that a picture left on an AMOLED
// panel doesn't burn in and the board idles; 0 never does, nor while the app keeps the screen
// on (platform_keep_screen_on). Pressing a button or the screen turns
// the panel on and resumes the app (APP_EVENT_RESUMED), which takes input again once
// everything is let go: the press that woke the board doesn't reach it. A run read for longer
// than this with no input builds with 0 (tools/board.py --flags -DIDLE_SECONDS=0); the perf
// suite keeps the screen on itself. Neither deep nor light sleep: both stop
// the USB port, and the board can then be flashed only by hand.
#ifndef IDLE_SECONDS
#define IDLE_SECONDS 300
#endif

// How often the board looks for a press while idle, in milliseconds: the core sleeps between.
#define IDLE_POLL_MS 50

// The CPU's clock while the panel is dark, in MHz: the lowest that keeps the APB bus, and so
// the USB Serial/JTAG port, the buttons' GPIO and the touch controller's I2C, at their rates.
// 240, the awake clock, keeps it unchanged, to measure what the lower clock saves.
#ifndef IDLE_CPU_MHZ
#define IDLE_CPU_MHZ 80
#endif

// With the app's vsync, how many frames a second a board draws at most, from 1 to
// PANEL_REFRESH_HZ: 30 halves the core's work at the panel's full rate. Where the panel's TE
// signal is wired (lcd_te_pin), a frame starts on every PANEL_REFRESH_HZ / VSYNC_FPS'th
// refresh, so at the panel's own rate divided; elsewhere a timer gives VSYNC_FPS. It can also
// be set from the build flags (-DVSYNC_FPS=60). 0 turns vsync off whatever the app asks for, to
// time its frames (tools/board.py ENV --fps, which builds with it).
#ifndef VSYNC_FPS
#define VSYNC_FPS 30
#endif

// The panels' refresh rate, near enough: their own clocks run a little slow or fast.
#define PANEL_REFRESH_HZ 60

#if VSYNC_FPS < 0 || VSYNC_FPS > PANEL_REFRESH_HZ
#error "VSYNC_FPS goes from 1 to PANEL_REFRESH_HZ, or is 0 for no vsync"
#endif

// With the app's vsync, how long the loop waits for a frame's refresh before drawing anyway,
// in milliseconds, should TE stop (two frames' time): it then says so once on the serial port.
#define REFRESH_TIMEOUT_MS (2000 / VSYNC_FPS)

// The USB Serial/JTAG port's buffers, in bytes: what platform_log can hold while the host is
// slower to read than the app writes, and the host's commands (poll_commands).
#define SERIAL_TX_BUFFER 1024
#define SERIAL_RX_BUFFER 256

// The stack of the task esp32_start and esp32_frame run on, in bytes: Arduino's loop task, or
// plain ESP-IDF's main task.
#if defined(ARDUINO)
#define LOOP_STACK_SIZE CONFIG_ARDUINO_LOOP_STACK_SIZE
#else
#define LOOP_STACK_SIZE CONFIG_ESP_MAIN_TASK_STACK_SIZE
#endif

// The board's own clock, which the idle time, the reports and a trace go by whatever the app's
// does (CLOCK_STEP_MS).
static inline uint64_t board_micros64(void)
{
    return (uint64_t)esp_timer_get_time();
}

static inline uint32_t board_millis(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

#if CLOCK_STEP_MS > 0
// The app's clock, which esp32_frame moves on.
static uint64_t app_clock_us = 0;

uint64_t platform_micros64(void)
{
    return app_clock_us;
}
#else
uint64_t platform_micros64(void)
{
    return board_micros64();
}
#endif

uint32_t platform_millis(void)
{
    return (uint32_t)(platform_micros64() / 1000);
}

uint32_t platform_micros(void)
{
    return (uint32_t)platform_micros64();
}

// Whether the USB Serial/JTAG driver is installed (serial_start).
static bool serial_ready = false;

// Installs the USB Serial/JTAG port's driver, for platform_log and the host's commands.
static void serial_start(void)
{
    usb_serial_jtag_driver_config_t config = {};
    config.tx_buffer_size = SERIAL_TX_BUFFER;
    config.rx_buffer_size = SERIAL_RX_BUFFER;
    serial_ready = usb_serial_jtag_driver_install(&config) == ESP_OK;
}

// Writes length bytes of text to the USB Serial/JTAG port, waiting up to wait for room, all or
// none: false if they weren't written. Without the wait, nothing stalls while no host reads.
static bool serial_write(const char* text, uint32_t length, TickType_t wait)
{
    if (!serial_ready || length == 0) { return serial_ready; }
    return usb_serial_jtag_write_bytes(text, length, wait) == (int)length;
}

// Dropped rather than waited for when the port's buffer is full: a host that isn't reading
// would stall every line.
void platform_log(const char* text)
{
    serial_write(text, (uint32_t)strlen(text), 0);
}

// Makes a pin an input, pulled up or not, interrupting at edge (GPIO_INTR_DISABLE for none):
// false if it can't.
static bool pin_input(int32_t pin, bool pull_up, gpio_int_type_t edge)
{
    gpio_config_t config = {};
    config.pin_bit_mask = 1ull << pin;
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = pull_up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE;
    config.intr_type = edge;
    return gpio_config(&config) == ESP_OK;
}

// Calls handler at edge on pin, an input pulled up or not, from the GPIO driver's interrupt
// service: false if it can't.
static bool pin_interrupt(int32_t pin, bool pull_up, gpio_int_type_t edge, gpio_isr_t handler)
{
    if (!pin_input(pin, pull_up, edge)) { return false; }
    // The service is installed once, by the first pin: later installs fail harmlessly.
    const esp_err_t installed = gpio_install_isr_service(0);
    if (installed != ESP_OK && installed != ESP_ERR_INVALID_STATE) { return false; }
    return gpio_isr_handler_add((gpio_num_t)pin, handler, NULL) == ESP_OK;
}

// The worker's stack, in bytes.
static const uint32_t pool_stack_size = 8192;

// The worker platform_run_parallel runs jobs on besides the calling thread: a task on the
// other core, started in esp32_start right after the display (pool_start), so that its stack comes
// out of internal RAM after the display's pixels have, and before anything else can take what is
// left: allocations of up to 4 KB go to internal RAM (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL),
// the library's small blocks among them, and once a test had made them first, there was no
// room for the stack and every job ran on one core. Without the worker, jobs run on the
// calling thread. It waits on start, takes job indices from next until none are left, then
// gives done. The semaphores order the job's fields before the worker reads them and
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

// The probe is each thread's share of a run of jobs: a gap between two is a thread with none.
static void pool_work(void)
{
    SR_PROBE_BEGIN(pool_work);
    for (;;)
    {
        const uint32_t index = __atomic_fetch_add(&pool.next, 1u, __ATOMIC_RELAXED);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
    SR_PROBE_END(pool_work);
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
    assert(pool.worker == NULL);
    if (portNUM_PROCESSORS < 2) { return false; }
    if (pool.start == NULL) { pool.start = xSemaphoreCreateBinary(); }
    if (pool.done == NULL) { pool.done = xSemaphoreCreateBinary(); }
    if (pool.start == NULL || pool.done == NULL) { return false; }
    // On the core the app's loop isn't on, at its priority. The deepest jobs (the 3D scene's
    // and the perf suite's) use about 3.3 KB of stack.
    const BaseType_t core = xPortGetCoreID() == 0 ? 1 : 0;
    return xTaskCreatePinnedToCore(&pool_worker, "sr_worker", pool_stack_size, NULL, uxTaskPriorityGet(NULL), &pool.worker, core) == pdPASS;
}

uint32_t platform_thread_count(void)
{
    return pool.worker != NULL ? 2 : 1;
}

void platform_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    pool.job = job;
    pool.data = data;
    pool.count = count;
    __atomic_store_n(&pool.next, 0u, __ATOMIC_RELAXED);
    const bool woken = count > 1 && pool.worker != NULL;
    if (woken) { xSemaphoreGive(pool.start); }
    pool_work();
    if (woken) { xSemaphoreTake(pool.done, portMAX_DELAY); }
}

// The app's thread, the task esp32_start and esp32_frame run on (esp32_start), for
// platform_stack: asking for the running task's mark would give the worker's on a job.
static TaskHandle_t loop_task = NULL;

bool platform_stack(uint32_t thread, platform_stack_t* stack)
{
    assert(thread < platform_thread_count());
    assert(stack != NULL);
    const TaskHandle_t task = thread == 0 ? loop_task : pool.worker;
    if (task == NULL) { return false; }
    // A task's high-water mark is the least of its stack it has had left, in bytes on ESP-IDF.
    stack->size = thread == 0 ? (uint32_t)LOOP_STACK_SIZE : pool_stack_size;
    stack->used = stack->size - (uint32_t)uxTaskGetStackHighWaterMark(task);
    return true;
}

// The system and the app are one: the heap is internal RAM and PSRAM together, and everything
// allocated from it is the app's.
bool platform_memory(platform_memory_t* memory)
{
    assert(memory != NULL);
    const uint64_t total = heap_caps_get_total_size(MALLOC_CAP_8BIT);
    const uint64_t available = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    memory->system_total = total;
    memory->system_free = available;
    memory->resident = total - available;
    memory->used = total - available;
    return true;
}

// The panel's display (esp32_start), for platform_screen.
static sr_display_t* panel_display = NULL;

#if IDLE_SECONDS > 0
// When the last input event came (board_millis), from which the board counts IDLE_SECONDS.
static uint32_t idle_input_ms = 0;
// platform_keep_screen_on's: while true, the board doesn't idle.
static bool idle_kept_on = false;
#endif

// The brightness platform_set_brightness asked for, which the next frame sets.
static int32_t brightness_level = PLATFORM_BRIGHTNESS_SYSTEM;
static bool brightness_changed = false;

// Gives the app an event (app_event): every event goes through it, so that REPORT_INPUT can
// print it first.
static void esp32_event(const app_event_t* event)
{
#if REPORT_INPUT
    report_input(event);
#endif
    app_event(event);
}

// An event from the buttons or the touch screen, which the idle time counts from.
static void input_event(const app_event_t* event)
{
#if IDLE_SECONDS > 0
    idle_input_ms = board_millis();
#endif
    esp32_event(event);
}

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

bool platform_set_rotation(sr_display_rotation_t rotation)
{
    assert(panel_display != NULL);
    const uint16_t width = panel_display->backbuffer->width;
    const uint16_t height = panel_display->backbuffer->height;
    if (!lcd_display_set_rotation(panel_display, rotation))
    {
        return false;
    }
    if (panel_display->backbuffer->width != width || panel_display->backbuffer->height != height)
    {
        app_event_t event;
        event.resize.type = APP_EVENT_RESIZED;
        event.resize.width = panel_display->backbuffer->width;
        event.resize.height = panel_display->backbuffer->height;
        esp32_event(&event);
    }
    return true;
}

void platform_keep_screen_on(bool on)
{
#if IDLE_SECONDS > 0
    idle_kept_on = on;
#else
    SR_UNUSED(on);
#endif
}

bool platform_set_brightness(int32_t level)
{
    brightness_level = level < 0 ? PLATFORM_BRIGHTNESS_SYSTEM : level > 255 ? 255 : level;
    brightness_changed = true;
    return true;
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

// The data cache's size in KB: 32, 64, or 0, the default, for the framework's, which is 32 in
// Arduino's prebuilt libraries. platformio.ini sets 64 for every board. 64 takes 32 KB of internal
// RAM, which is kept out of the heap. With 32 or 64, ESP-IDF's start-up code has to call the
// function below for the ROM's, by -Wl,--wrap=rom_config_data_cache_mode when linking: under
// PlatformIO data_cache.py adds the flag, and plain ESP-IDF has a setting of its own for the size
// (CONFIG_ESP32S3_DATA_CACHE_64KB), so leave this 0 there. To time a build with the smaller cache:
// tools/board.py ENV --flags "-DDATA_CACHE_KB=32".
#ifndef DATA_CACHE_KB
#define DATA_CACHE_KB 0
#endif
#if DATA_CACHE_KB != 0 && DATA_CACHE_KB != 32 && DATA_CACHE_KB != 64
#error "DATA_CACHE_KB is 0, 32 or 64"
#endif

#if DATA_CACHE_KB
extern "C" void __real_rom_config_data_cache_mode(uint32_t size, uint8_t ways, uint8_t line_size);

// Runs while the data cache is suspended, so it is in IRAM and reads nothing from flash or PSRAM.
extern "C" void IRAM_ATTR __wrap_rom_config_data_cache_mode(uint32_t size, uint8_t ways, uint8_t line_size)
{
    SR_UNUSED(size);
    __real_rom_config_data_cache_mode(DATA_CACHE_KB * 1024, ways, line_size);
}
#endif

#if DATA_CACHE_KB == 64
// The RAM the second 32 KB of the cache is in, a region of the heap's with a 32 KB cache
// (soc_memory_regions in ESP-IDF's heap/port/esp32s3/memory_layout.c).
SOC_RESERVE_MEMORY_REGION(0x3FCF0000, 0x3FCF8000, data_cache);
#endif

// The internal RAM the app's allocations leave free for ESP-IDF and the drivers, which allocate
// some as they run: the full-screen 3D scene's blocks took all but 500 bytes without it. A
// guess with margin; the scene ran as fast with it as without.
#define INTERNAL_RAM_RESERVE (16 * 1024)

// The default allocator's blocks, in bytes, as the heap sizes them: those not yet freed and the
// most there have been. Atomic: the worker task allocates too.
static size_t default_used = 0;
static size_t default_peak = 0;

// Records a block allocated or freed, of the size the heap gives it (see trace).
#if REPORT_TRACE
static void trace_block(size_t bytes, bool freed);
#else
static inline void trace_block(size_t bytes, bool freed) { SR_UNUSED(bytes); SR_UNUSED(freed); }
#endif

// The display's allocator unless the app gives one. Small blocks go to internal RAM, as malloc
// gives them (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL), while that leaves INTERNAL_RAM_RESERVE free:
// the full-screen 3D scene ran 4% slower with its small blocks in PSRAM. The rest go to PSRAM.
static void* default_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    void* block;
    if (size <= CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL && heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL) >= size + INTERNAL_RAM_RESERVE)
    {
        block = malloc(size);
    }
    else
    {
        block = heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT);
    }
    if (block != NULL)
    {
        const size_t bytes = heap_caps_get_allocated_size(block);
        const size_t used = __atomic_add_fetch(&default_used, bytes, __ATOMIC_RELAXED);
        size_t peak = __atomic_load_n(&default_peak, __ATOMIC_RELAXED);
        while (used > peak && !__atomic_compare_exchange_n(&default_peak, &peak, used, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
        trace_block(bytes, false);
    }
    return block;
}

static void default_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    if (p == NULL) { return; }
    const size_t bytes = heap_caps_get_allocated_size(p);
    __atomic_sub_fetch(&default_used, bytes, __ATOMIC_RELAXED);
    trace_block(bytes, true);
    free(p);
}

// The heap it allocates from is the default one, internal RAM and PSRAM together.
static bool default_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    SR_UNUSED(data);
    usage->size = heap_caps_get_total_size(MALLOC_CAP_DEFAULT);
    usage->used = __atomic_load_n(&default_used, __ATOMIC_RELAXED);
    usage->largest = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
    usage->peak = __atomic_load_n(&default_peak, __ATOMIC_RELAXED);
    return true;
}

#if HAS_TOUCH
// The touch controller. Its interrupt says it has something to report; it's read before a
// frame (as the buttons are) after one, and while anything is down, as a controller needn't
// interrupt when the last finger goes up, or while a finger keeps still.
static bool touch_ready = false;
static volatile bool touch_interrupt = false;
static bool touch_key = false;                  // its key (the CST816's circle) is down
static uint32_t touch_fingers_used = 0;         // a bit per app finger that's down
static bool touch_too_many = false;             // the last read was TOUCH_TOO_MANY
typedef struct
{
    bool down;
    uint32_t finger;                            // the app's number for it
    int32_t x, y;                               // where it was last, in backbuffer pixels
} touch_finger_t;
static touch_finger_t touch_fingers[TOUCH_MAX_POINTS];  // by the controller's number for the finger

static void IRAM_ATTR touch_isr(void* argument)
{
    SR_UNUSED(argument);
    touch_interrupt = true;
}

static void touch_setup(void)
{
    touch_ready = touch_init(TOUCH_SDA, TOUCH_SCL);
    if (!touch_ready)
    {
        platform_log("touch: the controller didn't answer\n");
        return;
    }
    if (!pin_interrupt(TOUCH_IRQ, true, GPIO_INTR_NEGEDGE, &touch_isr))
    {
        // Read only while something is down, which nothing then is.
        platform_log("touch: no interrupt from the controller, so no touches\n");
    }
}

// A point in the controller's coordinates (the backbuffer's at TOUCH_ROTATION) in the
// backbuffer's, within it.
static void touch_position(const touch_point_t* point, int32_t* x, int32_t* y)
{
    const int32_t width = panel_display->backbuffer->width;
    const int32_t height = panel_display->backbuffer->height;
    const uint32_t turn = ((uint32_t)panel_display->rotation + 360u - TOUCH_ROTATION) % 360u;
    const bool exchanged = turn == 90 || turn == 270;
    const int32_t touch_width = exchanged ? height : width;
    const int32_t touch_height = exchanged ? width : height;
    const int32_t tx = point->x < touch_width ? point->x : touch_width - 1;
    const int32_t ty = point->y < touch_height ? point->y : touch_height - 1;
    switch (turn)
    {
    case 90: *x = ty; *y = touch_width - 1 - tx; break;
    case 180: *x = touch_width - 1 - tx; *y = touch_height - 1 - ty; break;
    case 270: *x = touch_height - 1 - ty; *y = tx; break;
    default: *x = tx; *y = ty; break;
    }
}

static void touch_event(app_event_type_t type, uint32_t finger, int32_t x, int32_t y)
{
    app_event_t event;
    event.touch.type = type;
    event.touch.finger = finger;
    event.touch.x = x;
    event.touch.y = y;
    input_event(&event);
}

// The touch screen, as touch events when fingers go down, move or go up, and its key as
// the second button (APP_KEY_BUTTON_1 + 1).
static void poll_touch(void)
{
    if (!touch_ready || (!touch_interrupt && !touch_key && touch_fingers_used == 0 && !touch_too_many))
    {
        return;
    }
    touch_interrupt = false;
    touch_point_t points[TOUCH_MAX_POINTS];
    bool key;
    const int32_t count = touch_read(points, &key);
    // Read every frame until it has placed the fingers again, as the controller needn't
    // interrupt while they keep still.
    touch_too_many = count == TOUCH_TOO_MANY;
    if (count == TOUCH_TOO_MANY)
    {
        // More fingers than the controller can place: the ones down are lost, and cancelled
        // rather than lifted, so that the app doesn't act on them.
        for (uint32_t id = 0; id < TOUCH_MAX_POINTS; ++id)
        {
            if (touch_fingers[id].down)
            {
                touch_fingers[id].down = false;
                touch_fingers_used &= ~(1u << touch_fingers[id].finger);
                touch_event(APP_EVENT_TOUCH_CANCEL, touch_fingers[id].finger, touch_fingers[id].x, touch_fingers[id].y);
            }
        }
        return;
    }
    if (count < 0)
    {
        // Asleep, or a failed read: try again next frame if anything is down.
        return;
    }

    if (key != touch_key)
    {
        touch_key = key;
        app_event_t event;
        event.key.type = key ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP;
        event.key.key = (app_key_t)(APP_KEY_BUTTON_1 + 1);
        event.key.repeat = false;
        input_event(&event);
    }

    bool seen[TOUCH_MAX_POINTS] = { false };
    for (int32_t i = 0; i < count; ++i)
    {
        seen[points[i].id] = true;
    }
    for (uint32_t id = 0; id < TOUCH_MAX_POINTS; ++id)
    {
        if (touch_fingers[id].down && !seen[id])
        {
            touch_fingers[id].down = false;
            touch_fingers_used &= ~(1u << touch_fingers[id].finger);
            touch_event(APP_EVENT_TOUCH_UP, touch_fingers[id].finger, touch_fingers[id].x, touch_fingers[id].y);
        }
    }
    for (int32_t i = 0; i < count; ++i)
    {
        int32_t x;
        int32_t y;
        touch_position(&points[i], &x, &y);
        touch_finger_t* touched = &touch_fingers[points[i].id];
        if (!touched->down)
        {
            uint32_t finger = 0;
            while ((touch_fingers_used & (1u << finger)) != 0) { ++finger; }
            touch_fingers_used |= 1u << finger;
            touched->down = true;
            touched->finger = finger;
            touched->x = x;
            touched->y = y;
            touch_event(APP_EVENT_TOUCH_DOWN, finger, x, y);
        }
        else if (x != touched->x || y != touched->y)
        {
            touched->x = x;
            touched->y = y;
            touch_event(APP_EVENT_TOUCH_MOVE, touched->finger, x, y);
        }
        if (points[i].lifted)
        {
            // A tap between two reads: down above and up here, in the same frame.
            touched->down = false;
            touch_fingers_used &= ~(1u << touched->finger);
            touch_event(APP_EVENT_TOUCH_UP, touched->finger, x, y);
        }
    }
}
#endif

#if HAS_IMU
// The motion sensor, read in platform_motion: started in esp32_start if the app asks for a rate.
static bool imu_ready = false;
static platform_motion_t imu_last;     // the last readings, which a call with no new samples gives again

// The gyroscope's bias, which it reads at rest (12 degrees a second on one board), learnt while
// the board keeps still and taken out of every reading: in IMU_PER_DPS units, 0 until learnt.
// Still is a second in which no call's mean rotation rate on any axis moves more than
// IMU_STILL_DPS and no mean acceleration more than IMU_STILL_MG; the second's mean rate is
// then the bias, which each still second after moves a quarter of the way.
#define IMU_STILL_US        1000000
#define IMU_STILL_DPS       3
#define IMU_STILL_MG        30
static struct
{
    int32_t bias[3];
    bool learnt;
    uint64_t start_us;              // when the second began
    int64_t sum[3];                 // its samples' rotation rates
    int32_t count;                  // and how many
    int32_t low[6], high[6];        // the least and most of each call's mean: rotation rate x, y, z, then acceleration
} imu_still;

// Adds a call's samples to the second (sums of count samples, along the chip's axes) and
// learns the bias when it was still.
static void imu_learn_bias(const int32_t acceleration[3], const int32_t rotation_rate[3], int32_t count, uint64_t now_us)
{
    int32_t mean[6];
    for (uint32_t axis = 0; axis < 3; ++axis)
    {
        mean[axis] = rotation_rate[axis] / count;
        mean[3 + axis] = acceleration[axis] / count;
    }
    bool still = imu_still.count > 0;
    for (uint32_t i = 0; i < 6 && still; ++i)
    {
        if (mean[i] < imu_still.low[i]) { imu_still.low[i] = mean[i]; }
        if (mean[i] > imu_still.high[i]) { imu_still.high[i] = mean[i]; }
        const int32_t limit = i < 3 ? IMU_STILL_DPS * IMU_PER_DPS : IMU_STILL_MG * IMU_PER_G / 1000;
        still = imu_still.high[i] - imu_still.low[i] <= limit;
    }
    if (still && now_us - imu_still.start_us >= IMU_STILL_US)
    {
        for (uint32_t axis = 0; axis < 3; ++axis)
        {
            const int32_t second = (int32_t)(imu_still.sum[axis] / imu_still.count);
            imu_still.bias[axis] = imu_still.learnt ? imu_still.bias[axis] + (second - imu_still.bias[axis]) / 4 : second;
        }
        imu_still.learnt = true;
        still = false;
    }
    if (!still)
    {
        // A new second, from this call.
        imu_still.start_us = now_us;
        imu_still.count = 0;
        for (uint32_t i = 0; i < 6; ++i)
        {
            imu_still.low[i] = mean[i];
            imu_still.high[i] = mean[i];
        }
        for (uint32_t axis = 0; axis < 3; ++axis) { imu_still.sum[axis] = 0; }
    }
    for (uint32_t axis = 0; axis < 3; ++axis) { imu_still.sum[axis] += rotation_rate[axis]; }
    imu_still.count += count;
}

// A chip axis (IMU_X and the like: 1 to 3, negative for its opposite) of a reading.
static int32_t imu_axis(const int32_t reading[3], int32_t axis)
{
    return axis < 0 ? -reading[-axis - 1] : reading[axis - 1];
}

// A sum of count readings along the chip's axes, in units per a unit (IMU_PER_G or
// IMU_PER_DPS), as the mean along the backbuffer's, as the display is turned now. negate
// gives the opposite.
static void imu_axes(const int32_t sum[3], int32_t count, int32_t per, bool negate, platform_axes_t* axes)
{
    // Along the backbuffer's axes at 0 degrees, then turned as touch_position turns points.
    int32_t v[3] = { imu_axis(sum, IMU_X), imu_axis(sum, IMU_Y), imu_axis(sum, IMU_Z) };
    int32_t x = v[0];
    int32_t y = v[1];
    switch (panel_display->rotation)
    {
    case sr_display_rotation_90: x = v[1]; y = -v[0]; break;
    case sr_display_rotation_180: x = -v[0]; y = -v[1]; break;
    case sr_display_rotation_270: x = -v[1]; y = v[0]; break;
    default: break;
    }
    const int64_t scale = (int64_t)count * per * (negate ? -1 : 1);
    axes->x = (sr_fixed_t)((int64_t)x * SR_FIXED_1 / scale);
    axes->y = (sr_fixed_t)((int64_t)y * SR_FIXED_1 / scale);
    axes->z = (sr_fixed_t)((int64_t)v[2] * SR_FIXED_1 / scale);
}

static void imu_setup(uint32_t rate)
{
    if (rate == 0) { return; }
    uint32_t actual;
    imu_ready = imu_init(IMU_SDA, IMU_SCL, rate, &actual);
    if (!imu_ready)
    {
        platform_log("motion: the sensor didn't answer\n");
        return;
    }
    imu_last.sensors = PLATFORM_MOTION_ACCELEROMETER | PLATFORM_MOTION_GYROSCOPE;
    char line[48];
    snprintf(line, sizeof(line), "motion: %u samples a second\n", (unsigned)actual);
    platform_log(line);
}

bool platform_motion(platform_motion_t* motion)
{
    assert(motion != NULL);
    if (!imu_ready) { return false; }
    int32_t acceleration[3] = { 0, 0, 0 };
    int32_t rotation_rate[3] = { 0, 0, 0 };
    const int32_t count = imu_read(acceleration, rotation_rate);
    imu_last.sample_count = count > 0 ? (uint32_t)count : 0;
    if (count > 0)
    {
        const uint64_t now_us = platform_micros64();
        imu_learn_bias(acceleration, rotation_rate, count, now_us);
        for (uint32_t axis = 0; axis < 3; ++axis) { rotation_rate[axis] -= imu_still.bias[axis] * count; }
        // The chip measures the opposite of gravity: acceleration points down at rest.
        imu_axes(acceleration, count, IMU_PER_G, true, &imu_last.acceleration);
        imu_axes(rotation_rate, count, IMU_PER_DPS, false, &imu_last.rotation_rate);
        imu_last.micros = now_us;
    }
    *motion = imu_last;
    return true;
}
#else
bool platform_motion(platform_motion_t* motion)
{
    assert(motion != NULL);
    SR_UNUSED(motion);
    return false;
}
#endif

#if HAS_POWER
// The battery, read in platform_power at most every POWER_READ_MS, on the loop task, which
// reads the touch controller on the same I2C bus.
#define POWER_READ_MS       1000
static bool power_ready = false;
static bool power_read_once = false;    // power_last holds a reading
static uint32_t power_read_ms = 0;      // when it was last read, even if that failed
static power_reading_t power_last;

static void power_setup(void)
{
#if defined(POWER_ADC)
    power_ready = power_init(POWER_ADC_PIN);
#else
    power_ready = power_init(POWER_SDA, POWER_SCL);
#endif
    if (!power_ready)
    {
        platform_log("power: the battery can't be read\n");
    }
}

bool platform_power(platform_power_t* power)
{
    assert(power != NULL);
    if (!power_ready) { return false; }
    if (!power_read_once || platform_millis() - power_read_ms >= POWER_READ_MS)
    {
        power_read_ms = platform_millis();
        power_read_once = power_read(&power_last) || power_read_once;
    }
    if (!power_read_once) { return false; }
    static const platform_power_source_t sources[] =
    {
        PLATFORM_POWER_UNKNOWN,     // POWER_SOURCE_UNKNOWN
        PLATFORM_POWER_BATTERY,     // POWER_SOURCE_BATTERY
        PLATFORM_POWER_CHARGING,    // POWER_SOURCE_CHARGING
        PLATFORM_POWER_EXTERNAL     // POWER_SOURCE_EXTERNAL
    };
    power->source = sources[power_last.source];
    power->battery_percent = (int8_t)power_last.percent;
    power->battery_millivolts = (uint16_t)(power_last.millivolts <= UINT16_MAX ? power_last.millivolts : 0);
    return true;
}
#else
bool platform_power(platform_power_t* power)
{
    assert(power != NULL);
    SR_UNUSED(power);
    return false;
}
#endif

#if REPORT_MEMORY
// Internal DMA capable RAM before the display took any, and after it (esp32_start).
static size_t memory_before_display_free = 0;
static size_t memory_before_display_largest = 0;
static size_t memory_after_display_free = 0;
static size_t memory_after_display_largest = 0;

// Internal DMA capable RAM, before and after the display and now, and what the display's
// allocators hold, every 2 seconds (REPORT_MEMORY).
static void report_memory(void)
{
    static uint32_t last = 0;
    if (last != 0 && board_millis() - last < 2000) { return; }
    last = board_millis();
    const uint32_t caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL;
    char line[160];
    snprintf(line, sizeof(line), "memory: internal DMA before display free %u largest %u, after free %u largest %u, now free %u largest %u\n",
        (unsigned)memory_before_display_free, (unsigned)memory_before_display_largest,
        (unsigned)memory_after_display_free, (unsigned)memory_after_display_largest,
        (unsigned)heap_caps_get_free_size(caps), (unsigned)heap_caps_get_largest_free_block(caps));
    platform_log(line);
    sr_allocator_usage_t pixels;
    sr_allocator_usage_t other;
    if (sr_allocator_usage(&panel_display->pixel_allocator, &pixels) && sr_allocator_usage(&panel_display->allocator, &other))
    {
        snprintf(line, sizeof(line), "memory: pixel allocator used %u peak %u, allocator used %u peak %u of %u largest free %u\n",
            (unsigned)pixels.used, (unsigned)pixels.peak, (unsigned)other.used, (unsigned)other.peak, (unsigned)other.size, (unsigned)other.largest);
        platform_log(line);
    }
}
#endif

#if REPORT_SNAPSHOT
// Data for the host, a snapshot's or a trace's, one at a time: lines of text (host_write) and
// bytes as lines of 64 base64 digits (host_add), counted with their crc32 from host_begin to
// host_end. A write the host doesn't take within host_timeout_ms ends it: nothing more is sent.
static const uint32_t host_timeout_ms = 500;

static struct
{
    bool failed;                // a write timed out
    uint32_t bytes;             // how many bytes so far
    uint32_t crc;               // their crc32, as it goes (inverted)
    uint32_t group;             // up to 2 bytes not yet in base64, and how many
    uint32_t group_bytes;
    char line[64 + 1];          // base64 digits not yet sent, and their newline
    uint32_t line_length;
} host;

static void host_begin(void)
{
    host.failed = false;
    host.bytes = 0;
    host.crc = 0xffffffffu;
    host.group = 0;
    host.group_bytes = 0;
    host.line_length = 0;
}

static void host_write(const char* text, uint32_t length)
{
    if (host.failed) { return; }
    host.failed = !serial_write(text, length, pdMS_TO_TICKS(host_timeout_ms));
}

static void host_digits(uint32_t group, uint32_t count)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    // group holds 3 bytes, the first highest; count of its 4 digits are sent, then padding.
    for (uint32_t i = 0; i < 4; ++i)
    {
        host.line[host.line_length++] = i < count ? digits[(group >> (18 - 6 * i)) & 63] : '=';
    }
}

static void host_flush_line(void)
{
    if (host.line_length == 0) { return; }
    host.line[host.line_length++] = '\n';
    host_write(host.line, host.line_length);
    host.line_length = 0;
}

static void host_add(const uint8_t* bytes, uint32_t count)
{
    uint32_t crc = host.crc;
    for (uint32_t i = 0; i < count; ++i)
    {
        crc ^= bytes[i];
        for (uint32_t bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        host.group = (host.group << 8) | bytes[i];
        if (++host.group_bytes == 3)
        {
            host_digits(host.group, 4);
            host.group = 0;
            host.group_bytes = 0;
            if (host.line_length == 64) { host_flush_line(); }
        }
    }
    host.crc = crc;
    host.bytes += count;
}

// The last of the bytes, then "@@NAME end <bytes> <crc32 of the bytes, in hex>".
static void host_end(const char* name)
{
    if (host.group_bytes > 0)
    {
        host_digits(host.group << (8 * (3 - host.group_bytes)), host.group_bytes + 1);
    }
    host_flush_line();
    char line[64];
    const int length = snprintf(line, sizeof(line), "@@%s end %u %08x\n", name, (unsigned)host.bytes, (unsigned)~host.crc);
    host_write(line, (uint32_t)length);
}

// Snapshots: the host sends "snap" (tools/board.py --snap) and the next frame the display
// sends to the panel goes to the host too, as it is sent: the whole frame, or band by band,
// so that a banded display needs no memory for it. It goes on the USB serial port as base64
// lines between two lines that frame it:
//
//     @@snap begin <width> <height> <format>      format: xrgb8888, rgb565 or rgb565_swapped
//     <the pixels' bytes as they are in memory, top row first, 64 base64 digits a line>
//     @@snap end <bytes> <crc32 of the bytes, in hex>
//
// Sending them stalls that frame, by about the time the host takes to read 4/3 of the frame's
// bytes. A snapshot the host stops taking has no end line (host_timeout_ms). Lines logged meanwhile can fall between the base64 lines (the host skips them), or
// inside one (the crc then fails).
static struct
{
    sr_display_send_t send;     // the panel display's own
    bool requested;             // the next frame goes to the host
    bool sending;               // this one is going
} snapshot;

// Sends the host what the display sends to the panel, when it has asked for a frame.
static void snapshot_write(const sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    if (snapshot.requested && y == 0)
    {
#if defined(SR_PIXEL_XRGB8888)
        static const char format[] = "xrgb8888";
#elif defined(SR_PIXEL_RGB565)
        static const char format[] = "rgb565";
#else
        static const char format[] = "rgb565_swapped";
#endif
        snapshot.requested = false;
        snapshot.sending = true;
        host_begin();
        char line[64];
        const int length = snprintf(line, sizeof(line), "\n@@snap begin %u %u %s\n", (unsigned)backbuffer->width, (unsigned)backbuffer->height, format);
        host_write(line, (uint32_t)length);
    }
    if (!snapshot.sending) { return; }
    // Whole rows: what isn't, the host would put in the wrong place.
    assert(x == 0 && w == backbuffer->width);
    for (uint32_t row = 0; row < h && !host.failed; ++row)
    {
        host_add((const uint8_t*)pixels + (int32_t)row * pitch, (uint32_t)w * sizeof(sr_pixel_t));
    }
    if (y + h < backbuffer->height) { return; }
    host_end("snap");
    snapshot.sending = false;
}

// The panel display's send, which also sends a requested frame to the host: first, as it can
// change a band's pixels (lcd_display_send_columns).
static void snapshot_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    snapshot_write(display, pixels, pitch, x, y, w, h);
    snapshot.send(display, pixels, pitch, x, y, w, h);
}

#if REPORT_TRACE
// Traces: the host sends "trace" (tools/board.py --trace), and the runs of the probes from then on
// are recorded (sr_probe_hook_begin and sr_probe_hook_end), with the blocks that the default
// allocator allocates and frees (trace_block), until a core's buffer is full or trace_seconds
// have passed. Those of the whole frames then go to the host, between two frames:
//
//     @@trace recording                               at once, in answer
//     @@trace begin <CPU MHz> <frames> <recorded us> <recorded ticks> <round trip> <drift> <allocated>
//     @@trace probe <index> <line> <name> <function> <file>        for each probe
//     @@trace core <events> <app or worker>                        for each core
//     <the cores' events in turn (trace_event_t), 64 base64 digits a line>
//     @@trace end <bytes> <crc32 of the bytes, in hex>
//
// allocated is the default allocator's bytes as the recording started, which the blocks' events
// add to and take from. No whole frame (0 frames) sends what there is of the first one. On each
// core runs nest, and each that began has its end.
//
// The events' times are CCOUNT's, a counter of each core's own. Both count the same clock, so
// they stay a fixed number of ticks apart, which trace_clock_measure finds: before the recording,
// to put both cores' times on the app's, and after it, to show that they did (drift, in ticks).
typedef struct
{
    uint32_t ticks;             // since the recording started
    uint32_t what;              // the probe's index, or a block's bytes with trace_event_block
} trace_event_t;

static const uint32_t trace_event_end = 0x80000000u;    // the probe's run ended, or the block was freed
static const uint32_t trace_event_block = 0x40000000u;

// CCOUNT wraps after 17.9 seconds at 240 MHz, which leaves the runs open at the limit time to end.
static const uint32_t trace_seconds = 10;

// A core's events. Only the core itself writes them while recording: each has one task that runs
// probes and allocates, the app's or the pool's worker.
typedef struct
{
    trace_event_t* events;      // TRACE_EVENTS of them
    uint32_t count;
    uint32_t frames_count;      // of those, the ones in whole frames
    uint32_t open;              // recorded runs that haven't ended
    uint32_t start;             // the core's CCOUNT when the recording started
} trace_core_t;

static struct
{
    trace_core_t cores[portNUM_PROCESSORS];
    bool recording;             // changes only between frames, when the worker is idle
    bool full;                  // a run found no room or no time: no more begin
    uint32_t frames;
    uint32_t ticks_max;         // trace_seconds
    uint32_t offset;            // the worker's CCOUNT less the app's
    size_t allocated;           // default_used when the recording started
    uint64_t start_us;
} trace;

void sr_probe_hook_begin(sr_probe_scope_t* scope)
{
    const uint32_t probe = scope->probe->index;
    if (!trace.recording || probe >= SR_PROBES_MAX || __atomic_load_n(&trace.full, __ATOMIC_RELAXED)) { return; }
    trace_core_t* core = &trace.cores[xPortGetCoreID()];
    // Room for this run's two events and for the ends of those it is in.
    if (core->count + core->open + 2 > TRACE_EVENTS || SR_PROBE_TICKS() - core->start > trace.ticks_max)
    {
        __atomic_store_n(&trace.full, true, __ATOMIC_RELAXED);
        return;
    }
    scope->hook[0] = 1;
    ++core->open;
    trace_event_t* event = &core->events[core->count++];
    event->what = probe;
    event->ticks = SR_PROBE_TICKS() - core->start;
}

void sr_probe_hook_end(sr_probe_scope_t* scope)
{
    const uint32_t ticks = SR_PROBE_TICKS();
    if (scope->hook[0] == 0) { return; }
    trace_core_t* core = &trace.cores[xPortGetCoreID()];
    --core->open;
    trace_event_t* event = &core->events[core->count++];
    event->what = scope->probe->index | trace_event_end;
    event->ticks = ticks - core->start;
}

static void trace_block(size_t bytes, bool freed)
{
    if (!trace.recording || __atomic_load_n(&trace.full, __ATOMIC_RELAXED)) { return; }
    trace_core_t* core = &trace.cores[xPortGetCoreID()];
    const uint32_t ticks = SR_PROBE_TICKS() - core->start;
    // Room for this event and for the ends of the runs it is in.
    if (core->count + core->open + 1 > TRACE_EVENTS || ticks > trace.ticks_max)
    {
        __atomic_store_n(&trace.full, true, __ATOMIC_RELAXED);
        return;
    }
    trace_event_t* event = &core->events[core->count++];
    event->what = (uint32_t)bytes | trace_event_block | (freed ? trace_event_end : 0);
    event->ticks = ticks;
}

// The app's core asks and the worker's answers with its CCOUNT, trace_clock_rounds times. The
// answer was read between the app's two readings, so halfway between those of the quickest
// round it is out by half that round at most.
static const uint32_t trace_clock_rounds = 64;

static struct
{
    BaseType_t app_core;
    uint32_t arrived;
    uint32_t asked;             // the round, from 1
    uint32_t answered;
    uint32_t worker_ticks;
    uint32_t round_trip;        // the quickest round, in ticks
    uint32_t offset;            // the worker's CCOUNT less the app's
} trace_clock;

static void trace_clock_job(void* data, uint32_t index)
{
    SR_UNUSED(data);
    SR_UNUSED(index);
    // Waits for the other job, so that each is on a core of its own.
    __atomic_add_fetch(&trace_clock.arrived, 1u, __ATOMIC_ACQ_REL);
    while (__atomic_load_n(&trace_clock.arrived, __ATOMIC_ACQUIRE) < 2) {}
    const bool asks = xPortGetCoreID() == trace_clock.app_core;
    for (uint32_t round = 1; round <= trace_clock_rounds; ++round)
    {
        if (!asks)
        {
            while (__atomic_load_n(&trace_clock.asked, __ATOMIC_ACQUIRE) != round) {}
            trace_clock.worker_ticks = SR_PROBE_TICKS();
            __atomic_store_n(&trace_clock.answered, round, __ATOMIC_RELEASE);
            continue;
        }
        const uint32_t before = SR_PROBE_TICKS();
        __atomic_store_n(&trace_clock.asked, round, __ATOMIC_RELEASE);
        while (__atomic_load_n(&trace_clock.answered, __ATOMIC_ACQUIRE) != round) {}
        const uint32_t round_trip = SR_PROBE_TICKS() - before;
        if (round_trip < trace_clock.round_trip)
        {
            trace_clock.round_trip = round_trip;
            trace_clock.offset = trace_clock.worker_ticks - (before + round_trip / 2);
        }
    }
}

// Fills in trace_clock's offset and round_trip: both 0 without a worker.
static void trace_clock_measure(void)
{
    memset(&trace_clock, 0, sizeof(trace_clock));
    if (platform_thread_count() < 2) { return; }
    trace_clock.app_core = xPortGetCoreID();
    trace_clock.round_trip = UINT32_MAX;
    platform_run_parallel(&trace_clock_job, NULL, 2);
}

// Starts a recording, between two frames, unless one is under way.
static void trace_start(void)
{
    if (trace.recording) { return; }
    const BaseType_t app_core = xPortGetCoreID();
    for (uint32_t i = 0; i < portNUM_PROCESSORS; ++i)
    {
        trace_core_t* core = &trace.cores[i];
        // Kept for the next recording, and not from the default allocator, whose blocks are the app's.
        if (core->events == NULL) { core->events = (trace_event_t*)heap_caps_malloc_prefer(TRACE_EVENTS * sizeof(trace_event_t), 2, MALLOC_CAP_SPIRAM, MALLOC_CAP_DEFAULT); }
        if (core->events == NULL)
        {
            platform_log("trace: no memory for TRACE_EVENTS\n");
            return;
        }
        core->count = 0;
        core->frames_count = 0;
        core->open = 0;
    }
    host_begin();
    static const char answer[] = "\n@@trace recording\n";
    host_write(answer, sizeof(answer) - 1);
    trace.full = false;
    trace.frames = 0;
    trace.ticks_max = trace_seconds * esp_rom_get_cpu_ticks_per_us() * 1000000u;
    trace_clock_measure();
    trace.offset = trace_clock.offset;
    trace.allocated = __atomic_load_n(&default_used, __ATOMIC_RELAXED);
    trace.start_us = board_micros64();
    const uint32_t start = SR_PROBE_TICKS();
    for (uint32_t i = 0; i < portNUM_PROCESSORS; ++i)
    {
        trace.cores[i].start = (BaseType_t)i == app_core ? start : start + trace.offset;
    }
    trace.recording = true;
}

// Sends the recording to the host, ticks and micros long.
static void trace_send(uint32_t ticks, uint32_t micros)
{
    const BaseType_t app_core = xPortGetCoreID();
    trace_clock_measure();
    char line[128];
    host_begin();
    int length = snprintf(line, sizeof(line), "\n@@trace begin %u %u %u %u %u %d %u\n", (unsigned)esp_rom_get_cpu_ticks_per_us(), (unsigned)trace.frames,
        (unsigned)micros, (unsigned)ticks, (unsigned)trace_clock.round_trip, (int)(int32_t)(trace_clock.offset - trace.offset), (unsigned)trace.allocated);
    host_write(line, (uint32_t)length);
    const sr_probe_t* probe;
    for (uint32_t i = 0; (probe = sr_probe(i)) != NULL; ++i)
    {
        // In parts, as the names and the path can be of any length.
        length = snprintf(line, sizeof(line), "@@trace probe %u %u ", (unsigned)i, (unsigned)probe->line);
        host_write(line, (uint32_t)length);
        host_write(probe->name, (uint32_t)strlen(probe->name));
        host_write(" ", 1);
        host_write(probe->function, (uint32_t)strlen(probe->function));
        host_write(" ", 1);
        host_write(probe->file, (uint32_t)strlen(probe->file));
        host_write("\n", 1);
    }
    for (uint32_t i = 0; i < portNUM_PROCESSORS; ++i)
    {
        trace_core_t* core = &trace.cores[i];
        if (trace.frames == 0) { core->frames_count = core->count; }
        length = snprintf(line, sizeof(line), "@@trace core %u %s\n", (unsigned)core->frames_count, (BaseType_t)i == app_core ? "app" : "worker");
        host_write(line, (uint32_t)length);
    }
    for (uint32_t i = 0; i < portNUM_PROCESSORS && !host.failed; ++i)
    {
        host_add((const uint8_t*)trace.cores[i].events, trace.cores[i].frames_count * sizeof(trace_event_t));
    }
    host_end("trace");
}

// After each frame: counts it if all of it was recorded, and otherwise ends the recording.
static void trace_frame_end(void)
{
    if (!trace.recording) { return; }
    if (!trace.full)
    {
        ++trace.frames;
        for (uint32_t i = 0; i < portNUM_PROCESSORS; ++i) { trace.cores[i].frames_count = trace.cores[i].count; }
        return;
    }
    trace.recording = false;
    const uint32_t ticks = SR_PROBE_TICKS() - trace.cores[xPortGetCoreID()].start;
    trace_send(ticks, (uint32_t)(board_micros64() - trace.start_us));
}
#endif

// The keys the host can press (command_key), by name.
static const struct
{
    const char* name;
    app_key_t key;
} command_keys[] = {
    { "button1", APP_KEY_BUTTON_1 }, { "button2", (app_key_t)(APP_KEY_BUTTON_1 + 1) },
    { "button3", (app_key_t)(APP_KEY_BUTTON_1 + 2) }, { "button4", APP_KEY_BUTTON_4 },
    { "space", APP_KEY_SPACE }, { "enter", APP_KEY_ENTER }, { "escape", APP_KEY_ESCAPE },
    { "left", APP_KEY_LEFT }, { "right", APP_KEY_RIGHT }, { "up", APP_KEY_UP }, { "down", APP_KEY_DOWN },
};

// "key NAME down" or "key NAME up" (NAME from command_keys), as the board's buttons send them:
// no auto-repeat. Returns false for a line that isn't one.
static bool command_key(const char* line)
{
    if (strncmp(line, "key ", 4) != 0) { return false; }
    const char* name = line + 4;
    const char* state = strchr(name, ' ');
    if (state == NULL) { return false; }
    const bool down = strcmp(state + 1, "down") == 0;
    if (!down && strcmp(state + 1, "up") != 0) { return false; }
    for (uint32_t i = 0; i < sizeof(command_keys) / sizeof(command_keys[0]); ++i)
    {
        if (strlen(command_keys[i].name) == (size_t)(state - name) &&
            strncmp(command_keys[i].name, name, (size_t)(state - name)) == 0)
        {
            app_event_t event;
            event.key.type = down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP;
            event.key.key = command_keys[i].key;
            event.key.repeat = false;
            input_event(&event);
            return true;
        }
    }
    return false;
}

// "touch down X Y", "touch move X Y" or "touch up", in backbuffer pixels, as one finger: the
// lowest free when it goes down, as the touch screen's are, which it keeps from them until it
// goes up. Returns false for a line that isn't one.
static bool command_touch(const char* line)
{
    static bool down = false;
    static uint32_t finger = 0;
    static int32_t x = 0;
    static int32_t y = 0;
    app_event_type_t type;
    const char* rest;
    if (strncmp(line, "touch down ", 11) == 0) { type = APP_EVENT_TOUCH_DOWN; rest = line + 11; }
    else if (strncmp(line, "touch move ", 11) == 0) { type = APP_EVENT_TOUCH_MOVE; rest = line + 11; }
    else if (strcmp(line, "touch up") == 0) { type = APP_EVENT_TOUCH_UP; rest = NULL; }
    else { return false; }
    if (rest != NULL)
    {
        char* end;
        x = (int32_t)strtol(rest, &end, 10);
        y = (int32_t)strtol(end, NULL, 10);
    }
    // A finger that is up can't move or go up again, nor one that is down touch again.
    if ((type == APP_EVENT_TOUCH_DOWN) == down) { return true; }
    down = type != APP_EVENT_TOUCH_UP;
#if HAS_TOUCH
    uint32_t* used = &touch_fingers_used;
#else
    uint32_t none = 0;
    uint32_t* used = &none;
#endif
    if (type == APP_EVENT_TOUCH_DOWN)
    {
        finger = 0;
        while ((*used & (1u << finger)) != 0) { ++finger; }
        if (finger >= APP_TOUCH_COUNT) { down = false; return true; }
        *used |= 1u << finger;
    }
    else if (type == APP_EVENT_TOUCH_UP)
    {
        *used &= ~(1u << finger);
    }
    app_event_t event;
    event.touch.type = type;
    event.touch.finger = finger;
    event.touch.x = x;
    event.touch.y = y;
    input_event(&event);
    return true;
}

// Commands from the host, a line at a time on the USB serial port: "snap" sends the next frame
// to the host (snapshot); "trace" records the next frames' probes and sends them (trace); "key
// ..." and "touch ..." are input, as if from the board's buttons and touch screen (command_key,
// command_touch: tools/board.py --input). Others are ignored.
static void poll_commands(void)
{
    static char line[32];
    static uint32_t length = 0;
    uint8_t c;
    while (serial_ready && usb_serial_jtag_read_bytes(&c, 1, 0) == 1)
    {
        if (c != '\n' && c != '\r')
        {
            // A line too long for any command is let through, cut, to be ignored.
            if (length < sizeof(line) - 1) { line[length++] = (char)c; }
            continue;
        }
        line[length] = '\0';
        length = 0;
        if (strcmp(line, "snap") == 0)
        {
            snapshot.requested = true;
            // Every band, or those the frame doesn't change (sr_recorder_band_hash) would be
            // missing from it.
            sr_display_invalidate(panel_display);
        }
#if REPORT_TRACE
        else if (strcmp(line, "trace") == 0) { trace_start(); }
#endif
        else if (!command_key(line))
        {
            command_touch(line);
        }
    }
}
#endif

#if VSYNC_FPS > 0
// With the app's vsync, given when a frame is due (VSYNC_FPS): by the panel's TE signal's
// interrupt where the board wires it (lcd_te_pin), otherwise by a timer. NULL without vsync. A
// binary semaphore holds one frame at most, so a frame that took longer than its time starts
// the next at once, as the desktops do, rather than waiting for another.
static SemaphoreHandle_t refresh_semaphore = NULL;

static void IRAM_ATTR refresh_interrupt(void* argument)
{
    SR_UNUSED(argument);
    // Every PANEL_REFRESH_HZ / VSYNC_FPS'th refresh.
    static uint32_t refreshes = 0;
    if (++refreshes < PANEL_REFRESH_HZ / VSYNC_FPS) { return; }
    refreshes = 0;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(refresh_semaphore, &woken);
    if (woken == pdTRUE) { portYIELD_FROM_ISR(); }
}

static void refresh_timer(void* argument)
{
    SR_UNUSED(argument);
    xSemaphoreGive(refresh_semaphore);
}

// Starts giving refresh_semaphore, after the panel's lcd_init. Without it, frames go unpaced.
static void refresh_start(void)
{
    refresh_semaphore = xSemaphoreCreateBinary();
    if (refresh_semaphore == NULL)
    {
        platform_log("vsync: no semaphore, so frames are drawn as fast as they can be\n");
        return;
    }
    const int32_t te_pin = lcd_te_pin();
    if (te_pin >= 0 && pin_interrupt(te_pin, false, GPIO_INTR_POSEDGE, &refresh_interrupt))
    {
        return;
    }
    esp_timer_create_args_t timer_args = {};
    timer_args.callback = &refresh_timer;
    timer_args.dispatch_method = ESP_TIMER_TASK;
    timer_args.name = "refresh";
    timer_args.skip_unhandled_events = true;
    esp_timer_handle_t timer = NULL;
    if (esp_timer_create(&timer_args, &timer) != ESP_OK || esp_timer_start_periodic(timer, 1000000 / VSYNC_FPS) != ESP_OK)
    {
        platform_log("vsync: no timer, so frames are drawn as fast as they can be\n");
        vSemaphoreDelete(refresh_semaphore);
        refresh_semaphore = NULL;
    }
}

// With the app's vsync, blocks until the next frame is due, or returns at once if it fell due
// while the last frame was drawn. The core idles meanwhile.
static void refresh_wait(void)
{
    if (refresh_semaphore == NULL) { return; }
    static bool timeout_reported = false;
    if (xSemaphoreTake(refresh_semaphore, pdMS_TO_TICKS(REFRESH_TIMEOUT_MS)) != pdTRUE && !timeout_reported)
    {
        platform_log("vsync: no refresh from the panel in REFRESH_TIMEOUT_MS\n");
        timeout_reported = true;
    }
}
#endif

static void esp32_start(void)
{
    loop_task = xTaskGetCurrentTaskHandle();
    if (PIN_BUTTON_1 >= 0) { pin_input(PIN_BUTTON_1, true, GPIO_INTR_DISABLE); }
    if (PIN_BUTTON_2 >= 0) { pin_input(PIN_BUTTON_2, true, GPIO_INTR_DISABLE); }

    // For platform_log. Add a delay to catch the first lines.
    serial_start();
    // vTaskDelay(pdMS_TO_TICKS(3000));

    app_config_t config;
    config.title = "";
    config.width = 0;                   // the panel's
    config.height = 0;
    config.rotation = sr_display_rotation_0;
    config.orientation = APP_ORIENTATION_ANY;
    config.rotatable = false;
    config.band_rows = 0;               // LCD_BAND_ROWS
    config.pixel_size = 1;
    config.resize = APP_RESIZE_FIXED;
    config.vsync = true;
    config.motion_rate = 0;
    config.allocator = { { NULL }, &default_allocate, &default_free, &default_usage };
    config.find_target = NULL;
    config.list_targets = NULL;
    app_configure(&config);

#if REPORT_MEMORY
    memory_before_display_free = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    memory_before_display_largest = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
#endif
    sr_display_t* display = lcd_display_create(config.rotation, config.orientation, config.rotatable, config.allocator);
    assert(display != NULL);
    panel_display = display;
#if REPORT_SNAPSHOT
    snapshot.send = display->send;
    display->send = &snapshot_send;
#endif
#if REPORT_MEMORY
    memory_after_display_free = heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    memory_after_display_largest = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
#endif
    // Straight after the display's pixels (see pool).
    if (portNUM_PROCESSORS > 1 && !pool_start())
    {
        platform_log("platform_run_parallel: couldn't start the worker task, so jobs run on one core\n");
    }
    // 3D drawn into the display shares its work between the cores.
    display->run = &platform_run_parallel;
    display->run_threads = platform_thread_count();
#if HAS_TOUCH
    // After the display, whose pixels need the largest block of internal RAM there
    // is, and before a CST816 has been left untouched long enough to fall asleep.
    touch_setup();
#endif
#if HAS_IMU
    imu_setup(config.motion_rate);
#endif
#if HAS_POWER
    power_setup();
#endif
    files_setup();
#if VSYNC_FPS > 0
    if (config.vsync) { refresh_start(); }
#endif
    app_init(display);
}

// The buttons' pins (APP_KEY_BUTTON_1 on), and which of them the app was last told are down.
static const int8_t button_pins[] = { PIN_BUTTON_1, PIN_BUTTON_2 };
static bool button_down[sizeof(button_pins)];

// The buttons, as key events when they change: pressed is low.
static void poll_buttons(void)
{
    for (uint32_t i = 0; i < sizeof(button_pins); ++i)
    {
        if (button_pins[i] < 0) { continue; }
        const bool now = gpio_get_level((gpio_num_t)button_pins[i]) == 0;
        if (now != button_down[i])
        {
            button_down[i] = now;
            app_event_t event;
            event.key.type = now ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP;
            event.key.key = (app_key_t)(APP_KEY_BUTTON_1 + i);
            event.key.repeat = false;
            input_event(&event);
        }
    }
}

#if IDLE_SECONDS > 0
// Awake, the app runs and takes input; dark, the panel is off and the app suspended; waking,
// the app runs again, but takes no input until the press that woke it is let go.
typedef enum
{
    idle_awake,
    idle_dark,
    idle_waking
} idle_state_t;
static idle_state_t idle_state = idle_awake;
// The CPU's clock while awake, in MHz, which waking sets back.
static uint32_t idle_awake_cpu_mhz = 0;

// The CPU's clock, in MHz.
static uint32_t cpu_mhz(void)
{
    rtc_cpu_freq_config_t config;
    rtc_clk_cpu_freq_get_config(&config);
    return config.freq_mhz;
}

// Sets the CPU's clock to mhz (80, 160 or 240 on the S3), as ESP-IDF's power management would,
// which these builds leave out (CONFIG_PM_ENABLE), and as the Arduino core did: false if it
// can't. The APB clock stays at 80 MHz, so the peripherals keep their rates, and FreeRTOS's
// tick and esp_timer count the S3's systimer, which the CPU's clock doesn't drive.
static bool cpu_set_mhz(uint32_t mhz)
{
    rtc_cpu_freq_config_t config;
    if (!rtc_clk_cpu_freq_mhz_to_config(mhz, &config)) { return false; }
    rtc_clk_cpu_freq_set_config_fast(&config);
    return true;
}

// Whether the app was last told a button, a finger or the touch key is down.
static bool idle_input_down(void)
{
    for (uint32_t i = 0; i < sizeof(button_down); ++i)
    {
        if (button_down[i]) { return true; }
    }
#if HAS_TOUCH
    if (touch_key || touch_fingers_used != 0) { return true; }
#endif
    return false;
}

// What is pressed now, a button or the touch screen, read without telling the app: its name,
// for the log, or NULL if nothing is.
static const char* idle_input_pressed(void)
{
    static const char* const button_names[] = { "button 1", "button 2" };
    for (uint32_t i = 0; i < sizeof(button_pins); ++i)
    {
        if (button_pins[i] >= 0 && gpio_get_level((gpio_num_t)button_pins[i]) == 0) { return button_names[i]; }
    }
#if HAS_TOUCH
    // Read while it interrupts and while anything is held: a controller needn't interrupt when
    // the last finger goes up.
    static bool touch_held = false;
    if (touch_ready && (touch_interrupt || touch_held))
    {
        touch_interrupt = false;
        touch_point_t points[TOUCH_MAX_POINTS];
        bool key;
        const int32_t count = touch_read(points, &key);
        // A failed read, or a CST816 asleep, has nothing held. A lifted point, a tap the
        // controller saw, woke the board but isn't held.
        touch_held = key || count == TOUCH_TOO_MANY;
        for (int32_t i = 0; i < count; ++i)
        {
            if (!points[i].lifted) { touch_held = true; }
        }
        if (touch_held || count > 0) { return "the touch screen"; }
    }
#endif
    return NULL;
}

// After a frame: turns the panel off and suspends the app once there has been no input for
// IDLE_SECONDS, nothing being held. Kept on, the time counts from the last frame.
static void idle_check(void)
{
#if REPORT_TRACE
    // Going idle changes the CPU's clock, which a trace's times are in.
    if (trace.recording) { return; }
#endif
    if (idle_kept_on || idle_input_down())
    {
        idle_input_ms = board_millis();
        return;
    }
    if (board_millis() - idle_input_ms < (uint32_t)IDLE_SECONDS * 1000u) { return; }
    app_event_t event;
    event.type = APP_EVENT_SUSPENDED;
    esp32_event(&event);
    lcd_display_set_power(panel_display, false);
    idle_state = idle_dark;
    // After the panel's last transfer; waking sets it back before the panel's first.
    idle_awake_cpu_mhz = cpu_mhz();
    const bool lowered = cpu_set_mhz(IDLE_CPU_MHZ);
    char line[96];
    snprintf(line, sizeof(line), "idle: the panel is off until a button or the screen is pressed, the CPU at %u MHz\n", (unsigned)(lowered ? IDLE_CPU_MHZ : idle_awake_cpu_mhz));
    platform_log(line);
}

// Before a frame, while not awake: dark, turns the panel on and resumes the app at a press;
// waking, lets input reach the app again once the press is let go. Returns false while the
// app stays suspended.
static bool idle_wake(void)
{
    const char* const pressed = idle_input_pressed();
    if (idle_state == idle_dark)
    {
        if (pressed == NULL) { return false; }
        cpu_set_mhz(idle_awake_cpu_mhz);
        lcd_display_set_power(panel_display, true);
        idle_state = idle_waking;
        char line[64];
        snprintf(line, sizeof(line), "idle: %s pressed, the panel is on\n", pressed);
        platform_log(line);
        app_event_t event;
        event.type = APP_EVENT_RESUMED;
        esp32_event(&event);
    }
    if (pressed == NULL)
    {
        platform_log("idle: let go\n");
        idle_state = idle_awake;
        idle_input_ms = board_millis();
    }
    return true;
}
#endif

#if REPORT_STACK
// The stacks' use so far, every 2 seconds (REPORT_STACK).
static void report_stack(void)
{
    static uint32_t last = 0;
    if (last != 0 && board_millis() - last < 2000) { return; }
    last = board_millis();
    platform_stack_t loop_stack;
    if (!platform_stack(0, &loop_stack)) { return; }
    char line[96];
    platform_stack_t worker_stack;
    if (platform_thread_count() > 1 && platform_stack(1, &worker_stack))
    {
        snprintf(line, sizeof(line), "stack: loop used %u of %u bytes, worker used %u of %u bytes\n", (unsigned)loop_stack.used, (unsigned)loop_stack.size, (unsigned)worker_stack.used, (unsigned)worker_stack.size);
    }
    else
    {
        snprintf(line, sizeof(line), "stack: loop used %u of %u bytes\n", (unsigned)loop_stack.used, (unsigned)loop_stack.size);
    }
    platform_log(line);
}
#endif

#if REPORT_FPS
// The frames a second since the last report, every 2 seconds (REPORT_FPS): the app's seconds when
// its clock has a fixed step (CLOCK_STEP_MS), and the number of the last frame with them.
static void report_fps(void)
{
    static uint64_t last_us = 0;
    static uint32_t frames = 0;
    static uint32_t frame = 0;
    const uint64_t now_us = board_micros64();
    ++frame;
    if (last_us == 0) { last_us = now_us; return; }
    ++frames;
    const uint64_t elapsed_us = now_us - last_us;
    if (CLOCK_STEP_MS > 0 ? frames * CLOCK_STEP_MS < 2000 : elapsed_us < 2000000) { return; }
    const uint32_t tenths = (uint32_t)(((uint64_t)frames * 10000000 + elapsed_us / 2) / elapsed_us);
    char last_frame[32] = "";
    if (CLOCK_STEP_MS > 0) { snprintf(last_frame, sizeof(last_frame), " (to frame %u)", (unsigned)frame); }
    char line[64];
    snprintf(line, sizeof(line), "fps: %u.%u%s\n", (unsigned)(tenths / 10), (unsigned)(tenths % 10), last_frame);
    platform_log(line);
    last_us = now_us;
    frames = 0;
}
#endif

static void esp32_frame(void)
{
#if IDLE_SECONDS > 0
    if (idle_state != idle_awake && !idle_wake())
    {
        vTaskDelay(pdMS_TO_TICKS(IDLE_POLL_MS));
        return;
    }
#endif
#if VSYNC_FPS > 0
    // Before the input, so that the frame takes what came while it waited.
    refresh_wait();
#endif
#if REPORT_SNAPSHOT
    poll_commands();
#endif
#if IDLE_SECONDS > 0
    // The press that woke the board doesn't reach the app.
    if (idle_state == idle_awake)
#endif
    {
        poll_buttons();
#if HAS_TOUCH
        poll_touch();
#endif
    }
    // The panel is on here.
    if (brightness_changed)
    {
        lcd_display_set_brightness(panel_display, brightness_level);
        brightness_changed = false;
    }
#if CLOCK_STEP_MS > 0
    app_clock_us += CLOCK_STEP_MS * 1000u;
#endif
    SR_PROBE_BEGIN(frame);
    app_frame();
    SR_PROBE_END(frame);
#if REPORT_TRACE
    trace_frame_end();
#endif
#if REPORT_STACK
    report_stack();
#endif
#if REPORT_MEMORY
    report_memory();
#endif
#if REPORT_FPS
    report_fps();
#endif
#if IDLE_SECONDS > 0
    if (idle_state == idle_awake) { idle_check(); }
#endif
}

#if defined(ARDUINO)
// Arduino's entry points, under PlatformIO's Arduino framework, whose app_main starts the loop
// task (on core 1, with LOOP_STACK_SIZE) that calls them.
void setup()
{
    esp32_start();
}

void loop()
{
    esp32_frame();
}
#else
// Plain ESP-IDF's entry point, on its main task: its stack (CONFIG_ESP_MAIN_TASK_STACK_SIZE)
// wants to be as big as Arduino's loop task's (CONFIG_ARDUINO_LOOP_STACK_SIZE).
extern "C" void app_main(void)
{
    esp32_start();
    for (;;)
    {
        esp32_frame();
    }
}
#endif
