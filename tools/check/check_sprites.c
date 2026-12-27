// Part of the check driver (check.c): sprite sheets with a table of frames
// (sr_sprite_sheet_t::frames). The same frames are stored whole in a grid and packed together by
// their rects, and drawn from both: as every type of image, in 2D and 3D, at their own size and
// scaled, mirrored, clipped, smoothed and on a banded display. The pixels must be the same, and in
// 3D a pick must hit the same texels, or next to them (check_3d). The packed image's other texels would all draw, so that one
// read outside a frame's rect shows.
#include "sr_3d.h"
#include "check_sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FRAME_W = 17, FRAME_H = 13, FRAMES_COUNT = 5, GRID_COLUMNS = 3, GRID_ROWS = 2 };
enum { PACKED_W = 48, PACKED_H = 40, SCREEN_W = 128, SCREEN_H = 64 };
enum { SHEET_WHOLE, SHEET_PACKED, SHEET_MARGIN, SHEETS_COUNT };
enum { FORMAT_KEYED, FORMAT_ALPHA, FORMAT_LSB, FORMAT_MSB, FORMATS_COUNT };
static const char* const format_names[FORMATS_COUNT] = { "a keyed pixmap", "an alpha pixmap", "an LSB bitmap", "an MSB bitmap" };

static bool failed;
static uint32_t seed;
static sr_pixel_t screen[SCREEN_H][SCREEN_W];   // What the banded displays sent.

static void* sprites_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void sprites_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

static const sr_allocator_t allocator = { { NULL }, &sprites_allocate, &sprites_free, NULL };

static void sprites_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    for (int32_t row = 0; row < h; ++row) { memcpy(&screen[y + row][x], (const uint8_t*)pixels + row * pitch, w * sizeof(sr_pixel_t)); }
}

// A number from 0 to under n.
static int32_t random_under(int32_t n)
{
    seed = seed * 1664525u + 1013904223u;
    return (int32_t)((seed >> 8) % (uint32_t)n);
}

// The same from low to under high, in sr_fixed_t.
static sr_fixed_t random_between(int32_t low, int32_t high)
{
    return SR_INT32_TO_FIXED(low) + random_under(SR_INT32_TO_FIXED(high - low));
}

// Whether a frame has a pixel there: a blob with holes, a corner's pixel, a strip down the left edge,
// none, and all over.
static bool frame_has(int32_t frame, int32_t x, int32_t y)
{
    switch (frame)
    {
        case 0: return x >= 5 && x <= 11 && y >= 3 && y <= 9 && (x * 3 + y) % 4 != 0;
        case 1: return x == FRAME_W - 1 && y == FRAME_H - 1;
        case 2: return x <= 2 && y <= 10;
        case 3: return false;
        default: return (x + y) % 3 != 0;
    }
}

// Sets a texel of an image: whether it draws, and the colour and alpha of one that does.
static void set_texel(sr_backbuffer_t* image, int32_t x, int32_t y, bool drawn, uint8_t r, uint8_t g, uint8_t b, uint8_t alpha)
{
    if ((image->type & sr_backbuffer_type_alpha) != 0)
    {
        ((sr_alpha_texel_t*)(void*)(image->buffer + y * image->pitch))[x] = sr_alpha_texel(r, g, b, drawn ? alpha : 0);
        return;
    }
    if ((image->type & sr_backbuffer_type_pixmap) != 0)
    {
        ((sr_pixel_t*)(void*)(image->buffer + y * image->pitch))[x] = drawn ? sr_pack_pixel(r, g, b) : image->key;
        return;
    }
    const bool msb = (image->type & sr_backbuffer_type_bitmap_msb) != 0;
    const int32_t bit = msb ? y * image->pitch + x : y * image->pitch * 8 + x;
    const uint8_t mask = (uint8_t)(msb ? 0x80 >> (bit & 7) : 1 << (bit & 7));
    image->buffer[bit >> 3] = (uint8_t)(drawn ? image->buffer[bit >> 3] | mask : image->buffer[bit >> 3] & ~mask);
}

