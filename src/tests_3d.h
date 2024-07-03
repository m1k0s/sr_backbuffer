#include <stdint.h>
#include <assert.h>
#include <string.h>

#include "sr_backbuffer.h"
// #include "fonts/proggy_clean_8pt_7b.h"

#define SR_FIXED_DOT3(a, b) (SR_FIXED_MUL((a)[0], (b)[0]) + SR_FIXED_MUL((a)[1], (b)[1]) + SR_FIXED_MUL((a)[2], (b)[2]))

typedef struct
{
    uint16_t position;
    uint16_t normal;
//    uint16_t texcoord0;
//    uint16_t color;
} vertex_t;

typedef struct
{
    const sr_fixed_t* positions;
    uint16_t position_count;
    const sr_fixed_t* normals;
    uint16_t normal_count;
    const vertex_t* strips;
    uint16_t strips_count;
    const uint16_t* strip_lengths;
    uint16_t strip_lengths_count;
} mesh_t;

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
    // Divide by w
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

static void render_mesh(sr_backbuffer_t* backbuffer, sr_backbuffer_t* zbuffer, const viewport_t* viewport, const light_t* light, const mesh_t* mesh, sr_fixed_t sina, sr_fixed_t cosa)
{
    assert(backbuffer != NULL);
    assert(zbuffer != NULL);
    assert(viewport != NULL);
    assert(mesh != NULL);

    const uint16_t transformed_position_size = 3;
    static sr_fixed_t* transformed_positions = NULL;
    static uint16_t transformed_position_count = 0;
    if (transformed_position_count < mesh->position_count)
    {
        transformed_position_count = mesh->position_count;
        if (transformed_positions != NULL) { free(transformed_positions); }
        // Create transformed positions buffer (grows to accommodate largest mesh); leaked...
        transformed_positions = (sr_fixed_t*)malloc(sizeof(sr_fixed_t) * transformed_position_count);
    }

    const uint16_t transformed_normal_size = 3;
    static sr_fixed_t* transformed_normals = NULL;
    static uint16_t transformed_normal_count = 0;
    if (transformed_normal_count < mesh->normal_count)
    {
        transformed_normal_count = mesh->normal_count;
        if (transformed_normals != NULL) { free(transformed_normals); }
        // Create transformed normals buffer (grows to accommodate largest mesh); leaked...
        transformed_normals = (sr_fixed_t*)malloc(sizeof(sr_fixed_t) * transformed_normal_count);
    }

    // The vertex size that we need to produce, ultimately needs to make sense for
    // the scanline interpolator that will be used;
    // interpolate_line_XYZRGB expects 3 sr_fixed_t for position & 3 for color.
    const uint16_t projected_position_size = 3;
    const uint16_t projected_position_offset = 0;
    const uint16_t shaded_color_size = 3;
    const uint16_t shaded_color_offset = projected_position_offset + projected_position_size;
    const uint16_t mesh_vertex_size = projected_position_size + shaded_color_size;

    uint16_t mesh_vertex_count = mesh->position_count * mesh_vertex_size;

    static sr_fixed_t* vertices = NULL;
    static uint16_t vertex_count = 0;
    if (vertex_count < mesh_vertex_count)
    {
        vertex_count = mesh_vertex_count;
        if (vertices != NULL) { free(vertices); }
        // Create projected vertex buffer (grows to accommodate largest mesh); leaked...
        vertices = (sr_fixed_t*)malloc(sizeof(sr_fixed_t) * vertex_count);
    }

    for (uint16_t i = 0, j = 0; i < mesh->position_count; i += transformed_position_size, j += mesh_vertex_size)
    {
        // Trading off memory for speed; we need to reuse the transformed positions...
        rotate_y(&transformed_positions[i], &mesh->positions[i], sina, cosa);
        // Poor man's view matrix
        transformed_positions[i + 0] -= viewport->eye[0];
        transformed_positions[i + 1] -= viewport->eye[1];
        transformed_positions[i + 2] -= viewport->eye[2];
        viewport_project_point(&vertices[j + projected_position_offset], viewport, &transformed_positions[i]);
    }

    for (uint16_t i = 0; i < mesh->normal_count; i += transformed_normal_size)
    {
        // Trading off memory for speed; we need to reuse the transformed normal...
        rotate_y(&transformed_normals[i], &mesh->normals[i], sina, cosa);
    }

    for (uint16_t i = 0, j = 0; i < mesh->strip_lengths_count; ++i)
    {
        int strip_length = mesh->strip_lengths[i];
        assert(strip_length >= 3);

        assert(j < mesh->strips_count); const vertex_t* v0 = &mesh->strips[j++];
        assert(j < mesh->strips_count); const vertex_t* v1 = &mesh->strips[j++];
        assert(j < mesh->strips_count); const vertex_t* v2 = &mesh->strips[j];

        for (strip_length -= 3; strip_length >= 0; --strip_length)
        {
            assert(v0->normal * transformed_normal_size < transformed_normal_count);
            const sr_fixed_t* N0 = &transformed_normals[v0->normal * transformed_normal_size];

            assert(v0->position * transformed_position_size < transformed_position_count);
            const sr_fixed_t* V = &transformed_positions[v0->position * transformed_position_size];

            // Backface culling
            sr_fixed_t NdotV = SR_FIXED_DOT3(N0, V);
            if (NdotV < 0)
            {
                assert(v1->normal * transformed_normal_size < transformed_normal_count);
                const sr_fixed_t* N1 = &transformed_normals[v1->normal * transformed_normal_size];
                assert(v2->normal * transformed_normal_size < transformed_normal_count);
                const sr_fixed_t* N2 = &transformed_normals[v2->normal * transformed_normal_size];

                uint16_t i0 = v0->position * mesh_vertex_size;
                uint16_t i1 = v1->position * mesh_vertex_size;
                uint16_t i2 = v2->position * mesh_vertex_size;

                // Shading
                assert(i0 + shaded_color_offset < vertex_count); shade(&vertices[i0 + shaded_color_offset], light, N0);
                assert(i1 + shaded_color_offset < vertex_count); shade(&vertices[i1 + shaded_color_offset], light, N1);
                assert(i2 + shaded_color_offset < vertex_count); shade(&vertices[i2 + shaded_color_offset], light, N2);

                // Draw the tri.
                assert(i0 + projected_position_offset < vertex_count);
                const sr_fixed_t* V0 = &vertices[i0 + projected_position_offset];
                assert(i1 + projected_position_offset < vertex_count);
                const sr_fixed_t* V1 = &vertices[i1 + projected_position_offset];
                assert(i2 + projected_position_offset < vertex_count);
                const sr_fixed_t* V2 = &vertices[i2 + projected_position_offset];
                sr_interpolate_triangle(backbuffer, mesh_vertex_size, V0, V1, V2, &interpolate_line_XYZRGB, zbuffer);
            }

            if (++j == mesh->strips_count) { break; }
            v0 = v2;
            v2 = &mesh->strips[j];
        }
    }

    #if 0
    for (uint16_t i = 0, j = 0; i < mesh->strip_lengths_count; ++i)
    {
        int strip_length = mesh->strip_lengths[i];
        assert(strip_length >= 3);

        assert(j < mesh->strips_count); const vertex_t* v0 = &mesh->strips[j++];
        assert(j < mesh->strips_count); const vertex_t* v1 = &mesh->strips[j++];
        assert(j < mesh->strips_count); const vertex_t* v2 = &mesh->strips[j];

        for (strip_length -= 3; strip_length >= 0; --strip_length)
        {
            assert(v0->normal * transformed_normal_size < transformed_normal_count);
            const sr_fixed_t* N0 = &transformed_normals[v0->normal * transformed_normal_size];

            assert(v0->position * transformed_position_size < transformed_position_count);
            const sr_fixed_t* V0 = &transformed_positions[v0->position * transformed_position_size];

            // Backface culling
            sr_fixed_t NdotV = SR_FIXED_DOT3(N0, V0);
            if (NdotV < 0)
            {
                assert(v1->position * transformed_position_size < transformed_position_count);
                const sr_fixed_t* V1 = &transformed_positions[v1->position * transformed_position_size];
                assert(v2->position * transformed_position_size < transformed_position_count);
                const sr_fixed_t* V2 = &transformed_positions[v2->position * transformed_position_size];

                sr_fixed_t V[3] = {
                    (V0[0] + V1[0] + V2[0]) / 3,
                    (V0[1] + V1[1] + V2[1]) / 3,
                    (V0[2] + V1[2] + V2[2]) / 3
                };
                sr_fixed_t VN[3] = { V[0] + N0[0], V[1] + N0[1], V[2] + N0[2] };
                viewport_project_point(V, viewport, V);
                viewport_project_point(VN, viewport, VN);

                int16_t x0 = SR_FIXED_TO_INT32(V[0]);
                int16_t y0 = SR_FIXED_TO_INT32(V[1]);
                sr_fill_rect(backbuffer, x0 - 1, y0 - 1, 3, 3, SR_PIXEL_RED);
                char s[16]; snprintf(s, sizeof(s), "%d/%d", i, j);
                sr_draw_text(backbuffer, strlen(s), s, x0 + 2, y0 + 2 + proggy_clean_8pt_7b.baseline, 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_RED);

                int16_t x1 = SR_FIXED_TO_INT32(VN[0]);
                int16_t y1 = SR_FIXED_TO_INT32(VN[1]);
                sr_fill_rect(backbuffer, x1 - 1, y1 - 1, 3, 3, SR_PIXEL_YELLOW);
                sr_draw_line(backbuffer, x0, y0, x1, y1, SR_PIXEL_YELLOW);
            }

            if (++j == mesh->strips_count) { break; }
            v0 = v2;
            v2 = &mesh->strips[j];
        }
    }

    for (uint16_t i = 0, p = mesh->position_count / transformed_position_size, j = 0; i < p; ++i, j += mesh_vertex_size)
    {
        sr_fixed_t* v = &vertices[j + projected_position_offset];
        int16_t x = SR_FIXED_TO_INT32(v[0]);
        int16_t y = SR_FIXED_TO_INT32(v[1]);
        sr_fill_rect(backbuffer, x - 1, y - 1, 3, 3, SR_PIXEL_WHITE);
        char s[16]; snprintf(s, sizeof(s), "%d", i);
        sr_draw_text(backbuffer, strlen(s), s, x + 2, y + 2 + proggy_clean_8pt_7b.baseline, 0, 0, &proggy_clean_8pt_7b, SR_PIXEL_WHITE);
    }
    #endif
}

