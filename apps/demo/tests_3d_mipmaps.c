#include "tests.h"
#include "sr_3d.h"
#include "cube.h"
#include <string.h>

/*
 * test_3d_mipmaps: textures with mipmaps (sr_pixmap_create_with_args) seen from near to far, on
 * boxes in rows that go away from the camera, which swings about them with the angle.
 *
 * - Two floors side by side, their tiles repeated: glossy and perspective-correct. The left one has
 *   mipmaps and the right one is the same image without: only the right one's far tiles break up.
 * - On the left, a row of fences: a keyed image with mipmaps, twice as high as it is wide, whose
 *   thin bars are cut out at every distance.
 * - In the middle, a row of panes: an alpha pixmap with mipmaps, blended.
 * - On the right, a row of crates drawn affine, a level for each triangle, in turn lit smooth, flat
 *   and as the texture is (SR_3D_TEXTURE_REPLACE).
 *
 * It is laid out to fit the backbuffer, centred and panned by ox, oy, and draws every pixel of the
 * scissor. Its images and materials are allocated (through the backbuffer's display's allocator) on
 * first use, as the draw calls keep pointers to them until they are drawn.
 */

#define MIPMAPS_ROWS            5
#define MIPMAPS_SPACING         SR_INT32_TO_FIXED(5)
#define MIPMAPS_FLOOR_LENGTH    SR_INT32_TO_FIXED(16)
#define MIPMAPS_NEAR            SR_FLOAT_TO_FIXED(0.5f)
#define MIPMAPS_FAR             SR_INT32_TO_FIXED(60)
#define MIPMAPS_PANE_SIZE       32
// The pane's texels, every level's: 32 * 32 + 16 * 16 and so on to 1.
#define MIPMAPS_PANE_TEXELS     1365

// What the draw calls point to, which must stay valid until they are drawn.
typedef struct
{
    sr_backbuffer_t* tiles;
    sr_backbuffer_t plain_tiles;    // The same image, without its mipmaps.
    sr_backbuffer_t* fence;
    sr_backbuffer_t pane;
    sr_alpha_texel_t pane_texels[MIPMAPS_PANE_TEXELS];
    sr_3d_mesh_t box;               // The cube, white.
    sr_3d_mesh_t floor;             // The same, its texture coordinates repeated.
    sr_3d_material_t floors[2];
    sr_3d_material_t fence_material;
    sr_3d_material_t pane_material;
    sr_3d_material_t crates[3];
} mipmaps_scene_t;

static mipmaps_scene_t* mipmaps_scene;
static sr_3d_z_buffer_t* mipmaps_z_buffer;

