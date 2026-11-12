#include "nuklear_backbuffer.h"

/* demo.c is compiled as C in its own translation unit (src/nuklear_demo.c);
 * declare its entry points rather than #including it, so the demo sources
 * aren't also compiled as C++ here (they don't build as C++). */
#ifdef __cplusplus
extern "C" {
#endif
void demo(struct nk_context *ctx, struct nk_colorf *bg);
void demo_calculator(struct nk_context *ctx);
void demo_canvas(struct nk_context *ctx);
int demo_overview(struct nk_context *ctx);
int demo_node_editor(struct nk_context *ctx);
#ifdef __cplusplus
}
#endif

static nk_context nk_ctx;
static nk_user_font nk_font;

void test_nuklear_setup(const sr_font_t* const font)
{
    nk_backbuffer_font(&nk_font, font);
    nk_init_default(&nk_ctx, &nk_font);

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
    nk_style_from_table(&nk_ctx, table);
}

void test_nuklear_teardown(void)
{
    nk_free(&nk_ctx);
}

sr_pixel_t test_nuklear_update(void)
{
    static nk_colorf bg = { 50 / 255.0f, 60 / 255.0f, 60 / 255.0f, 1.0f };

    // demo(&nk_ctx, &bg);
    demo_calculator(&nk_ctx);
    // demo_canvas(&nk_ctx);
    // demo_overview(&nk_ctx);
    // demo_node_editor(&nk_ctx);

    return sr_pack_pixel((uint8_t)(bg.r * 255.0f), (uint8_t)(bg.g * 255.0f), (uint8_t)(bg.b * 255.0f));
}

void test_nuklear_render(sr_backbuffer_t* backbuffer)
{
    nk_backbuffer_render(&nk_ctx, backbuffer);
}
