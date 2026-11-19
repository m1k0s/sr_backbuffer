#include "sr_backbuffer.h"

/*
 * 1 to draw the heavier variants of some scenes (100 triangles in test_tris, a grid of
 * texts, bitmaps and pixmaps in test_text, test_bitmap and test_pixmap), to load the
 * rasterizer more than the usual frame does.
 */
#ifndef TESTS_STRESS
#define TESTS_STRESS 0
#endif

#ifdef  __cplusplus
extern "C" {
#endif

void test_fixed(void);
void test_interpolation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool toggle);
void test_arcs(sr_backbuffer_t* backbuffer, sr_fixed_t angle, sr_fixed_t ox, sr_fixed_t oy);
void test_tris(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_rect_multi_color(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_lines(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_shapes(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_text(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, const sr_font_t* const font);
void test_bitmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* bitmap);
void test_pixmap(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, sr_backbuffer_t* pixmap);
void test_image_scaling(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_aa_lines(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_scissor_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_text_overhang(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_large_gradients(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy);
void test_polygons(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);
void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy);

#ifdef  __cplusplus
}
#endif