// The table of the frames packed in rows by the box round each one's pixels, or with room round them
// for SR_DRAW_BILINEAR by that and an empty texel each way that the frame has one.
static void pack_frames(sr_sprite_frame_t* frames, bool margin)
{
    int32_t packed_x = 1;
    int32_t packed_y = 1;
    int32_t row_h = 0;
    for (int32_t f = 0; f < FRAMES_COUNT; ++f)
    {
        int32_t x0 = FRAME_W;
        int32_t y0 = FRAME_H;
        int32_t x1 = -1;
        int32_t y1 = -1;
        for (int32_t i = 0; i < FRAME_W * FRAME_H; ++i)
        {
            const int32_t x = i % FRAME_W;
            const int32_t y = i / FRAME_W;
            if (!frame_has(f, x, y)) { continue; }
            if (x < x0) { x0 = x; }
            if (x > x1) { x1 = x; }
            if (y < y0) { y0 = y; }
            if (y > y1) { y1 = y; }
        }
        memset(&frames[f], 0, sizeof(frames[f]));
        if (x1 < 0) { continue; }
        if (margin)
        {
            x0 -= x0 > 0 ? 1 : 0;
            y0 -= y0 > 0 ? 1 : 0;
            x1 += x1 < FRAME_W - 1 ? 1 : 0;
            y1 += y1 < FRAME_H - 1 ? 1 : 0;
        }
        const int32_t w = x1 - x0 + 1;
        const int32_t h = y1 - y0 + 1;
        if (packed_x + w > PACKED_W)
        {
            packed_x = 1;
            packed_y += row_h;
            row_h = 0;
        }
        frames[f].x = (int16_t)packed_x;
        frames[f].y = (int16_t)packed_y;
        frames[f].w = (int16_t)w;
        frames[f].h = (int16_t)h;
        frames[f].offset_x = (int16_t)x0;
        frames[f].offset_y = (int16_t)y0;
        packed_x += w;
        row_h = h > row_h ? h : row_h;
    }
}

// Makes a sheet of the frames, whole in a grid or, with a table, where that has them.
static void make_sheet(sr_sprite_sheet_t* sheet, sr_backbuffer_t* image, uint8_t* bytes, int32_t format, const sr_sprite_frame_t* frames)
{
    const int32_t w = frames != NULL ? PACKED_W : FRAME_W * GRID_COLUMNS;
    const int32_t h = frames != NULL ? PACKED_H : FRAME_H * GRID_ROWS;
    const uint32_t types[FORMATS_COUNT] = { sr_backbuffer_type_pixmap | sr_backbuffer_type_keyed, sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha,
        sr_backbuffer_type_bitmap, sr_backbuffer_type_bitmap | sr_backbuffer_type_bitmap_msb };
    const int32_t pitches[FORMATS_COUNT] = { w * (int32_t)sizeof(sr_pixel_t), w * (int32_t)sizeof(sr_alpha_texel_t), (w + 7) / 8, w };
    memset(image, 0, sizeof(*image));
    image->buffer = bytes;
    image->width = (uint16_t)w;
    image->height = (uint16_t)h;
    image->pitch = (uint16_t)pitches[format];
    image->scissor_x1 = (int16_t)(w - 1);
    image->scissor_y1 = (int16_t)(h - 1);
    image->type = (sr_backbuffer_type_t)(types[format] | sr_backbuffer_type_external);
    image->key = SR_PIXEL_MAGENTA;
    memset(sheet, 0, sizeof(*sheet));
    sheet->image = image;
    sheet->w = FRAME_W;
    sheet->h = FRAME_H;
    sheet->columns = GRID_COLUMNS;
    sheet->count = FRAMES_COUNT;
    sheet->frames = frames;
    for (int32_t i = 0; i < w * h; ++i) { set_texel(image, i % w, i / w, frames != NULL, 255, 255, 255, 255); }
    for (int32_t f = 0; f < FRAMES_COUNT; ++f)
    {
        const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, (uint32_t)f);
        for (int32_t i = 0; i < rect.w * rect.h; ++i)
        {
            const int32_t x = rect.offset_x + i % rect.w;
            const int32_t y = rect.offset_y + i / rect.w;
            set_texel(image, rect.x + i % rect.w, rect.y + i / rect.w, frame_has(f, x, y),
                (uint8_t)(40 + x * 12), (uint8_t)(40 + y * 16), (uint8_t)(60 + f * 30), (uint8_t)(120 + x * 8));
        }
    }
}

