#include "tests.h"
#include "sr_3d.h"
#define SR_ASSETS_WRITER 1
#include "sr_assets.h"
#include "cube.h"
#include "utah_teapot.h"
#include "meshes/test_character.h"
#include <string.h>

/*
 * test_3d_assets: assets drawn from the structs that make them, or from a pack of them
 * (sr_assets.h), which must draw the same pixels:
 *
 * - Top: the textured cube, the Utah Teapot (University of Utah), and the cube split into two
 *   submeshes of their own materials, red and blue, which share the cube's texture.
 * - Bottom: the character walking (its clip looked up by name in the pack), and sprites: a
 *   sheet of four frames, a bitmap star, the cube's checkerboard, the texture the materials
 *   share, and a magenta glow, an alpha pixmap, over the squares.
 *
 * test_assets_font gives a font through a pack of its own, for the check driver's text_pack.
 *
 * Everything turns with the angle; panning moves the eye. The pack is written and loaded on
 * first use, through the backbuffer's allocator, as are the sheet's image and the z-buffer,
 * which is made again when the backbuffer's size changes. The sheet's and the glow's colours are
 * exact in 565, so that the pack's pixels convert back to the same ones in an XRGB8888 build.
 */

#define ASSETS_EYE_Z SR_INT32_TO_FIXED(12)
#define ASSETS_FRAME 8

// A star, 8 by 8, a byte a row, bit 0 leftmost.
static uint8_t assets_star[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };

// The structs, made once, and the pack of them.
typedef struct
{
    const sr_3d_mesh_t* cube;
    const sr_3d_mesh_t* teapot;
    const sr_3d_mesh_t* character;
    const sr_3d_mesh_t* split;
    const sr_3d_animation_clip_t* walk;
    const sr_3d_sprite_t* sheet_sprite;
    const sr_3d_sprite_t* star_sprite;
    const sr_3d_sprite_t* checkerboard_sprite;
    const sr_3d_sprite_t* glow_sprite;
} assets_set_t;

static assets_set_t assets_structs;
static assets_set_t assets_packed;

