// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.
#include <stddef.h>
#include "sr_unity.h"

static uint8_t bound_sr_allocator_usage(uint8_t* sr_result, const sr_allocator_t *allocator, sr_allocator_usage_t *usage)
{
    SR_UNITY_ENTER();
    *sr_result = sr_allocator_usage(allocator, usage);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_fixed_t noinline_sr_fixed_round(sr_fixed_t n)
{
    return sr_fixed_round(n);
}

static uint8_t bound_sr_fixed_round(sr_fixed_t* sr_result, sr_fixed_t n)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_fixed_round(n);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_maths_trig(sr_fixed_t a, sr_fixed_t *sina, sr_fixed_t *cosa)
{
    SR_UNITY_ENTER();
    sr_maths_trig(a, sina, cosa);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_maths_reciprocal_sqrt(sr_fixed_t* sr_result, sr_fixed_t n)
{
    SR_UNITY_ENTER();
    *sr_result = sr_maths_reciprocal_sqrt(n);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_hash_string(uint32_t* sr_result, const char *text)
{
    SR_UNITY_ENTER();
    *sr_result = sr_hash_string(text);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_pixel_argb_t noinline_sr_pack_pixel_argb(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return sr_pack_pixel_argb(r, g, b, a);
}

static uint8_t bound_sr_pack_pixel_argb(sr_pixel_argb_t* sr_result, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_pack_pixel_argb(r, g, b, a);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_unpack_pixel_argb(sr_pixel_argb_t p, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)
{
    sr_unpack_pixel_argb(p, r, g, b, a);
}

static uint8_t bound_sr_unpack_pixel_argb(sr_pixel_argb_t p, uint8_t *r, uint8_t *g, uint8_t *b, uint8_t *a)
{
    SR_UNITY_ENTER();
    noinline_sr_unpack_pixel_argb(p, r, g, b, a);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_unpack_pixel_argb_fixed(sr_pixel_argb_t p, sr_fixed_t *r, sr_fixed_t *g, sr_fixed_t *b, sr_fixed_t *a)
{
    sr_unpack_pixel_argb_fixed(p, r, g, b, a);
}

static uint8_t bound_sr_unpack_pixel_argb_fixed(sr_pixel_argb_t p, sr_fixed_t *r, sr_fixed_t *g, sr_fixed_t *b, sr_fixed_t *a)
{
    SR_UNITY_ENTER();
    noinline_sr_unpack_pixel_argb_fixed(p, r, g, b, a);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE uint32_t noinline_sr_rotate_right(uint32_t x, uint32_t n)
{
    return sr_rotate_right(x, n);
}

static uint8_t bound_sr_rotate_right(uint32_t* sr_result, uint32_t x, uint32_t n)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_rotate_right(x, n);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE uint32_t noinline_sr_coverage_spread(uint32_t color)
{
    return sr_coverage_spread(color);
}

static uint8_t bound_sr_coverage_spread(uint32_t* sr_result, uint32_t color)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_coverage_spread(color);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE uint32_t noinline_sr_spread_scale(uint32_t spread, uint32_t weight, uint32_t offset)
{
    return sr_spread_scale(spread, weight, offset);
}

static uint8_t bound_sr_spread_scale(uint32_t* sr_result, uint32_t spread, uint32_t weight, uint32_t offset)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_spread_scale(spread, weight, offset);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE uint32_t noinline_sr_spread_add_bits(uint32_t a, uint32_t b)
{
    return sr_spread_add_bits(a, b);
}

static uint8_t bound_sr_spread_add_bits(uint32_t* sr_result, uint32_t a, uint32_t b)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_spread_add_bits(a, b);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_pixel_t noinline_sr_spread_add(uint32_t a, uint32_t b)
{
    return sr_spread_add(a, b);
}

static uint8_t bound_sr_spread_add(sr_pixel_t* sr_result, uint32_t a, uint32_t b)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_spread_add(a, b);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_alpha_dither_offsets(int32_t x, int32_t y, uint32_t *offsets)
{
    sr_alpha_dither_offsets(x, y, offsets);
}

static uint8_t bound_sr_alpha_dither_offsets(int32_t x, int32_t y, uint32_t *offsets)
{
    SR_UNITY_ENTER();
    noinline_sr_alpha_dither_offsets(x, y, offsets);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_pixel_t noinline_sr_blend_alpha_texel(sr_alpha_texel_t texel, sr_pixel_t pixel, uint32_t offset)
{
    return sr_blend_alpha_texel(texel, pixel, offset);
}

static uint8_t bound_sr_blend_alpha_texel(sr_pixel_t* sr_result, sr_alpha_texel_t texel, sr_pixel_t pixel, uint32_t offset)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_blend_alpha_texel(texel, pixel, offset);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_blend_alpha_store(sr_pixel_t *dst, sr_alpha_texel_t texel, uint32_t offset)
{
    sr_blend_alpha_store(dst, texel, offset);
}

static uint8_t bound_sr_blend_alpha_store(sr_pixel_t *dst, sr_alpha_texel_t texel, uint32_t offset)
{
    SR_UNITY_ENTER();
    noinline_sr_blend_alpha_store(dst, texel, offset);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_alpha_texel_t noinline_sr_alpha_texel_fade(sr_alpha_texel_t texel, uint32_t keep, sr_pixel_t fog, uint32_t share, uint32_t offset)
{
    return sr_alpha_texel_fade(texel, keep, fog, share, offset);
}

static uint8_t bound_sr_alpha_texel_fade(sr_alpha_texel_t* sr_result, sr_alpha_texel_t texel, uint32_t keep, sr_pixel_t fog, uint32_t share, uint32_t offset)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_alpha_texel_fade(texel, keep, fog, share, offset);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_unpack_pixel(sr_pixel_t p, uint8_t *r, uint8_t *g, uint8_t *b)
{
    sr_unpack_pixel(p, r, g, b);
}

static uint8_t bound_sr_unpack_pixel(sr_pixel_t p, uint8_t *r, uint8_t *g, uint8_t *b)
{
    SR_UNITY_ENTER();
    noinline_sr_unpack_pixel(p, r, g, b);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_pixel_t noinline_sr_pack_pixel_fixed(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b)
{
    return sr_pack_pixel_fixed(r, g, b);
}

static uint8_t bound_sr_pack_pixel_fixed(sr_pixel_t* sr_result, sr_fixed_t r, sr_fixed_t g, sr_fixed_t b)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_pack_pixel_fixed(r, g, b);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_unpack_pixel_fixed(sr_pixel_t p, sr_fixed_t *r, sr_fixed_t *g, sr_fixed_t *b)
{
    sr_unpack_pixel_fixed(p, r, g, b);
}

static uint8_t bound_sr_unpack_pixel_fixed(sr_pixel_t p, sr_fixed_t *r, sr_fixed_t *g, sr_fixed_t *b)
{
    SR_UNITY_ENTER();
    noinline_sr_unpack_pixel_fixed(p, r, g, b);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE sr_pixel_t noinline_sr_pack_pixel_fixed_blend_premult_alpha(sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src)
{
    return sr_pack_pixel_fixed_blend_premult_alpha(r_a, g_a, b_a, inv_a, src);
}

static uint8_t bound_sr_pack_pixel_fixed_blend_premult_alpha(sr_pixel_t* sr_result, sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_pack_pixel_fixed_blend_premult_alpha(r_a, g_a, b_a, inv_a, src);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_run_serial(sr_job_t job, void *data, uint32_t count)
{
    SR_UNITY_ENTER();
    sr_run_serial(job, data, count);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_probe_begin(sr_probe_scope_t *scope, sr_probe_t *probe)
{
    SR_UNITY_ENTER();
    sr_probe_begin(scope, probe);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_probe_end(sr_probe_scope_t *scope)
{
    SR_UNITY_ENTER();
    sr_probe_end(scope);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_probe(const sr_probe_t ** sr_result, uint32_t index)
{
    SR_UNITY_ENTER();
    *sr_result = sr_probe(index);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_probes_reset(void)
{
    SR_UNITY_ENTER();
    sr_probes_reset();
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_font_text_size(const sr_font_t *const font, uint32_t length, const char *text, int16_t *w, int16_t *h)
{
    SR_UNITY_ENTER();
    sr_font_text_size(font, length, text, w, h);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_font_identify(sr_font_t *font)
{
    SR_UNITY_ENTER();
    sr_font_identify(font);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE uint8_t *noinline_sr_backbuffer_row(const sr_backbuffer_t *backbuffer, int32_t y)
{
    return sr_backbuffer_row(backbuffer, y);
}

static uint8_t bound_sr_backbuffer_row(uint8_t ** sr_result, const sr_backbuffer_t *backbuffer, int32_t y)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_backbuffer_row(backbuffer, y);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_bitmap_create(sr_backbuffer_t ** sr_result, uint16_t w, uint16_t h, uint8_t *bitmap_data)
{
    SR_UNITY_ENTER();
    *sr_result = sr_bitmap_create(w, h, bitmap_data, sr_unity_allocator, sr_unity_allocator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_pixmap_create_with_args(sr_backbuffer_t ** sr_result, uint16_t w, uint16_t h, uint8_t *pixmap_data, const sr_pixmap_create_args_t* args)
{
    SR_UNITY_ENTER();
    sr_pixmap_create_args_t sr_args = *args;
    sr_args.pixel_allocator = sr_unity_allocator;
    *sr_result = sr_pixmap_create_with_args(w, h, pixmap_data, sr_unity_allocator, sr_args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_pixmap_update_mipmaps(sr_backbuffer_t *pixmap)
{
    SR_UNITY_ENTER();
    sr_pixmap_update_mipmaps(pixmap);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_pixmap_mipmap(sr_backbuffer_t* sr_result, const sr_backbuffer_t *pixmap, uint8_t level)
{
    SR_UNITY_ENTER();
    *sr_result = sr_pixmap_mipmap(pixmap, level);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_backbuffer_identify(sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    sr_backbuffer_identify(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_backbuffer_band_rows(uint16_t* sr_result, const sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    *sr_result = sr_backbuffer_band_rows(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_backbuffer_defer(uint8_t* sr_result, sr_backbuffer_t *backbuffer, sr_deferred_draw_t draw)
{
    SR_UNITY_ENTER();
    *sr_result = sr_backbuffer_defer(backbuffer, draw);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_backbuffer_destroy(sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    sr_backbuffer_destroy(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_scissor_reset(sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    sr_scissor_reset(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_scissor(sr_backbuffer_t *backbuffer, int16_t x, int16_t y, int16_t w, int16_t h)
{
    SR_UNITY_ENTER();
    sr_scissor(backbuffer, x, y, w, h);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE bool noinline_sr_scissor_is_empty(const sr_backbuffer_t *backbuffer)
{
    return sr_scissor_is_empty(backbuffer);
}

static uint8_t bound_sr_scissor_is_empty(uint8_t* sr_result, const sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_scissor_is_empty(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_scissor_check_rect(uint16_t* sr_result, sr_backbuffer_t *backbuffer, int16_t x, int16_t y, int16_t w, int16_t h)
{
    SR_UNITY_ENTER();
    *sr_result = sr_scissor_check_rect(backbuffer, x, y, w, h);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_clear(sr_backbuffer_t *backbuffer, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_clear(backbuffer, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_pixel(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_pixel(backbuffer, flags, x, y, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_line(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_line(backbuffer, flags, x0, y0, x1, y1, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_line_horizontal(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_line_horizontal(backbuffer, flags, x0, y0, x1, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_line_vertical(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_line_vertical(backbuffer, flags, x0, y0, y1, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_rect_with_args(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, const sr_draw_outline_args_t* args)
{
    SR_UNITY_ENTER();
    sr_draw_rect_with_args(backbuffer, flags, x, y, w, h, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_rect(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_rect(backbuffer, flags, x, y, w, h, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_rect_multi_color(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br)
{
    SR_UNITY_ENTER();
    sr_fill_rect_multi_color(backbuffer, flags, x, y, w, h, tl, tr, bl, br);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_circle_with_args(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, const sr_draw_outline_args_t* args)
{
    SR_UNITY_ENTER();
    sr_draw_circle_with_args(backbuffer, flags, x, y, w, h, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_circle(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_circle(backbuffer, flags, x, y, w, h, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_rect_rounded_with_args(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, const sr_draw_outline_args_t* args)
{
    SR_UNITY_ENTER();
    sr_draw_rect_rounded_with_args(backbuffer, flags, x, y, w, h, radius, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_rect_rounded(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_rect_rounded(backbuffer, flags, x, y, w, h, radius, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_arc_with_args(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, const sr_draw_outline_args_t* args)
{
    SR_UNITY_ENTER();
    sr_draw_arc_with_args(backbuffer, flags, cx, cy, radius, a_min, a_max, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_arc_closed(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_arc_closed(backbuffer, flags, cx, cy, radius, a_min, a_max, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_arc(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_arc(backbuffer, flags, cx, cy, radius, a_min, a_max, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_triangle(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_triangle(backbuffer, flags, x0, y0, x1, y1, x2, y2, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_triangle(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_triangle(backbuffer, flags, x0, y0, x1, y1, x2, y2, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_curve(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_curve(backbuffer, flags, x0, y0, x1, y1, x2, y2, x3, y3, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_polyline(sr_backbuffer_t *backbuffer, uint16_t flags, const int16_t *coords, uint16_t count, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_polyline(backbuffer, flags, coords, count, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_polygon(sr_backbuffer_t *backbuffer, uint16_t flags, const int16_t *coords, uint16_t count, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_polygon(backbuffer, flags, coords, count, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_fill_polygon(sr_backbuffer_t *backbuffer, uint16_t flags, const int16_t *coords, uint16_t count, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_fill_polygon(backbuffer, flags, coords, count, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_image(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_backbuffer_t *image, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_image(backbuffer, flags, x, y, w, h, image, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_sprite_sheet_frame_size(const sr_sprite_sheet_t *sheet, int16_t *w, int16_t *h)
{
    SR_UNITY_ENTER();
    sr_sprite_sheet_frame_size(sheet, w, h);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_sprite_sheet_frame(sr_sprite_frame_t* sr_result, const sr_sprite_sheet_t *sheet, uint32_t frame)
{
    SR_UNITY_ENTER();
    *sr_result = sr_sprite_sheet_frame(sheet, frame);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_sprite_with_args(sr_backbuffer_t *backbuffer, uint16_t flags, int16_t x, int16_t y, const sr_sprite_sheet_t *sheet, const sr_draw_sprite_args_t* args)
{
    SR_UNITY_ENTER();
    sr_draw_sprite_with_args(backbuffer, flags, x, y, sheet, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_text(sr_backbuffer_t *backbuffer, uint16_t flags, uint32_t length, const char *text, int16_t x, int16_t y, int16_t w, int16_t h, const sr_font_t *const font, sr_pixel_t color)
{
    SR_UNITY_ENTER();
    sr_draw_text(backbuffer, flags, length, text, x, y, w, h, font, color);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_draw_callback(uint8_t* sr_result, sr_backbuffer_t *backbuffer, int16_t y0, int16_t y1, sr_draw_callback_t draw, const void *data, uint32_t size)
{
    SR_UNITY_ENTER();
    *sr_result = sr_draw_callback(backbuffer, y0, y1, draw, data, size);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_attributes_step(uint16_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    sr_attributes_step(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step1(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step1(n, a, a_step);
}

static uint8_t bound_sr_attributes_step1(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step1(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step2(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step2(n, a, a_step);
}

static uint8_t bound_sr_attributes_step2(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step2(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step3(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step3(n, a, a_step);
}

static uint8_t bound_sr_attributes_step3(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step3(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step4(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step4(n, a, a_step);
}

static uint8_t bound_sr_attributes_step4(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step4(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step5(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step5(n, a, a_step);
}

static uint8_t bound_sr_attributes_step5(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step5(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step6(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step6(n, a, a_step);
}

static uint8_t bound_sr_attributes_step6(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step6(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step7(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step7(n, a, a_step);
}

static uint8_t bound_sr_attributes_step7(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step7(n, a, a_step);
    SR_UNITY_LEAVE();
}

static SR_NOINLINE void noinline_sr_attributes_step8(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    sr_attributes_step8(n, a, a_step);
}

static uint8_t bound_sr_attributes_step8(uint32_t n, sr_fixed_t *a, const sr_fixed_t *a_step)
{
    SR_UNITY_ENTER();
    noinline_sr_attributes_step8(n, a, a_step);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_scanline_RGBA_premult(sr_backbuffer_t *backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t *a, const sr_fixed_t *a_step, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_scanline_RGBA_premult(backbuffer, x, y, width, n, a, a_step, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_scanline_RGB(sr_backbuffer_t *backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t *a, const sr_fixed_t *a_step, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_scanline_RGB(backbuffer, x, y, width, n, a, a_step, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_scanline_color(sr_backbuffer_t *backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t *a, const sr_fixed_t *a_step, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_scanline_color(backbuffer, x, y, width, n, a, a_step, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_triangle(sr_backbuffer_t *backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t *v0, const sr_fixed_t *v1, const sr_fixed_t *v2, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_triangle(backbuffer, flags, n, v0, v1, v2, interpolate_scanline, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_set_up_triangle(uint8_t* sr_result, sr_fixed_t *triangle, uint16_t n, const sr_fixed_t *v0, const sr_fixed_t *v1, const sr_fixed_t *v2)
{
    SR_UNITY_ENTER();
    *sr_result = sr_set_up_triangle(triangle, n, v0, v1, v2);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_set_up_triangle(sr_backbuffer_t *backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t *triangle, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_set_up_triangle(backbuffer, flags, n, triangle, interpolate_scanline, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_interpolate_polygon(sr_backbuffer_t *backbuffer, uint16_t flags, uint16_t n, uint16_t count, const sr_fixed_t *const *vertices, sr_interpolate_scanline_t interpolate_scanline, void* data)
{
    SR_UNITY_ENTER();
    sr_interpolate_polygon(backbuffer, flags, n, count, vertices, interpolate_scanline, (sr_handle_t){ .ptr = data });
    SR_UNITY_LEAVE();
}

static SR_NOINLINE bool noinline_sr_backbuffer_is_recording(const sr_backbuffer_t *backbuffer)
{
    return sr_backbuffer_is_recording(backbuffer);
}

static uint8_t bound_sr_backbuffer_is_recording(uint8_t* sr_result, const sr_backbuffer_t *backbuffer)
{
    SR_UNITY_ENTER();
    *sr_result = noinline_sr_backbuffer_is_recording(backbuffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_create(sr_display_t ** sr_result, uint16_t width, uint16_t height, uint16_t band_rows, sr_display_destroy_t destroy, sr_display_send_t send, sr_display_wait_t wait)
{
    SR_UNITY_ENTER();
    *sr_result = sr_display_create(width, height, band_rows, sr_unity_allocator, destroy, send, wait, sr_unity_allocator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_resize(uint8_t* sr_result, sr_display_t *display, uint16_t width, uint16_t height)
{
    SR_UNITY_ENTER();
    *sr_result = sr_display_resize(display, width, height);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_destroy(sr_display_t *display)
{
    SR_UNITY_ENTER();
    sr_display_destroy(display);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_present(sr_display_t *display)
{
    SR_UNITY_ENTER();
    sr_display_present(display);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_invalidate(sr_display_t *display)
{
    SR_UNITY_ENTER();
    sr_display_invalidate(display);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_display_wait(sr_display_t *display)
{
    SR_UNITY_ENTER();
    sr_display_wait(display);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_identity(sr_3d_transform_t *transform)
{
    SR_UNITY_ENTER();
    sr_3d_transform_identity(transform);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_multiply(sr_3d_transform_t *result, const sr_3d_transform_t *a, const sr_3d_transform_t *b)
{
    SR_UNITY_ENTER();
    sr_3d_transform_multiply(result, a, b);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_translate(sr_3d_transform_t *transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    SR_UNITY_ENTER();
    sr_3d_transform_translate(transform, x, y, z);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_rotate_x(sr_3d_transform_t *transform, sr_fixed_t sina, sr_fixed_t cosa)
{
    SR_UNITY_ENTER();
    sr_3d_transform_rotate_x(transform, sina, cosa);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_rotate_y(sr_3d_transform_t *transform, sr_fixed_t sina, sr_fixed_t cosa)
{
    SR_UNITY_ENTER();
    sr_3d_transform_rotate_y(transform, sina, cosa);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_rotate_z(sr_3d_transform_t *transform, sr_fixed_t sina, sr_fixed_t cosa)
{
    SR_UNITY_ENTER();
    sr_3d_transform_rotate_z(transform, sina, cosa);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_scale(sr_3d_transform_t *transform, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    SR_UNITY_ENTER();
    sr_3d_transform_scale(transform, x, y, z);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_point(sr_fixed_t *result, const sr_3d_transform_t *transform, const sr_fixed_t *point)
{
    SR_UNITY_ENTER();
    sr_3d_transform_point(result, transform, point);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_direction(sr_fixed_t *result, const sr_3d_transform_t *transform, const sr_fixed_t *direction)
{
    SR_UNITY_ENTER();
    sr_3d_transform_direction(result, transform, direction);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_quaternion_rotation(sr_3d_quaternion_t *q, sr_fixed_t degrees, sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    SR_UNITY_ENTER();
    sr_3d_quaternion_rotation(q, degrees, x, y, z);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_quaternion_multiply(sr_3d_quaternion_t *result, const sr_3d_quaternion_t *a, const sr_3d_quaternion_t *b)
{
    SR_UNITY_ENTER();
    sr_3d_quaternion_multiply(result, a, b);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_quaternion_interpolate(sr_3d_quaternion_t *result, const sr_3d_quaternion_t *a, const sr_3d_quaternion_t *b, sr_fixed_t f)
{
    SR_UNITY_ENTER();
    sr_3d_quaternion_interpolate(result, a, b, f);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_quaternion_normalize(sr_3d_quaternion_t *q)
{
    SR_UNITY_ENTER();
    sr_3d_quaternion_normalize(q);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_rotate(sr_3d_transform_t *transform, const sr_3d_quaternion_t *q)
{
    SR_UNITY_ENTER();
    sr_3d_transform_rotate(transform, q);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_from_placement(sr_3d_transform_t *transform, const sr_3d_placement_t *placement)
{
    SR_UNITY_ENTER();
    sr_3d_transform_from_placement(transform, placement);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_linear_interpolate(sr_fixed_t *result, const sr_fixed_t *a, const sr_fixed_t *b, sr_fixed_t f, uint32_t count)
{
    SR_UNITY_ENTER();
    sr_3d_linear_interpolate(result, a, b, f, count);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_transform_look_at(sr_3d_transform_t *transform, const sr_fixed_t *eye, const sr_fixed_t *target, const sr_fixed_t *up)
{
    SR_UNITY_ENTER();
    sr_3d_transform_look_at(transform, eye, target, up);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_perspective_init(sr_3d_projection_t *projection, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far)
{
    SR_UNITY_ENTER();
    sr_3d_perspective_init(projection, fovy, aspect, near, far);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_orthographic_init(sr_3d_projection_t *projection, sr_fixed_t width, sr_fixed_t height, sr_fixed_t near, sr_fixed_t far)
{
    SR_UNITY_ENTER();
    sr_3d_orthographic_init(projection, width, height, near, far);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_z_buffer_create(sr_3d_z_buffer_t ** sr_result, uint16_t width, uint16_t height)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_z_buffer_create(width, height, sr_unity_allocator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_z_buffer_destroy(sr_3d_z_buffer_t *z_buffer)
{
    SR_UNITY_ENTER();
    sr_3d_z_buffer_destroy(z_buffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_z_buffer_clear(sr_3d_z_buffer_t *z_buffer)
{
    SR_UNITY_ENTER();
    sr_3d_z_buffer_clear(z_buffer);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_z_buffer_read(sr_3d_z_buffer_t *z_buffer, int32_t x, int32_t y, int32_t width, int32_t height, sr_3d_depth_t *depths)
{
    SR_UNITY_ENTER();
    sr_3d_z_buffer_read(z_buffer, x, y, width, height, depths);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_mesh_compute_extents(sr_3d_mesh_t *mesh)
{
    SR_UNITY_ENTER();
    sr_3d_mesh_compute_extents(mesh);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_mesh_identify(sr_3d_mesh_t *mesh)
{
    SR_UNITY_ENTER();
    sr_3d_mesh_identify(mesh);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_material_blends(uint8_t* sr_result, const sr_3d_material_t *material)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_material_blends(material);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animation_pose(const sr_3d_animation_clip_t *clip, sr_fixed_t time, sr_3d_pose_t *pose)
{
    SR_UNITY_ENTER();
    sr_3d_animation_pose(clip, time, pose);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_skin_bone_transform(const sr_3d_mesh_t *mesh, const sr_3d_pose_t *pose, uint32_t bone, sr_3d_transform_t *transform)
{
    SR_UNITY_ENTER();
    sr_3d_skin_bone_transform(mesh, pose, bone, transform);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_init(sr_3d_animator_t *animator, const sr_3d_animation_clip_t *clips, uint32_t clips_count, uint32_t clip)
{
    SR_UNITY_ENTER();
    sr_3d_animator_init(animator, clips, clips_count, clip);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_play(sr_3d_animator_t *animator, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags)
{
    SR_UNITY_ENTER();
    sr_3d_animator_play(animator, clip, blend_seconds, flags);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_advance(uint32_t* sr_result, sr_3d_animator_t *animator, sr_fixed_t seconds)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_animator_advance(animator, seconds);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_seek(sr_3d_animator_t *animator, sr_fixed_t time)
{
    SR_UNITY_ENTER();
    sr_3d_animator_seek(animator, time);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_pose(const sr_3d_animator_t *animator, sr_3d_pose_t *pose)
{
    SR_UNITY_ENTER();
    sr_3d_animator_pose(animator, pose);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_passed(uint8_t* sr_result, const sr_3d_animator_t *animator, sr_fixed_t time)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_animator_passed(animator, time);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_animator_finished(uint8_t* sr_result, const sr_3d_animator_t *animator)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_animator_finished(animator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_clear_with_args(sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_clear_args_t* args)
{
    SR_UNITY_ENTER();
    sr_3d_clear_with_args(backbuffer, z_buffer, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_draw_mesh_with_args(sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_camera_t *camera, const sr_3d_lighting_t *lighting, const sr_3d_mesh_t *mesh, const sr_3d_pose_t *pose, const sr_3d_draw_mesh_args_t* args)
{
    SR_UNITY_ENTER();
    sr_unity_draw_mesh(backbuffer, z_buffer, camera, lighting, mesh, pose, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_draw_sprites_with_args(sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_camera_t *camera, const sr_3d_sprite_instance_t *sprites, const sr_3d_draw_sprites_args_t* args)
{
    SR_UNITY_ENTER();
    sr_unity_draw_sprites(backbuffer, z_buffer, camera, sprites, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_particles_create(sr_3d_particles_t ** sr_result, const sr_3d_particles_emitter_t *emitter, uint32_t capacity, uint32_t seed)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_particles_create(emitter, capacity, seed, sr_unity_allocator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_particles_destroy(sr_3d_particles_t *particles)
{
    SR_UNITY_ENTER();
    sr_3d_particles_destroy(particles);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_particles_advance(sr_3d_particles_t *particles, sr_fixed_t seconds)
{
    SR_UNITY_ENTER();
    sr_3d_particles_advance(particles, seconds);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_particles_burst(sr_3d_particles_t *particles, uint32_t count)
{
    SR_UNITY_ENTER();
    sr_3d_particles_burst(particles, count);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_triangle_list_create(sr_3d_triangle_list_t ** sr_result, uint16_t bands)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_triangle_list_create(sr_unity_allocator, bands);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_triangle_list_destroy(sr_3d_triangle_list_t *list)
{
    SR_UNITY_ENTER();
    sr_3d_triangle_list_destroy(list);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_triangle_list_clear(sr_3d_triangle_list_t *list)
{
    SR_UNITY_ENTER();
    sr_3d_triangle_list_clear(list);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_prepare_mesh(sr_3d_triangle_list_t *list, sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_camera_t *camera, const sr_3d_lighting_t *lighting, const sr_3d_mesh_t *mesh, const sr_3d_pose_t *pose, const sr_3d_transform_t *model)
{
    SR_UNITY_ENTER();
    sr_3d_prepare_mesh(list, backbuffer, z_buffer, camera, lighting, mesh, pose, model);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_prepare_meshes_with_args(sr_3d_triangle_list_t *list, sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_camera_t *camera, const sr_3d_lighting_t *lighting, const sr_3d_mesh_instance_t *instances, const sr_3d_prepare_meshes_args_t* args)
{
    SR_UNITY_ENTER();
    sr_3d_prepare_meshes_with_args(list, backbuffer, z_buffer, camera, lighting, instances, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_prepare_sprites_with_args(sr_3d_triangle_list_t *list, sr_backbuffer_t *backbuffer, sr_3d_z_buffer_t *z_buffer, const sr_3d_camera_t *camera, const sr_3d_sprite_instance_t *sprites, const sr_3d_prepare_sprites_args_t* args)
{
    SR_UNITY_ENTER();
    sr_3d_prepare_sprites_with_args(list, backbuffer, z_buffer, camera, sprites, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_draw_triangle_list_with_args(sr_3d_triangle_list_t *list, const sr_3d_draw_triangle_list_args_t* args)
{
    SR_UNITY_ENTER();
    sr_unity_draw_triangle_list(list, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_camera_ray(sr_3d_ray_t *ray, const sr_3d_camera_t *camera, sr_fixed_t x, sr_fixed_t y)
{
    SR_UNITY_ENTER();
    sr_3d_camera_ray(ray, camera, x, y);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_pick_mesh(uint8_t* sr_result, const sr_3d_ray_t *ray, const sr_3d_mesh_t *mesh, const sr_3d_pose_t *pose, const sr_3d_transform_t *model, sr_3d_hit_t *hit)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_pick_mesh(ray, mesh, pose, model, hit);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_pick_sprite(uint8_t* sr_result, const sr_3d_ray_t *ray, const sr_3d_camera_t *camera, const sr_3d_sprite_instance_t *sprite, sr_3d_hit_t *hit)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_pick_sprite(ray, camera, sprite, hit);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_hit_texcoords(const sr_3d_mesh_t *mesh, const sr_3d_hit_t *hit, const sr_3d_material_t *material, sr_fixed_t *uv)
{
    SR_UNITY_ENTER();
    sr_3d_hit_texcoords(mesh, hit, material, uv);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_create(sr_3d_world_t ** sr_result, const sr_3d_scene_t *scene)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_create(scene, sr_unity_allocator);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_destroy(sr_3d_world_t *world)
{
    SR_UNITY_ENTER();
    sr_3d_world_destroy(world);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node(sr_3d_world_node_t ** sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_instantiate(sr_3d_world_node_handle_t* sr_result, sr_3d_world_t *world, const sr_3d_prefab_t *prefab, sr_3d_world_node_handle_t parent)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_instantiate(world, prefab, parent);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_add(sr_3d_world_node_handle_t* sr_result, sr_3d_world_t *world, uint32_t kind, const void *object, sr_3d_world_node_handle_t parent)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_add(world, kind, object, parent);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_remove(sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_remove(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_reparent_with_args(sr_3d_world_t *world, sr_3d_world_node_handle_t node, const sr_3d_world_node_reparent_args_t* args)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_reparent_with_args(world, node, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_reparent_to_bone_with_args(sr_3d_world_t *world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, const sr_3d_world_node_reparent_to_bone_args_t* args)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_reparent_to_bone_with_args(world, node, parent, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_prefab_node_find(uint32_t* sr_result, const sr_3d_prefab_t *prefab, uint32_t id)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_prefab_node_find(prefab, id);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_instance_node(sr_3d_world_node_handle_t* sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t instance, uint32_t index)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_instance_node(world, instance, index);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_find(sr_3d_world_node_handle_t* sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t instance, uint32_t id)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_find(world, instance, id);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_next(sr_3d_world_node_handle_t* sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t within, sr_3d_world_node_handle_t node, uint8_t skip_children)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_next(world, within, node, skip_children != 0);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_transform(const sr_3d_world_t *world, sr_3d_world_node_handle_t node, sr_3d_transform_t *transform)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_transform(world, node, transform);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_advance(sr_3d_world_t *world, sr_fixed_t seconds)
{
    SR_UNITY_ENTER();
    sr_3d_world_advance(world, seconds);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_play(sr_3d_world_t *world, sr_3d_world_node_handle_t node, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_play(world, node, clip, blend_seconds, flags);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_animator(sr_3d_animator_t ** sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_animator(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_unshare_material(sr_3d_material_t ** sr_result, sr_3d_world_t *world, sr_3d_world_node_handle_t node, uint32_t submesh)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_unshare_material(world, node, submesh);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_material(sr_3d_material_t ** sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t node, uint32_t submesh)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_material(world, node, submesh);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_unshare_light(sr_3d_node_light_t ** sr_result, sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_unshare_light(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_unshare_camera(sr_3d_node_camera_t ** sr_result, sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_unshare_camera(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_particles(sr_3d_particles_t ** sr_result, const sr_3d_world_t *world, sr_3d_world_node_handle_t node)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_node_particles(world, node);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_burst(sr_3d_world_t *world, sr_3d_world_node_handle_t node, uint32_t count)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_burst(world, node, count);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_draw_with_args(sr_3d_world_t *world, sr_backbuffer_t *backbuffer, const sr_3d_world_draw_args_t* args)
{
    SR_UNITY_ENTER();
    sr_unity_draw_world(world, backbuffer, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_lighting(const sr_3d_world_t *world, const sr_fixed_t *center, sr_fixed_t radius, uint32_t scope, sr_3d_lighting_t *lighting)
{
    SR_UNITY_ENTER();
    sr_3d_world_lighting(world, center, radius, scope, lighting);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_node_sprite_instance(const sr_3d_world_t *world, sr_3d_world_node_handle_t node, sr_3d_sprite_instance_t *instance)
{
    SR_UNITY_ENTER();
    sr_3d_world_node_sprite_instance(world, node, instance);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_3d_world_pick(sr_3d_world_node_handle_t* sr_result, const sr_3d_world_t *world, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t *hit)
{
    SR_UNITY_ENTER();
    *sr_result = sr_3d_world_pick(world, scope, x, y, hit);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_load_with_args(sr_assets_t ** sr_result, const void *data, uint32_t size, const sr_assets_load_args_t* args)
{
    SR_UNITY_ENTER();
    sr_assets_load_args_t sr_args = *args;
    sr_args.allocator = sr_unity_allocator;
    *sr_result = sr_assets_load_with_args(data, size, sr_args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_error_text(const sr_assets_error_t *error, char *text, size_t size)
{
    SR_UNITY_ENTER();
    sr_assets_error_text(error, text, size);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_unload(sr_assets_t *assets)
{
    SR_UNITY_ENTER();
    sr_assets_unload(assets);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_get(const void ** sr_result, const sr_assets_t *assets, sr_assets_type_t type, uint32_t id)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_get(assets, type, id);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_count(uint32_t* sr_result, const sr_assets_t *assets, sr_assets_type_t type)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_count(assets, type);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_at(const void ** sr_result, const sr_assets_t *assets, sr_assets_type_t type, uint32_t index, uint32_t *id)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_at(assets, type, index, id);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_hash(uint32_t* sr_result, const char *name)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_hash(name);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_name(const char ** sr_result, const sr_assets_t *assets, uint32_t id)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_name(assets, id);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_write(uint8_t* sr_result, const sr_assets_entry_t *entries, uint32_t count, void **pack, uint32_t *size)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_write(entries, count, sr_unity_allocator, pack, size);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_assets_write_with_args(uint8_t* sr_result, const sr_assets_entry_t *entries, uint32_t count, void **pack, uint32_t *size, const sr_assets_write_args_t* args)
{
    SR_UNITY_ENTER();
    *sr_result = sr_assets_write_with_args(entries, count, sr_unity_allocator, pack, size, *args);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_error(const char ** sr_result)
{
    SR_UNITY_ENTER();
    *sr_result = sr_unity_error();
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_display_create(sr_display_t ** sr_result, uint16_t width, uint16_t height)
{
    SR_UNITY_ENTER();
    *sr_result = sr_unity_display_create(width, height);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_display_present(sr_display_t *display, uint32_t *pixels)
{
    SR_UNITY_ENTER();
    sr_unity_display_present(display, pixels);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_draw_queued(void)
{
    SR_UNITY_ENTER();
    sr_unity_draw_queued();
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_threads(uint32_t* sr_result)
{
    SR_UNITY_ENTER();
    *sr_result = sr_unity_threads();
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_set_threads(uint32_t count)
{
    SR_UNITY_ENTER();
    sr_unity_set_threads(count);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_assets_load(sr_assets_t ** sr_result, const void *pack, uint32_t size, char *error, uint32_t error_size)
{
    SR_UNITY_ENTER();
    *sr_result = sr_unity_assets_load(pack, size, error, error_size);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_assets_unload(sr_assets_t *assets)
{
    SR_UNITY_ENTER();
    sr_unity_assets_unload(assets);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_font(const sr_font_t ** sr_result)
{
    SR_UNITY_ENTER();
    *sr_result = sr_unity_font();
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_free(void *block)
{
    SR_UNITY_ENTER();
    sr_unity_free(block);
    SR_UNITY_LEAVE();
}

static uint8_t bound_sr_unity_free_all(void)
{
    SR_UNITY_ENTER();
    sr_unity_free_all();
    SR_UNITY_LEAVE();
}

static const sr_unity_function_t functions[] =
{
    (sr_unity_function_t)bound_sr_allocator_usage,
    (sr_unity_function_t)bound_sr_fixed_round,
    (sr_unity_function_t)bound_sr_maths_trig,
    (sr_unity_function_t)bound_sr_maths_reciprocal_sqrt,
    (sr_unity_function_t)bound_sr_hash_string,
    (sr_unity_function_t)bound_sr_pack_pixel_argb,
    (sr_unity_function_t)bound_sr_unpack_pixel_argb,
    (sr_unity_function_t)bound_sr_unpack_pixel_argb_fixed,
    (sr_unity_function_t)bound_sr_rotate_right,
    (sr_unity_function_t)bound_sr_coverage_spread,
    (sr_unity_function_t)bound_sr_spread_scale,
    (sr_unity_function_t)bound_sr_spread_add_bits,
    (sr_unity_function_t)bound_sr_spread_add,
    (sr_unity_function_t)bound_sr_alpha_dither_offsets,
    (sr_unity_function_t)bound_sr_blend_alpha_texel,
    (sr_unity_function_t)bound_sr_blend_alpha_store,
    (sr_unity_function_t)bound_sr_alpha_texel_fade,
    (sr_unity_function_t)bound_sr_unpack_pixel,
    (sr_unity_function_t)bound_sr_pack_pixel_fixed,
    (sr_unity_function_t)bound_sr_unpack_pixel_fixed,
    (sr_unity_function_t)bound_sr_pack_pixel_fixed_blend_premult_alpha,
    (sr_unity_function_t)bound_sr_run_serial,
    (sr_unity_function_t)bound_sr_probe_begin,
    (sr_unity_function_t)bound_sr_probe_end,
    (sr_unity_function_t)bound_sr_probe,
    (sr_unity_function_t)bound_sr_probes_reset,
    (sr_unity_function_t)bound_sr_font_text_size,
    (sr_unity_function_t)bound_sr_font_identify,
    (sr_unity_function_t)bound_sr_backbuffer_row,
    (sr_unity_function_t)bound_sr_bitmap_create,
    (sr_unity_function_t)bound_sr_pixmap_create_with_args,
    (sr_unity_function_t)bound_sr_pixmap_update_mipmaps,
    (sr_unity_function_t)bound_sr_pixmap_mipmap,
    (sr_unity_function_t)bound_sr_backbuffer_identify,
    (sr_unity_function_t)bound_sr_backbuffer_band_rows,
    (sr_unity_function_t)bound_sr_backbuffer_defer,
    (sr_unity_function_t)bound_sr_backbuffer_destroy,
    (sr_unity_function_t)bound_sr_scissor_reset,
    (sr_unity_function_t)bound_sr_scissor,
    (sr_unity_function_t)bound_sr_scissor_is_empty,
    (sr_unity_function_t)bound_sr_scissor_check_rect,
    (sr_unity_function_t)bound_sr_clear,
    (sr_unity_function_t)bound_sr_draw_pixel,
    (sr_unity_function_t)bound_sr_draw_line,
    (sr_unity_function_t)bound_sr_draw_line_horizontal,
    (sr_unity_function_t)bound_sr_draw_line_vertical,
    (sr_unity_function_t)bound_sr_draw_rect_with_args,
    (sr_unity_function_t)bound_sr_fill_rect,
    (sr_unity_function_t)bound_sr_fill_rect_multi_color,
    (sr_unity_function_t)bound_sr_draw_circle_with_args,
    (sr_unity_function_t)bound_sr_fill_circle,
    (sr_unity_function_t)bound_sr_draw_rect_rounded_with_args,
    (sr_unity_function_t)bound_sr_fill_rect_rounded,
    (sr_unity_function_t)bound_sr_draw_arc_with_args,
    (sr_unity_function_t)bound_sr_draw_arc_closed,
    (sr_unity_function_t)bound_sr_fill_arc,
    (sr_unity_function_t)bound_sr_draw_triangle,
    (sr_unity_function_t)bound_sr_fill_triangle,
    (sr_unity_function_t)bound_sr_draw_curve,
    (sr_unity_function_t)bound_sr_draw_polyline,
    (sr_unity_function_t)bound_sr_draw_polygon,
    (sr_unity_function_t)bound_sr_fill_polygon,
    (sr_unity_function_t)bound_sr_draw_image,
    (sr_unity_function_t)bound_sr_sprite_sheet_frame_size,
    (sr_unity_function_t)bound_sr_sprite_sheet_frame,
    (sr_unity_function_t)bound_sr_draw_sprite_with_args,
    (sr_unity_function_t)bound_sr_draw_text,
    (sr_unity_function_t)bound_sr_draw_callback,
    (sr_unity_function_t)bound_sr_attributes_step,
    (sr_unity_function_t)bound_sr_attributes_step1,
    (sr_unity_function_t)bound_sr_attributes_step2,
    (sr_unity_function_t)bound_sr_attributes_step3,
    (sr_unity_function_t)bound_sr_attributes_step4,
    (sr_unity_function_t)bound_sr_attributes_step5,
    (sr_unity_function_t)bound_sr_attributes_step6,
    (sr_unity_function_t)bound_sr_attributes_step7,
    (sr_unity_function_t)bound_sr_attributes_step8,
    (sr_unity_function_t)bound_sr_interpolate_scanline_RGBA_premult,
    (sr_unity_function_t)bound_sr_interpolate_scanline_RGB,
    (sr_unity_function_t)bound_sr_interpolate_scanline_color,
    (sr_unity_function_t)bound_sr_interpolate_triangle,
    (sr_unity_function_t)bound_sr_set_up_triangle,
    (sr_unity_function_t)bound_sr_interpolate_set_up_triangle,
    (sr_unity_function_t)bound_sr_interpolate_polygon,
    (sr_unity_function_t)bound_sr_backbuffer_is_recording,
    (sr_unity_function_t)bound_sr_display_create,
    (sr_unity_function_t)bound_sr_display_resize,
    (sr_unity_function_t)bound_sr_display_destroy,
    (sr_unity_function_t)bound_sr_display_present,
    (sr_unity_function_t)bound_sr_display_invalidate,
    (sr_unity_function_t)bound_sr_display_wait,
    (sr_unity_function_t)bound_sr_3d_transform_identity,
    (sr_unity_function_t)bound_sr_3d_transform_multiply,
    (sr_unity_function_t)bound_sr_3d_transform_translate,
    (sr_unity_function_t)bound_sr_3d_transform_rotate_x,
    (sr_unity_function_t)bound_sr_3d_transform_rotate_y,
    (sr_unity_function_t)bound_sr_3d_transform_rotate_z,
    (sr_unity_function_t)bound_sr_3d_transform_scale,
    (sr_unity_function_t)bound_sr_3d_transform_point,
    (sr_unity_function_t)bound_sr_3d_transform_direction,
    (sr_unity_function_t)bound_sr_3d_quaternion_rotation,
    (sr_unity_function_t)bound_sr_3d_quaternion_multiply,
    (sr_unity_function_t)bound_sr_3d_quaternion_interpolate,
    (sr_unity_function_t)bound_sr_3d_quaternion_normalize,
    (sr_unity_function_t)bound_sr_3d_transform_rotate,
    (sr_unity_function_t)bound_sr_3d_transform_from_placement,
    (sr_unity_function_t)bound_sr_3d_linear_interpolate,
    (sr_unity_function_t)bound_sr_3d_transform_look_at,
    (sr_unity_function_t)bound_sr_3d_perspective_init,
    (sr_unity_function_t)bound_sr_3d_orthographic_init,
    (sr_unity_function_t)bound_sr_3d_z_buffer_create,
    (sr_unity_function_t)bound_sr_3d_z_buffer_destroy,
    (sr_unity_function_t)bound_sr_3d_z_buffer_clear,
    (sr_unity_function_t)bound_sr_3d_z_buffer_read,
    (sr_unity_function_t)bound_sr_3d_mesh_compute_extents,
    (sr_unity_function_t)bound_sr_3d_mesh_identify,
    (sr_unity_function_t)bound_sr_3d_material_blends,
    (sr_unity_function_t)bound_sr_3d_animation_pose,
    (sr_unity_function_t)bound_sr_3d_skin_bone_transform,
    (sr_unity_function_t)bound_sr_3d_animator_init,
    (sr_unity_function_t)bound_sr_3d_animator_play,
    (sr_unity_function_t)bound_sr_3d_animator_advance,
    (sr_unity_function_t)bound_sr_3d_animator_seek,
    (sr_unity_function_t)bound_sr_3d_animator_pose,
    (sr_unity_function_t)bound_sr_3d_animator_passed,
    (sr_unity_function_t)bound_sr_3d_animator_finished,
    (sr_unity_function_t)bound_sr_3d_clear_with_args,
    (sr_unity_function_t)bound_sr_3d_draw_mesh_with_args,
    (sr_unity_function_t)bound_sr_3d_draw_sprites_with_args,
    (sr_unity_function_t)bound_sr_3d_particles_create,
    (sr_unity_function_t)bound_sr_3d_particles_destroy,
    (sr_unity_function_t)bound_sr_3d_particles_advance,
    (sr_unity_function_t)bound_sr_3d_particles_burst,
    (sr_unity_function_t)bound_sr_3d_triangle_list_create,
    (sr_unity_function_t)bound_sr_3d_triangle_list_destroy,
    (sr_unity_function_t)bound_sr_3d_triangle_list_clear,
    (sr_unity_function_t)bound_sr_3d_prepare_mesh,
    (sr_unity_function_t)bound_sr_3d_prepare_meshes_with_args,
    (sr_unity_function_t)bound_sr_3d_prepare_sprites_with_args,
    (sr_unity_function_t)bound_sr_3d_draw_triangle_list_with_args,
    (sr_unity_function_t)bound_sr_3d_camera_ray,
    (sr_unity_function_t)bound_sr_3d_pick_mesh,
    (sr_unity_function_t)bound_sr_3d_pick_sprite,
    (sr_unity_function_t)bound_sr_3d_hit_texcoords,
    (sr_unity_function_t)bound_sr_3d_world_create,
    (sr_unity_function_t)bound_sr_3d_world_destroy,
    (sr_unity_function_t)bound_sr_3d_world_node,
    (sr_unity_function_t)bound_sr_3d_world_instantiate,
    (sr_unity_function_t)bound_sr_3d_world_node_add,
    (sr_unity_function_t)bound_sr_3d_world_node_remove,
    (sr_unity_function_t)bound_sr_3d_world_node_reparent_with_args,
    (sr_unity_function_t)bound_sr_3d_world_node_reparent_to_bone_with_args,
    (sr_unity_function_t)bound_sr_3d_prefab_node_find,
    (sr_unity_function_t)bound_sr_3d_world_instance_node,
    (sr_unity_function_t)bound_sr_3d_world_node_find,
    (sr_unity_function_t)bound_sr_3d_world_node_next,
    (sr_unity_function_t)bound_sr_3d_world_node_transform,
    (sr_unity_function_t)bound_sr_3d_world_advance,
    (sr_unity_function_t)bound_sr_3d_world_node_play,
    (sr_unity_function_t)bound_sr_3d_world_node_animator,
    (sr_unity_function_t)bound_sr_3d_world_node_unshare_material,
    (sr_unity_function_t)bound_sr_3d_world_node_material,
    (sr_unity_function_t)bound_sr_3d_world_node_unshare_light,
    (sr_unity_function_t)bound_sr_3d_world_node_unshare_camera,
    (sr_unity_function_t)bound_sr_3d_world_node_particles,
    (sr_unity_function_t)bound_sr_3d_world_node_burst,
    (sr_unity_function_t)bound_sr_3d_world_draw_with_args,
    (sr_unity_function_t)bound_sr_3d_world_lighting,
    (sr_unity_function_t)bound_sr_3d_world_node_sprite_instance,
    (sr_unity_function_t)bound_sr_3d_world_pick,
    (sr_unity_function_t)bound_sr_assets_load_with_args,
    (sr_unity_function_t)bound_sr_assets_error_text,
    (sr_unity_function_t)bound_sr_assets_unload,
    (sr_unity_function_t)bound_sr_assets_get,
    (sr_unity_function_t)bound_sr_assets_count,
    (sr_unity_function_t)bound_sr_assets_at,
    (sr_unity_function_t)bound_sr_assets_hash,
    (sr_unity_function_t)bound_sr_assets_name,
    (sr_unity_function_t)bound_sr_assets_write,
    (sr_unity_function_t)bound_sr_assets_write_with_args,
    (sr_unity_function_t)bound_sr_unity_error,
    (sr_unity_function_t)bound_sr_unity_display_create,
    (sr_unity_function_t)bound_sr_unity_display_present,
    (sr_unity_function_t)bound_sr_unity_draw_queued,
    (sr_unity_function_t)bound_sr_unity_threads,
    (sr_unity_function_t)bound_sr_unity_set_threads,
    (sr_unity_function_t)bound_sr_unity_assets_load,
    (sr_unity_function_t)bound_sr_unity_assets_unload,
    (sr_unity_function_t)bound_sr_unity_font,
    (sr_unity_function_t)bound_sr_unity_free,
    (sr_unity_function_t)bound_sr_unity_free_all,
};

static const uint32_t layouts[] =
{
    sizeof(sr_glyph_t),
    offsetof(sr_glyph_t, x),
    offsetof(sr_glyph_t, y),
    offsetof(sr_glyph_t, width),
    offsetof(sr_glyph_t, height),
    offsetof(sr_glyph_t, x_advance),
    offsetof(sr_glyph_t, x_offset),
    offsetof(sr_glyph_t, y_offset),
    sizeof(sr_font_t),
    offsetof(sr_font_t, data),
    offsetof(sr_font_t, glyphs),
    offsetof(sr_font_t, first),
    offsetof(sr_font_t, last),
    offsetof(sr_font_t, y_advance),
    offsetof(sr_font_t, baseline),
    offsetof(sr_font_t, format),
    offsetof(sr_font_t, serial),
    sizeof(sr_sprite_frame_t),
    offsetof(sr_sprite_frame_t, x),
    offsetof(sr_sprite_frame_t, y),
    offsetof(sr_sprite_frame_t, w),
    offsetof(sr_sprite_frame_t, h),
    offsetof(sr_sprite_frame_t, offset_x),
    offsetof(sr_sprite_frame_t, offset_y),
    sizeof(sr_sprite_sheet_t),
    offsetof(sr_sprite_sheet_t, image),
    offsetof(sr_sprite_sheet_t, x),
    offsetof(sr_sprite_sheet_t, y),
    offsetof(sr_sprite_sheet_t, w),
    offsetof(sr_sprite_sheet_t, h),
    offsetof(sr_sprite_sheet_t, stride_x),
    offsetof(sr_sprite_sheet_t, stride_y),
    offsetof(sr_sprite_sheet_t, columns),
    offsetof(sr_sprite_sheet_t, count),
    offsetof(sr_sprite_sheet_t, frames),
    sizeof(sr_3d_color_t),
    offsetof(sr_3d_color_t, r),
    offsetof(sr_3d_color_t, g),
    offsetof(sr_3d_color_t, b),
    sizeof(sr_3d_material_t),
    offsetof(sr_3d_material_t, emissive),
    offsetof(sr_3d_material_t, diffuse),
    offsetof(sr_3d_material_t, specular),
    offsetof(sr_3d_material_t, shininess),
    offsetof(sr_3d_material_t, transparency),
    offsetof(sr_3d_material_t, diffuse_map),
    offsetof(sr_3d_material_t, compositing),
    offsetof(sr_3d_material_t, texture_blend),
    offsetof(sr_3d_material_t, texture_wrap),
    offsetof(sr_3d_material_t, shading),
    offsetof(sr_3d_material_t, culling),
    offsetof(sr_3d_material_t, perspective),
    offsetof(sr_3d_material_t, layer),
    offsetof(sr_3d_material_t, depth_offset_factor),
    offsetof(sr_3d_material_t, depth_offset_units),
    offsetof(sr_3d_material_t, texcoord_scale),
    offsetof(sr_3d_material_t, texcoord_offset),
    sizeof(sr_3d_submesh_t),
    offsetof(sr_3d_submesh_t, strips),
    offsetof(sr_3d_submesh_t, strips_count),
    offsetof(sr_3d_submesh_t, strip_lengths),
    offsetof(sr_3d_submesh_t, strip_lengths_count),
    offsetof(sr_3d_submesh_t, triangle_colors),
    offsetof(sr_3d_submesh_t, material),
    sizeof(sr_3d_animation_clip_t),
    offsetof(sr_3d_animation_clip_t, frame_times),
    offsetof(sr_3d_animation_clip_t, frames_per_second),
    offsetof(sr_3d_animation_clip_t, first_frame),
    offsetof(sr_3d_animation_clip_t, frames_count),
    offsetof(sr_3d_animation_clip_t, loops),
    sizeof(sr_3d_skin_vertex_t),
    offsetof(sr_3d_skin_vertex_t, bones),
    offsetof(sr_3d_skin_vertex_t, weight),
    sizeof(sr_3d_skin_t),
    offsetof(sr_3d_skin_t, vertices),
    offsetof(sr_3d_skin_t, rigid_count),
    offsetof(sr_3d_skin_t, frames),
    offsetof(sr_3d_skin_t, frames_count),
    offsetof(sr_3d_skin_t, bones_count),
    sizeof(sr_3d_mesh_t),
    offsetof(sr_3d_mesh_t, positions),
    offsetof(sr_3d_mesh_t, vertices_count),
    offsetof(sr_3d_mesh_t, positions_range_log2),
    offsetof(sr_3d_mesh_t, positions_center),
    offsetof(sr_3d_mesh_t, positions_extents),
    offsetof(sr_3d_mesh_t, normals),
    offsetof(sr_3d_mesh_t, skin),
    offsetof(sr_3d_mesh_t, clips),
    offsetof(sr_3d_mesh_t, clips_count),
    offsetof(sr_3d_mesh_t, texcoords0),
    offsetof(sr_3d_mesh_t, texcoords0_scale),
    offsetof(sr_3d_mesh_t, colors),
    offsetof(sr_3d_mesh_t, colors_count),
    offsetof(sr_3d_mesh_t, vertex_colors),
    offsetof(sr_3d_mesh_t, color),
    offsetof(sr_3d_mesh_t, submeshes),
    offsetof(sr_3d_mesh_t, submeshes_count),
    offsetof(sr_3d_mesh_t, serial),
    sizeof(sr_3d_projection_t),
    offsetof(sr_3d_projection_t, x_scale),
    offsetof(sr_3d_projection_t, y_scale),
    offsetof(sr_3d_projection_t, near),
    offsetof(sr_3d_projection_t, far),
    offsetof(sr_3d_projection_t, type),
    offsetof(sr_3d_projection_t, depth_scale),
    sizeof(sr_3d_transform_t),
    offsetof(sr_3d_transform_t, m),
    offsetof(sr_3d_transform_t, t),
    sizeof(sr_3d_camera_t),
    offsetof(sr_3d_camera_t, transform),
    offsetof(sr_3d_camera_t, projection),
    offsetof(sr_3d_camera_t, half_width),
    offsetof(sr_3d_camera_t, half_height),
    sizeof(sr_3d_light_t),
    offsetof(sr_3d_light_t, transform),
    offsetof(sr_3d_light_t, color),
    offsetof(sr_3d_light_t, attenuation),
    offsetof(sr_3d_light_t, spot_angle),
    offsetof(sr_3d_light_t, spot_exponent),
    offsetof(sr_3d_light_t, type),
    offsetof(sr_3d_light_t, reserved),
    sizeof(sr_3d_lighting_t),
    offsetof(sr_3d_lighting_t, ambient),
    offsetof(sr_3d_lighting_t, lights),
    sizeof(sr_3d_quaternion_t),
    offsetof(sr_3d_quaternion_t, x),
    offsetof(sr_3d_quaternion_t, y),
    offsetof(sr_3d_quaternion_t, z),
    offsetof(sr_3d_quaternion_t, w),
    sizeof(sr_3d_placement_t),
    offsetof(sr_3d_placement_t, position),
    offsetof(sr_3d_placement_t, rotation),
    offsetof(sr_3d_placement_t, scale),
    sizeof(sr_3d_pose_t),
    offsetof(sr_3d_pose_t, frame),
    offsetof(sr_3d_pose_t, next_frame),
    offsetof(sr_3d_pose_t, blend),
    sizeof(sr_3d_animator_t),
    offsetof(sr_3d_animator_t, clips),
    offsetof(sr_3d_animator_t, time),
    offsetof(sr_3d_animator_t, previous_time),
    offsetof(sr_3d_animator_t, speed),
    offsetof(sr_3d_animator_t, blend_time),
    offsetof(sr_3d_animator_t, blend_duration),
    offsetof(sr_3d_animator_t, clips_count),
    offsetof(sr_3d_animator_t, clip),
    offsetof(sr_3d_animator_t, blend_frame),
    offsetof(sr_3d_animator_t, stepped_frame),
    offsetof(sr_3d_animator_t, step_fraction),
    offsetof(sr_3d_animator_t, flags),
    offsetof(sr_3d_animator_t, events),
    offsetof(sr_3d_animator_t, paused),
    sizeof(sr_3d_fog_t),
    offsetof(sr_3d_fog_t, color),
    offsetof(sr_3d_fog_t, near_distance),
    offsetof(sr_3d_fog_t, far_distance),
    sizeof(sr_3d_sprite_t),
    offsetof(sr_3d_sprite_t, sheet),
    offsetof(sr_3d_sprite_t, size),
    offsetof(sr_3d_sprite_t, anchor),
    offsetof(sr_3d_sprite_t, compositing),
    offsetof(sr_3d_sprite_t, color),
    offsetof(sr_3d_sprite_t, layer),
    sizeof(sr_3d_sprite_instance_t),
    offsetof(sr_3d_sprite_instance_t, sprite),
    offsetof(sr_3d_sprite_instance_t, position),
    offsetof(sr_3d_sprite_instance_t, frame),
    offsetof(sr_3d_sprite_instance_t, flags),
    offsetof(sr_3d_sprite_instance_t, fade),
    offsetof(sr_3d_sprite_instance_t, scale),
    sizeof(sr_3d_particles_emitter_t),
    offsetof(sr_3d_particles_emitter_t, sprite),
    offsetof(sr_3d_particles_emitter_t, rate),
    offsetof(sr_3d_particles_emitter_t, lifetime),
    offsetof(sr_3d_particles_emitter_t, lifetime_variation),
    offsetof(sr_3d_particles_emitter_t, position_variation),
    offsetof(sr_3d_particles_emitter_t, velocity),
    offsetof(sr_3d_particles_emitter_t, velocity_variation),
    offsetof(sr_3d_particles_emitter_t, acceleration),
    offsetof(sr_3d_particles_emitter_t, scale_birth),
    offsetof(sr_3d_particles_emitter_t, scale_death),
    offsetof(sr_3d_particles_emitter_t, scale_variation),
    offsetof(sr_3d_particles_emitter_t, fade_birth),
    offsetof(sr_3d_particles_emitter_t, fade_death),
    offsetof(sr_3d_particles_emitter_t, flags),
    sizeof(sr_3d_mesh_instance_t),
    offsetof(sr_3d_mesh_instance_t, mesh),
    offsetof(sr_3d_mesh_instance_t, model),
    offsetof(sr_3d_mesh_instance_t, pose),
    offsetof(sr_3d_mesh_instance_t, material),
    offsetof(sr_3d_mesh_instance_t, fog),
    offsetof(sr_3d_mesh_instance_t, fade),
    offsetof(sr_3d_mesh_instance_t, submeshes),
    offsetof(sr_3d_mesh_instance_t, lighting),
    sizeof(sr_3d_ray_t),
    offsetof(sr_3d_ray_t, origin),
    offsetof(sr_3d_ray_t, direction),
    offsetof(sr_3d_ray_t, near),
    sizeof(sr_3d_hit_t),
    offsetof(sr_3d_hit_t, t),
    offsetof(sr_3d_hit_t, point),
    offsetof(sr_3d_hit_t, normal),
    offsetof(sr_3d_hit_t, submesh),
    offsetof(sr_3d_hit_t, triangle),
    offsetof(sr_3d_hit_t, vertices),
    offsetof(sr_3d_hit_t, weights),
    offsetof(sr_3d_hit_t, texel),
    sizeof(sr_3d_node_t),
    offsetof(sr_3d_node_t, placement),
    offsetof(sr_3d_node_t, id),
    offsetof(sr_3d_node_t, scope),
    offsetof(sr_3d_node_t, object),
    offsetof(sr_3d_node_t, parent),
    offsetof(sr_3d_node_t, frame),
    offsetof(sr_3d_node_t, animation),
    offsetof(sr_3d_node_t, bone),
    offsetof(sr_3d_node_t, kind),
    offsetof(sr_3d_node_t, flags),
    offsetof(sr_3d_node_t, fade),
    offsetof(sr_3d_node_t, reserved),
    sizeof(sr_3d_node_camera_t),
    offsetof(sr_3d_node_camera_t, fovy),
    offsetof(sr_3d_node_camera_t, near),
    offsetof(sr_3d_node_camera_t, far),
    offsetof(sr_3d_node_camera_t, scope),
    offsetof(sr_3d_node_camera_t, type),
    offsetof(sr_3d_node_camera_t, reserved),
    sizeof(sr_3d_node_light_t),
    offsetof(sr_3d_node_light_t, color),
    offsetof(sr_3d_node_light_t, attenuation),
    offsetof(sr_3d_node_light_t, spot_angle),
    offsetof(sr_3d_node_light_t, spot_exponent),
    offsetof(sr_3d_node_light_t, scope),
    offsetof(sr_3d_node_light_t, type),
    offsetof(sr_3d_node_light_t, reserved),
    sizeof(sr_3d_node_particles_t),
    offsetof(sr_3d_node_particles_t, emitter),
    offsetof(sr_3d_node_particles_t, capacity),
    offsetof(sr_3d_node_particles_t, burst),
    sizeof(sr_3d_node_channel_t),
    offsetof(sr_3d_node_channel_t, node),
    offsetof(sr_3d_node_channel_t, property),
    offsetof(sr_3d_node_channel_t, submesh),
    sizeof(sr_3d_prefab_animation_t),
    offsetof(sr_3d_prefab_animation_t, channels),
    offsetof(sr_3d_prefab_animation_t, frames),
    offsetof(sr_3d_prefab_animation_t, clips),
    offsetof(sr_3d_prefab_animation_t, channels_count),
    offsetof(sr_3d_prefab_animation_t, values_count),
    offsetof(sr_3d_prefab_animation_t, frames_count),
    offsetof(sr_3d_prefab_animation_t, clips_count),
    offsetof(sr_3d_prefab_animation_t, node),
    sizeof(sr_3d_prefab_t),
    offsetof(sr_3d_prefab_t, nodes),
    offsetof(sr_3d_prefab_t, meshes),
    offsetof(sr_3d_prefab_t, sprites),
    offsetof(sr_3d_prefab_t, cameras),
    offsetof(sr_3d_prefab_t, lights),
    offsetof(sr_3d_prefab_t, animations),
    offsetof(sr_3d_prefab_t, particles),
    offsetof(sr_3d_prefab_t, nodes_count),
    offsetof(sr_3d_prefab_t, meshes_count),
    offsetof(sr_3d_prefab_t, sprites_count),
    offsetof(sr_3d_prefab_t, cameras_count),
    offsetof(sr_3d_prefab_t, lights_count),
    offsetof(sr_3d_prefab_t, animations_count),
    offsetof(sr_3d_prefab_t, particles_count),
    sizeof(sr_3d_scene_t),
    offsetof(sr_3d_scene_t, environment),
    offsetof(sr_3d_scene_t, background_image),
    offsetof(sr_3d_scene_t, fog),
    offsetof(sr_3d_scene_t, camera),
    offsetof(sr_3d_scene_t, clear),
    offsetof(sr_3d_scene_t, background_color),
    sizeof(sr_allocator_usage_t),
    offsetof(sr_allocator_usage_t, size),
    offsetof(sr_allocator_usage_t, used),
    offsetof(sr_allocator_usage_t, largest),
    offsetof(sr_allocator_usage_t, peak),
    sizeof(sr_allocator_t),
    offsetof(sr_allocator_t, data),
    offsetof(sr_allocator_t, allocate),
    offsetof(sr_allocator_t, free),
    offsetof(sr_allocator_t, usage),
    sizeof(sr_probe_t),
    offsetof(sr_probe_t, name),
    offsetof(sr_probe_t, function),
    offsetof(sr_probe_t, file),
    offsetof(sr_probe_t, line),
    offsetof(sr_probe_t, index),
    offsetof(sr_probe_t, ticks),
    offsetof(sr_probe_t, calls),
    offsetof(sr_probe_t, claimed),
    offsetof(sr_probe_t, ticks_low),
    offsetof(sr_probe_t, ticks_high),
    sizeof(sr_probe_scope_t),
    offsetof(sr_probe_scope_t, probe),
    offsetof(sr_probe_scope_t, start),
    offsetof(sr_probe_scope_t, hook),
    sizeof(sr_backbuffer_t),
    offsetof(sr_backbuffer_t, buffer),
    offsetof(sr_backbuffer_t, width),
    offsetof(sr_backbuffer_t, height),
    offsetof(sr_backbuffer_t, pitch),
    offsetof(sr_backbuffer_t, scissor_x0),
    offsetof(sr_backbuffer_t, scissor_y0),
    offsetof(sr_backbuffer_t, scissor_x1),
    offsetof(sr_backbuffer_t, scissor_y1),
    offsetof(sr_backbuffer_t, type),
    offsetof(sr_backbuffer_t, key),
    offsetof(sr_backbuffer_t, band_first_row),
    offsetof(sr_backbuffer_t, band_row_count),
    offsetof(sr_backbuffer_t, version),
    offsetof(sr_backbuffer_t, display),
    offsetof(sr_backbuffer_t, serial),
    offsetof(sr_backbuffer_t, mipmaps_count),
    sizeof(sr_pixmap_create_args_t),
    offsetof(sr_pixmap_create_args_t, pixel_allocator),
    offsetof(sr_pixmap_create_args_t, mipmapped),
    sizeof(sr_draw_outline_args_t),
    offsetof(sr_draw_outline_args_t, color),
    offsetof(sr_draw_outline_args_t, thickness),
    sizeof(sr_draw_sprite_args_t),
    offsetof(sr_draw_sprite_args_t, frame),
    offsetof(sr_draw_sprite_args_t, w),
    offsetof(sr_draw_sprite_args_t, h),
    offsetof(sr_draw_sprite_args_t, flags),
    offsetof(sr_draw_sprite_args_t, color),
    sizeof(sr_display_t),
    offsetof(sr_display_t, data),
    offsetof(sr_display_t, backbuffer),
    offsetof(sr_display_t, rotation),
    offsetof(sr_display_t, band_rows),
    offsetof(sr_display_t, allocator),
    offsetof(sr_display_t, pixel_allocator),
    offsetof(sr_display_t, destroy),
    offsetof(sr_display_t, send),
    offsetof(sr_display_t, wait),
    offsetof(sr_display_t, run),
    offsetof(sr_display_t, run_threads),
    offsetof(sr_display_t, bands[0]),
    offsetof(sr_display_t, bands[1]),
    offsetof(sr_display_t, next_band),
    offsetof(sr_display_t, pixel_capacity),
    offsetof(sr_display_t, redraw),
    offsetof(sr_display_t, recorder),
    offsetof(sr_display_t, deferred),
    offsetof(sr_display_t, presents),
    offsetof(sr_display_t, serial),
    offsetof(sr_display_t, changed_first_row),
    offsetof(sr_display_t, changed_last_row),
    offsetof(sr_display_t, tentative_draw),
    offsetof(sr_display_t, tentative_draws_in_band),
    offsetof(sr_display_t, all_changed_frames),
    sizeof(sr_3d_z_buffer_t),
    offsetof(sr_3d_z_buffer_t, depth),
    offsetof(sr_3d_z_buffer_t, cleared),
    offsetof(sr_3d_z_buffer_t, width),
    offsetof(sr_3d_z_buffer_t, height),
    offsetof(sr_3d_z_buffer_t, segment_shift),
    offsetof(sr_3d_z_buffer_t, allocator),
    offsetof(sr_3d_z_buffer_t, target),
    offsetof(sr_3d_z_buffer_t, source),
    offsetof(sr_3d_z_buffer_t, version),
    offsetof(sr_3d_z_buffer_t, far_rows),
    offsetof(sr_3d_z_buffer_t, source_covered),
    offsetof(sr_3d_z_buffer_t, serial),
    offsetof(sr_3d_z_buffer_t, recording),
    offsetof(sr_3d_z_buffer_t, recording_presents),
    sizeof(sr_3d_clear_args_t),
    offsetof(sr_3d_clear_args_t, color),
    offsetof(sr_3d_clear_args_t, image),
    offsetof(sr_3d_clear_args_t, depth),
    offsetof(sr_3d_clear_args_t, z_buffer_only),
    sizeof(sr_3d_draw_mesh_args_t),
    offsetof(sr_3d_draw_mesh_args_t, model),
    offsetof(sr_3d_draw_mesh_args_t, run),
    offsetof(sr_3d_draw_mesh_args_t, material),
    offsetof(sr_3d_draw_mesh_args_t, materials),
    offsetof(sr_3d_draw_mesh_args_t, fog),
    offsetof(sr_3d_draw_mesh_args_t, fade),
    offsetof(sr_3d_draw_mesh_args_t, submeshes),
    sizeof(sr_3d_draw_sprites_args_t),
    offsetof(sr_3d_draw_sprites_args_t, count),
    offsetof(sr_3d_draw_sprites_args_t, run),
    offsetof(sr_3d_draw_sprites_args_t, fog),
    sizeof(sr_3d_particles_t),
    offsetof(sr_3d_particles_t, emitter),
    offsetof(sr_3d_particles_t, transform),
    offsetof(sr_3d_particles_t, sprites),
    offsetof(sr_3d_particles_t, count),
    offsetof(sr_3d_particles_t, capacity),
    offsetof(sr_3d_particles_t, motions),
    offsetof(sr_3d_particles_t, births),
    offsetof(sr_3d_particles_t, random),
    offsetof(sr_3d_particles_t, remainders),
    offsetof(sr_3d_particles_t, allocator),
    sizeof(sr_3d_prepare_meshes_args_t),
    offsetof(sr_3d_prepare_meshes_args_t, count),
    offsetof(sr_3d_prepare_meshes_args_t, run),
    sizeof(sr_3d_prepare_sprites_args_t),
    offsetof(sr_3d_prepare_sprites_args_t, count),
    offsetof(sr_3d_prepare_sprites_args_t, fog),
    sizeof(sr_3d_draw_triangle_list_args_t),
    offsetof(sr_3d_draw_triangle_list_args_t, backbuffer),
    offsetof(sr_3d_draw_triangle_list_args_t, run),
    sizeof(sr_3d_world_animator_t),
    offsetof(sr_3d_world_animator_t, animator),
    offsetof(sr_3d_world_animator_t, animation),
    offsetof(sr_3d_world_animator_t, next),
    offsetof(sr_3d_world_animator_t, group),
    offsetof(sr_3d_world_animator_t, first_posed_skin),
    sizeof(sr_3d_world_node_t),
    offsetof(sr_3d_world_node_t, pose),
    offsetof(sr_3d_world_node_t, id),
    offsetof(sr_3d_world_node_t, run),
    offsetof(sr_3d_world_node_t, generation),
    offsetof(sr_3d_world_node_t, scope),
    offsetof(sr_3d_world_node_t, object),
    offsetof(sr_3d_world_node_t, placement),
    offsetof(sr_3d_world_node_t, fade),
    offsetof(sr_3d_world_node_t, visible),
    offsetof(sr_3d_world_node_t, pickable),
    offsetof(sr_3d_world_node_t, kind),
    offsetof(sr_3d_world_node_t, bone),
    offsetof(sr_3d_world_node_t, drawn_alpha),
    offsetof(sr_3d_world_node_t, placed),
    offsetof(sr_3d_world_node_t, moved),
    offsetof(sr_3d_world_node_t, parent),
    offsetof(sr_3d_world_node_t, first_child),
    offsetof(sr_3d_world_node_t, next_sibling),
    offsetof(sr_3d_world_node_t, placed_from),
    offsetof(sr_3d_world_node_t, world),
    offsetof(sr_3d_world_node_t, drawn_depth),
    offsetof(sr_3d_world_node_t, next_drawn),
    offsetof(sr_3d_world_node_t, drawn_rank),
    offsetof(sr_3d_world_node_t, drawn_unsorted),
    offsetof(sr_3d_world_node_t, animator),
    offsetof(sr_3d_world_node_t, frame),
    offsetof(sr_3d_world_node_t, first_copy),
    offsetof(sr_3d_world_node_t, run_count),
    offsetof(sr_3d_world_node_t, run_live),
    offsetof(sr_3d_world_node_t, next_posed_skin),
    offsetof(sr_3d_world_node_t, held_frame),
    sizeof(sr_3d_world_pool_t),
    offsetof(sr_3d_world_pool_t, chunks),
    offsetof(sr_3d_world_pool_t, chunks_count),
    offsetof(sr_3d_world_pool_t, chunks_capacity),
    offsetof(sr_3d_world_pool_t, chunk_size),
    sizeof(sr_3d_world_t),
    offsetof(sr_3d_world_t, camera),
    offsetof(sr_3d_world_t, fog),
    offsetof(sr_3d_world_t, background_image),
    offsetof(sr_3d_world_t, background_color),
    offsetof(sr_3d_world_t, clear),
    offsetof(sr_3d_world_t, root),
    offsetof(sr_3d_world_t, drawn_camera),
    offsetof(sr_3d_world_t, drawn_scope),
    offsetof(sr_3d_world_t, allocator),
    offsetof(sr_3d_world_t, nodes),
    offsetof(sr_3d_world_t, animators),
    offsetof(sr_3d_world_t, copies),
    offsetof(sr_3d_world_t, particles),
    offsetof(sr_3d_world_t, particles_started),
    offsetof(sr_3d_world_t, free_run),
    offsetof(sr_3d_world_t, first_light),
    sizeof(sr_3d_world_node_reparent_args_t),
    offsetof(sr_3d_world_node_reparent_args_t, parent),
    offsetof(sr_3d_world_node_reparent_args_t, in_place),
    sizeof(sr_3d_world_node_reparent_to_bone_args_t),
    offsetof(sr_3d_world_node_reparent_to_bone_args_t, bone),
    offsetof(sr_3d_world_node_reparent_to_bone_args_t, in_place),
    sizeof(sr_3d_world_draw_args_t),
    offsetof(sr_3d_world_draw_args_t, z_buffer),
    offsetof(sr_3d_world_draw_args_t, camera),
    offsetof(sr_3d_world_draw_args_t, run),
    sizeof(sr_assets_error_t),
    offsetof(sr_assets_error_t, kind),
    offsetof(sr_assets_error_t, reason),
    offsetof(sr_assets_error_t, value),
    offsetof(sr_assets_error_t, type),
    offsetof(sr_assets_error_t, index),
    offsetof(sr_assets_error_t, id),
    offsetof(sr_assets_error_t, name),
    offsetof(sr_assets_error_t, part),
    offsetof(sr_assets_error_t, part_index),
    sizeof(sr_assets_load_args_t),
    offsetof(sr_assets_load_args_t, allocator),
    offsetof(sr_assets_load_args_t, error),
    sizeof(sr_assets_entry_t),
    offsetof(sr_assets_entry_t, type),
    offsetof(sr_assets_entry_t, name),
    offsetof(sr_assets_entry_t, asset),
    sizeof(sr_assets_write_args_t),
    offsetof(sr_assets_write_args_t, names),
    offsetof(sr_assets_write_args_t, extra_names),
    offsetof(sr_assets_write_args_t, extra_names_count),
};

const sr_unity_library_t* sr_unity_library(void)
{
#if defined(SR_PIXEL_RGB565)
    static const sr_unity_library_t library = { 0x6649ef59u, sizeof(functions) / sizeof(*functions), functions,
#else
    static const sr_unity_library_t library = { 0xe09a5df4u, sizeof(functions) / sizeof(*functions), functions,
#endif
        sizeof(layouts) / sizeof(*layouts), layouts };
    return &library;
}
