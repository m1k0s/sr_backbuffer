#include "nuklear_backbuffer.h"

#include "../lib/nuklear/demo/demo.c"
#include "../lib/nuklear/demo/calculator.c"
#include "../lib/nuklear/demo/canvas.c"
#include "../lib/nuklear/demo/overview.c"
#include "../lib/nuklear/demo/node_editor.c"

static nk_context nk_ctx;
static nk_user_font nk_font;

void test_nuklear_setup(const sr_font_t* const font)
{
    nk_backbuffer_font(&nk_font, font);
    nk_init_default(&nk_ctx, &nk_font);
}

void test_nuklear_teardown(void)
{
    nk_free(&nk_ctx);
}

sr_pixel_t test_nuklear_update(void)
{
    static nk_colorf bg = { 50 / 255.0f, 60 / 255.0f, 60 / 255.0f, 1.0f };
    
    // demo(&nk_ctx, &bg);
    calculator(&nk_ctx);
    // canvas(&nk_ctx);
    // overview(&nk_ctx);
    // node_editor(&nk_ctx);

    return sr_pack_pixel((uint8_t)(bg.r * 255.0f), (uint8_t)(bg.g * 255.0f), (uint8_t)(bg.b * 255.0f));
}

void test_nuklear_render(sr_backbuffer_t* backbuffer)
{
    nk_backbuffer_render(&nk_ctx, backbuffer);
}
