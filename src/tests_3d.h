#include <stdint.h>
#include <assert.h>
#include <string.h>

#include "sr_backbuffer.h"
// #include "fonts/proggy_clean_8pt_7b.h"

#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

typedef struct
{
    sr_fixed_t m00;
//    sr_fixed_t m01; //< 0
//    sr_fixed_t m02; //< 0
//    sr_fixed_t m03; //< 0
//    sr_fixed_t m10; //< 0
    sr_fixed_t m11;
//    sr_fixed_t m12; //< 0
//    sr_fixed_t m13; //< 0
//    sr_fixed_t m20; //< 0
//    sr_fixed_t m21; //< 0
    sr_fixed_t m22;
//    sr_fixed_t m23; //< -1
//    sr_fixed_t m30; //< 0
//    sr_fixed_t m31; //< 0
    sr_fixed_t m32;
//    sr_fixed_t m33; //< 0
} perspective_projection_matrix_t;

typedef struct
{
    perspective_projection_matrix_t m;
    sr_fixed_t eye[3];
    sr_fixed_t half_width;
    sr_fixed_t half_height;
} viewport_t;

typedef struct
{
    sr_fixed_t direction[3];
    uint32_t ambient;
    uint32_t diffuse;
} light_t;

static void interpolate_line_XYZRGB(sr_backbuffer_t* backbuffer, sr_fixed_t x0, sr_fixed_t y0, sr_fixed_t x1, sr_interpolator_fixed_t* i, void* data)
{
    uint16_t x = SR_FIXED_TO_INT32(x0);
    uint16_t y = SR_FIXED_TO_INT32(y0);

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y;
    buffer += sizeof(sr_pixel_t) * x;

    sr_backbuffer_t* zbuffer_pixmap = (sr_backbuffer_t*)data;
    sr_pixel_t* zbuffer = (sr_pixel_t*)zbuffer_pixmap->buffer;
    zbuffer += zbuffer_pixmap->width * y;
    zbuffer += x;

    sr_fixed_t* v = i->v;

    for (uint16_t x_last = SR_FIXED_TO_INT32(x1); x < x_last; ++x, buffer += sizeof(sr_pixel_t), ++zbuffer, sr_interpolator_step4(i))
    {
        uint16_t z = v[0] >> 15;
        if (z <= *zbuffer)
        {
            *zbuffer = z;
            *(sr_pixel_t*)buffer = sr_pack_pixel_fixed(v[1], v[2], v[3]);
        }
    }
}

static void perspective_projection_matrix_create(perspective_projection_matrix_t* m, sr_fixed_t fovy, sr_fixed_t aspect, sr_fixed_t near, sr_fixed_t far)
{
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(fovy >> 1, &sina, &cosa);
    sr_fixed_t tana = SR_FIXED_DIV(sina, cosa);

    sr_fixed_t h = tana;
    sr_fixed_t w = SR_FIXED_MUL(aspect, h);
    sr_fixed_t d  = far - near;
    
    assert(h != 0);
    assert(w != 0);
    assert(d != 0);

    // Perspective projection 4x4 matrices are special; we only need 4 elements
    m->m00 = SR_FIXED_DIV(near << 1, w);
    m->m11 = SR_FIXED_DIV(near << 1, h);
    m->m22 = SR_FIXED_DIV(-(far + near), d);
    m->m32 = SR_FIXED_DIV(-SR_FIXED_MUL(near, far) << 1, d);
}

static inline void viewport_project_point(sr_fixed_t* r, const viewport_t* viewport, const sr_fixed_t* p)
{
    sr_fixed_t px = *p++;
    sr_fixed_t py = *p++;
    sr_fixed_t pz = *p;
    sr_fixed_t rx = SR_FIXED_MUL(viewport->m.m00, px);
    sr_fixed_t ry = SR_FIXED_MUL(viewport->m.m11, py);
    sr_fixed_t rz = SR_FIXED_MUL(viewport->m.m22, pz) + viewport->m.m32;
//    sr_fixed_t rw = SR_FIXED_MUL(viewport->m.m23, pz); //< m23 is -1
    sr_fixed_t rw = -pz;
    // Perspective divide
    assert(rw != 0);
    rw = SR_FIXED_DIV(SR_FIXED_1, rw);
    rx = SR_FIXED_MUL(rx, rw);
    ry = SR_FIXED_MUL(ry, rw);
    rz = SR_FIXED_MUL(rz, rw);
    // NDC->viewport
    *r++ = SR_FIXED_MUL(rx, viewport->half_width) + viewport->half_width;
    *r++ = SR_FIXED_MUL(ry, viewport->half_height) + viewport->half_height;
    *r   = rz;
}

