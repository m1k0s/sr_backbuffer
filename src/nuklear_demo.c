/* Compiles the Nuklear demo sources as C, in their own translation unit: they
 * don't build as C++ (implicit int to enum conversions), so main.cpp can't
 * #include them. */
#include "../external/Nuklear-4.13.4/demo/demo.c"

/* The individual demos are static in the demo sources; export the ones
 * tests_nuklear.h can run on their own (demo() runs all of them). */
void demo_calculator(struct nk_context *ctx) { calculator(ctx); }
void demo_canvas(struct nk_context *ctx) { canvas(ctx); }
int demo_overview(struct nk_context *ctx) { return overview(ctx); }
int demo_node_editor(struct nk_context *ctx) { return node_editor(ctx); }
