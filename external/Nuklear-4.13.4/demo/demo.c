#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include <time.h>
#include "nuklear_backbuffer.h"

/* nuklear.h only defines NK_ASSERT inside its NK_IMPLEMENTATION section, but the
 * demo sources use it too. Defining it here (after the declarations, so
 * nuklear_backbuffer.c's implementation include sees the same definition)
 * keeps the demo sources unmodified. */
#ifndef NK_ASSERT
  #include <assert.h>
  #define NK_ASSERT(expr) assert(expr)
#endif

/* ===============================================================
 *
 *                          EXAMPLE
 *
 * ===============================================================*/
/* This are some code examples to provide a small overview of what can be
 * done with this library. To try out an example define one or more of these
 * in the build flags (e.g. -DINCLUDE_CALCULATOR); with none, INCLUDE_ALL:
 *   INCLUDE_ALL
 *   INCLUDE_MAIN           the "Demo" window from Nuklear's demo main.c files
 *   INCLUDE_STYLE
 *   INCLUDE_CALCULATOR     (INCLUDE_CALCULATOR_COMPACT for small, non-touch
 *                           displays: see common/calculator.c)
 *   INCLUDE_CANVAS
 *   INCLUDE_OVERVIEW
 *   INCLUDE_CONFIGURATOR
 *   INCLUDE_NODE_EDITOR
 */
#if !defined(INCLUDE_ALL) && !defined(INCLUDE_MAIN) && !defined(INCLUDE_STYLE) && \
    !defined(INCLUDE_CALCULATOR) && !defined(INCLUDE_CANVAS) && !defined(INCLUDE_OVERVIEW) && \
    !defined(INCLUDE_CONFIGURATOR) && !defined(INCLUDE_NODE_EDITOR)
  #define INCLUDE_ALL
#endif

#ifdef INCLUDE_ALL
  #define INCLUDE_MAIN
  #define INCLUDE_STYLE
  #define INCLUDE_CALCULATOR
  #define INCLUDE_CANVAS
  #define INCLUDE_OVERVIEW
  #define INCLUDE_CONFIGURATOR
  #define INCLUDE_NODE_EDITOR
#endif

#ifdef INCLUDE_STYLE
  #include "common/style.c"
#endif
#ifdef INCLUDE_CALCULATOR
  #include "common/calculator.c"
#endif
#ifdef INCLUDE_CANVAS
  #include "common/canvas.c"
#endif
#ifdef INCLUDE_OVERVIEW
  #include "common/overview.c"
#endif
#ifdef INCLUDE_CONFIGURATOR
  #include "common/style_configurator.c"
#endif
#ifdef INCLUDE_NODE_EDITOR
  #include "common/node_editor.c"
#endif

/* ===============================================================
 *
 *                          DEMO
 *
 * ===============================================================*/
void demo(struct nk_context *ctx, struct nk_colorf *bg)
{
    /* GUI */
    #ifdef INCLUDE_CONFIGURATOR
    static struct nk_color color_table[NK_COLOR_COUNT];
    static nk_bool configurator_init = nk_false;
    if (configurator_init == nk_false)
    {
        configurator_init = nk_true;
        memcpy(color_table, nk_backbuffer_default_color_style(), sizeof(color_table));
    }
    #endif

    #ifdef INCLUDE_MAIN
    if (nk_begin(ctx, "Demo", nk_rect(50, 50, 230, 250),
        NK_WINDOW_BORDER|NK_WINDOW_MOVABLE|NK_WINDOW_SCALABLE|
        NK_WINDOW_MINIMIZABLE|NK_WINDOW_TITLE))
    {
        enum {EASY, HARD};
        static int op = EASY;
        static int property = 20;

        nk_layout_row_static(ctx, 30, 80, 1);
        if (nk_button_label(ctx, "button"))
            fprintf(stdout, "button pressed\n");
        nk_layout_row_dynamic(ctx, 30, 2);
        if (nk_option_label(ctx, "easy", op == EASY)) op = EASY;
        if (nk_option_label(ctx, "hard", op == HARD)) op = HARD;
        nk_layout_row_dynamic(ctx, 25, 1);
        nk_property_int(ctx, "Compression:", 0, &property, 100, 10, 1);

        nk_layout_row_dynamic(ctx, 20, 1);
        nk_label(ctx, "background:", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, 25, 1);
        if (nk_combo_begin_color(ctx, nk_rgb_cf(*bg), nk_vec2(nk_widget_width(ctx),400))) {
            nk_layout_row_dynamic(ctx, 120, 1);
            *bg = nk_color_picker(ctx, *bg, NK_RGBA);
            nk_layout_row_dynamic(ctx, 25, 1);
            bg->r = nk_propertyf(ctx, "#R:", 0, bg->r, 1.0f, 0.01f,0.005f);
            bg->g = nk_propertyf(ctx, "#G:", 0, bg->g, 1.0f, 0.01f,0.005f);
            bg->b = nk_propertyf(ctx, "#B:", 0, bg->b, 1.0f, 0.01f,0.005f);
            bg->a = nk_propertyf(ctx, "#A:", 0, bg->a, 1.0f, 0.01f,0.005f);
            nk_combo_end(ctx);
        }
    }
    nk_end(ctx);
    #else
    (void)bg;
    #endif

    /* -------------- EXAMPLES ---------------- */
    #ifdef INCLUDE_CALCULATOR
    calculator(ctx);
    #endif
    #ifdef INCLUDE_CANVAS
    canvas(ctx);
    #endif
    #ifdef INCLUDE_OVERVIEW
    overview(ctx);
    #endif
    #ifdef INCLUDE_CONFIGURATOR
    style_configurator(ctx, color_table);
    #endif
    #ifdef INCLUDE_NODE_EDITOR
    node_editor(ctx);
    #endif
    /* ----------------------------------------- */
}