static void assets_make(sr_backbuffer_t* backbuffer)
{
    static sr_3d_material_t red;
    static sr_3d_material_t blue;
    static sr_3d_submesh_t halves[2];
    static sr_3d_mesh_t split;
    static sr_sprite_sheet_t sheets[4];
    static sr_3d_sprite_t sprites[4];
    static sr_alpha_texel_t glow_texels[ASSETS_FRAME * ASSETS_FRAME];
    static sr_backbuffer_t glow;
    if (assets_structs.cube != NULL) { return; }
    const sr_allocator_t allocator = backbuffer->display->allocator;

    const sr_3d_mesh_t* cube = &cube_mesh;
    const sr_backbuffer_t* checkerboard = cube->submeshes[0].material->diffuse_map;
    // Textured, so tinted by their emissive colours: a textured material has no diffuse one.
    red = *cube->submeshes[0].material;
    red.emissive = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.6f), SR_FLOAT_TO_FIXED(0.05f), SR_FLOAT_TO_FIXED(0.05f) };
    blue = *cube->submeshes[0].material;
    blue.emissive = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.05f), SR_FLOAT_TO_FIXED(0.1f), SR_FLOAT_TO_FIXED(0.6f) };
    blue.specular = (sr_3d_color_t){ SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f), SR_FLOAT_TO_FIXED(0.5f) };
    // The cube's strips split in two, each half of them in a submesh of its own.
    const sr_3d_submesh_t* whole = &cube->submeshes[0];
    const uint32_t first_strips = whole->strip_lengths_count / 2u;
    uint32_t first_indices = 0;
    for (uint32_t i = 0; i < first_strips; ++i) { first_indices += whole->strip_lengths[i]; }
    halves[0] = (sr_3d_submesh_t){ .strips = whole->strips, .strips_count = (uint16_t)first_indices,
        .strip_lengths = whole->strip_lengths, .strip_lengths_count = (uint16_t)first_strips, .material = &red };
    halves[1] = (sr_3d_submesh_t){ .strips = whole->strips + first_indices, .strips_count = (uint16_t)(whole->strips_count - first_indices),
        .strip_lengths = whole->strip_lengths + first_strips, .strip_lengths_count = (uint16_t)(whole->strip_lengths_count - first_strips), .material = &blue };
    split = *cube;
    split.submeshes = halves;
    split.submeshes_count = 2;

    // Four frames in a row, a pixel apart: squares of four colours, growing.
    sr_backbuffer_t* image = sr_pixmap_create(4 * (ASSETS_FRAME + 1) - 1, ASSETS_FRAME, NULL, allocator, allocator);
    assert(image != NULL);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    sr_clear(image, image->key);
    static const sr_pixel_t colors[4] = { SR_PIXEL_RED, SR_PIXEL_GREEN, SR_PIXEL_YELLOW, SR_PIXEL_WHITE };
    for (int32_t frame = 0; frame < 4; ++frame)
    {
        const int16_t size = (int16_t)(2 + frame * 2);
        const int16_t at = (int16_t)((ASSETS_FRAME - size) / 2);
        sr_fill_rect(image, SR_CLIP_CHECKED_NONE, (int16_t)(frame * (ASSETS_FRAME + 1) + at), at, size, size, colors[frame]);
    }
    sr_backbuffer_t* star = sr_bitmap_create(8, 8, assets_star, allocator, allocator);
    assert(star != NULL);
    sheets[0] = (sr_sprite_sheet_t){ .image = image, .w = ASSETS_FRAME, .h = ASSETS_FRAME, .stride_x = ASSETS_FRAME + 1, .count = 4 };
    sheets[1] = (sr_sprite_sheet_t){ .image = star };
    sheets[2] = (sr_sprite_sheet_t){ .image = checkerboard };
    // A glow fading out from its centre, its alpha 0 in the corners: magenta premultiplied by
    // alphas whose 5 bits widened to 8 are themselves, so that 565 keeps them.
    for (int32_t y = 0; y < ASSETS_FRAME; ++y)
    {
        for (int32_t x = 0; x < ASSETS_FRAME; ++x)
        {
            const int32_t dx = 2 * x - (ASSETS_FRAME - 1);
            const int32_t dy = 2 * y - (ASSETS_FRAME - 1);
            const int32_t far = 2 * (ASSETS_FRAME - 1) * (ASSETS_FRAME - 1);
            const int32_t k = 31 * (far - (dx * dx + dy * dy)) / far;
            const uint32_t v = (uint32_t)((k << 3) | (k >> 2));
            glow_texels[y * ASSETS_FRAME + x] = (sr_alpha_texel_t)sr_pack_pixel(v, 0, v) | (sr_alpha_texel_t)v << SR_ALPHA_TEXEL_SHIFT;
        }
    }
    glow = (sr_backbuffer_t){ .buffer = (uint8_t*)glow_texels, .width = ASSETS_FRAME, .height = ASSETS_FRAME,
        .pitch = ASSETS_FRAME * sizeof(sr_alpha_texel_t), .scissor_x1 = ASSETS_FRAME - 1, .scissor_y1 = ASSETS_FRAME - 1,
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
    sheets[3] = (sr_sprite_sheet_t){ .image = &glow };
    sprites[0] = (sr_3d_sprite_t){ .sheet = &sheets[0], .size = { SR_FLOAT_TO_FIXED(1.5f), SR_FLOAT_TO_FIXED(1.5f) } };
    sprites[1] = (sr_3d_sprite_t){ .sheet = &sheets[1], .anchor = SR_3D_SPRITE_BOTTOM, .color = SR_PIXEL_CYAN };
    sprites[2] = (sr_3d_sprite_t){ .sheet = &sheets[2], .size = { SR_FIXED_1, SR_FIXED_1 } };
    sprites[3] = (sr_3d_sprite_t){ .sheet = &sheets[3], .size = { SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(2) } };

    const sr_3d_mesh_t* character = &test_character_mesh;
    assets_structs = (assets_set_t){ .cube = cube, .teapot = &utah_teapot_mesh, .character = character, .split = &split,
        .walk = &character->clips[TEST_CHARACTER_CLIP_WALK], .sheet_sprite = &sprites[0], .star_sprite = &sprites[1], .checkerboard_sprite = &sprites[2], .glow_sprite = &sprites[3] };

    // The pack: the meshes, one clip and the sprites by name; their materials, the sheets and
    // the textures through them.
    const sr_assets_entry_t entries[] =
    {
        { SR_ASSETS_TYPE_MESH, "cube", assets_structs.cube },
        { SR_ASSETS_TYPE_MESH, "teapot", assets_structs.teapot },
        { SR_ASSETS_TYPE_MESH, "character", assets_structs.character },
        { SR_ASSETS_TYPE_MESH, "split", assets_structs.split },
        { SR_ASSETS_TYPE_CLIP, "character/walk", assets_structs.walk },
        { SR_ASSETS_TYPE_SPRITE, "squares", assets_structs.sheet_sprite },
        { SR_ASSETS_TYPE_SPRITE, "star", assets_structs.star_sprite },
        { SR_ASSETS_TYPE_SPRITE, "checkerboard", assets_structs.checkerboard_sprite },
        { SR_ASSETS_TYPE_SPRITE, "glow", assets_structs.glow_sprite },
    };
    void* pack;
    uint32_t size;
    bool written = sr_assets_write(entries, sizeof(entries) / sizeof(*entries), allocator, &pack, &size);
    assert(written);
    SR_UNUSED(written);
    const sr_assets_t* assets = sr_assets_load(pack, size, allocator);
    assert(assets != NULL);
    assets_packed = (assets_set_t){
        .cube = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("cube")),
        .teapot = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("teapot")),
        .character = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("character")),
        .split = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("split")),
        .walk = (const sr_3d_animation_clip_t*)sr_assets_get(assets, SR_ASSETS_TYPE_CLIP, sr_assets_hash("character/walk")),
        .sheet_sprite = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("squares")),
        .star_sprite = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("star")),
        .checkerboard_sprite = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("checkerboard")),
        .glow_sprite = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash("glow")) };
}

