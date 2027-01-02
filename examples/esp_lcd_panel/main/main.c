// Draws on a panel with sr_backbuffer: a ball that bounces off the edges, and how many frames were
// drawn in the last second.
//
// The number can be higher than the whole frames that the panel's bus could carry, as only the bands
// of rows that have changed are sent.
//
// menuconfig chooses the panel, under Example. For another one, write a file like panel_t_display_s3.c
// or panel_st7789_spi.c: its panel_start() starts the panel with esp_lcd, and nothing here changes.

#include <inttypes.h>
#include <stdio.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "sr_backbuffer.h"
#include "sr_esp32.h"
#include "noto_sans_regular_8pt_7b.h"
#include "panel.h"

#define BALL_SIZE 60

static panel_t panel;
static sr_display_t* display;

// Where something is that moves from 0 to range and back, a pixel every us_per_pixel microseconds.
static int32_t bounce(int64_t us, int32_t us_per_pixel, int32_t range)
{
    const int32_t moved = (int32_t)(us / us_per_pixel % (2 * range));
    return moved < range ? moved : 2 * range - moved;
}

static void draw(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, uint32_t frames_per_second)
{
    char text[40];
    const int length = snprintf(text, sizeof(text), "%dx%d, %" PRIu32 " frames a second", backbuffer->width, backbuffer->height, frames_per_second);

    // Each frame draws every pixel, as the last frame's aren't kept.
    sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, BALL_SIZE, BALL_SIZE, sr_pack_pixel(240, 140, 60));
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)length, text, 8, 20, 0, 0, &noto_sans_regular_8pt_7b, SR_PIXEL_WHITE);
}

// Starts the panel and makes its display. Returns false if it can't, once it has logged why. Called by
// app_main(), or by setup() (arduino.cpp).
bool start(void)
{
    panel = panel_start();
    display = sr_esp32_display_create(panel.io, panel.panel, panel.width, panel.height);
    return display != NULL;
}

// Draws a frame, if the ball has moved since the last one. Called again and again by app_main(), or by
// loop() (arduino.cpp).
void draw_frame(void)
{
    static int64_t second;      // When the second began that frames counts.
    static uint32_t frames;
    static uint32_t frames_per_second;
    static int32_t last_x = -1;
    static int32_t last_y = -1;

    const int64_t now = esp_timer_get_time();
    if (now - second >= 1000000)
    {
        frames_per_second = frames;
        frames = 0;
        second = now;
        ESP_LOGI("example", "%" PRIu32 " frames a second", frames_per_second);
        // ESP-IDF's idle task must run now and then, or its watchdog complains: a program that
        // draws all the time may never leave it any.
        vTaskDelay(1);
    }

    const int32_t x = bounce(now, 5000, panel.width - BALL_SIZE);
    const int32_t y = bounce(now, 8000, panel.height - BALL_SIZE);
    // The panel shows this frame already.
    if (x == last_x && y == last_y) { return; }
    last_x = x;
    last_y = y;

    sr_display_wait(display);
    draw(display->backbuffer, x, y, frames_per_second);
    // The frame can still be being sent when this returns.
    sr_display_present(display);
    ++frames;
}

#if !defined(ARDUINO)
void app_main(void)
{
    if (!start()) { return; }
    for (;;) { draw_frame(); }
}
#endif
