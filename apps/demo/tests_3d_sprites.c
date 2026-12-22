#include "tests.h"
#include "sr_3d.h"
#include "cube.h"
#include <string.h>

/*
 * test_3d_sprites: sprites in 2D and 3D, the camera circling a forest with the angle:
 *
 * - A floor (a flattened cube, its checkerboard repeated) and a cube turning at its centre.
 * - Trees: a keyed pixmap, scaled in world units and standing on the floor
 *   (SR_3D_SPRITE_BOTTOM), every other one mirrored. Two stand outside the camera's circle, so
 *   that at some angles they are behind it and dropped.
 * - An explosion over the cube: a sheet of 8 frames in two rows, animated by frame, with depth
 *   writes off, so that the trees behind it still show through its keyed pixels.
 * - Labels at their frame's size whatever the distance: a bitmap with its first pixel in each
 *   byte's lowest bit over the cube, drawn over everything (depth testing off), and one with its
 *   first pixel in the highest bit, mirrored top to bottom, over a tree, depth tested.
 * - In 2D over the top left corner: the explosion's sheet at its frame's size, at twice it
 *   mirrored, a tree mirrored top to bottom and a label mirrored left to right.
 * - Picking (sr_3d_pick_sprite with sr_3d_pick_mesh): a press selects the sprite drawn there,
 *   which is then drawn a quarter bigger if scaled, red if a bitmap (test_3d_sprites_press);
 *   test_3d_sprites_picking draws dots over the scene coloured by what each point shows.
 *
 * The meshes and sprites go to the backbuffer in four calls, meshes and sprites in turn, so
 * that a display queues them in four groups; the halves prepare the same four into a triangle
 * list of band_count bands, which draws the same pixels. Laid out from the backbuffer's size;
 * panning moves the eye. Its images, z-buffer and list are made on first use through the
 * backbuffer's allocator, the z-buffer again when the backbuffer's size changes.
 */

#define SPRITES_TREES 12
#define SPRITES_SHEET_FRAMES 8
#define SPRITES_SHEET_COLUMNS 4
#define SPRITES_FRAME_SIZE 20
#define SPRITES_EYE_DISTANCE SR_INT32_TO_FIXED(9)

static sr_backbuffer_t* sprites_tree_image;
static sr_backbuffer_t* sprites_sheet_image;
static sr_backbuffer_t* sprites_label_lsb;
static sr_backbuffer_t* sprites_label_msb;
static sr_3d_z_buffer_t* sprites_z_buffer;
static sr_3d_triangle_list_t* sprites_list;
static uint16_t sprites_bands;
static uint32_t sprites_frame;
// The sprite selected (test_3d_sprites_press): an index into the trees, then the others; or -1.
static int32_t sprites_selected = -1;

// A star, 8 by 8, a byte a row: bit 0 leftmost (LSB), then bit 7 leftmost (MSB).
static uint8_t sprites_star_lsb[8] = { 0x18, 0x18, 0xff, 0x7e, 0x3c, 0x7e, 0xe7, 0xc3 };
static uint8_t sprites_star_msb[8];

static sr_backbuffer_t* sprites_pixmap(sr_backbuffer_t* backbuffer, uint16_t w, uint16_t h)
{
    sr_backbuffer_t* image = sr_pixmap_create(w, h, NULL, backbuffer->display->allocator, backbuffer->display->allocator);
    assert(image != NULL);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    sr_clear(image, image->key);
    return image;
}

