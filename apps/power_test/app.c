// A board's current on a USB power meter in line with its USB-C port: a fixed sequence of
// phases, each a full-screen fill at one brightness held for POWER_TEST_PHASE_SECONDS, with
// nothing to press. Each phase logs its start and end, and where the power comes from, and
// shows its pass, number and name small in a corner to read, or film, beside the meter. After
// the last phase the app lets the screen go, so a board turns its panel off after IDLE_SECONDS;
// a press wakes it and starts the next pass.
//
//   tools/board.py <env> --app power_test --flags -DIDLE_SECONDS=10 --keep
//
// - A Waveshare board charges its battery over USB: take it out, and check that each phase
//   logs "power external, no battery".
// - A meter can lag: read each phase from about 20 s in, in watts if the meter shows them
//   more finely than amps. -DIDLE_CPU_MHZ=240 keeps the awake clock while dark, to compare.
//
// A desktop runs the same sequence, but can't set the brightness or turn its screen off.

#include <stdio.h>
#include "sr_backbuffer.h"
#include "noto_sans_regular_8pt_7b.h"
#include "app.h"
#include "platform.h"

// How long each phase holds, in seconds.
#ifndef POWER_TEST_PHASE_SECONDS
#define POWER_TEST_PHASE_SECONDS 60
#endif

typedef struct
{
    const char* name;
    uint8_t grey;           // the fill's level, 0 (black) to 255 (white)
    int16_t brightness;     // platform_set_brightness's level
    bool redraw;            // true: draws and presents every frame; false: once
} phase_t;

static const phase_t phases[] =
{
    { "black 255", 0, 255, false },
    { "white 0", 255, 0, false },
    { "white 16", 255, 16, false },
    { "white 64", 255, 64, false },
    { "white 128", 255, 128, false },
    { "white 192", 255, 192, false },
    { "white 255", 255, 255, false },
    { "grey 128", 128, 128, false },
    { "grey 255", 128, 255, false },
    { "white 128 redrawn", 255, 128, true },
};
#define PHASE_COUNT ((uint32_t)(sizeof(phases) / sizeof(phases[0])))

static sr_display_t* display;
static const sr_font_t* font;
static uint32_t pass;               // 1 for the first pass through the phases
static uint32_t phase;              // the phase showing, or PHASE_COUNT once they are done
static uint32_t phase_start_ms;
static bool drawn;                  // the phase has been drawn and presented at least once

// Where the power comes from and the battery's charge, for the log: "external, no battery"
// is the reading wanted (external with a full battery attached still tops it up).
static void power_text(char* text, uint32_t size)
{
    platform_power_t power;
    if (!platform_power(&power))
    {
        snprintf(text, size, "unknown");
        return;
    }
    static const char* const sources[] = { "unknown", "battery", "charging", "external" };
    const char* const source = (uint32_t)power.source < 4u ? sources[power.source] : "unknown";
    if (power.battery_percent < 0)
    {
        snprintf(text, size, "%s, no battery", source);
    }
    else
    {
        snprintf(text, size, "%s, battery %d%%", source, (int)power.battery_percent);
    }
}

static void log_phase(const char* what)
{
    char power[40];
    power_text(power, sizeof(power));
    char line[160];
    snprintf(line, sizeof(line), "power: pass %u phase %u/%u %s %s at %u ms, power %s\n", (unsigned)pass, (unsigned)(phase + 1), (unsigned)PHASE_COUNT, phases[phase].name, what, (unsigned)platform_millis(), power);
    platform_log(line);
}

static void start_phase(uint32_t index)
{
    phase = index;
    phase_start_ms = platform_millis();
    drawn = false;
    if (phase < PHASE_COUNT)
    {
        platform_set_brightness(phases[phase].brightness);
        log_phase("begin");
        return;
    }
    // Done: the panel goes off after IDLE_SECONDS, at the panel's own brightness when it wakes.
    platform_set_brightness(PLATFORM_BRIGHTNESS_SYSTEM);
    platform_keep_screen_on(false);
    char line[96];
    snprintf(line, sizeof(line), "power: pass %u done at %u ms: the screen goes dark; a press starts the next pass\n", (unsigned)pass, (unsigned)platform_millis());
    platform_log(line);
}

static void start_pass(void)
{
    ++pass;
    platform_keep_screen_on(true);
    start_phase(0);
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 320;
    config->height = 240;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    font = noto_sans_regular_8pt_7b();
    start_pass();
}

void app_frame(void)
{
    if (phase < PHASE_COUNT && platform_millis() - phase_start_ms >= (uint32_t)POWER_TEST_PHASE_SECONDS * 1000u)
    {
        log_phase("end");
        start_phase(phase + 1);
    }
    // Once done, the last phase stays on the screen until it goes dark.
    if (drawn && (phase >= PHASE_COUNT || !phases[phase].redraw)) { return; }

    sr_display_wait(display);
    sr_backbuffer_t* backbuffer = display->backbuffer;
    const phase_t* shown = &phases[phase < PHASE_COUNT ? phase : PHASE_COUNT - 1];
    const uint8_t grey = shown->grey;
    sr_clear(backbuffer, sr_pack_pixel(grey, grey, grey));

    // The label, in the corner inside the screen's safe area, dark on a light fill.
    platform_screen_t screen;
    platform_screen(&screen);
    char label[48];
    const int written = snprintf(label, sizeof(label), "%u.%u %s", (unsigned)pass, (unsigned)(phase < PHASE_COUNT ? phase + 1 : PHASE_COUNT), shown->name);
    const sr_pixel_t ink = grey >= 128 ? SR_PIXEL_BLACK : sr_pack_pixel(96, 96, 96);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)written, label, (int16_t)screen.inset_left, (int16_t)(screen.inset_top + font->baseline), 0, 0, font, ink);

    sr_display_present(display);
    drawn = true;
}

void app_cleanup(void)
{
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_RESIZED:
        drawn = false;
        break;
    case APP_EVENT_SUSPENDED:
        platform_log("power: dark\n");
        break;
    case APP_EVENT_RESUMED:
        platform_log("power: awake\n");
        start_pass();
        break;
    case APP_EVENT_QUIT_REQUESTED:
        platform_quit();
        break;
    default:
        break;
    }
}

// The other single headers' code: compiled once, in this file, after the app so that its own
// code can't lean on what the implementations include. The library's is apps/shared's, which
// sources.txt names: compiled once for every app, and cached across them.
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
