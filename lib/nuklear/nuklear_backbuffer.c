#include "math.h"
#include "nuklear_backbuffer.h"

//#define NK_INV_SQRT maths_reciprocal_sqrt_float
//inline float maths_reciprocal_sqrt_float(float n)
//{
//    return FIXED_TO_FLOAT(maths_reciprocal_sqrt(FLOAT_TO_FIXED(n)));
//}

#define NK_SIN maths_trig_float_sin
inline float maths_trig_float_sin(float a)
{
    fixed_t sina;
    fixed_t cosa;
    maths_trig(FLOAT_TO_FIXED(a), &sina, &cosa);
    return FIXED_TO_FLOAT(sina);
}

#define NK_COS maths_trig_float_cos
inline float maths_trig_float_cos(float a)
{
    fixed_t sina;
    fixed_t cosa;
    maths_trig(FLOAT_TO_FIXED(a), &sina, &cosa);
    return FIXED_TO_FLOAT(cosa);
}

static inline pixel_t nk_color_to_pixel(const struct nk_color* c)
{
    return pack_pixel(c->r, c->g, c->b);
}

static inline pixel_argb_t nk_color_to_pixel_argb(const struct nk_color* c)
{
    pixel_argb_t r = c->r;
    pixel_argb_t g = c->g;
    pixel_argb_t b = c->b;
    pixel_argb_t a = c->a;
    return (a << 24) | (r << 16) | (g << 8) | (b << 0);
}

