#include "tests.h"
#include "nuklear_backbuffer.h"
#include "proggy_clean_8pt_7b.h"
#include <assert.h>

// Scenes that check the Nuklear renderer (lib/nuklear) rather than Nuklear's demo. Each has its own
// Nuklear context, allocated through the backbuffer's allocator on first use and then kept, as
// test_3d keeps its z-buffer (a context is about 18 KB, too much for static data in the ESP32's
// internal RAM).
typedef struct
{
    struct nk_context context;
    struct nk_user_font font;
} test_nuklear_t;

static struct nk_context* test_nuklear_begin(test_nuklear_t** nuklear, sr_backbuffer_t* backbuffer)
{
    if (*nuklear == NULL)
    {
        *nuklear = (test_nuklear_t*)backbuffer->display->allocator.allocate(backbuffer->display->allocator.data, sizeof(test_nuklear_t));
        assert(*nuklear != NULL);
        nk_backbuffer_font(&(*nuklear)->font, proggy_clean_8pt_7b());
        const nk_bool initialised = nk_init_default(&(*nuklear)->context, &(*nuklear)->font);
        assert(initialised);
        SR_UNUSED(initialised);
    }

    // These scenes take no input, but Nuklear expects a (here empty) input frame before the UI
    nk_input_begin(&(*nuklear)->context);
    nk_input_end(&(*nuklear)->context);

    return &(*nuklear)->context;
}

void test_nuklear_style(struct nk_context* ctx)
{
    assert(ctx != NULL);

    struct nk_color table[NK_COLOR_COUNT];
    table[NK_COLOR_TEXT] = nk_rgba(210, 210, 210, 255);
    table[NK_COLOR_WINDOW] = nk_rgba(57, 67, 71, 215);
    table[NK_COLOR_HEADER] = nk_rgba(51, 51, 56, 220);
    table[NK_COLOR_BORDER] = nk_rgba(46, 46, 46, 255);
    table[NK_COLOR_BUTTON] = nk_rgba(48, 83, 111, 255);
    table[NK_COLOR_BUTTON_HOVER] = nk_rgba(58, 93, 121, 255);
    table[NK_COLOR_BUTTON_ACTIVE] = nk_rgba(63, 98, 126, 255);
    table[NK_COLOR_TOGGLE] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_TOGGLE_HOVER] = nk_rgba(45, 53, 56, 255);
    table[NK_COLOR_TOGGLE_CURSOR] = nk_rgba(48, 83, 111, 255);
    table[NK_COLOR_SELECT] = nk_rgba(57, 67, 61, 255);
    table[NK_COLOR_SELECT_ACTIVE] = nk_rgba(48, 83, 111, 255);
    table[NK_COLOR_SLIDER] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_SLIDER_CURSOR] = nk_rgba(48, 83, 111, 245);
    table[NK_COLOR_SLIDER_CURSOR_HOVER] = nk_rgba(53, 88, 116, 255);
    table[NK_COLOR_SLIDER_CURSOR_ACTIVE] = nk_rgba(58, 93, 121, 255);
    table[NK_COLOR_PROPERTY] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_EDIT] = nk_rgba(50, 58, 61, 225);
    table[NK_COLOR_EDIT_CURSOR] = nk_rgba(210, 210, 210, 255);
    table[NK_COLOR_COMBO] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_CHART] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_CHART_COLOR] = nk_rgba(48, 83, 111, 255);
    table[NK_COLOR_CHART_COLOR_HIGHLIGHT] = nk_rgba(255, 0, 0, 255);
    table[NK_COLOR_SCROLLBAR] = nk_rgba(50, 58, 61, 255);
    table[NK_COLOR_SCROLLBAR_CURSOR] = nk_rgba(48, 83, 111, 255);
    table[NK_COLOR_SCROLLBAR_CURSOR_HOVER] = nk_rgba(53, 88, 116, 255);
    table[NK_COLOR_SCROLLBAR_CURSOR_ACTIVE] = nk_rgba(58, 93, 121, 255);
    table[NK_COLOR_TAB_HEADER] = nk_rgba(48, 83, 111, 255);
    nk_style_from_table(ctx, table);
}