static bool rows_equal(const sr_backbuffer_t* a, const uint8_t* b, int32_t pitch)
{
    for (int32_t y = 0; y < SCREEN_H; ++y)
    {
        if (memcmp(a->buffer + y * a->pitch, b + y * pitch, sizeof(sr_pixel_t) * SCREEN_W) != 0) { return false; }
    }
    return true;
}

// Fails unless both targets hold the same pixels, saying so once for each what.
static void expect_equal(const sr_backbuffer_t* const* targets, const char* what, const char* format, int32_t c, uint32_t* wrong)
{
    if (rows_equal(targets[0], targets[1]->buffer, targets[1]->pitch)) { return; }
    if ((*wrong)++ == 0) { fprintf(stderr, "a sheet's table, %s, %s, case %d: drawn otherwise than whole\n", format, what, (int)c); }
    failed = true;
}

static void expect_sent(const sr_backbuffer_t* target, const char* what, const char* format)
{
    if (rows_equal(target, (const uint8_t*)screen, sizeof(screen[0]))) { return; }
    fprintf(stderr, "a sheet's table, %s, %s: a banded display drawn otherwise than whole\n", format, what);
    failed = true;
}

// In 2D: one sprite at a time, then many over each other, which a banded display draws too.
static void check_2d(sr_backbuffer_t* const* targets, const sr_sprite_sheet_t* sheets, const char* format)
{
    enum { CASES = 1500, BANDED = 100 };
    sr_display_t* display = sr_display_create(SCREEN_W, SCREEN_H, 16, allocator, NULL, &sprites_send, NULL, allocator);
    sr_clear(display->backbuffer, SR_PIXEL_BLUE);
    uint32_t wrong = 0;
    for (int32_t c = 0; c < CASES + BANDED; ++c)
    {
        const bool banded = c >= CASES;
        const int16_t x = (int16_t)(random_under(SCREEN_W + 40) - 30);
        const int16_t y = (int16_t)(random_under(SCREEN_H + 30) - 20);
        const bool scaled = random_under(3) != 0;
        const int16_t w = (int16_t)(scaled ? 1 + random_under(70) : 0);
        const int16_t h = (int16_t)(scaled ? 1 + random_under(60) : 0);
        const uint8_t flip = (uint8_t)random_under(4);
        const uint32_t frame = (uint32_t)random_under(FRAMES_COUNT);
        const bool bilinear = random_under(3) == 0;
        const uint16_t flags = (uint16_t)(SR_CLIP_CHECKED_NONE | (bilinear ? SR_DRAW_BILINEAR : 0));
        const bool clipped = !banded && random_under(2) != 0;
        const sr_sprite_sheet_t* const drawn[2] = { &sheets[SHEET_WHOLE], &sheets[bilinear ? SHEET_MARGIN : SHEET_PACKED] };
        for (int32_t k = 0; k < 2; ++k)
        {
            sr_scissor_reset(targets[k]);
            if (c <= CASES) { sr_clear(targets[k], SR_PIXEL_BLUE); }
            if (clipped) { sr_scissor(targets[k], 9, 7, 60, 41); }
            sr_draw_sprite(targets[k], flags, x, y, drawn[k], frame, .w = w, .h = h, .flags = flip, .color = SR_PIXEL_YELLOW);
        }
        if (banded) { sr_draw_sprite(display->backbuffer, flags, x, y, drawn[1], frame, .w = w, .h = h, .flags = flip, .color = SR_PIXEL_YELLOW); }
        expect_equal((const sr_backbuffer_t* const*)targets, "in 2D", format, c, &wrong);
    }
    sr_display_present(display);
    expect_sent(targets[0], "in 2D", format);
    sr_display_destroy(display);
}

// Whether a frame has a texel without a pixel next to one, or is it.
static bool near_empty(int32_t frame, int32_t x, int32_t y)
{
    for (int32_t i = 0; i < 9; ++i)
    {
        const int32_t near_x = x + i % 3 - 1;
        const int32_t near_y = y + i / 3 - 1;
        if (near_x < 0 || near_x >= FRAME_W || near_y < 0 || near_y >= FRAME_H || !frame_has(frame, near_x, near_y)) { return true; }
    }
    return false;
}