static void mipmaps_scene_create(sr_backbuffer_t* backbuffer)
{
    const sr_allocator_t allocator = backbuffer->display->allocator;
    mipmaps_scene_t* scene = (mipmaps_scene_t*)allocator.allocate(allocator.data, sizeof(mipmaps_scene_t));
    assert(scene != NULL);
    memset(scene, 0, sizeof(*scene));

    // Four tiles of two colours, each with a light edge and a fine pattern.
    sr_backbuffer_t* tiles = sr_pixmap_create(64, 64, NULL, allocator, allocator, .mipmapped = true);
    assert(tiles != NULL);
    for (int16_t i = 0; i < 4; ++i)
    {
        const int16_t x = (int16_t)((i & 1) * 32);
        const int16_t y = (int16_t)((i >> 1) * 32);
        const bool dark = i == 0 || i == 3;
        sr_fill_rect(tiles, SR_CLIP_CHECKED_NONE, x, y, 32, 32, dark ? sr_pack_pixel(40, 70, 120) : sr_pack_pixel(200, 180, 140));
        for (int16_t line = 4; line < 30; line = (int16_t)(line + 4))
        {
            sr_draw_line_horizontal(tiles, SR_CLIP_CHECKED_NONE, (int16_t)(x + 3), (int16_t)(x + 28), (int16_t)(y + line), dark ? sr_pack_pixel(90, 130, 190) : sr_pack_pixel(120, 90, 60));
        }
        sr_draw_rect(tiles, SR_CLIP_CHECKED_NONE, x, y, 32, 32, SR_PIXEL_WHITE);
    }
    sr_pixmap_update_mipmaps(tiles);
    scene->tiles = tiles;
    scene->plain_tiles = *tiles;
    scene->plain_tiles.mipmaps_count = 0;
    sr_backbuffer_identify(&scene->plain_tiles);

    // Bars 2 to 6 texels wide, the gaps between them the key.
    sr_backbuffer_t* fence = sr_pixmap_create(32, 64, NULL, allocator, allocator, .mipmapped = true);
    assert(fence != NULL);
    fence->type = (sr_backbuffer_type_t)(fence->type | sr_backbuffer_type_keyed);
    sr_clear(fence, fence->key);
    sr_fill_rect(fence, SR_CLIP_CHECKED_NONE, 0, 4, 32, 6, sr_pack_pixel(150, 100, 50));
    sr_fill_rect(fence, SR_CLIP_CHECKED_NONE, 0, 48, 32, 6, sr_pack_pixel(150, 100, 50));
    for (int16_t bar = 0; bar < 4; ++bar)
    {
        sr_fill_rect(fence, SR_CLIP_CHECKED_NONE, (int16_t)(bar * 8 + 2), 0, (int16_t)(2 + bar), 64, sr_pack_pixel(210, 160, 90));
    }
    sr_pixmap_update_mipmaps(fence);
    scene->fence = fence;

    // Stripes of glass, clearer to the right.
    for (uint32_t y = 0; y < MIPMAPS_PANE_SIZE; ++y)
    {
        for (uint32_t x = 0; x < MIPMAPS_PANE_SIZE; ++x)
        {
            const bool stripe = ((x + y) & 4u) != 0;
            scene->pane_texels[y * MIPMAPS_PANE_SIZE + x] = sr_alpha_texel(stripe ? 230 : 40, stripe ? 60 : 200, 160, 240 - x * 6);
        }
    }
    scene->pane = (sr_backbuffer_t){ .buffer = (uint8_t*)scene->pane_texels, .width = MIPMAPS_PANE_SIZE, .height = MIPMAPS_PANE_SIZE,
        .pitch = MIPMAPS_PANE_SIZE * sizeof(sr_alpha_texel_t),
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external), .mipmaps_count = 5 };
    sr_scissor_reset(&scene->pane);
    sr_backbuffer_identify(&scene->pane);
    sr_pixmap_update_mipmaps(&scene->pane);

    scene->box = cube_mesh;
    scene->box.vertex_colors = NULL;
    for (uint32_t c = 0; c < 4; ++c) { scene->box.color[c] = 255; }
    scene->floor = scene->box;
    scene->floor.texcoords0_scale = SR_INT32_TO_FIXED(8);

    const sr_3d_material_t lit = {
        .emissive = { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f) },
        .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .diffuse_map = tiles,
    };
    for (uint32_t i = 0; i < 2; ++i)
    {
        scene->floors[i] = lit;
        scene->floors[i].diffuse_map = i == 0 ? tiles : &scene->plain_tiles;
        scene->floors[i].texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        scene->floors[i].specular = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.3f) };
        scene->floors[i].shininess = SR_INT32_TO_FIXED(8);
    }
    scene->fence_material = lit;
    scene->fence_material.diffuse_map = fence;
    scene->fence_material.culling = SR_3D_CULL_NONE;
    scene->pane_material = lit;
    scene->pane_material.diffuse_map = &scene->pane;
    scene->pane_material.compositing = SR_3D_DEPTH_WRITE_OFF;
    for (uint32_t i = 0; i < 3; ++i)
    {
        scene->crates[i] = lit;
        scene->crates[i].perspective = SR_3D_PERSPECTIVE_AFFINE;
    }
    scene->crates[1].shading = SR_3D_SHADE_FLAT;
    scene->crates[2].texture_blend = SR_3D_TEXTURE_REPLACE;
    mipmaps_scene = scene;
}