const sr_font_t* test_assets_font(sr_backbuffer_t* backbuffer, const sr_font_t* font)
{
    assert(backbuffer != NULL && font != NULL);
    static const sr_font_t* fonts[16];
    static const sr_font_t* packed[16];
    uint32_t i = 0;
    while (i < 16 && fonts[i] != NULL && fonts[i] != font) { ++i; }
    assert(i < 16);
    if (fonts[i] == NULL)
    {
        const sr_allocator_t allocator = backbuffer->display->allocator;
        const sr_assets_entry_t entry = { SR_ASSETS_TYPE_FONT, "font", font };
        void* pack;
        uint32_t size;
        bool written = sr_assets_write(&entry, 1, allocator, &pack, &size);
        assert(written);
        SR_UNUSED(written);
        const sr_assets_t* assets = sr_assets_load(pack, size, allocator);
        assert(assets != NULL);
        fonts[i] = font;
        packed[i] = (const sr_font_t*)sr_assets_get(assets, SR_ASSETS_TYPE_FONT, sr_assets_hash("font"));
        assert(packed[i] != NULL);
    }
    return packed[i];
}

// Draws a mesh at (x, y), scaled, turned by the angle about y after a tilt towards the eye.
static void assets_draw(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting,
    const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_fixed_t x, sr_fixed_t y, sr_fixed_t scale, sr_fixed_t sina, sr_fixed_t cosa)
{
    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(20), &tilt_s, &tilt_c);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, x, y, 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_transform_scale(&model, scale, scale, scale);
    sr_3d_draw_mesh(backbuffer, z_buffer, camera, lighting, mesh, pose, &model);
}

void test_3d_assets(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy, bool from_pack)
{
    assert(backbuffer != NULL);
    static sr_3d_z_buffer_t* z_buffer;
    assets_make(backbuffer);
    const assets_set_t* set = from_pack ? &assets_packed : &assets_structs;
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(z_buffer != NULL);
    }

    // The plane through the origin, 12 units away, is 12 units high.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(ASSETS_EYE_Z);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, SR_FIXED_DIV(-ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), ASSETS_EYE_Z);

    // A white light from above, to the right and in front.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    sr_fixed_t s, c;
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(35), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);

    sr_3d_z_buffer_clear(z_buffer);
    assets_draw(backbuffer, z_buffer, &camera, &lighting, set->cube, NULL, SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(2), SR_FIXED_1, sina, cosa);
    assets_draw(backbuffer, z_buffer, &camera, &lighting, set->teapot, NULL, 0, SR_INT32_TO_FIXED(1), SR_FLOAT_TO_FIXED(0.5f), sina, cosa);
    assets_draw(backbuffer, z_buffer, &camera, &lighting, set->split, NULL, SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(2), SR_FIXED_1, -sina, cosa);

    // Walking, from -2 s to 2 s and back with the angle.
    sr_3d_pose_t pose;
    sr_3d_animation_pose(set->walk, 2 * sina, &pose);
    assets_draw(backbuffer, z_buffer, &camera, &lighting, set->character, &pose, 0, SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(3), sina, cosa);

    // The glow last, as blended things are drawn after what they cover.
    sr_3d_sprite_instance_t sprites[4] =
    {
        { .sprite = set->sheet_sprite, .position = { SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(-3), 0 }, .frame = (uint16_t)((sina + SR_FIXED_1) * 2 / SR_FIXED_1 % 4) },
        { .sprite = set->star_sprite, .position = { SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(-4), 0 }, .flags = sina < 0 ? SR_SPRITE_FLIP_X : 0 },
        { .sprite = set->checkerboard_sprite, .position = { SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(-2), SR_FIXED_MUL(cosa, SR_INT32_TO_FIXED(2)) } },
        { .sprite = set->glow_sprite, .position = { SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(-3), SR_FIXED_1 } },
    };
    sr_3d_draw_sprites(backbuffer, z_buffer, &camera, sprites, 4);
}