NK_API void nk_backbuffer_render(struct nk_context* context, backbuffer_t* backbuffer)
{
    const struct nk_command* cmd;

    nk_foreach(cmd, context)
    {
        switch (cmd->type)
        {
        case NK_COMMAND_NOP:
            break;
        case NK_COMMAND_SCISSOR: {
            const struct nk_command_scissor* s =(const struct nk_command_scissor*)cmd;
            backbuffer_scissor(backbuffer, s->x, s->y, s->w, s->h);
            break; }
        case NK_COMMAND_LINE: {
            const struct nk_command_line* l = (const struct nk_command_line *)cmd;
            backbuffer_draw_line(backbuffer, l->begin.x, l->begin.y, l->end.x, l->end.y, nk_color_to_pixel(&l->color));
            break; }
        case NK_COMMAND_RECT: {
            const struct nk_command_rect* r = (const struct nk_command_rect *)cmd;
            if (r->rounding == 0)
            {
                backbuffer_draw_rect(backbuffer, r->x, r->y, r->w, r->h, nk_color_to_pixel(&r->color));
            }
            else
            {
                backbuffer_draw_rect_rounded(backbuffer, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
            }
            break; }
        case NK_COMMAND_RECT_FILLED: {
            const struct nk_command_rect_filled* r = (const struct nk_command_rect_filled *)cmd;
            if (r->rounding == 0)
            {
                backbuffer_fill_rect(backbuffer, r->x, r->y, r->w, r->h, nk_color_to_pixel(&r->color));
            }
            else
            {
                backbuffer_fill_rect_rounded(backbuffer, r->x, r->y, r->w, r->h, r->rounding, nk_color_to_pixel(&r->color));
            }
            break; }
        case NK_COMMAND_RECT_MULTI_COLOR: {
            const struct nk_command_rect_multi_color* r = (const struct nk_command_rect_multi_color *)cmd;
            pixel_argb_t tl = nk_color_to_pixel_argb(&r->left);
            pixel_argb_t tr = nk_color_to_pixel_argb(&r->top);
            pixel_argb_t bl = nk_color_to_pixel_argb(&r->bottom);
            pixel_argb_t br = nk_color_to_pixel_argb(&r->right);
            backbuffer_fill_rect_multi_color(backbuffer, r->x, r->y, r->w, r->h, tl, tr, bl, br);
            break; }
        case NK_COMMAND_CIRCLE: {
            const struct nk_command_circle* c = (const struct nk_command_circle *)cmd;
            backbuffer_draw_circle(backbuffer, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_CIRCLE_FILLED: {
            const struct nk_command_circle_filled* c = (const struct nk_command_circle_filled *)cmd;
            backbuffer_fill_circle(backbuffer, c->x, c->y, c->w, c->h, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_TRIANGLE: {
            const struct nk_command_triangle* t = (const struct nk_command_triangle*)cmd;
            backbuffer_draw_triangle(backbuffer, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            break; }
        case NK_COMMAND_TRIANGLE_FILLED: {
            const struct nk_command_triangle_filled* t = (const struct nk_command_triangle_filled *)cmd;
            backbuffer_fill_triangle(backbuffer, t->a.x, t->a.y, t->b.x, t->b.y, t->c.x, t->c.y, nk_color_to_pixel(&t->color));
            break; }
        case NK_COMMAND_POLYGON: {
            const struct nk_command_polygon* p = (const struct nk_command_polygon*)cmd;
            backbuffer_draw_polygon(backbuffer, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            break; }
        case NK_COMMAND_POLYGON_FILLED: {
            const struct nk_command_polygon_filled* p = (const struct nk_command_polygon_filled *)cmd;
            backbuffer_fill_polygon(backbuffer, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            break; }
        case NK_COMMAND_POLYLINE: {
            const struct nk_command_polyline* p = (const struct nk_command_polyline *)cmd;
            backbuffer_draw_polyline(backbuffer, &p->points[0].x, p->point_count * 2, nk_color_to_pixel(&p->color));
            break; }
        case NK_COMMAND_TEXT: {
            const struct nk_command_text* t = (const struct nk_command_text*)cmd;
            const font_t* const f = (const font_t* const)t->font->userdata.ptr;
            backbuffer_draw_text(backbuffer, t->length, t->string, t->x, t->y + f->baseline, 0, 0, f, nk_color_to_pixel(&t->foreground));
            break; }
        case NK_COMMAND_ARC: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            fixed_t a_min = FIXED_MUL(FLOAT_TO_FIXED(a->a[0]), FIXED_TO_DEG);
            fixed_t a_max = FIXED_MUL(FLOAT_TO_FIXED(a->a[1]), FIXED_TO_DEG);
            backbuffer_draw_arc(backbuffer, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            break; }
        case NK_COMMAND_ARC_FILLED: {
            const struct nk_command_arc* a = (const struct nk_command_arc *)cmd;
            fixed_t a_min = FIXED_MUL(FLOAT_TO_FIXED(a->a[0]), FIXED_TO_DEG);
            fixed_t a_max = FIXED_MUL(FLOAT_TO_FIXED(a->a[1]), FIXED_TO_DEG);
            backbuffer_fill_arc(backbuffer, a->cx, a->cy, a->r, a_min, a_max, nk_color_to_pixel(&a->color));
            break; }
        case NK_COMMAND_CURVE: {
            const struct nk_command_curve* c = (const struct nk_command_curve *)cmd;
            backbuffer_draw_curve(backbuffer, c->begin.x, c->begin.y, c->ctrl[0].x, c->ctrl[0].y, c->ctrl[1].x, c->ctrl[1].y, c->end.x, c->end.y, nk_color_to_pixel(&c->color));
            break; }
        case NK_COMMAND_IMAGE: {
            const struct nk_command_image* i = (const struct nk_command_image *)cmd;
            backbuffer_t* image = (backbuffer_t*)i->img.handle.ptr;
            backbuffer_scissor(image, i->img.region[0], i->img.region[1], i->img.region[2], i->img.region[3]);
            backbuffer_draw_backbuffer(backbuffer, i->x, i->y, i->w, i->h, image, nk_color_to_pixel(&i->col));
            break; }
        default:
            break;
        }
    }
    
    nk_clear(context);
}

static float nk_text_width(nk_handle font_handle, float height, const char* text, int len)
{
    int16_t x;
    int16_t y;
    uint16_t w;
    uint16_t h;
    font_text_bounds((const font_t* const)font_handle.ptr, len, text, &x, &y, &w, &h);
    return w;
}

NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const font_t* const font)
{
    user_font->userdata.ptr = (void*)font;
    user_font->height = font->y_advance;
    user_font->width = &nk_text_width;
}

#define NK_IMPLEMENTATION
#include "nuklear.h"