static void sprites_images(sr_backbuffer_t* backbuffer)
{
    if (sprites_tree_image != NULL) { return; }

    // A tree, 24 by 40: a trunk under a canopy of three circles.
    sr_backbuffer_t* tree = sprites_tree_image = sprites_pixmap(backbuffer, 24, 40);
    sr_fill_rect(tree, SR_CLIP_CHECKED_NONE, 10, 26, 4, 14, sr_pack_pixel(110, 70, 30));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 2, 10, 20, 20, sr_pack_pixel(30, 120, 40));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 5, 1, 14, 14, sr_pack_pixel(50, 160, 60));
    sr_fill_circle(tree, SR_CLIP_CHECKED_NONE, 12, 12, 9, 9, sr_pack_pixel(90, 190, 80));

    // The explosion: 8 frames of 20 by 20, 4 to a row, a pixel apart, growing then fading.
    const int16_t stride = SPRITES_FRAME_SIZE + 1;
    sr_backbuffer_t* sheet = sprites_sheet_image = sprites_pixmap(backbuffer, SPRITES_SHEET_COLUMNS * stride - 1, 2 * stride - 1);
    for (int32_t frame = 0; frame < SPRITES_SHEET_FRAMES; ++frame)
    {
        const int16_t x = (int16_t)((frame % SPRITES_SHEET_COLUMNS) * stride);
        const int16_t y = (int16_t)((frame / SPRITES_SHEET_COLUMNS) * stride);
        const int16_t size = (int16_t)(6 + frame * 2);
        const int16_t at = (int16_t)((SPRITES_FRAME_SIZE - size) / 2);
        const uint8_t fade = (uint8_t)(255 - frame * 24);
        sr_fill_circle(sheet, SR_CLIP_CHECKED_NONE, (int16_t)(x + at), (int16_t)(y + at), size, size, sr_pack_pixel(fade, (uint8_t)(fade / 3), 20));
        sr_fill_circle(sheet, SR_CLIP_CHECKED_NONE, (int16_t)(x + at + size / 4), (int16_t)(y + at + size / 4), (int16_t)(size / 2), (int16_t)(size / 2), sr_pack_pixel(255, fade, 60));
    }

    for (int32_t row = 0; row < 8; ++row)
    {
        uint32_t reversed = 0;
        for (int32_t bit = 0; bit < 8; ++bit) { reversed |= ((sprites_star_lsb[row] >> bit) & 1u) << (7 - bit); }
        sprites_star_msb[row] = (uint8_t)reversed;
    }
    sprites_label_lsb = sr_bitmap_create(8, 8, sprites_star_lsb, backbuffer->display->allocator, backbuffer->display->allocator);
    sprites_label_msb = sr_bitmap_create(8, 8, sprites_star_msb, backbuffer->display->allocator, backbuffer->display->allocator);
    assert(sprites_label_lsb != NULL && sprites_label_msb != NULL);
    sprites_label_msb->type = (sr_backbuffer_type_t)(sprites_label_msb->type | sr_backbuffer_type_bitmap_msb);
    sprites_label_msb->pitch = 8;
}

// The camera, circling the forest with the angle, a little above it, and the light; the meshes
// and sprites in the four groups they are drawn in.
typedef struct
{
    sr_3d_camera_t camera;
    sr_3d_lighting_t lighting;
    sr_3d_mesh_instance_t floor;
    sr_3d_mesh_instance_t cube;
    sr_3d_sprite_instance_t trees[SPRITES_TREES];
    sr_3d_sprite_instance_t others[3];
} sprites_scene_t;

// The scene as last drawn or prepared, for picking it.
static sprites_scene_t sprites_last;
static bool sprites_drawn = false;

