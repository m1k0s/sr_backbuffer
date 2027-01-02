// Draws where the board's screen is touched. The BOOT button clears the drawing.
//
// menuconfig chooses the board, under Example.

#include <stdlib.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include "sr_backbuffer.h"
#include "sr_esp32_board.h"
#include "noto_sans_regular_8pt_7b.h"

#if defined(CONFIG_EXAMPLE_BOARD_WAVESHARE_S3_TOUCH_AMOLED_1_8)
#define BOARD sr_esp32_board_waveshare_s3_touch_amoled_1_8
#else
#define BOARD sr_esp32_board_lilygo_t_display_s3_amoled_touch
#endif

#define DOT_SIZE    9   // in pixels
#define DOT_SPACING 3   // the most pixels between a line's dots, across or down

static sr_display_t* display;

// A line is drawn as dots. They are kept, as a display doesn't keep the last frame's pixels: each
// frame draws them all. Once there are as many as fit, a new one replaces the oldest.
typedef struct
{
    int16_t x;
    int16_t y;
    uint8_t finger;
} dot_t;

static dot_t dots[2000];
#define DOTS_MAX (sizeof(dots) / sizeof(dots[0]))
static uint32_t dots_added;     // since the drawing was cleared

static void add_dot(int32_t x, int32_t y, uint32_t finger)
{
    dots[dots_added % DOTS_MAX] = (dot_t){ .x = (int16_t)x, .y = (int16_t)y, .finger = (uint8_t)finger };
    ++dots_added;
}

// Adds the dots of a line, without the one that it starts from.
static void add_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t finger)
{
    const int32_t across = abs(x1 - x0);
    const int32_t down = abs(y1 - y0);
    const int32_t steps = ((across > down ? across : down) + DOT_SPACING - 1) / DOT_SPACING;
    for (int32_t i = 1; i <= steps; ++i)
    {
        add_dot(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, finger);
    }
}

// Adds what fingers have done since the last call to the drawing. Returns whether that changed it.
static bool read_touch(void)
{
    static int32_t last_x[SR_ESP32_BOARD_FINGERS_MAX];
    static int32_t last_y[SR_ESP32_BOARD_FINGERS_MAX];

    sr_esp32_board_touch_t read;
    sr_esp32_board_read_touch(&read);
    bool changed = false;
    for (uint32_t i = 0; i < read.count; ++i)
    {
        const sr_esp32_touch_t* touch = &read.touches[i];
        if (touch->type == SR_ESP32_TOUCH_DOWN)
        {
            add_dot(touch->x, touch->y, touch->finger);
        }
        else if (touch->type == SR_ESP32_TOUCH_MOVE)
        {
            add_line(last_x[touch->finger], last_y[touch->finger], touch->x, touch->y, touch->finger);
        }
        else
        {
            continue;   // Lifted or cancelled: there is nothing to add.
        }
        last_x[touch->finger] = touch->x;
        last_y[touch->finger] = touch->y;
        changed = true;
    }
    return changed;
}

static void draw(sr_backbuffer_t* backbuffer)
{
    static const char text[] = "Draw with a finger. BOOT clears.";
    const sr_pixel_t colors[SR_ESP32_BOARD_FINGERS_MAX] = { sr_pack_pixel(240, 140, 60), sr_pack_pixel(90, 180, 240) };
    const int16_t inset = sr_esp32_board()->safe_inset;     // The panel's corners are rounded.

    sr_clear(backbuffer, SR_PIXEL_BLACK);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, inset, inset + 12, 0, 0, &noto_sans_regular_8pt_7b, SR_PIXEL_WHITE);
    const uint32_t first = dots_added > DOTS_MAX ? dots_added - DOTS_MAX : 0;
    for (uint32_t i = first; i < dots_added; ++i)
    {
        const dot_t* dot = &dots[i % DOTS_MAX];
        sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, dot->x - DOT_SIZE / 2, dot->y - DOT_SIZE / 2, DOT_SIZE, DOT_SIZE, colors[dot->finger]);
    }
}

// Starts the board and makes its display. Returns false if it can't, once it has logged why. Called by
// app_main(), or by setup() (arduino.cpp).
bool start(void)
{
    display = sr_esp32_board_display_create(&BOARD, sr_display_rotation_90);
    return display != NULL;
}

// Reads the board, and draws a frame if that changed the drawing. Called again and again by app_main(),
// or by loop() (arduino.cpp).
void draw_frame(void)
{
    static uint32_t last_held;
    static bool changed = true;     // The first frame is always drawn.

    const uint32_t held = sr_esp32_board_read_buttons();
    if ((held & ~last_held & SR_ESP32_BUTTON_1) != 0)
    {
        dots_added = 0;
        changed = true;
    }
    last_held = held;
    changed |= read_touch();

    if (changed)
    {
        sr_display_wait(display);
        draw(display->backbuffer);
        sr_display_present(display);
        changed = false;
    }
    // About as often as the touch controller has a new position. It also leaves ESP-IDF's idle task
    // time to run.
    vTaskDelay(pdMS_TO_TICKS(10));
}

#if !defined(ARDUINO)
void app_main(void)
{
    if (!start()) { return; }
    for (;;) { draw_frame(); }
}
#endif
