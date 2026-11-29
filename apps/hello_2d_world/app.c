// The least an app does to draw with sr_backbuffer, the same on every platform: a dial with a
// hand that turns once every 4 seconds, and a line of text. Build it with an app name after the
// configuration, such as platforms/macos/run.sh release hello_2d_world (see AGENTS.md).

// The library and the font are single headers: their code is compiled in one file, this one.
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define FREE_SANS_9PT_7B_IMPLEMENTATION
#include "free_sans_9pt_7b.h"
#include "app.h"
#include "platform.h"

static sr_display_t* display;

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
}

void app_frame(void)
{
    // Wait until the last frame has been sent, then draw this one. The backbuffer's size can
    // change between frames, so lay out from it every frame.
    sr_display_wait(display);
    sr_backbuffer_t* backbuffer = display->backbuffer;
    const int32_t width = backbuffer->width;
    const int32_t height = backbuffer->height;
    const int32_t radius = (width < height ? width : height) / 3;
    const int32_t cx = width / 2;
    const int32_t cy = height / 2;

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

    // The text centred below the dial.
    static const char text[] = "Hello, 2D world!";
    const sr_font_t* font = free_sans_9pt_7b();
    int16_t text_width;
    int16_t text_height;
    sr_font_text_size(font, sizeof(text) - 1, text, &text_width, &text_height);
    const int32_t text_top = cy + radius + (height / 2 - radius - text_height) / 2;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, (int16_t)(cx - text_width / 2), (int16_t)(text_top + font->baseline), 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
}

void app_event(const app_event_t* event)
{
    // A desktop's close button asks first: this app quits whenever it's asked to.
    if (event->type == APP_EVENT_QUIT_REQUESTED)
    {
        platform_quit();
    }
}
