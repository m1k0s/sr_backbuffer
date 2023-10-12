#include <stdio.h>
#include <Arduino.h>

#include "backbuffer.h"
#include "fonts/free_mono_12pt_7b.h"

static void interpolate_line_XYZRGB(backbuffer_t* backbuffer, fixed_t x0, fixed_t y0, fixed_t x1, interpolator_fixed_t* i, void* data)
{
    uint16_t x = FIXED_TO_INT32(x0);
    uint16_t y = FIXED_TO_INT32(y0);

    uint16_t pitch = backbuffer->pitch;
    uint8_t* buffer = backbuffer->buffer;
    buffer += pitch * y;
    buffer += sizeof(pixel_t) * x;

    uint16_t* zbuffer = (uint16_t*)data;
    zbuffer += backbuffer->width * y;
    zbuffer += x;

    fixed_t* v = i->v;

    // Serial.printf("%d: %d (%d)\n", y, x, FIXED_TO_INT32_ROUND(x1 - x0));
    for (uint16_t x_last = FIXED_TO_INT32(x1); x < x_last; ++x, buffer += sizeof(pixel_t), ++zbuffer, interpolator_step(i))
    {
        uint16_t z = v[0] >> 15;
        if (z <= *zbuffer)
        {
            *zbuffer = z;
            fixed_t r = v[1]; if (r < 0) r = 0; else if (r > FIXED_255) r = FIXED_255;
            fixed_t g = v[2]; if (g < 0) g = 0; else if (g > FIXED_255) g = FIXED_255;
            fixed_t b = v[3]; if (b < 0) b = 0; else if (b > FIXED_255) b = FIXED_255;
            *(pixel_t*)buffer = pack_pixel(FIXED_TO_INT32(r), FIXED_TO_INT32(g), FIXED_TO_INT32(b));
        }
    }
}

typedef struct
{
    fixed_t half_width;
    fixed_t half_height;
    fixed_t fov;
    fixed_t eye_distance;
    fixed_t near;
    fixed_t far;
} viewport_t;

static inline void viewport_project(viewport_t* viewport, fixed_t* p, const fixed_t* v)
{
    fixed_t x = *v++;
    fixed_t y = *v++;
    fixed_t z = *v;
    fixed_t factor = FIXED_DIV(viewport->fov, viewport->eye_distance + z);
    *p++ = FIXED_MUL(x, factor) + viewport->half_width;
    *p++ = FIXED_MUL(-y, factor) + viewport->half_height;
    *p   = FIXED_DIV(viewport->far - viewport->near, z - viewport->near);
}

static inline void rotate_x(fixed_t *d, const fixed_t *s, fixed_t sina, fixed_t cosa)
{
    fixed_t x = *s++;
    fixed_t y = *s++;
    fixed_t z = *s;
    *d++ = x;
    *d++ = FIXED_MUL(y, cosa) - FIXED_MUL(z, sina);
    *d   = FIXED_MUL(y, sina) + FIXED_MUL(z, cosa);
}

static inline void rotate_y(fixed_t *d, const fixed_t *s, fixed_t sina, fixed_t cosa)
{
    fixed_t x = *s++;
    fixed_t y = *s++;
    fixed_t z = *s;
    *d++ = FIXED_MUL(x, cosa) - FIXED_MUL(z, sina);
    *d++ = y;
    *d   = FIXED_MUL(x, sina) + FIXED_MUL(z, cosa);
}

static inline void rotate_z(fixed_t *d, const fixed_t *s, fixed_t sina, fixed_t cosa)
{
    fixed_t x = *s++;
    fixed_t y = *s++;
    fixed_t z = *s;
    *d++ = FIXED_MUL(x, cosa) + FIXED_MUL(y, sina);
    *d++ = FIXED_MUL(x, -sina) + FIXED_MUL(y, cosa);
    *d   = z;
}