void test_nuklear_strokes(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static test_nuklear_t* nuklear = NULL;
    struct nk_context* ctx = test_nuklear_begin(&nuklear, backbuffer);

    // The window's background has alpha 0, so it must leave the backbuffer as it is
    ctx->style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
    ctx->style.window.padding = nk_vec2(0, 0);
    ctx->style.window.border = 0;

    // One column per stroke thickness, 1 to 6 pixels; one row per kind of outline
    const int32_t columns = 6;
    const int32_t rows = 5;
    const int32_t cell_w = 80;
    const int32_t cell_h = 40;
    const int32_t x0 = 6 + SR_FIXED_TO_INT32(ox);
    const int32_t y0 = 6 + SR_FIXED_TO_INT32(oy);

    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x0 - 2), (int16_t)(y0 - 2), (int16_t)(columns * cell_w + 4), (int16_t)(rows * cell_h + 4), sr_pack_pixel(24, 28, 24));

    if (nk_begin(ctx, "test_nuklear_strokes", nk_rect(0, 0, backbuffer->width, backbuffer->height), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT))
    {
        struct nk_command_buffer* canvas = nk_window_get_canvas(ctx);
        const float y = (float)y0;

        for (int32_t column = 0; column < columns; ++column)
        {
            const float x = (float)(x0 + column * cell_w);
            const float t = (float)(column + 1);

            // Lines: sloped, horizontal and vertical
            nk_stroke_line(canvas, x + 4, y + 4, x + 60, y + 20, t, nk_rgb(189, 45, 75));
            nk_stroke_line(canvas, x + 4, y + 32, x + 60, y + 32, t, nk_rgb(189, 45, 75));
            nk_stroke_line(canvas, x + 70, y + 4, x + 70, y + 34, t, nk_rgb(189, 45, 75));

            // Rects: square and rounded corners, whose thick outlines must meet without gaps at the corners
            nk_stroke_rect(canvas, nk_rect(x + 4, y + 44, 30, 30), 0, t, nk_rgb(80, 80, 255));
            nk_stroke_rect(canvas, nk_rect(x + 40, y + 44, 34, 30), 8, t, nk_rgb(80, 80, 255));

            // A circle and a narrow ellipse, whose thick outlines must have no holes
            nk_stroke_circle(canvas, nk_rect(x + 4, y + 84, 32, 32), t, nk_rgb(0, 255, 120));
            nk_stroke_circle(canvas, nk_rect(x + 46, y + 84, 20, 32), t, nk_rgb(0, 255, 120));

            // A triangle and a quarter-circle arc (drawn as a pie outline)
            nk_stroke_triangle(canvas, x + 4, y + 124, x + 40, y + 124, x + 22, y + 154, t, nk_rgb(255, 0, 143));
            nk_stroke_arc(canvas, x + 48, y + 126, 26, 0, 3.141592654f / 2.0f, t, nk_rgb(0, 255, 255));

            // A polyline and a bezier curve
            {
                const float points[12] = {
                    x + 4, y + 170, x + 18, y + 164, x + 32, y + 174,
                    x + 46, y + 164, x + 60, y + 172, x + 74, y + 164,
                };
                nk_stroke_polyline(canvas, points, 6, t, nk_rgb(255, 128, 0));
            }
            nk_stroke_curve(canvas, x + 4, y + 186, x + 24, y + 200, x + 54, y + 172, x + 74, y + 186, t, nk_rgb(0, 150, 220));
        }

        // Over the last column's bottom two rows: alpha 0 on the left must draw nothing, and
        // alpha 128 on the right must blend half white over the shapes (with NK_BACKBUFFER_BLEND;
        // otherwise it is drawn opaque)
        const float x = (float)(x0 + (columns - 1) * cell_w);
        nk_fill_rect(canvas, nk_rect(x, y + 120, cell_w / 2, 80), 0, nk_rgba(255, 255, 255, 0));
        nk_fill_rect(canvas, nk_rect(x + cell_w / 2, y + 120, cell_w / 2, 80), 0, nk_rgba(255, 255, 255, 128));
    }
    nk_end(ctx);

    nk_backbuffer_render(ctx, backbuffer);
}