static void render_cube(sr_backbuffer_t* backbuffer, sr_backbuffer_t* zbuffer, const viewport_t* viewport, const light_t* light, sr_fixed_t sina, sr_fixed_t cosa)
{
    static const sr_fixed_t positions[] = {
        -SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1, -SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1, -SR_FIXED_1,
        -SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
        -SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1,  SR_FIXED_1,  SR_FIXED_1,
         SR_FIXED_1, -SR_FIXED_1,  SR_FIXED_1,
    };
    static const sr_fixed_t normals[] = {
         0,  0, -SR_FIXED_1,
         0,  0,  SR_FIXED_1,
         0, -SR_FIXED_1,  0,
         0,  SR_FIXED_1,  0,
        -SR_FIXED_1,  0,  0,
         SR_FIXED_1,  0,  0,
    };
    static const vertex_t strips[] = {
        { 1, 0 }, { 2, 0 }, { 0, 0 }, { 3, 0 },
        { 6, 1 }, { 5, 1 }, { 7, 1 }, { 4, 1 },
        { 3, 2 }, { 7, 2 }, { 0, 2 }, { 4, 2 },
        { 1, 3 }, { 5, 3 }, { 2, 3 }, { 6, 3 },
        { 5, 4 }, { 1, 4 }, { 4, 4 }, { 0, 4 },
        { 2, 5 }, { 6, 5 }, { 3, 5 }, { 7, 5 },
    };
    static const uint16_t strip_lengths[] = {
        4,
        4,
        4,
        4,
        4,
        4,
    };
    static const mesh_t cube = {
        positions, sizeof(positions) / sizeof(sr_fixed_t),
        normals, sizeof(normals) / sizeof(sr_fixed_t),
        strips, sizeof(strips) / sizeof(vertex_t),
        strip_lengths, sizeof(strip_lengths) / sizeof(uint16_t),
    };
    render_mesh(backbuffer, zbuffer, viewport, light, &cube, sina, cosa);
}

void test_3d(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa)
{
    assert(backbuffer != NULL);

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

    render_cube(backbuffer, zbuffer, &viewport, &light, sina, cosa);
}
