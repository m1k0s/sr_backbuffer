#include "nuklear_backbuffer.h"
#include "tests.h"

/* demo.c is compiled in its own translation unit; declare its entry point rather
 * than #including it, as check.cpp includes this too and the demo sources don't
 * build as C++. Which examples demo() shows is chosen by demo.c's INCLUDE_XXX
 * defines in the platform's build flags. */
#ifdef __cplusplus
extern "C"
#endif
void demo(struct nk_context *ctx, struct nk_colorf *bg);

static struct nk_context nk_ctx;
static struct nk_user_font nk_font;
static struct nk_buffer nk_last;                   // the last frame's commands (test_nuklear_changed)

void test_nuklear_setup(const sr_font_t* const font)
{
    nk_backbuffer_font(&nk_font, font);
    nk_init_default(&nk_ctx, &nk_font);
    nk_buffer_init_default(&nk_last);

    test_nuklear_style(&nk_ctx);
}

void test_nuklear_teardown(void)
{
    nk_buffer_free(&nk_last);
    nk_free(&nk_ctx);
}

sr_pixel_t test_nuklear_update(void)
{
    static struct nk_colorf bg = { 50 / 255.0f, 60 / 255.0f, 60 / 255.0f, 1.0f };

    demo(&nk_ctx, &bg);

    return sr_pack_pixel((uint8_t)(bg.r * 255.0f), (uint8_t)(bg.g * 255.0f), (uint8_t)(bg.b * 255.0f));
}

void test_nuklear_render(sr_backbuffer_t* backbuffer)
{
    nk_backbuffer_render(&nk_ctx, backbuffer);
}

// Whether the demo, once updated, draws anything other than it did the last time this was
// called (nk_backbuffer_changed).
bool test_nuklear_changed(void)
{
    return nk_backbuffer_changed(&nk_ctx, &nk_last);
}