static void sprites_scene(sprites_scene_t* scene, sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    static sr_3d_material_t floor_material;
    static sr_3d_submesh_t floor_submesh;
    static sr_3d_mesh_t floor_mesh;
    static sr_sprite_sheet_t sheets[4];
    static sr_3d_sprite_t sprites[4];
    static sr_3d_sprite_t selected[4];
    const sr_3d_mesh_t* cube = &cube_mesh;
    if (floor_mesh.submeshes == NULL)
    {
        floor_material = *cube->submeshes[0].material;
        floor_material.texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
        floor_submesh = cube->submeshes[0];
        floor_submesh.material = &floor_material;
        floor_mesh = *cube;
        floor_mesh.submeshes = &floor_submesh;
        floor_mesh.texcoords0_scale = SR_INT32_TO_FIXED(8);
        // A single image, a sheet of 8 frames, and the two labels.
        sheets[0] = (sr_sprite_sheet_t){ .image = sprites_tree_image };
        sheets[1] = (sr_sprite_sheet_t){ .image = sprites_sheet_image, .w = SPRITES_FRAME_SIZE, .h = SPRITES_FRAME_SIZE,
            .stride_x = SPRITES_FRAME_SIZE + 1, .stride_y = SPRITES_FRAME_SIZE + 1, .columns = SPRITES_SHEET_COLUMNS, .count = SPRITES_SHEET_FRAMES };
        sheets[2] = (sr_sprite_sheet_t){ .image = sprites_label_lsb };
        sheets[3] = (sr_sprite_sheet_t){ .image = sprites_label_msb };
        sprites[0] = (sr_3d_sprite_t){ .sheet = &sheets[0], .size = { SR_FLOAT_TO_FIXED(1.2f), SR_INT32_TO_FIXED(2) }, .anchor = SR_3D_SPRITE_BOTTOM };
        sprites[1] = (sr_3d_sprite_t){ .sheet = &sheets[1], .size = { SR_FLOAT_TO_FIXED(1.6f), SR_FLOAT_TO_FIXED(1.6f) }, .compositing = SR_3D_DEPTH_WRITE_OFF };
        sprites[2] = (sr_3d_sprite_t){ .sheet = &sheets[2], .compositing = SR_3D_DEPTH_TEST_OFF, .color = SR_PIXEL_WHITE };
        sprites[3] = (sr_3d_sprite_t){ .sheet = &sheets[3], .anchor = SR_3D_SPRITE_BOTTOM, .color = SR_PIXEL_YELLOW };
        // Each as it is drawn selected: a quarter bigger if scaled, red if a bitmap.
        for (int32_t i = 0; i < 4; ++i)
        {
            selected[i] = sprites[i];
            selected[i].size[0] = sprites[i].size[0] + sprites[i].size[0] / 4;
            selected[i].size[1] = sprites[i].size[1] + sprites[i].size[1] / 4;
            selected[i].color = SR_PIXEL_RED;
        }
    }

    // The backbuffer's height in pixels per unit at a unit's distance.
    sr_3d_camera_t* camera = &scene->camera;
    camera->half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera->projection.x_scale = SR_FIXED_DIV(focal, camera->half_width);
    camera->projection.y_scale = SR_FIXED_DIV(focal, camera->half_height);
    // Panning moves the eye and what it looks at, by as much as moves the forest's centre by ox
    // and oy pixels, roughly.
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(SPRITES_EYE_DISTANCE);
    const sr_fixed_t pan_x = SR_FIXED_DIV(-ox, pixels_per_unit);
    const sr_fixed_t pan_y = SR_FIXED_DIV(oy, pixels_per_unit);
    const sr_fixed_t eye[3] = { SR_FIXED_MUL(sina, SPRITES_EYE_DISTANCE) + SR_FIXED_MUL(cosa, pan_x), SR_INT32_TO_FIXED(3) + pan_y, SR_FIXED_MUL(cosa, SPRITES_EYE_DISTANCE) - SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t target[3] = { SR_FIXED_MUL(cosa, pan_x), SR_FIXED_1 + pan_y, -SR_FIXED_MUL(sina, pan_x) };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera->transform, eye, target, up);

    memset(&scene->lighting, 0, sizeof(scene->lighting));
    sr_3d_light_t* light = &scene->lighting.lights[0];
    light->color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    sr_fixed_t s, c;
    sr_3d_transform_identity(&light->transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&light->transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(50), &s, &c);
    sr_3d_transform_rotate_x(&light->transform, -s, c);

    // The floor's top at y = 0, 14 units across; the cube on it, turning.
    const sr_fixed_t* extents = cube->positions_extents;
    memset(&scene->floor, 0, sizeof(scene->floor));
    scene->floor.mesh = &floor_mesh;
    sr_3d_transform_identity(&scene->floor.model);
    sr_3d_transform_translate(&scene->floor.model, 0, -SR_FIXED_MUL(extents[1], SR_FIXED_1 / 10), 0);
    sr_3d_transform_scale(&scene->floor.model, SR_FIXED_DIV(SR_INT32_TO_FIXED(7), extents[0]), SR_FIXED_1 / 10, SR_FIXED_DIV(SR_INT32_TO_FIXED(7), extents[2]));
    memset(&scene->cube, 0, sizeof(scene->cube));
    scene->cube.mesh = cube;
    const sr_fixed_t cube_scale = SR_FIXED_DIV(SR_FLOAT_TO_FIXED(0.6f), extents[1]);
    sr_3d_transform_identity(&scene->cube.model);
    sr_3d_transform_translate(&scene->cube.model, 0, SR_FLOAT_TO_FIXED(0.6f), 0);
    sr_3d_transform_rotate_y(&scene->cube.model, cosa, sina);
    sr_3d_transform_scale(&scene->cube.model, cube_scale, cube_scale, cube_scale);

    // Ten trees in a ring of 3.5 units, every other one mirrored, and two beyond the eye's.
    for (int32_t i = 0; i < SPRITES_TREES; ++i)
    {
        sr_3d_sprite_instance_t* tree = &scene->trees[i];
        memset(tree, 0, sizeof(*tree));
        tree->sprite = &sprites[0];
        const bool far = i >= SPRITES_TREES - 2;
        sr_maths_trig(SR_INT32_TO_FIXED(far ? 90 + (i - (SPRITES_TREES - 2)) * 140 : i * 36), &s, &c);
        const sr_fixed_t radius = far ? SR_INT32_TO_FIXED(11) : SR_FLOAT_TO_FIXED(3.5f);
        tree->position[0] = SR_FIXED_MUL(s, radius);
        tree->position[2] = SR_FIXED_MUL(c, radius);
        tree->flags = (i & 1) != 0 ? SR_SPRITE_FLIP_X : 0;
    }
    // The explosion over the cube, a label over the cube and one over the first tree.
    const sr_3d_sprite_instance_t others[3] = {
        { &sprites[1], { 0, SR_FLOAT_TO_FIXED(1.6f), 0 }, (uint16_t)(frame % SPRITES_SHEET_FRAMES), 0 },
        { &sprites[2], { 0, SR_FLOAT_TO_FIXED(2.8f), 0 }, 0, 0 },
        { &sprites[3], { scene->trees[0].position[0], SR_FLOAT_TO_FIXED(2.2f), scene->trees[0].position[2] }, 0, SR_SPRITE_FLIP_Y },
    };
    memcpy(scene->others, others, sizeof(others));
    if (sprites_selected >= 0)
    {
        sr_3d_sprite_instance_t* chosen = sprites_selected < SPRITES_TREES ? &scene->trees[sprites_selected] : &scene->others[sprites_selected - SPRITES_TREES];
        chosen->sprite = &selected[chosen->sprite - sprites];
    }
}

