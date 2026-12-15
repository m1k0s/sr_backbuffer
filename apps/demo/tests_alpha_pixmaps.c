#include "sr_backbuffer.h"
#include "tests.h"
#include <stdbool.h>
#include <stdint.h>

// The scene's images, built once: a ramp of every alpha, and a sheet of two frames, a soft
// disc and a ring, tinted across and down so that mirroring shows.
#define ALPHA_RAMP_W 64
#define ALPHA_RAMP_H 8
#define ALPHA_FRAME 16
static sr_alpha_texel_t alpha_ramp_texels[ALPHA_RAMP_H][ALPHA_RAMP_W];
static sr_alpha_texel_t alpha_sheet_texels[ALPHA_FRAME][2 * ALPHA_FRAME];

static void alpha_pixmaps_build(void)
{
    static bool built = false;
    if (built) { return; }
    built = true;

    // Alpha from 0 at the left to 255 at the right: white over red.
    for (int32_t y = 0; y < ALPHA_RAMP_H; ++y)
    {
        for (int32_t x = 0; x < ALPHA_RAMP_W; ++x)
        {
            const uint32_t a = (uint32_t)(x * 255 / (ALPHA_RAMP_W - 1));
            alpha_ramp_texels[y][x] = y < ALPHA_RAMP_H / 2 ? sr_alpha_texel(255, 255, 255, a) : sr_alpha_texel(255, 0, 0, a);
        }
    }

    // In half texels from the frame's centre, so that both frames are symmetric before the tint.
    const int32_t r2 = ALPHA_FRAME * ALPHA_FRAME;
    for (int32_t y = 0; y < ALPHA_FRAME; ++y)
    {
        for (int32_t x = 0; x < ALPHA_FRAME; ++x)
        {
            const int32_t dx = 2 * x + 1 - ALPHA_FRAME;
            const int32_t dy = 2 * y + 1 - ALPHA_FRAME;
            const int32_t d2 = dx * dx + dy * dy;
            const uint32_t g = (uint32_t)(40 + 12 * x);
            const uint32_t b = (uint32_t)(30 + 14 * y);
            // The disc: opaque at the centre, fading to nothing at its edge.
            const uint32_t disc = d2 >= r2 ? 0u : (uint32_t)(255 - 255 * d2 / r2);
            alpha_sheet_texels[y][x] = sr_alpha_texel(255, g, b, disc);
            // The ring: opaque halfway out, fading to nothing at the centre and the edge.
            const int32_t from_middle = d2 - r2 / 4 < 0 ? r2 / 4 - d2 : d2 - r2 / 4;
            const uint32_t ring = d2 >= r2 || from_middle >= r2 / 4 ? 0u : (uint32_t)(255 - 255 * from_middle / (r2 / 4));
            alpha_sheet_texels[y][ALPHA_FRAME + x] = sr_alpha_texel(b, g, 255, ring);
        }
    }
}

/**
 *  Alpha pixmaps (sr_backbuffer_type_alpha) over gradients: a ramp of every alpha at 1x and 3x
 *  wide, white over red; a soft disc at 1x, 3x and 3x with SR_DRAW_BILINEAR, which an alpha
 *  pixmap ignores, so the last two match; frames of a sheet mirrored, unscaled and scaled; a
 *  table of constant texels (sr_alpha_texel()) of alpha 0, 85, 170 and 255 from the left; and the
 *  disc at 4x running off the right edge. Alpha 0 leaves the gradient, 255 hides it, and the
 *  steps between are dithered on 565.
 */