static inline void rotate_x(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = x;
    *d++ = SR_FIXED_MUL(y, cosa) - SR_FIXED_MUL(z, sina);
    *d   = SR_FIXED_MUL(y, sina) + SR_FIXED_MUL(z, cosa);
}

static inline void rotate_y(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = SR_FIXED_MUL(x, cosa) - SR_FIXED_MUL(z, sina);
    *d++ = y;
    *d   = SR_FIXED_MUL(x, sina) + SR_FIXED_MUL(z, cosa);
}

static inline void rotate_z(sr_fixed_t *d, const sr_fixed_t *s, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t x = *s++;
    sr_fixed_t y = *s++;
    sr_fixed_t z = *s;
    *d++ = SR_FIXED_MUL(x, cosa) + SR_FIXED_MUL(y, sina);
    *d++ = SR_FIXED_MUL(x, -sina) + SR_FIXED_MUL(y, cosa);
    *d   = z;
}

static inline void shade(sr_fixed_t *d, const light_t* light, const sr_fixed_t* N)
{
    const uint32_t ambient = light->ambient;
    const uint32_t diffuse = light->diffuse;

    const sr_fixed_t* L = light->direction;
    sr_fixed_t NdotL = SR_FIXED_DOT3(N, L);
    if (NdotL < 0) NdotL = 0;

    sr_fixed_t R = SR_INT32_TO_FIXED((ambient >> 0) & 0xff) + NdotL * ((diffuse >> 0) & 0xff);
    sr_fixed_t G = SR_INT32_TO_FIXED((ambient >> 8) & 0xff) + NdotL * ((diffuse >> 8) & 0xff);
    sr_fixed_t B = SR_INT32_TO_FIXED((ambient >> 16) & 0xff) + NdotL * ((diffuse >> 16) & 0xff);
    *d++ = R > SR_FIXED_255 ? SR_FIXED_255 : R;
    *d++ = G > SR_FIXED_255 ? SR_FIXED_255 : G;
    *d   = B > SR_FIXED_255 ? SR_FIXED_255 : B;
}