// What the ray through a point of the backbuffer shows, the nearest of the meshes and sprites: 0
// for the floor, 1 for the cube, then from 2 the trees and the others; or -1 for nothing.
static int32_t sprites_pick(const sprites_scene_t* scene, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit)
{
    sr_3d_ray_t ray;
    sr_3d_camera_ray(&ray, &scene->camera, x, y);
    hit->t = SR_FIXED_MAX;
    int32_t picked = -1;
    if (sr_3d_pick_mesh(&ray, scene->floor.mesh, NULL, &scene->floor.model, hit)) { picked = 0; }
    if (sr_3d_pick_mesh(&ray, scene->cube.mesh, NULL, &scene->cube.model, hit)) { picked = 1; }
    for (int32_t i = 0; i < SPRITES_TREES; ++i)
    {
        if (sr_3d_pick_sprite(&ray, &scene->camera, &scene->trees[i], hit)) { picked = 2 + i; }
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        if (sr_3d_pick_sprite(&ray, &scene->camera, &scene->others[i], hit)) { picked = 2 + SPRITES_TREES + i; }
    }
    return picked;
}

void test_3d_sprites_press(int32_t x, int32_t y)
{
    if (!sprites_drawn) { return; }
    sr_3d_hit_t hit;
    const int32_t picked = sprites_pick(&sprites_last, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), &hit);
    sprites_selected = picked >= 2 ? picked - 2 : -1;
}

// The 2D sprites, over the top left corner of the backbuffer.
static void sprites_2d(sr_backbuffer_t* backbuffer, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    const sr_sprite_sheet_t sheet = { .image = sprites_sheet_image, .w = SPRITES_FRAME_SIZE, .h = SPRITES_FRAME_SIZE,
        .stride_x = SPRITES_FRAME_SIZE + 1, .stride_y = SPRITES_FRAME_SIZE + 1, .columns = SPRITES_SHEET_COLUMNS, .count = SPRITES_SHEET_FRAMES };
    const sr_sprite_sheet_t tree = { .image = sprites_tree_image };
    const sr_sprite_sheet_t label = { .image = sprites_label_lsb };
    const int16_t x = (int16_t)(8 + SR_FIXED_TO_INT32(ox));
    const int16_t y = (int16_t)(8 + SR_FIXED_TO_INT32(oy));
    const uint32_t f = frame % SPRITES_SHEET_FRAMES;
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &sheet, f);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + 24), y, &sheet, f, .w = 2 * SPRITES_FRAME_SIZE, .h = 2 * SPRITES_FRAME_SIZE, .flags = SR_SPRITE_FLIP_X);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + 68), y, &tree, 0, .flags = SR_SPRITE_FLIP_Y);
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x + 96), y, &label, 0, .flags = SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y, .color = SR_PIXEL_CYAN);
}

