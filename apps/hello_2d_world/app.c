// The least an app does to draw with sr_backbuffer, the same on every platform: a dial with a
// hand that turns once every 4 seconds, and a line of text. Build it with an app name after the
// configuration, such as platforms/macos/run.sh release hello_2d_world (see AGENTS.md).
//
// What doesn't change from frame to frame is worked out once: in app_init, and again when the
// backbuffer's size changes (APP_EVENT_RESIZED) for what depends on it. A frame only draws.

#include "sr_backbuffer.h"
#include "noto_sans_regular_8pt_7b.h"
#include "app.h"
#include "platform.h"

static const char text[] = "Hello, 2D world!";
#define TEXT_LENGTH (sizeof(text) - 1)

static sr_display_t* display;
static const sr_font_t* font;
static int16_t text_width;
static int16_t text_height;

// The layout, from the backbuffer's size.
static int32_t cx;
static int32_t cy;
static int32_t radius;
static int32_t text_x;
static int32_t text_y;

// The dial in the middle and the text centred below it.
static void layout(const sr_backbuffer_t* backbuffer)
{
    const int32_t width = backbuffer->width;
    const int32_t height = backbuffer->height;
    radius = (width < height ? width : height) / 3;
    cx = width / 2;
    cy = height / 2;
    text_x = cx - text_width / 2;
    text_y = cy + radius + (height / 2 - radius - text_height) / 2 + font->baseline;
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
    sr_font_text_size(font, TEXT_LENGTH, text, &text_width, &text_height);
    layout(display->backbuffer);
}

void app_frame(void)
{
    // Wait until the last frame has been sent, then draw this one.
    sr_display_wait(display);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // The hand's angle in degrees, clockwise from straight up.
    const sr_fixed_t turn = SR_FIXED_DIV(SR_INT32_TO_FIXED(platform_millis() % 4000), SR_INT32_TO_FIXED(4000));
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_FIXED_MUL(SR_FIXED_360, turn), &sina, &cosa);
    const int32_t hand = radius - 8;
    const int32_t hx = cx + SR_FIXED_TO_INT32(SR_FIXED_MUL(SR_INT32_TO_FIXED(hand), sina));
    const int32_t hy = cy - SR_FIXED_TO_INT32(SR_FIXED_MUL(SR_INT32_TO_FIXED(hand), cosa));

    // SR_CLIP_CHECKED_NONE: nothing is known to be inside the scissor, so every call clips.
    sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(cx - radius), (int16_t)(cy - radius), (int16_t)(radius * 2), (int16_t)(radius * 2), sr_pack_pixel(60, 120, 160));
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(cx - radius), (int16_t)(cy - radius), (int16_t)(radius * 2), (int16_t)(radius * 2), SR_PIXEL_WHITE);
    sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)cx, (int16_t)cy, (int16_t)hx, (int16_t)hy, SR_PIXEL_YELLOW);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, TEXT_LENGTH, text, (int16_t)text_x, (int16_t)text_y, 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        layout(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
        platform_quit();
        break;
    default:
        break;
    }
}

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