static void render_unit_cube(sr_backbuffer_t* backbuffer, sr_backbuffer_t* zbuffer, const viewport_t* viewport, const light_t* light, sr_fixed_t sina, sr_fixed_t cosa)
{
    static const sr_fixed_t VERTICES[8][3] = {
        { -SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1 },
        { -SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1 },
        {  SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1 },
        {  SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1 },
        { -SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1 },
        { -SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1 },
        {  SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1 },
        {  SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1 }
    };
    static const sr_fixed_t NORMALS[6][3] = {
        {  0,  0, -SR_FIXED_1 },
        {  0,  0,  SR_FIXED_1 },
        {  0, -SR_FIXED_1,  0 },
        {  0,  SR_FIXED_1,  0 },
        { -SR_FIXED_1,  0,  0 },
        {  SR_FIXED_1,  0,  0 },
    };
    static const uint8_t FACES[6][4] = {
        { 1, 2, 0, 3 },
        { 6, 5, 7, 4 },
        { 3, 7, 0, 4 },
        { 1, 5, 2, 6 },
        { 5, 1, 4, 0 },
        { 2, 6, 3, 7 },
    };

    sr_fixed_t vertices_transformed[8][6];
    sr_fixed_t vertices_projected[8][6];
    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        rotate_y(vertices_transformed[i], VERTICES[i], sina, cosa);
        vertices_transformed[i][0] -= viewport->eye[0];
        vertices_transformed[i][1] -= viewport->eye[1];
        vertices_transformed[i][2] -= viewport->eye[2];
        viewport_project_point(vertices_projected[i], viewport, vertices_transformed[i]);
    }

    sr_fixed_t normals_transformed[6][3];
    for (int i = 0; i < sizeof(NORMALS) / sizeof(NORMALS[0]); ++i)
    {
        rotate_y(normals_transformed[i], NORMALS[i], sina, cosa);
    }

    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const uint8_t* I = FACES[i];
        const sr_fixed_t* N = normals_transformed[i];
        const sr_fixed_t* V0 = vertices_transformed[I[0]];

        // Backface culling
        sr_fixed_t NdotV = SR_FIXED_DOT3(N, V0);
        if (NdotV >= 0) continue;

        // Shading
        sr_fixed_t* v0 = vertices_projected[I[0]];
        sr_fixed_t* v1 = vertices_projected[I[1]];
        sr_fixed_t* v2 = vertices_projected[I[2]];
        sr_fixed_t* v3 = vertices_projected[I[3]];
        shade(&v0[3], light, N);
        // Flat shading; copy color data to all vertices
        v1[3] = v2[3] = v3[3] = v0[3];
        v1[4] = v2[4] = v3[4] = v0[4];
        v1[5] = v2[5] = v3[5] = v0[5];

        // Draw the quad.
        sr_interpolate_triangle(backbuffer, 6, v0, v1, v2, &interpolate_line_XYZRGB, zbuffer);
        sr_interpolate_triangle(backbuffer, 6, v2, v1, v3, &interpolate_line_XYZRGB, zbuffer);
    }

    #if 0
    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const sr_fixed_t* N = normals_transformed[i];
        const uint8_t* I = FACES[i];

        sr_fixed_t* V1 = vertices_transformed[I[1]];
        sr_fixed_t NdotV = SR_FIXED_DOT3(N, V1);
        if (NdotV >= 0) continue; // Backface culling

        sr_fixed_t* V2 = vertices_transformed[I[2]];
        sr_fixed_t N0[3] = { (V1[0] + V2[0]) / 2, (V1[1] + V2[1]) / 2, (V1[2] + V2[2]) / 2 };
        sr_fixed_t N1[3] = { N0[0] + N[0], N0[1] + N[1], N0[2] + N[2] };
        viewport_project_point(N0, viewport, N0);
        viewport_project_point(N1, viewport, N1);

        int16_t x0 = SR_FIXED_TO_INT32(N0[0]);
        int16_t y0 = SR_FIXED_TO_INT32(N0[1]);
        sr_fill_rect(backbuffer, x0 - 1, y0 - 1, 3, 3, SR_PIXEL_RED);
        char s = '0' + i;
        sr_draw_text(backbuffer, 1, &s, x0 + 2, y0 + 2 + proggy_clean_8pt_7b.baseline, 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_RED);
        
        int16_t x1 = SR_FIXED_TO_INT32(N1[0]);
        int16_t y1 = SR_FIXED_TO_INT32(N1[1]);
        sr_fill_rect(backbuffer, x1 - 1, y1 - 1, 3, 3, SR_PIXEL_YELLOW);
        sr_draw_line(backbuffer, x0, y0, x1, y1, SR_PIXEL_YELLOW);
    }

    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        sr_fixed_t* v = vertices_projected[i];
        int16_t x = SR_FIXED_TO_INT32(v[0]);
        int16_t y = SR_FIXED_TO_INT32(v[1]);
        sr_fill_rect(backbuffer, x - 1, y - 1, 3, 3, SR_PIXEL_WHITE);
        char s = '0' + i;
        sr_draw_text(backbuffer, 1, &s, x + 2, y + 2 + proggy_clean_8pt_7b.baseline, 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_WHITE);
    }
    #endif
}

void test_cube(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa)
{
    static viewport_t viewport;
    static light_t light = {
        { SR_FIXED_1 / 2, -SR_FIXED_1, SR_FIXED_1 },
        0x202020,
        0x7ed579,
    };
    static sr_backbuffer_t* zbuffer = NULL;
    
    // One-off prep
    if (zbuffer == NULL)
    {
        // Create zbuffer; we are leaking it but ¯\_(ツ)_/¯
        zbuffer = sr_pixmap_create(backbuffer->width, backbuffer->height, NULL);
        
        // Prepare the viewport details
        viewport.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
        viewport.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
        perspective_projection_matrix_create(
            &viewport.m,
            SR_INT32_TO_FIXED(60),
            SR_FIXED_DIV(viewport.half_width, viewport.half_height),
            SR_FLOAT_TO_FIXED(0.3f),
            SR_FLOAT_TO_FIXED(3.0f)
        );
        viewport.eye[0] = 0;
        viewport.eye[1] = 0;
        viewport.eye[2] = SR_FIXED_1 * 3;
        
        // Prepare the light
        sr_fixed_t* L = light.direction;
        sr_fixed_t l = sr_maths_reciprocal_sqrt(SR_FIXED_DOT3(L, L));
        L[0] = SR_FIXED_MUL(L[0], l);
        L[1] = SR_FIXED_MUL(L[1], l);
        L[2] = SR_FIXED_MUL(L[2], l);
    }
    
    sr_clear(zbuffer, SR_PIXEL_WHITE);
    
    render_unit_cube(backbuffer, zbuffer, &viewport, &light, sina, cosa);
}