static void sprites_z_buffer_for(sr_backbuffer_t* backbuffer)
{
    if (sprites_z_buffer == NULL || sprites_z_buffer->width != backbuffer->width || sprites_z_buffer->height != backbuffer->height)
    {
        if (sprites_z_buffer != NULL) { sr_3d_z_buffer_destroy(sprites_z_buffer); }
        sprites_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(sprites_z_buffer != NULL);
    }
}

void test_3d_sprites(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    sprites_images(backbuffer);
    sprites_z_buffer_for(backbuffer);
    sprites_scene_t scene;
    sprites_scene(&scene, backbuffer, sina, cosa, frame, ox, oy);
    sr_3d_clear(backbuffer, sprites_z_buffer, sr_pack_pixel(90, 140, 200));
    sr_3d_draw_mesh(backbuffer, sprites_z_buffer, &scene.camera, &scene.lighting, scene.floor.mesh, NULL, &scene.floor.model);
    sr_3d_draw_sprites(backbuffer, sprites_z_buffer, &scene.camera, scene.trees, SPRITES_TREES);
    sr_3d_draw_mesh(backbuffer, sprites_z_buffer, &scene.camera, &scene.lighting, scene.cube.mesh, NULL, &scene.cube.model);
    sr_3d_draw_sprites(backbuffer, sprites_z_buffer, &scene.camera, scene.others, 3);
    sprites_2d(backbuffer, frame, ox, oy);
    sprites_last = scene;
    sprites_drawn = true;
}

void test_3d_sprites_picking(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy)
{
    test_3d_sprites(backbuffer, sina, cosa, frame, ox, oy);
    // Shaded towards the camera: sprites face it.
    const sr_fixed_t (*m)[3] = sprites_last.camera.transform.m;
    const sr_fixed_t towards_camera[3] = { m[0][2], m[1][2], m[2][2] };
    for (int32_t y = 4; y < backbuffer->height; y += 8)
    {
        for (int32_t x = 4; x < backbuffer->width; x += 8)
        {
            sr_3d_hit_t hit;
            const int32_t picked = sprites_pick(&sprites_last, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), &hit);
            test_3d_pick_dot(backbuffer, x, y, 3, picked, &hit, towards_camera);
        }
    }
}

void test_3d_sprites_prepare(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, uint32_t frame, sr_fixed_t ox, sr_fixed_t oy, uint16_t band_count, sr_run_parallel_t run)
{
    assert(backbuffer != NULL);
    sprites_images(backbuffer);
    sprites_z_buffer_for(backbuffer);
    if (sprites_list == NULL || band_count != sprites_bands)
    {
        sr_3d_triangle_list_destroy(sprites_list);
        sprites_list = sr_3d_triangle_list_create(backbuffer->display->allocator, band_count);
        assert(sprites_list != NULL);
        sprites_bands = band_count;
    }
    sr_3d_triangle_list_clear(sprites_list);
    sprites_frame = frame;
    sprites_scene_t scene;
    sprites_scene(&scene, backbuffer, sina, cosa, frame, ox, oy);
    sr_3d_z_buffer_clear(sprites_z_buffer);
    sr_3d_prepare_meshes(sprites_list, backbuffer, sprites_z_buffer, &scene.camera, &scene.lighting, &scene.floor, 1, .run = run);
    sr_3d_prepare_sprites(sprites_list, backbuffer, sprites_z_buffer, &scene.camera, scene.trees, SPRITES_TREES);
    sr_3d_prepare_meshes(sprites_list, backbuffer, sprites_z_buffer, &scene.camera, &scene.lighting, &scene.cube, 1, .run = run);
    sr_3d_prepare_sprites(sprites_list, backbuffer, sprites_z_buffer, &scene.camera, scene.others, 3);
    sprites_last = scene;
    sprites_drawn = true;
}

void test_3d_sprites_draw(sr_backbuffer_t* backbuffer, sr_fixed_t ox, sr_fixed_t oy, sr_run_parallel_t run)
{
    assert(backbuffer != NULL && sprites_list != NULL);
    sr_clear(backbuffer, sr_pack_pixel(90, 140, 200));
    sr_3d_draw_triangle_list(sprites_list, backbuffer, .run = run);
    sprites_2d(backbuffer, sprites_frame, ox, oy);
}