// Whether picking a sprite of each sheet through a pixel gives the same: the same texel if exact, or
// else that or the next one, which may be empty.
static bool picks_alike(const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* instances, int32_t x, int32_t y, bool exact, uint32_t* moved)
{
    sr_3d_ray_t ray;
    sr_3d_camera_ray(&ray, camera, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y));
    sr_3d_hit_t hits[2];
    bool picked[2];
    for (int32_t k = 0; k < 2; ++k)
    {
        memset(&hits[k], 0, sizeof(hits[k]));
        hits[k].t = SR_FIXED_MAX;
        picked[k] = sr_3d_pick_sprite(&ray, camera, &instances[k], &hits[k]);
        if (picked[k] && (hits[k].texel[0] >= FRAME_W || hits[k].texel[1] >= FRAME_H || !frame_has(instances[k].frame, hits[k].texel[0], hits[k].texel[1]))) { return false; }
    }
    const int32_t dx = (int32_t)hits[0].texel[0] - hits[1].texel[0];
    const int32_t dy = (int32_t)hits[0].texel[1] - hits[1].texel[1];
    if (picked[0] == picked[1] && hits[0].t == hits[1].t && dx == 0 && dy == 0) { return true; }
    if (exact) { return false; }
    ++*moved;
    if (picked[0] && picked[1]) { return hits[0].t == hits[1].t && dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1; }
    const sr_3d_hit_t* hit = &hits[picked[0] ? 0 : 1];
    return near_empty(instances[0].frame, hit->texel[0], hit->texel[1]);
}