static inline void shade(fixed_t *d, fixed_t NdotL, uint32_t ambient, uint32_t diffuse)
{
    assert(NdotL >= 0);
    fixed_t R = INT32_TO_FIXED((ambient >> 0) & 0xff) + NdotL * ((diffuse >> 0) & 0xff);
    fixed_t G = INT32_TO_FIXED((ambient >> 8) & 0xff) + NdotL * ((diffuse >> 8) & 0xff);
    fixed_t B = INT32_TO_FIXED((ambient >> 16) & 0xff) + NdotL * ((diffuse >> 16) & 0xff);
    *d++ = R > FIXED_255 ? FIXED_255 : R;
    *d++ = G > FIXED_255 ? FIXED_255 : G;
    *d   = B > FIXED_255 ? FIXED_255 : B;
}

void test_cube(backbuffer_t* backbuffer, fixed_t sina, fixed_t cosa)
{
    static const fixed_t VERTICES[8][3] = {
        { -FIXED_1, -FIXED_1, -FIXED_1 },
        { -FIXED_1,  FIXED_1, -FIXED_1 },
        {  FIXED_1,  FIXED_1, -FIXED_1 },
        {  FIXED_1, -FIXED_1, -FIXED_1 },
        { -FIXED_1, -FIXED_1,  FIXED_1 },
        { -FIXED_1,  FIXED_1,  FIXED_1 },
        {  FIXED_1,  FIXED_1,  FIXED_1 },
        {  FIXED_1, -FIXED_1,  FIXED_1 }
    };
    static const fixed_t NORMALS[6][3] = {
        {  FIXED_1,  0,  0 },
        { -FIXED_1,  0,  0 },
        {  0, -FIXED_1,  0 },
        {  0,  FIXED_1,  0 },
        {  0,  0,  FIXED_1 },
        {  0,  0, -FIXED_1 },
    };
    static const uint8_t FACES[6][4] = {
        { 2, 6, 3, 7 },
        { 5, 1, 4, 0 },
        { 3, 7, 0, 4 },
        { 1, 5, 2, 6 },
        { 1, 2, 0, 3 },
        { 6, 5, 7, 4 },
    };
    static const fixed_t L[3] = { 0, 0, FIXED_1 };
    static const uint32_t AMBIENT = 0x101010;
    static const uint32_t DIFFUSE = 0x7ed579;

    static uint16_t* zbuffer = NULL;
    if (zbuffer == NULL)
    {
        zbuffer = (uint16_t*)malloc(backbuffer->width * backbuffer->height * sizeof(uint16_t));
    }
    memset(zbuffer, 0xff, backbuffer->width * backbuffer->height * sizeof(uint16_t));

    viewport_t viewport = {
        w >> 1,
        h >> 1,
        w < h ? w : h,
        INT32_TO_FIXED(4),
        -FIXED_1 * 2,
        FIXED_1 * 2,
    };

    fixed_t vertices_transformed[8][6];
    fixed_t vertices_projected[8][6];
    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        const fixed_t* V = VERTICES[i];
        fixed_t* v = vertices_projected[i];
        rotate_y(vertices_transformed[i], V, sina, cosa);
        viewport_project(&viewport, v, vertices_transformed[i]);
    }

    fixed_t normals_transformed[6][3];
    for (int i = 0; i < sizeof(NORMALS) / sizeof(NORMALS[0]); ++i)
    {
        const fixed_t* N = NORMALS[i];
        fixed_t* n = normals_transformed[i];
        rotate_y(n, N, -sina, cosa); // inverse transpose
    }

    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const uint8_t* I = FACES[i];
        fixed_t* v0 = vertices_projected[I[0]];
        fixed_t* v1 = vertices_projected[I[1]];
        fixed_t* v2 = vertices_projected[I[2]];
        fixed_t* v3 = vertices_projected[I[3]];

        const fixed_t* N = normals_transformed[i];

        fixed_t* V0 = vertices_transformed[I[0]];
        fixed_t V_P[3] = { V0[0] - 0, V0[1] - 0, V0[2] - viewport.eye_distance };
        fixed_t NdotV = FIXED_DOT3(N, V_P);
        if (NdotV >= 0) continue;

        fixed_t NdotL = FIXED_DOT3(N, L);
        if (NdotL < 0) NdotL = 0;

        shade(&v0[3], NdotL, AMBIENT, DIFFUSE);
        v1[3] = v2[3] = v3[3] = v0[3];
        v1[4] = v2[4] = v3[4] = v0[4];
        v1[5] = v2[5] = v3[5] = v0[5];

        backbuffer_interpolate_triangle(backbuffer, 6, v0, v1, v2, &interpolate_line_XYZRGB, zbuffer);
        backbuffer_interpolate_triangle(backbuffer, 6, v2, v1, v3, &interpolate_line_XYZRGB, zbuffer);
    }

    #if 0
    {
        static char s[256];
        int l = snprintf(s, sizeof(s),
            "N0: %.2f %.2f %.2f\n"
            "N1: %.2f %.2f %.2f\n"
            "N2: %.2f %.2f %.2f\n"
            "N3: %.2f %.2f %.2f\n"
            "N4: %.2f %.2f %.2f\n"
            "N5: %.2f %.2f %.2f\n",
            FIXED_TO_FLOAT(normals[0][0]), FIXED_TO_FLOAT(normals[0][1]), FIXED_TO_FLOAT(normals[0][2]),
            FIXED_TO_FLOAT(normals[1][0]), FIXED_TO_FLOAT(normals[1][1]), FIXED_TO_FLOAT(normals[1][2]),
            FIXED_TO_FLOAT(normals[2][0]), FIXED_TO_FLOAT(normals[2][1]), FIXED_TO_FLOAT(normals[2][2]),
            FIXED_TO_FLOAT(normals[3][0]), FIXED_TO_FLOAT(normals[3][1]), FIXED_TO_FLOAT(normals[3][2]),
            FIXED_TO_FLOAT(normals[4][0]), FIXED_TO_FLOAT(normals[4][1]), FIXED_TO_FLOAT(normals[4][2]),
            FIXED_TO_FLOAT(normals[5][0]), FIXED_TO_FLOAT(normals[5][1]), FIXED_TO_FLOAT(normals[5][2])
        );
        backbuffer_draw_text(backbuffer, l, s, 20, backbuffer->scissor_y1 - free_mono_12pt_7b.y_advance * 5, 0, 0, &free_mono_12pt_7b, PIXEL_RED);
    }

    for (int i = 0; i < sizeof(FACES) / sizeof(FACES[0]); ++i)
    {
        const fixed_t* N = normals_transformed[i];

        const uint8_t* I = FACES[i];
        fixed_t* V1 = vertices_transformed[I[1]];
        fixed_t* V2 = vertices_transformed[I[2]];
        fixed_t N0[3] = { (V1[0] + V2[0]) / 2, (V1[1] + V2[1]) / 2, (V1[2] + V2[2]) / 2 };
        fixed_t V_P[3] = { N0[0] - 0, N0[1] - 0, N0[2] - viewport.eye_distance };
        fixed_t NdotV = FIXED_DOT3(N, V_P);
        if (NdotV >= 0) continue;

        fixed_t N1[3] = { N0[0] + N[0], N0[1] + N[1], N0[2] + N[2] };
        viewport_project(&viewport, N0, N0);
        viewport_project(&viewport, N1, N1);

        char s = '0';
        s += i;
        backbuffer_draw_text(backbuffer, 1, &s, FIXED_TO_INT32(N0[0]), FIXED_TO_INT32(N0[1]), 0, 0, &free_mono_12pt_7b, PIXEL_RED);
        backbuffer_draw_line(backbuffer, FIXED_TO_INT32(N0[0]), FIXED_TO_INT32(N0[1]), FIXED_TO_INT32(N1[0]), FIXED_TO_INT32(N1[1]), PIXEL_YELLOW);
    }

    for (int i = 0; i < sizeof(VERTICES) / sizeof(VERTICES[0]); ++i)
    {
        fixed_t* v = vertices_projected[i];
        int16_t x = FIXED_TO_INT32(v[0]);
        int16_t y = FIXED_TO_INT32(v[1]);
        char s = '0';
        s += i;
        backbuffer_draw_text(backbuffer, 1, &s, x, y, 0, 0, &free_mono_12pt_7b, PIXEL_WHITE);
    }
    #endif
}