void test_nuklear_scissor(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static test_nuklear_t* nuklear = NULL;
    struct nk_context* ctx = test_nuklear_begin(&nuklear, backbuffer);

    // The box sets its own scissor; restore the caller's afterwards.
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    const int32_t box_w = 240;
    const int32_t box_h = 130;
    const int32_t bx0 = 40 + SR_FIXED_TO_INT32(ox);
    const int32_t by0 = backbuffer->height - 30 - box_h + SR_FIXED_TO_INT32(oy);
    const int32_t bx1 = bx0 + box_w - 1;
    const int32_t by1 = by0 + box_h - 1;

    // Guard frame and a checkerboard background, drawn with the caller's scissor. Nuklear must
    // not draw over the frame or outside it.
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bx0 - 1), (int16_t)(by0 - 1), (int16_t)(box_w + 2), (int16_t)(box_h + 2), SR_PIXEL_GREEN);
    for (int32_t y = by0; y <= by1; y += 16)
    {
        for (int32_t x = bx0; x <= bx1; x += 16)
        {
            const int32_t w = bx1 - x + 1 < 16 ? bx1 - x + 1 : 16;
            const int32_t h = by1 - y + 1 < 16 ? by1 - y + 1 : 16;
            const bool odd = (((x - bx0) + (y - by0)) / 16) & 1;
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, odd ? sr_pack_pixel(120, 30, 30) : SR_PIXEL_BLACK);
        }
    }

    // Box scissor, intersected with the caller's so we never draw outside it.
    const int32_t ix0 = bx0 > scissor_x0 ? bx0 : scissor_x0;
    const int32_t iy0 = by0 > scissor_y0 ? by0 : scissor_y0;
    const int32_t ix1 = bx1 < scissor_x1 ? bx1 : scissor_x1;
    const int32_t iy1 = by1 < scissor_y1 ? by1 : scissor_y1;
    if (ix0 <= ix1 && iy0 <= iy1)
    {
        sr_scissor(backbuffer, (int16_t)ix0, (int16_t)iy0, (int16_t)(ix1 - ix0 + 1), (int16_t)(iy1 - iy0 + 1));

        // Two windows that overhang the box: one past its top-left corner, one past its
        // bottom-right. Both must be cut off at the box's edges.
        const struct nk_rect top_left = nk_rect(bx0 - 30, by0 - 20, 150, 95);
        nk_window_set_bounds(ctx, "Top left", top_left);
        if (nk_begin(ctx, "Top left", top_left, NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR))
        {
            static float value = 0.6f;
            nk_layout_row_dynamic(ctx, 18, 1);
            nk_label(ctx, "Cut off by the box", NK_TEXT_LEFT);
            nk_button_label(ctx, "Button");
            nk_slider_float(ctx, 0, &value, 1.0f, 0.01f);
        }
        nk_end(ctx);

        const struct nk_rect bottom_right = nk_rect(bx1 - 110, by1 - 55, 140, 80);
        nk_window_set_bounds(ctx, "Bottom right", bottom_right);
        if (nk_begin(ctx, "Bottom right", bottom_right, NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR))
        {
            static nk_bool checked = nk_true;
            static nk_size progress = 70;
            nk_layout_row_dynamic(ctx, 18, 1);
            nk_checkbox_label(ctx, "Checkbox", &checked);
            nk_progress(ctx, &progress, 100, nk_false);
        }
        nk_end(ctx);

        nk_backbuffer_render(ctx, backbuffer);

        // nk_backbuffer_render must leave the scissor as it found it, so this line, drawn across the
        // whole backbuffer, must only show inside the box.
        sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, 0, (int16_t)(by1 - 3), (int16_t)(backbuffer->width - 1), (int16_t)(by1 - 3), SR_PIXEL_YELLOW);
    }
    else
    {
        // Nothing of the box is visible, so no UI was built: still end the frame.
        nk_clear(ctx);
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;
}
