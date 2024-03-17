#include <stdint.h>
#include <assert.h>
#include <string.h>

#include "sr_backbuffer.h"
// #include "fonts/proggy_clean_8pt_7b.h"

#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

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

typedef struct
{
    sr_fixed_t half_width;
    sr_fixed_t half_height;
    sr_fixed_t fov;
    sr_fixed_t eye_distance;
    sr_fixed_t near;
    sr_fixed_t far;
} viewport_t;

static inline void viewport_project(const viewport_t* viewport, sr_fixed_t* p, const sr_fixed_t* v)
{
    sr_fixed_t x = *v++;
    sr_fixed_t y = *v++;
    sr_fixed_t z = *v;
    sr_fixed_t factor = SR_FIXED_DIV(viewport->fov, viewport->eye_distance + z);
    *p++ = SR_FIXED_MUL(x, factor) + viewport->half_width;
    *p++ = SR_FIXED_MUL(-y, factor) + viewport->half_height;
    *p   = SR_FIXED_DIV(viewport->far - viewport->near, z - viewport->near);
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

static inline void shade(sr_fixed_t *d, sr_fixed_t NdotL, uint32_t ambient, uint32_t diffuse)
{
    assert(NdotL >= 0);
    sr_fixed_t R = SR_INT32_TO_FIXED((ambient >> 0) & 0xff) + NdotL * ((diffuse >> 0) & 0xff);
    sr_fixed_t G = SR_INT32_TO_FIXED((ambient >> 8) & 0xff) + NdotL * ((diffuse >> 8) & 0xff);
    sr_fixed_t B = SR_INT32_TO_FIXED((ambient >> 16) & 0xff) + NdotL * ((diffuse >> 16) & 0xff);
    *d++ = R > SR_FIXED_255 ? SR_FIXED_255 : R;
    *d++ = G > SR_FIXED_255 ? SR_FIXED_255 : G;
    *d   = B > SR_FIXED_255 ? SR_FIXED_255 : B;
}

void test_cube(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa)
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
        {  SR_FIXED_1,  0,  0 },
        { -SR_FIXED_1,  0,  0 },
        {  0,  SR_FIXED_1,  0 },
        {  0, -SR_FIXED_1,  0 },
        {  0,  0,  SR_FIXED_1 },
        {  0,  0, -SR_FIXED_1 },
    };
    static const uint8_t FACES[6][4] = {
        { 2, 6, 3, 7 },
        { 5, 1, 4, 0 },
        { 1, 5, 2, 6 },
        { 3, 7, 0, 4 },
        { 1, 2, 0, 3 },
        { 6, 5, 7, 4 },
    };

    static const viewport_t VIEWPORT = {
        SR_INT32_TO_FIXED(60),
        SR_INT32_TO_FIXED(60),
        SR_INT32_TO_FIXED(100),
        SR_INT32_TO_FIXED(4),
        -SR_FIXED_1 * 2,
        SR_FIXED_1 * 2,
    };
    static const sr_fixed_t P[3] = { 0, 0, VIEWPORT.eye_distance };

    static const sr_fixed_t L[3] = { 0, 0, SR_FIXED_1 };
    static const uint32_t AMBIENT = 0x101010;
    static const uint32_t DIFFUSE = 0x7ed579;

    static sr_backbuffer_t* zbuffer = NULL;
    if (zbuffer == NULL)
    {
        zbuffer = sr_pixmap_create(SR_FIXED_TO_INT32(VIEWPORT.half_width) * 2, SR_FIXED_TO_INT32(VIEWPORT.half_height) * 2, NULL);
    }
    sr_clear(zbuffer, SR_PIXEL_WHITE);

    sr_fixed_t vertices_transformed[8][6];
    sr_fixed_t vertices_projected[8][6];
    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        const sr_fixed_t* V = VERTICES[i];
        sr_fixed_t* v = vertices_projected[i];
        rotate_y(vertices_transformed[i], V, sina, cosa);
        viewport_project(&VIEWPORT, v, vertices_transformed[i]);
    }

    sr_fixed_t normals_transformed[6][3];
    for (int i = 0; i < sizeof(NORMALS) / sizeof(NORMALS[0]); ++i)
    {
        const sr_fixed_t* N = NORMALS[i];
        sr_fixed_t* n = normals_transformed[i];
        rotate_y(n, N, -sina, cosa); // inverse transpose
    }

    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const uint8_t* I = FACES[i];
        const sr_fixed_t* N = normals_transformed[i];

        sr_fixed_t* V0 = vertices_transformed[I[0]];
        sr_fixed_t V[3] = { V0[0] - P[0], V0[1] - P[1], V0[2] - P[2] };
        sr_fixed_t NdotV = SR_FIXED_DOT3(N, V);
        if (NdotV >= 0) continue; // Backface culling

        sr_fixed_t* v0 = vertices_projected[I[0]];
        sr_fixed_t* v1 = vertices_projected[I[1]];
        sr_fixed_t* v2 = vertices_projected[I[2]];
        sr_fixed_t* v3 = vertices_projected[I[3]];

        sr_fixed_t NdotL = SR_FIXED_DOT3(N, L);
        if (NdotL < 0) NdotL = 0;

        shade(&v0[3], NdotL, AMBIENT, DIFFUSE);
        v1[3] = v2[3] = v3[3] = v0[3];
        v1[4] = v2[4] = v3[4] = v0[4];
        v1[5] = v2[5] = v3[5] = v0[5];

        sr_interpolate_triangle(backbuffer, 6, v0, v1, v2, &interpolate_line_XYZRGB, zbuffer);
        sr_interpolate_triangle(backbuffer, 6, v2, v1, v3, &interpolate_line_XYZRGB, zbuffer);
    }

    #if 0
    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const sr_fixed_t* N = normals_transformed[i];
        const uint8_t* I = FACES[i];

        sr_fixed_t* V1 = vertices_transformed[I[1]];
        sr_fixed_t V[3] = { V1[0] - P[0], V1[1] - P[1], V1[2] - P[2] };
        sr_fixed_t NdotV = SR_FIXED_DOT3(N, V);
        if (NdotV >= 0) continue; // Backface culling

        sr_fixed_t* V2 = vertices_transformed[I[2]];
        sr_fixed_t N0[3] = { (V1[0] + V2[0]) / 2, (V1[1] + V2[1]) / 2, (V1[2] + V2[2]) / 2 };
        sr_fixed_t N1[3] = { N0[0] + N[0], N0[1] + N[1], N0[2] + N[2] };
        viewport_project(&VIEWPORT, N0, N0);
        viewport_project(&VIEWPORT, N1, N1);

        char s = '0';
        s += i;
        sr_draw_text(backbuffer, 1, &s, SR_FIXED_TO_INT32(N0[0]), SR_FIXED_TO_INT32(N0[1]), 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_RED);
        sr_draw_line(backbuffer, SR_FIXED_TO_INT32(N0[0]), SR_FIXED_TO_INT32(N0[1]), SR_FIXED_TO_INT32(N1[0]), SR_FIXED_TO_INT32(N1[1]), SR_PIXEL_YELLOW);
    }

    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        sr_fixed_t* v = vertices_projected[i];
        int16_t x = SR_FIXED_TO_INT32(v[0]);
        int16_t y = SR_FIXED_TO_INT32(v[1]);
        char s = '0';
        s += i;
        sr_draw_text(backbuffer, 1, &s, x, y, 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_WHITE);
    }
    #endif
}