// In 3D, through a camera: sprites as in 2D, with depth, and picks. A frame stored whole that has no
// whole number of pixels can have its last sample fall past its edge, which squeezes the row's samples
// in, so a pixel can then take the next texel. A sprite at its frame's pixel size has whole pixels,
// and aligned says that the scaled ones do too.
static void check_3d(sr_backbuffer_t* const* targets, const sr_sprite_sheet_t* sheets, const char* format, const char* what, const sr_3d_camera_t* camera, bool aligned)
{
    enum { CASES = 600, BANDED = 60, PICKS = 60 };
    sr_3d_z_buffer_t* z_buffers[2] = { sr_3d_z_buffer_create(SCREEN_W, SCREEN_H, allocator), sr_3d_z_buffer_create(SCREEN_W, SCREEN_H, allocator) };
    static sr_3d_sprite_t sprites[2][CASES + BANDED];
    static sr_3d_sprite_instance_t instances[2][CASES + BANDED];
    uint32_t wrong = 0;
    uint32_t mispicked = 0;
    uint32_t moved = 0;
    for (int32_t c = 0; c < CASES + BANDED; ++c)
    {
        const bool scaled = random_under(4) != 0;
        // Aligned, a unit is 16 pixels, and a size an even number of them, as half of it is each side.
        sr_fixed_t position[3] = { random_between(-3, 3), random_between(-2, 2), random_between(-6, 3) };
        sr_fixed_t size[2] = { SR_FIXED_1 / 8 + random_between(0, 4), SR_FIXED_1 / 8 + random_between(0, 4) };
        if (aligned)
        {
            for (int32_t i = 0; i < 2; ++i)
            {
                position[i] &= -(SR_FIXED_1 / 16);
                size[i] &= -(SR_FIXED_1 / 8);
            }
        }
        const uint8_t anchor = (uint8_t)(random_under(2) != 0 ? SR_3D_SPRITE_BOTTOM : SR_3D_SPRITE_CENTER);
        const uint8_t compositing = (uint8_t)((random_under(4) == 0 ? SR_3D_DEPTH_WRITE_OFF : 0) | (random_under(4) == 0 ? SR_3D_DEPTH_TEST_OFF : 0));
        const uint8_t flip = (uint8_t)random_under(4);
        const uint8_t fade = (uint8_t)(random_under(3) == 0 ? random_under(256) : 0);
        const uint16_t frame = (uint16_t)random_under(FRAMES_COUNT);
        for (int32_t k = 0; k < 2; ++k)
        {
            const sr_3d_sprite_t sprite = { .sheet = &sheets[k == 0 ? SHEET_WHOLE : SHEET_PACKED], .size = { scaled ? size[0] : 0, scaled ? size[1] : 0 }, .anchor = anchor, .compositing = compositing, .color = SR_PIXEL_YELLOW };
            const sr_3d_sprite_instance_t instance = { .sprite = &sprites[k][c], .position = { position[0], position[1], position[2] }, .frame = frame, .flags = flip, .fade = fade };
            sprites[k][c] = sprite;
            instances[k][c] = instance;
        }
        if (c >= CASES) { continue; }
        const bool exact = aligned || !scaled;
        for (int32_t k = 0; exact && k < 2; ++k)
        {
            sr_scissor_reset(targets[k]);
            // Aligned, a few over each other, by their depth.
            if (!aligned || c % 4 == 0) { sr_3d_clear(targets[k], z_buffers[k], SR_PIXEL_BLUE); }
            if (c % 3 == 0) { sr_scissor(targets[k], 9, 7, 60, 41); }
            sr_3d_draw_sprites(targets[k], z_buffers[k], camera, &instances[k][c], 1);
        }
        if (exact) { expect_equal((const sr_backbuffer_t* const*)targets, what, format, c, &wrong); }
        // A fully faded sprite isn't picked.
        const sr_3d_sprite_instance_t pair[2] = { instances[0][c], instances[1][c] };
        for (int32_t i = 0; i < PICKS; ++i)
        {
            const int32_t x = random_under(SCREEN_W);
            const int32_t y = random_under(SCREEN_H);
            if (picks_alike(camera, pair, x, y, exact, &moved)) { continue; }
            if (mispicked++ == 0) { fprintf(stderr, "a sheet's table, %s, %s, case %d: picked otherwise than whole at %d, %d\n", format, what, (int)c, (int)x, (int)y); }
            failed = true;
        }
    }
    // Few pixels take the next texel.
    if (moved > CASES * PICKS / 50)
    {
        fprintf(stderr, "a sheet's table, %s, %s: %u of %d picks hit another texel than whole\n", format, what, (unsigned)moved, (int)(CASES * PICKS));
        failed = true;
    }

    sr_display_t* display = sr_display_create(SCREEN_W, SCREEN_H, 16, allocator, NULL, &sprites_send, NULL, allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(SCREEN_W, SCREEN_H, allocator);
    sr_scissor_reset(targets[0]);
    sr_3d_clear(targets[0], z_buffers[0], SR_PIXEL_BLUE);
    sr_3d_draw_sprites(targets[0], z_buffers[0], camera, &instances[1][CASES], BANDED);
    sr_3d_clear(display->backbuffer, z_buffer, SR_PIXEL_BLUE);
    sr_3d_draw_sprites(display->backbuffer, z_buffer, camera, &instances[1][CASES], BANDED);
    sr_display_present(display);
    expect_sent(targets[0], what, format);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_display_destroy(display);
    for (int32_t k = 0; k < 2; ++k) { sr_3d_z_buffer_destroy(z_buffers[k]); }
}

// A camera in perspective, an orthographic one, both askew, and an orthographic one whose pixels are
// sixteenths of a unit.
static void make_cameras(sr_3d_camera_t cameras[3])
{
    memset(cameras, 0, 3 * sizeof(*cameras));
    const sr_fixed_t eye[3] = { SR_FLOAT_TO_FIXED(1.3f), SR_FLOAT_TO_FIXED(1.7f), SR_FLOAT_TO_FIXED(5.1f) };
    const sr_fixed_t look[3] = { SR_FLOAT_TO_FIXED(0.1f), SR_FLOAT_TO_FIXED(-0.2f), 0 };
    const sr_fixed_t up[3] = { SR_FLOAT_TO_FIXED(0.1f), SR_FIXED_1, 0 };
    for (int32_t i = 0; i < 3; ++i)
    {
        cameras[i].half_width = SR_INT32_TO_FIXED(SCREEN_W / 2);
        cameras[i].half_height = SR_INT32_TO_FIXED(SCREEN_H / 2);
        sr_3d_transform_look_at(&cameras[i].transform, eye, look, up);
    }
    sr_3d_perspective_init(&cameras[0].projection, SR_INT32_TO_FIXED(53), SR_INT32_TO_FIXED(SCREEN_W / SCREEN_H), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(50));
    sr_3d_orthographic_init(&cameras[1].projection, SR_FLOAT_TO_FIXED(7.7f), SR_FLOAT_TO_FIXED(3.85f), 0, SR_INT32_TO_FIXED(50));
    sr_3d_orthographic_init(&cameras[2].projection, SR_INT32_TO_FIXED(SCREEN_W / 16), SR_INT32_TO_FIXED(SCREEN_H / 16), 0, SR_INT32_TO_FIXED(50));
    sr_3d_transform_identity(&cameras[2].transform);
    sr_3d_transform_translate(&cameras[2].transform, 0, 0, SR_INT32_TO_FIXED(10));
}

// One call of sr_internal_sprite_cut(): the edges in pixels, the texel coordinates in quarters.
static void check_cut(const char* what, const int32_t texels_in[2], int32_t first, bool draws, const int32_t edges_out[2], const int32_t texels_out[2])
{
    sr_fixed_t edges[2] = { SR_INT32_TO_FIXED(100), SR_INT32_TO_FIXED(132) };
    sr_fixed_t texels[2] = { texels_in[0] * (SR_FIXED_1 / 4), texels_in[1] * (SR_FIXED_1 / 4) };
    const bool drew = sr_internal_sprite_cut(edges, texels, 16, first, draws ? 8 : 0);
    if (drew == draws && edges[0] == SR_INT32_TO_FIXED(edges_out[0]) && edges[1] == SR_INT32_TO_FIXED(edges_out[1]) &&
        texels[0] == texels_out[0] * (SR_FIXED_1 / 4) && texels[1] == texels_out[1] * (SR_FIXED_1 / 4)) { return; }
    fprintf(stderr, "check_sprites: sr_internal_sprite_cut %s: %s, edges %d and %d, texels %d and %d in 4096ths\n", what, drew ? "true" : "false",
        (int)SR_FIXED_TO_INT32(edges[0]), (int)SR_FIXED_TO_INT32(edges[1]), (int)texels[0], (int)texels[1]);
    failed = true;
}

// The example in sr_internal_sprite_cut()'s comment, then mirrored, then without a texel stored.
static void check_cuts(void)
{
    static const int32_t along[2] = { 1, 65 };      // 0.25 and 16.25.
    static const int32_t mirrored[2] = { 63, -1 };  // 15.75 and -0.25.
    static const int32_t whole[2] = { 100, 132 };
    check_cut("as documented", along, 2, true, (const int32_t[2]) { 104, 120 }, (const int32_t[2]) { 9, 41 });
    check_cut("mirrored", mirrored, 2, true, (const int32_t[2]) { 112, 128 }, (const int32_t[2]) { 39, 7 });
    check_cut("of nothing", along, 2, false, whole, along);
}

bool check_sprites(void)
{
    failed = false;
    check_cuts();
    seed = 4321;
    static uint32_t texels[SHEETS_COUNT][PACKED_W * PACKED_H];
    sr_backbuffer_t* targets[2] = { sr_pixmap_create(SCREEN_W, SCREEN_H, NULL, allocator, allocator), sr_pixmap_create(SCREEN_W, SCREEN_H, NULL, allocator, allocator) };
    sr_sprite_frame_t packed[FRAMES_COUNT];
    sr_sprite_frame_t with_margin[FRAMES_COUNT];
    pack_frames(packed, false);
    pack_frames(with_margin, true);
    sr_3d_camera_t cameras[3];
    make_cameras(cameras);
    for (int32_t format = 0; format < FORMATS_COUNT; ++format)
    {
        sr_backbuffer_t images[SHEETS_COUNT];
        sr_sprite_sheet_t sheets[SHEETS_COUNT];
        make_sheet(&sheets[SHEET_WHOLE], &images[SHEET_WHOLE], (uint8_t*)texels[SHEET_WHOLE], format, NULL);
        make_sheet(&sheets[SHEET_PACKED], &images[SHEET_PACKED], (uint8_t*)texels[SHEET_PACKED], format, packed);
        make_sheet(&sheets[SHEET_MARGIN], &images[SHEET_MARGIN], (uint8_t*)texels[SHEET_MARGIN], format, with_margin);
        check_2d(targets, sheets, format_names[format]);
        check_3d(targets, sheets, format_names[format], "in 3D, in perspective", &cameras[0], false);
        check_3d(targets, sheets, format_names[format], "in 3D, orthographic", &cameras[1], false);
        check_3d(targets, sheets, format_names[format], "in 3D, on whole pixels", &cameras[2], true);
    }
    for (int32_t k = 0; k < 2; ++k) { sr_backbuffer_destroy(targets[k]); }
    return !failed;
}