void test_alpha_pixmaps(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    alpha_pixmaps_build();

    static const sr_alpha_texel_t table_texels[4][4] PROGMEM = {
        { sr_alpha_texel(255, 255, 255, 0), sr_alpha_texel(255, 255, 255, 85), sr_alpha_texel(255, 255, 255, 170), sr_alpha_texel(255, 255, 255, 255) },
        { sr_alpha_texel(255, 0, 0, 0), sr_alpha_texel(255, 0, 0, 85), sr_alpha_texel(255, 0, 0, 170), sr_alpha_texel(255, 0, 0, 255) },
        { sr_alpha_texel(0, 255, 0, 0), sr_alpha_texel(0, 255, 0, 85), sr_alpha_texel(0, 255, 0, 170), sr_alpha_texel(0, 255, 0, 255) },
        { sr_alpha_texel(0, 0, 255, 0), sr_alpha_texel(0, 0, 255, 85), sr_alpha_texel(0, 0, 255, 170), sr_alpha_texel(0, 0, 255, 255) },
    };
    static const sr_backbuffer_t table PROGMEM = {
        .buffer = (uint8_t*)table_texels, .width = 4, .height = 4, .pitch = 4 * sizeof(sr_alpha_texel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = 3, .scissor_y1 = 3,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
    };
    static const sr_backbuffer_t ramp = {
        .buffer = (uint8_t*)alpha_ramp_texels, .width = ALPHA_RAMP_W, .height = ALPHA_RAMP_H, .pitch = ALPHA_RAMP_W * sizeof(sr_alpha_texel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = ALPHA_RAMP_W - 1, .scissor_y1 = ALPHA_RAMP_H - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
    };
    // The sheet, and the disc alone: the sheet with its scissor on the first frame.
    static const sr_backbuffer_t sheet_image = {
        .buffer = (uint8_t*)alpha_sheet_texels, .width = 2 * ALPHA_FRAME, .height = ALPHA_FRAME, .pitch = 2 * ALPHA_FRAME * sizeof(sr_alpha_texel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = 2 * ALPHA_FRAME - 1, .scissor_y1 = ALPHA_FRAME - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
    };
    static const sr_backbuffer_t disc = {
        .buffer = (uint8_t*)alpha_sheet_texels, .width = 2 * ALPHA_FRAME, .height = ALPHA_FRAME, .pitch = 2 * ALPHA_FRAME * sizeof(sr_alpha_texel_t),
        .scissor_x0 = 0, .scissor_y0 = 0, .scissor_x1 = ALPHA_FRAME - 1, .scissor_y1 = ALPHA_FRAME - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
    };
    static const sr_sprite_sheet_t sheet = { .image = &sheet_image, .w = ALPHA_FRAME, .h = ALPHA_FRAME, .count = 2 };

    // Clear of the app's border (16 pixels on a panel), and narrower than a 240-pixel panel within it.
    const int16_t margin = 20;
    const int16_t gap = 4;
    const int16_t left = (int16_t)(margin + SR_FIXED_TO_INT32(ox));
    int16_t y = (int16_t)(margin + SR_FIXED_TO_INT32(oy));

    // Gradients under everything: black to white across the top, blue to yellow at the bottom.
    sr_fill_rect_multi_color(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)SR_FIXED_TO_INT32(ox), (int16_t)SR_FIXED_TO_INT32(oy), (int16_t)backbuffer->width, (int16_t)backbuffer->height,
        0xff000000u, 0xffffffffu, 0xff2040c0u, 0xffc0c020u);

    sr_backbuffer_t* image = (sr_backbuffer_t*)&ramp;
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, left, y, ALPHA_RAMP_W, ALPHA_RAMP_H, image, 0);
    y = (int16_t)(y + ALPHA_RAMP_H + gap);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, left, y, 3 * ALPHA_RAMP_W, 3 * ALPHA_RAMP_H, image, 0);
    y = (int16_t)(y + 3 * ALPHA_RAMP_H + gap);

    // The disc, then frames of the sheet: the disc mirrored both ways at 1x, the ring mirrored
    // down at 3x.
    int16_t x = left;
    image = (sr_backbuffer_t*)&disc;
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, ALPHA_FRAME, ALPHA_FRAME, image, 0);
    x = (int16_t)(x + ALPHA_FRAME + gap);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, 3 * ALPHA_FRAME, 3 * ALPHA_FRAME, image, 0);
    x = (int16_t)(x + 3 * ALPHA_FRAME + gap);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, x, y, 3 * ALPHA_FRAME, 3 * ALPHA_FRAME, image, 0);
    x = (int16_t)(x + 3 * ALPHA_FRAME + gap);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &sheet, 0, .flags = SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y);
    x = (int16_t)(x + ALPHA_FRAME + gap);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &sheet, 1, .w = 3 * ALPHA_FRAME, .h = 3 * ALPHA_FRAME, .flags = SR_SPRITE_FLIP_Y);
    y = (int16_t)(y + 3 * ALPHA_FRAME + gap);

    // The table at 8x, and the disc at 4x half off the right edge.
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, left, y, 32, 32, (sr_backbuffer_t*)&table, 0);
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(backbuffer->width - 2 * ALPHA_FRAME + SR_FIXED_TO_INT32(ox)), y, 4 * ALPHA_FRAME, 4 * ALPHA_FRAME, image, 0);
}
