#include "nuklear_backbuffer.h"

#define NK_INV_SQRT maths_reciprocal_sqrt_float
static inline float maths_reciprocal_sqrt_float(float n)
{
    return SR_FIXED_TO_FLOAT(sr_maths_reciprocal_sqrt(SR_FLOAT_TO_FIXED(n)));
}

/* Nuklear works in radians, of any sign and size; sr_maths_trig takes degrees in [0, 360). */
static inline sr_fixed_t maths_radians_to_degrees(float a)
{
    sr_fixed_t degrees = SR_FLOAT_TO_FIXED(a * (180.0f / 3.1415926535f)) % SR_FIXED_360;
    if (degrees < 0) { degrees += SR_FIXED_360; }
    return degrees;
}

#define NK_SIN maths_trig_float_sin
static inline float maths_trig_float_sin(float a)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(maths_radians_to_degrees(a), &sina, &cosa);
    return SR_FIXED_TO_FLOAT(sina);
}

#define NK_COS maths_trig_float_cos
static inline float maths_trig_float_cos(float a)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(maths_radians_to_degrees(a), &sina, &cosa);
    return SR_FIXED_TO_FLOAT(cosa);
}

static inline sr_pixel_t nk_color_to_pixel(const struct nk_color* c)
{
    return sr_pack_pixel(c->r, c->g, c->b);
}

NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer)
{
    const struct nk_command* cmd;

    /* Nuklear's scissor commands are applied within the scissor the caller had set,
     * which is put back once the frame is drawn. */
    const int32_t scissor_x0 = backbuffer->scissor_x0;
    const int32_t scissor_y0 = backbuffer->scissor_y0;
    const int32_t scissor_x1 = backbuffer->scissor_x1;
    const int32_t scissor_y1 = backbuffer->scissor_y1;

    nk_foreach(cmd, context)
    {
        switch (cmd->type)
        {
        case NK_COMMAND_NOP:
            break;
        case NK_COMMAND_SCISSOR: {
            const struct nk_command_scissor* s =(const struct nk_command_scissor*)cmd;
            /* Intersect with the caller's scissor (inclusive edges). */
            int32_t x0 = s->x;
            int32_t y0 = s->y;
            int32_t x1 = x0 + s->w - 1;
            int32_t y1 = y0 + s->h - 1;
            if (x0 < scissor_x0) { x0 = scissor_x0; }
            if (y0 < scissor_y0) { y0 = scissor_y0; }
            if (x1 > scissor_x1) { x1 = scissor_x1; }
            if (y1 > scissor_y1) { y1 = scissor_y1; }
            if (x0 > x1 || y0 > y1)
            {
                sr_scissor(backbuffer, 0, 0, 0, 0);
            }
            else
            {
                sr_scissor(backbuffer, (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1));
            }
            break; }
        case NK_COMMAND_LINE: {
            const struct nk_command_line* l = (const struct nk_command_line *)cmd;
            sr_draw_line(backbuffer, SR_CLIP_CHECKED_NONE, l->begin.x, l->begin.y, l->end.x, l->end.y, nk_color_to_pixel(&l->color));
            break; }
        case NK_COMMAND_RECT: {
            const struct nk_command_rect* r = (const struct nk_command_rect *)cmd;
            if (r->rounding == 0)
            {
                sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, nk_color_to_pixel(&r->color));
            }
            else
            {
                sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
            }
            break; }
        case NK_COMMAND_RECT_FILLED: {
            const struct nk_command_rect_filled* r = (const struct nk_command_rect_filled *)cmd;
            if (r->rounding == 0)
            {
                sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, nk_color_to_pixel(&r->color));
            }
            else
            {
                sr_fill_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
            }
            break; }
        case NK_COMMAND_RECT_MULTI_COLOR: {
            const struct nk_command_rect_multi_color* r = (const struct nk_command_rect_multi_color *)cmd;
            sr_pixel_argb_t tl = sr_pack_pixel_argb(r->left.r, r->left.g, r->left.b, r->left.a);
            sr_pixel_argb_t tr = sr_pack_pixel_argb(r->top.r, r->top.g, r->top.b, r->top.a);
            sr_pixel_argb_t bl = sr_pack_pixel_argb(r->bottom.r, r->bottom.g, r->bottom.b, r->bottom.a);
            sr_pixel_argb_t br = sr_pack_pixel_argb(r->right.r, r->right.g, r->right.b, r->right.a);
            sr_fill_rect_multi_color(backbuffer, SR_CLIP_CHECKED_NONE, r->x, r->y, r->w, r->h, tl, tr, bl, br);
            break; }
        case NK_COMMAND_CIRCLE: {
            const struct nk_command_circle* c = (const struct nk_command_circle *)cmd;
            sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_CIRCLE_FILLED: {
            const struct nk_command_circle_filled* c = (const struct nk_command_circle_filled *)cmd;
            sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_TRIANGLE: {
            const struct nk_command_triangle* t = (const struct nk_command_triangle*)cmd;
            sr_draw_triangle(backbuffer, SR_CLIP_CHECKED_NONE, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            break; }
        case NK_COMMAND_TRIANGLE_FILLED: {
            const struct nk_command_triangle_filled* t = (const struct nk_command_triangle_filled *)cmd;
            sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            break; }
        case NK_COMMAND_POLYGON: {
            const struct nk_command_polygon* p = (const struct nk_command_polygon*)cmd;
            sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            break; }
        case NK_COMMAND_POLYGON_FILLED: {
            const struct nk_command_polygon_filled* p = (const struct nk_command_polygon_filled *)cmd;
            if (p->point_count <= SR_MAX_POLY_CORNERS)
            {
                sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            else
            {
                /* More points than sr_fill_polygon takes: the outline is the best that can be done. */
                sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            }
            break; }
        case NK_COMMAND_POLYLINE: {
            const struct nk_command_polyline* p = (const struct nk_command_polyline *)cmd;
            sr_draw_polyline(backbuffer, SR_CLIP_CHECKED_NONE, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            break; }
        case NK_COMMAND_TEXT: {
            const struct nk_command_text* t = (const struct nk_command_text*)cmd;
            const sr_font_t* const f = (const sr_font_t* const)t->font->userdata.ptr;
            sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, t->length, t->string, t->x, t->y + f->baseline, t->w, 0, f, nk_color_to_pixel(&t->foreground));
            break; }
        case NK_COMMAND_ARC: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            sr_fixed_t a_min = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[0]), SR_FIXED_TO_DEG);
            sr_fixed_t a_max = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[1]), SR_FIXED_TO_DEG);
            sr_draw_arc_closed(backbuffer, SR_CLIP_CHECKED_NONE, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            break; }
        case NK_COMMAND_ARC_FILLED: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            sr_fixed_t a_min = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[0]), SR_FIXED_TO_DEG);
            sr_fixed_t a_max = SR_FIXED_MUL(SR_FLOAT_TO_FIXED(a->a[1]), SR_FIXED_TO_DEG);
            sr_fill_arc(backbuffer, SR_CLIP_CHECKED_NONE, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            break; }
        case NK_COMMAND_CURVE: {
            const struct nk_command_curve* c = (const struct nk_command_curve *)cmd;
            sr_draw_curve(backbuffer, SR_CLIP_CHECKED_NONE, c->begin.x, c->begin.y, c->ctrl[0].x, c->ctrl[0].y, c->ctrl[1].x, c->ctrl[1].y, c->end.x, c->end.y, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_IMAGE: {
            const struct nk_command_image* i = (const struct nk_command_image *)cmd;
            sr_backbuffer_t* image = (sr_backbuffer_t*)i->img.handle.ptr;
            if (nk_image_is_subimage(&i->img))
            {
                /* Draw just the region, leaving the image's own scissor as it was. */
                const int32_t image_x0 = image->scissor_x0;
                const int32_t image_y0 = image->scissor_y0;
                const int32_t image_x1 = image->scissor_x1;
                const int32_t image_y1 = image->scissor_y1;
                sr_scissor(image, i->img.region[0], i->img.region[1], i->img.region[2], i->img.region[3]);
                sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, i->x, i->y, i->w, i->h, image, nk_color_to_pixel(&i->col));
                image->scissor_x0 = image_x0;
                image->scissor_y0 = image_y0;
                image->scissor_x1 = image_x1;
                image->scissor_y1 = image_y1;
            }
            else
            {
                /* No region (it is all zero): the image as it is, i.e. its current scissor. */
                sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, i->x, i->y, i->w, i->h, image, nk_color_to_pixel(&i->col));
            }
            break; }
        default:
            break;
        }
    }

    backbuffer->scissor_x0 = scissor_x0;
    backbuffer->scissor_y0 = scissor_y0;
    backbuffer->scissor_x1 = scissor_x1;
    backbuffer->scissor_y1 = scissor_y1;

    nk_clear(context);
}

static float nk_text_width(nk_handle font_handle, float height, const char* text, int len)
{
    int16_t w, h;
    sr_font_text_size((const sr_font_t* const)font_handle.ptr, len, text, &w, &h);
    return w;
}

NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const sr_font_t* const font)
{
    user_font->userdata.ptr = (void*)font;
    user_font->height = font->y_advance;
    user_font->width = &nk_text_width;
}

#define NK_IMPLEMENTATION
#include "nuklear.h"

NK_API const struct nk_color* nk_backbuffer_default_color_style(void)
{
    return nk_default_color_style;
}
