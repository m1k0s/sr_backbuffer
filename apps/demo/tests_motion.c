// test_motion: a ball rolling in a box, and what the motion sensors read (see tests.h).
#include "tests.h"

// How long a bar is for its full scale either side of its centre, as a fraction of the box's
// width, and the full scales: 2 g and 360 degrees a second.
#define MOTION_BAR_G_FULL       SR_INT32_TO_FIXED(2)
#define MOTION_BAR_DPS_FULL     SR_INT32_TO_FIXED(360)

// A reading as a bar from x (its centre) of half_width pixels at full, within it.
static void motion_bar(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t half_width, int32_t height, sr_fixed_t value, sr_fixed_t full, sr_pixel_t color)
{
    if (value > full) { value = full; }
    if (value < -full) { value = -full; }
    const int32_t length = (int32_t)((int64_t)value * half_width / full);
    const int32_t left = length < 0 ? x + length : x;
    const int32_t width = length < 0 ? -length : length;
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - half_width), (int16_t)y, (int16_t)(half_width * 2 + 1), (int16_t)height, sr_pack_pixel(80, 80, 80));
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)left, (int16_t)(y + 1), (int16_t)(width + 1), (int16_t)(height - 2), color);
}

void test_motion(sr_backbuffer_t* backbuffer, const test_motion_t* motion, sr_fixed_t ox, sr_fixed_t oy)
{
    // The box: the scissor, 8 pixels in.
    const int32_t x0 = backbuffer->scissor_x0 + 8 + SR_FIXED_TO_INT32(ox);
    const int32_t y0 = backbuffer->scissor_y0 + 8 + SR_FIXED_TO_INT32(oy);
    const int32_t w = backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1 - 16;
    const int32_t h = backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1 - 16;
    if (w < 32 || h < 32) { return; }
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x0, (int16_t)y0, (int16_t)w, (int16_t)h, sr_pack_pixel(140, 140, 140));
    const int32_t cx = x0 + w / 2;
    const int32_t cy = y0 + h / 2;
    const int32_t size = w < h ? w : h;

    // The bars along the bottom: the acceleration's x, y and z, then the rotation rate's.
    const int32_t bar_height = size / 40 > 4 ? size / 40 : 4;
    const int32_t bar_half_width = w / 4;
    for (uint32_t i = 0; i < 6; ++i)
    {
        const int32_t y = y0 + h - 4 - (int32_t)(6 - i) * (bar_height + 2);
        if (i < 3)
        {
            motion_bar(backbuffer, cx, y, bar_half_width, bar_height, motion->acceleration[i], MOTION_BAR_G_FULL, SR_PIXEL_CYAN);
        }
        else
        {
            motion_bar(backbuffer, cx, y, bar_half_width, bar_height, motion->rotation_rate[i - 3], MOTION_BAR_DPS_FULL, SR_PIXEL_MAGENTA);
        }
    }

    // The ball, from wall to wall, under the dial.
    const int32_t radius = size / 12;
    const int32_t travel_x = w / 2 - radius - 1;
    const int32_t travel_y = h / 2 - radius - 1;
    const int32_t bx = cx + (int32_t)((int64_t)motion->ball_x * travel_x / SR_FIXED_1);
    const int32_t by = cy + (int32_t)((int64_t)motion->ball_y * travel_y / SR_FIXED_1);
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bx - radius), (int16_t)(by - radius), (int16_t)(radius * 2 + 1), (int16_t)(radius * 2 + 1), SR_PIXEL_WHITE);
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bx - radius), (int16_t)(by - radius), (int16_t)(radius * 2 + 1), (int16_t)(radius * 2 + 1), SR_PIXEL_BLUE);

    // A needle in a dial turned back by the spin, so that it keeps pointing the way it started
    // as the screen turns, and down as an arrow from its centre, 1 g to the dial's edge: green
    // while the screen faces up (z into it is down), red while it faces down.
    const int32_t dial = size / 6;
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(cx - dial), (int16_t)(cy - dial), (int16_t)(dial * 2 + 1), (int16_t)(dial * 2 + 1), sr_pack_pixel(80, 80, 80));
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(motion->spin == 0 ? 0 : SR_FIXED_360 - motion->spin, &sina, &cosa);
    sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)cx, (int16_t)cy, (int16_t)(cx + SR_FIXED_TO_INT32(cosa * dial)), (int16_t)(cy + SR_FIXED_TO_INT32(sina * dial)), SR_PIXEL_YELLOW);
    sr_fixed_t ax = motion->acceleration[0];
    sr_fixed_t ay = motion->acceleration[1];
    const sr_fixed_t limit = SR_INT32_TO_FIXED(2);
    ax = ax > limit ? limit : ax < -limit ? -limit : ax;
    ay = ay > limit ? limit : ay < -limit ? -limit : ay;
    const int32_t tip_x = cx + SR_FIXED_TO_INT32(ax * dial);
    const int32_t tip_y = cy + SR_FIXED_TO_INT32(ay * dial);
    const sr_pixel_t down = motion->acceleration[2] >= 0 ? SR_PIXEL_GREEN : SR_PIXEL_RED;
    sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)cx, (int16_t)cy, (int16_t)tip_x, (int16_t)tip_y, down);
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(tip_x - 3), (int16_t)(tip_y - 3), 7, 7, down);
}