// Draws a mesh the size of the cube, 2 on each side, scaled and put with its centre at x, y, z.
static void mipmaps_box(sr_backbuffer_t* backbuffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_material_t* material,
    sr_fixed_t x, sr_fixed_t y, sr_fixed_t z, sr_fixed_t scale_x, sr_fixed_t scale_y, sr_fixed_t scale_z)
{
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, x, y, z);
    sr_3d_transform_scale(&model, scale_x, scale_y, scale_z);
    sr_3d_draw_mesh(backbuffer, mipmaps_z_buffer, camera, lighting, mesh, NULL, &model, .material = material);
}

void test_3d_mipmaps(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    SR_UNUSED(cosa);

    if (mipmaps_scene == NULL) { mipmaps_scene_create(backbuffer); }
    const mipmaps_scene_t* scene = mipmaps_scene;
    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (mipmaps_z_buffer == NULL || mipmaps_z_buffer->width != backbuffer->width || mipmaps_z_buffer->height != backbuffer->height)
    {
        if (mipmaps_z_buffer != NULL) { sr_3d_z_buffer_destroy(mipmaps_z_buffer); }
        mipmaps_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(mipmaps_z_buffer != NULL);
    }

    // Above the floor's near end, looking down it, up to 20 degrees to either side.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(50), SR_FIXED_DIV(camera.half_width, camera.half_height), MIPMAPS_NEAR, MIPMAPS_FAR);
    sr_fixed_t s, c;
    sr_3d_transform_identity(&camera.transform);
    sr_maths_trig(sina < 0 ? SR_FIXED_360 + sina * 20 : sina * 20, &s, &c);
    sr_3d_transform_rotate_y(&camera.transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(12), &s, &c);
    sr_3d_transform_rotate_x(&camera.transform, -s, c);
    sr_3d_transform_translate(&camera.transform, -ox / 32, SR_FIXED_1 + oy / 32, SR_INT32_TO_FIXED(8));

    // A white light from above, to the right and in front.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = lighting.lights[0].color.g = lighting.lights[0].color.b = SR_FLOAT_TO_FIXED(0.8f);
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(50), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);

    // The background, every pixel of the scissor (a banded display keeps none).
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1), sr_pack_pixel(24, 32, 48));
    sr_3d_z_buffer_clear(mipmaps_z_buffer);

    for (int32_t i = 0; i < 2; ++i)
    {
        mipmaps_box(backbuffer, &camera, &lighting, &scene->floor, &scene->floors[i], SR_INT32_TO_FIXED(i * 8 - 4), -SR_FLOAT_TO_FIXED(1.1f), -SR_INT32_TO_FIXED(12),
            SR_INT32_TO_FIXED(4), SR_FIXED_1 / 10, MIPMAPS_FLOOR_LENGTH);
    }
    for (int32_t i = 0; i < MIPMAPS_ROWS; ++i)
    {
        const sr_fixed_t z = -i * MIPMAPS_SPACING;
        mipmaps_box(backbuffer, &camera, &lighting, &scene->box, &scene->fence_material, -SR_FLOAT_TO_FIXED(2.6f), SR_FLOAT_TO_FIXED(0.2f), z, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(1.2f), SR_FIXED_1 / 16);
        mipmaps_box(backbuffer, &camera, &lighting, &scene->box, &scene->crates[i % 3], SR_FLOAT_TO_FIXED(2.6f), -SR_FLOAT_TO_FIXED(0.4f), z, SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.6f));
    }
    // What blends after what is behind it, the farthest first.
    for (int32_t i = MIPMAPS_ROWS - 1; i >= 0; --i)
    {
        mipmaps_box(backbuffer, &camera, &lighting, &scene->box, &scene->pane_material, (i % 2 * 2 - 1) * SR_FLOAT_TO_FIXED(0.5f), 0, -i * MIPMAPS_SPACING, SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(0.7f), SR_FIXED_1 / 16);
    }
}
