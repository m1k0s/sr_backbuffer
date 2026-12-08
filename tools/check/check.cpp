// The check driver, for coverage.sh and regression.sh: draws every scene the app can show, each
// on its own in frames of its own, at many angles, pans and scissors, on whole-frame, banded and
// resized displays, then the Nuklear demo with the mouse moved and clicked, and hashes what each
// frame sends to the display (64-bit FNV-1a over the rects, and over their pixels a word at a
// time).
//
//   check                 runs every frame, then the perf suite (coverage.sh: what code runs)
//   check --hashes        prints a line per setting and scene: its frames' hashes, folded
//   check --frames        prints a line per frame: setting, scene, index and hash
//   check --counters      prints a line per setting and scene that draws meshes: its frames
//                         and sr_3d.h's counters, summed (SR_3D_PROFILE_COUNTERS builds: the
//                         profile configuration; regression.sh --counters runs it)
//   check --dump DIR ID   writes frames, named setting/scene/index (as --frames prints them),
//                         to DIR as PPM files
//
// To debug a frame, temporary code in the library can test check_frame_selected, true while a
// frame --dump names draws, from its first draw call to the end of its present (a banded
// display draws inside present), and print check_frame_id, which names the frame then drawing:
//
//   extern bool check_frame_selected;
//   if (check_frame_selected) fprintf(stderr, ...);
//
// Only check defines them: such code builds into regression.sh's configurations, not the apps.
//
// It also checks what must hold whatever the golden hashes say: the 3D scene draws the same
// pixels with its list split into 1, 3 or 8 bands, and what draws no pixels (library_checks:
// the creation functions free what they took when an allocation fails, and so on). A run
// that finds otherwise exits with 1.
#include <atomic>
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"
#include "sr_backbuffer.h"
#include "noto_sans_mono_regular_8pt_7b.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "noto_serif_regular_7pt_7b.h"
#include "font8x8_basic.h"
#include "minogram_6x10.h"
#include "cube.h"
#include "utah_teapot.h"
#include "noto_sans_regular_8pt_7b.h"
#include "noto_sans_regular_13pt_7b.h"
#include "noto_serif_regular_12pt_7b.h"
#include "proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "sr_3d.h"
#include "tests_nuklear.h"

static void* allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void deallocate(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

// What a frame draws a scene with.
typedef struct
{
    sr_backbuffer_t* bb;
    sr_backbuffer_t* bitmap;
    sr_backbuffer_t* pixmap;
    int32_t degrees;
    sr_fixed_t s, c, ox, oy;
} frame_t;

typedef struct
{
    const char* name;
    void (*draw)(const frame_t* f);
    bool whole_frame_only;  // draws its 3D list more than once a frame, which a banded display can't
    const char* same_as;    // a scene before it that must draw the same pixels, or NULL
} scene_t;

static const sr_font_t* (*const fonts[])(void) = { noto_sans_mono_regular_8pt_7b, noto_sans_mono_regular_13pt_7b, noto_serif_regular_7pt_7b, font8x8_basic, minogram_6x10, noto_sans_regular_8pt_7b, proggy_clean_8pt_7b, noto_sans_regular_13pt_7b, noto_serif_regular_12pt_7b };

// test_motion with readings that turn with the frame's angle: down going round, the screen
// facing up and down by turns, and the ball round the walls.
static void draw_motion(const frame_t* f)
{
    test_motion_t motion;
    motion.ball_x = f->c;
    motion.ball_y = f->s;
    motion.acceleration[0] = f->s;
    motion.acceleration[1] = f->c * 3 / 2;
    motion.acceleration[2] = -f->s / 2;
    motion.rotation_rate[0] = f->c * 400;
    motion.rotation_rate[1] = -f->s * 200;
    motion.rotation_rate[2] = f->s * 90;
    motion.spin = SR_INT32_TO_FIXED(f->degrees % 360);
    if (motion.spin < 0) { motion.spin += SR_FIXED_360; }
    test_motion(f->bb, &motion, f->ox, f->oy);
}

static void draw_text(const frame_t* f)
{
    for (size_t i = 0; i < sizeof(fonts) / sizeof(*fonts); ++i)
    {
        test_text(f->bb, (i & 1) ? -f->s : f->s, (i & 2) ? -f->c : f->c, f->ox, f->oy, fonts[i]());
    }
}

static void draw_3d_scene_bands(const frame_t* f, uint16_t bands)
{
    test_3d_scene_prepare(f->bb, f->s, f->c, f->ox, f->oy, bands, bands == 1 ? &sr_run_serial : &platform_run_parallel);
    test_3d_scene_draw(f->bb, bands == 1 ? &sr_run_serial : &platform_run_parallel);
}

static void draw_3d_sprites_bands(const frame_t* f, uint16_t bands)
{
    test_3d_sprites_prepare(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy, bands, bands == 1 ? &sr_run_serial : &platform_run_parallel);
    test_3d_sprites_draw(f->bb, f->ox, f->oy, bands == 1 ? &sr_run_serial : &platform_run_parallel);
}

static const scene_t scene_list[] =
{
    { "shapes", [](const frame_t* f) { test_shapes(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "bitmap", [](const frame_t* f) { test_bitmap(f->bb, f->s, f->c, f->ox, f->oy, f->bitmap); }, false, NULL },
    { "pixmap", [](const frame_t* f) { test_pixmap(f->bb, f->s, f->c, f->ox, f->oy, f->pixmap); }, false, NULL },
    { "text", draw_text, false, NULL },
    { "tris", [](const frame_t* f) { test_tris(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "arcs", [](const frame_t* f) { test_arcs(f->bb, SR_INT32_TO_FIXED(f->degrees), f->ox, f->oy); }, false, NULL },
    { "interpolation", [](const frame_t* f) { test_interpolation(f->bb, f->s, f->c, f->ox, f->oy, ((f->degrees / 15) & 1) != 0); }, false, NULL },
    { "rect_multi_color", [](const frame_t* f) { test_rect_multi_color(f->bb, f->ox, f->oy); }, false, NULL },
    { "lines", [](const frame_t* f) { test_lines(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "3d", [](const frame_t* f) { test_3d(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "3d_shading", [](const frame_t* f) { test_3d_shading(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "3d_materials", [](const frame_t* f) { test_3d_materials(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "3d_depth_offset", [](const frame_t* f) { test_3d_depth_offset(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "image_scaling", [](const frame_t* f) { test_image_scaling(f->bb, f->ox, f->oy); }, false, NULL },
    { "aa_lines", [](const frame_t* f) { test_aa_lines(f->bb, f->ox, f->oy); }, false, NULL },
    { "scissor_overhang", [](const frame_t* f) { test_scissor_overhang(f->bb, f->ox, f->oy); }, false, NULL },
    { "text_overhang", [](const frame_t* f) { test_text_overhang(f->bb, f->ox, f->oy); }, false, NULL },
    { "large_gradients", [](const frame_t* f) { test_large_gradients(f->bb, f->ox, f->oy); }, false, NULL },
    { "polygons", [](const frame_t* f) { test_polygons(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "edge_cases", [](const frame_t* f) { test_edge_cases(f->bb, f->s, f->c, f->ox, f->oy, f->pixmap); }, false, NULL },
    { "3d_edge_cases", [](const frame_t* f) { test_3d_edge_cases(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "3d_skinning", [](const frame_t* f) { test_3d_skinning(f->bb, f->s, f->c, f->ox, f->oy); }, false, NULL },
    { "motion", draw_motion, false, NULL },
    { "nuklear_strokes", [](const frame_t* f) { test_nuklear_strokes(f->bb, f->ox, f->oy); }, false, NULL },
    { "nuklear_scissor", [](const frame_t* f) { test_nuklear_scissor(f->bb, f->ox, f->oy); }, false, NULL },
    // The teapot on threads, which splits its prepare (see sr_3d_prepare_meshes), at either size.
    { "3d_teapot_threads", [](const frame_t* f)
        {
            test_3d_teapot_prepare(f->bb, (uint32_t)f->degrees * 100u, NULL, ((f->degrees / 15) & 1) != 0, f->ox, f->oy, 2, &platform_run_parallel);
            test_3d_teapot_draw(f->bb, &platform_run_parallel);
        }, false, NULL },
    { "3d_scene_threads", [](const frame_t* f) { draw_3d_scene_bands(f, 2); }, false, NULL },
    // Turned on top of its animation (as the app turns it by dragging): by the frame's angle
    // about the view's vertical.
    { "3d_teapot_turned", [](const frame_t* f)
        {
            sr_3d_quaternion_t turn;
            sr_3d_quaternion_rotation(&turn, SR_INT32_TO_FIXED(f->degrees), 0, SR_FIXED_1, 0);
            test_3d_teapot(f->bb, (uint32_t)f->degrees * 100u, &turn, false, f->ox, f->oy);
        }, true, NULL },
    { "3d_scene", [](const frame_t* f) { test_3d_scene(f->bb, f->s, f->c, f->ox, f->oy); }, true, NULL },
    // Same_as: must draw the same pixels (checked below), whatever the golden hashes say.
    { "3d_scene_bands1", [](const frame_t* f) { draw_3d_scene_bands(f, 1); }, true, NULL },
    { "3d_scene_bands3", [](const frame_t* f) { draw_3d_scene_bands(f, 3); }, true, "3d_scene_bands1" },
    { "3d_scene_bands8", [](const frame_t* f) { draw_3d_scene_bands(f, 8); }, true, "3d_scene_bands1" },
    // A depth pre-pass (SR_3D_COLOR_WRITE_OFF through sr_3d_draw_mesh's material) changes no pixel.
    { "3d_scene_prepass", [](const frame_t* f) { test_3d_scene_meshes(f->bb, f->s, f->c, f->ox, f->oy, &sr_run_serial, false, true); }, true, "3d_scene_bands1" },
    // Sprites queued by a display with the meshes, and through a list of 1, 3 and 8 bands.
    { "3d_sprites", [](const frame_t* f) { test_3d_sprites(f->bb, f->s, f->c, (uint32_t)f->degrees / 10u, f->ox, f->oy); }, false, NULL },
    { "3d_sprites_bands1", [](const frame_t* f) { draw_3d_sprites_bands(f, 1); }, true, "3d_sprites" },
    { "3d_sprites_bands3", [](const frame_t* f) { draw_3d_sprites_bands(f, 3); }, true, "3d_sprites_bands1" },
    { "3d_sprites_bands8", [](const frame_t* f) { draw_3d_sprites_bands(f, 8); }, true, "3d_sprites_bands1" },
};
enum { SCENE_COUNT = sizeof(scene_list) / sizeof(*scene_list) };

// The settings frames are drawn in, each a line of hashes per scene.
static const char* const setting_names[] = { "frame", "scissors", "banded32", "banded7", "resized", "resized_banded32", "nuklear" };
enum { SETTING_FRAME, SETTING_SCISSORS, SETTING_BANDED32, SETTING_BANDED7, SETTING_RESIZED, SETTING_RESIZED_BANDED32, SETTING_NUKLEAR, SETTING_COUNT };

static const uint64_t fnv_offset = 0xcbf29ce484222325ull;
static const uint64_t fnv_prime = 0x100000001b3ull;

static uint64_t fnv(uint64_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < size; ++i)
    {
        hash = (hash ^ bytes[i]) * fnv_prime;
    }
    return hash;
}

// FNV-1a over 64-bit words, in four lanes that take a word in turn (so that their multiplies
// overlap), the lanes then folded into hash, then the bytes left over: several times as fast
// as fnv over a frame's pixels. A word is read in the host's order: every host the driver
// runs on is little-endian.
static uint64_t fnv_words(uint64_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    uint64_t lanes[4] = { hash, hash ^ 1, hash ^ 2, hash ^ 3 };
    size_t i = 0;
    for (; i + sizeof(lanes) <= size; i += sizeof(lanes))
    {
        for (size_t k = 0; k < 4; ++k)
        {
            uint64_t word;
            memcpy(&word, bytes + i + k * sizeof(word), sizeof(word));
            lanes[k] = (lanes[k] ^ word) * fnv_prime;
        }
    }
    for (size_t k = 0; k < 4; ++k)
    {
        hash = (hash ^ lanes[k]) * fnv_prime;
    }
    return fnv(hash, bytes + i, size - i);
}

static struct
{
    bool print_frames;
    const char* dump_dir;
    char** dump_ids;
    int dump_count;

    uint64_t frame_hash;        // the frame on the screen
    uint32_t sends;             // how many rects have been sent
    uint8_t* capture;           // its RGB pixels, when it's to be dumped
    uint16_t capture_width;
    uint16_t capture_height;

    uint64_t folded[SETTING_COUNT][SCENE_COUNT];
    uint32_t frames[SETTING_COUNT][SCENE_COUNT];
    bool used[SETTING_COUNT][SCENE_COUNT];
    bool failed;
#if SR_3D_PROFILE_COUNTERS
    sr_3d_profile_counters_t counters[SETTING_COUNT][SCENE_COUNT];  // summed over the frames
#endif
} check;

extern "C"
{
bool check_frame_selected;          // the frame drawing is one --dump names
const char* check_frame_id = "";    // setting/scene/index of the frame drawing
}

// Names the next frame a setting's scene draws, for check_frame_id, and says whether --dump
// names it; present() ends it.
static char frame_id[128];

static void begin_frame(uint32_t setting, uint32_t scene)
{
    snprintf(frame_id, sizeof(frame_id), "%s/%s/%u", setting_names[setting], setting == SETTING_NUKLEAR ? "demo" : scene_list[scene].name, (unsigned)check.frames[setting][scene]);
    check_frame_id = frame_id;
    check_frame_selected = false;
    for (int i = 0; i < check.dump_count; ++i)
    {
        check_frame_selected = check_frame_selected || strcmp(check.dump_ids[i], frame_id) == 0;
    }
}

#if SR_3D_PROFILE_COUNTERS
// Adds sr_3d.h's counters, all uint32_t, to a scene's.
static void add_counters(sr_3d_profile_counters_t* sum)
{
    static_assert(sizeof(sr_3d_profile_counters_t) % sizeof(uint32_t) == 0, "the counters are all uint32_t");
    uint32_t* to = (uint32_t*)sum;
    const uint32_t* from = (const uint32_t*)&sr_3d_profile_counters;
    for (size_t i = 0; i < sizeof(sr_3d_profile_counters_t) / sizeof(uint32_t); ++i)
    {
        to[i] += from[i];
    }
}

// A line per setting and scene that drew a mesh: its frames and sr_3d.h's counters, summed.
static void print_scene_counters(void)
{
    for (uint32_t setting = 0; setting < SETTING_NUKLEAR; ++setting)
    {
        for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
        {
            const sr_3d_profile_counters_t* c = &check.counters[setting][scene];
            if (c->meshes == 0)
            {
                continue;
            }
            printf("%s %s frames %u meshes %u culled %u in_view %u triangles %u facing %u clipped %u clip_left %u clip_top %u clip_right %u clip_bottom %u clip_near %u small %u big %u vertices %u spans %u pixels %u textured %u untested %u untouched %u segments_cleared %u\n",
                setting_names[setting], scene_list[scene].name, (unsigned)check.frames[setting][scene], (unsigned)c->meshes, (unsigned)c->meshes_culled, (unsigned)c->meshes_in_view,
                (unsigned)c->triangles, (unsigned)c->facing, (unsigned)c->clipped, (unsigned)c->clipped_by_plane[0], (unsigned)c->clipped_by_plane[1], (unsigned)c->clipped_by_plane[2],
                (unsigned)c->clipped_by_plane[3], (unsigned)c->clipped_by_plane[4], (unsigned)c->small_triangles, (unsigned)c->big_triangles, (unsigned)c->vertices, (unsigned)c->spans,
                (unsigned)c->pixels, (unsigned)c->textured, (unsigned)c->untested, (unsigned)c->untouched, (unsigned)c->segments_cleared);
        }
    }
}
#endif

// The screen the displays send to (their largest size), which keeps what it was sent until
// it's sent something else, as a panel does: a banded display sends only the bands that changed.
enum { CAPTURE_MAX_WIDTH = 900, CAPTURE_MAX_HEIGHT = 500 };
static sr_pixel_t screen[CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT];

static void send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    assert(x >= 0 && y >= 0 && x + w <= CAPTURE_MAX_WIDTH && y + h <= CAPTURE_MAX_HEIGHT);
    ++check.sends;
    for (int32_t row = 0; row < h; ++row)
    {
        memcpy(&screen[(y + row) * CAPTURE_MAX_WIDTH + x], (const uint8_t*)pixels + row * pitch, w * sizeof(sr_pixel_t));
    }
}

// Hashes a rect of the screen, as sending it did before displays skipped bands.
static void hash_screen(int32_t x, int32_t y, int32_t w, int32_t h)
{
    const int32_t rect[4] = { x, y, w, h };
    check.frame_hash = fnv(check.frame_hash, rect, sizeof(rect));
    for (int32_t row = 0; row < h; ++row)
    {
        const sr_pixel_t* line = &screen[(y + row) * CAPTURE_MAX_WIDTH + x];
        check.frame_hash = fnv_words(check.frame_hash, line, w * sizeof(sr_pixel_t));
        if (check.capture != NULL)
        {
            for (int32_t col = 0; col < w; ++col)
            {
                uint8_t* rgb = &check.capture[((y + row) * CAPTURE_MAX_WIDTH + x + col) * 3];
                sr_unpack_pixel(line[col], &rgb[0], &rgb[1], &rgb[2]);
            }
        }
    }
}

static void dump(const char* id, uint16_t width, uint16_t height)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", check.dump_dir, id);
    for (char* c = path + strlen(check.dump_dir) + 1; *c != '\0'; ++c)
    {
        if (*c == '/')
        {
            *c = '-';
        }
    }
    FILE* file = fopen(path, "wb");
    if (file == NULL)
    {
        fprintf(stderr, "can't write %s\n", path);
        check.failed = true;
        return;
    }
    fprintf(file, "P6\n%u %u\n255\n", (unsigned)width, (unsigned)height);
    for (uint32_t row = 0; row < height; ++row)
    {
        fwrite(&check.capture[row * CAPTURE_MAX_WIDTH * 3], 3, width, file);
    }
    fclose(file);
}

// A banded display sends only the bands whose calls changed: none for a frame the same as the
// last, all of them after sr_display_invalidate, and where an image whose version changed is.
static void check_band_skipping(sr_allocator_t a)
{
    sr_display_t* display = sr_display_create(64, 48, 16, a, NULL, &send, NULL, a);
    sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, a, a);
    sr_clear(image, SR_PIXEL_RED);
    // A rect in band 0 and the image in band 1 of 3: how many bands sending it took.
    const auto frame = [&](int16_t rect_y) {
        sr_backbuffer_t* bb = display->backbuffer;
        sr_clear(bb, SR_PIXEL_BLACK);
        sr_fill_rect(bb, SR_CLIP_CHECKED_NONE, 4, rect_y, 8, 4, SR_PIXEL_WHITE);
        sr_draw_image(bb, SR_CLIP_CHECKED_NONE, 20, 20, 8, 8, image, SR_PIXEL_WHITE);
        const uint32_t sends = check.sends;
        sr_display_present(display);
        return check.sends - sends;
    };
    const auto expect = [](const char* what, uint32_t sends, uint32_t expected) {
        if (sends == expected) { return; }
        fprintf(stderr, "band skipping, %s: %u bands sent, expected %u\n", what, (unsigned)sends, (unsigned)expected);
        check.failed = true;
    };
    expect("the first frame", frame(2), 3);
    expect("the same frame", frame(2), 0);
    expect("the rect moved", frame(3), 1);
    sr_display_invalidate(display);
    expect("after sr_display_invalidate", frame(3), 3);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 0, 0, 4, 4, SR_PIXEL_GREEN);
    expect("the image drawn into", frame(3), 1);
    sr_backbuffer_row(image, 7)[0] ^= 1;
    ++image->version;
    expect("the image's pixels changed and its version with them", frame(3), 1);
    expect("the same frame again", frame(3), 0);
    sr_display_resize(display, 64, 40);
    expect("after sr_display_resize", frame(3), 3);
    sr_backbuffer_destroy(image);
    sr_display_destroy(display);

    // A mesh that stands still: its bands are skipped once its triangles are the last frame's.
    display = sr_display_create(64, 48, 16, a, NULL, &send, NULL, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(64, 48, a);
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(32);
    camera.half_height = SR_INT32_TO_FIXED(24);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    sr_3d_light_t light;
    light.color.r = light.color.g = light.color.b = SR_FIXED_1;
    sr_3d_transform_identity(&light.transform);
    // A cube in the top band, or with angle nonzero, turned (rows 4 to 12 or so either way).
    const auto mesh_frame = [&](int32_t angle) {
        sr_backbuffer_t* bb = display->backbuffer;
        sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.6f), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30 + angle), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_clear(bb, z_buffer, SR_PIXEL_BLACK);
        sr_3d_draw_mesh(bb, z_buffer, &camera, &light, cube_mesh(), NULL, &model);
        sr_display_wait(display);
        const uint32_t sends = check.sends;
        sr_display_present(display);
        return check.sends - sends;
    };
    // Its triangles are hashed once what it was drawn from is the last frame's, so a mesh that
    // stops is skipped from its third frame: the second hashes, the first was stamped.
    expect("a mesh, the first frame", mesh_frame(0), 3);
    mesh_frame(0);
    expect("a mesh, the same frame", mesh_frame(0), 0);
    const uint32_t turned = mesh_frame(10);
    if (turned == 0)
    {
        fprintf(stderr, "band skipping, a mesh turned: no bands sent\n");
        check.failed = true;
    }
    mesh_frame(10);
    expect("a mesh, the same frame again", mesh_frame(10), 0);

    // A still mesh whose texture is drawn into: its bands are drawn again, as an image's are.
    sr_backbuffer_t* texture = sr_pixmap_create(8, 8, NULL, a, a);
    sr_clear(texture, SR_PIXEL_RED);
    sr_3d_material_t textured = {};
    textured.ambient.r = textured.ambient.g = textured.ambient.b = SR_FIXED_1;
    textured.diffuse_map = texture;
    const auto textured_frame = [&]() {
        sr_backbuffer_t* bb = display->backbuffer;
        sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.6f), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
        sr_3d_transform_t model;
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_clear(bb, z_buffer, SR_PIXEL_BLACK);
        sr_3d_draw_mesh(bb, z_buffer, &camera, &light, cube_mesh(), NULL, &model, .material = &textured);
        sr_display_wait(display);
        const uint32_t sends = check.sends;
        sr_display_present(display);
        return check.sends - sends;
    };
    textured_frame();
    textured_frame();
    expect("a textured mesh, the same frame", textured_frame(), 0);
    sr_fill_rect(texture, SR_CLIP_CHECKED_NONE, 0, 0, 8, 8, SR_PIXEL_GREEN);
    if (textured_frame() == 0)
    {
        fprintf(stderr, "band skipping, a still mesh's texture drawn into: no bands sent\n");
        check.failed = true;
    }
    sr_backbuffer_destroy(texture);

    // Meshes and a sprite, three groups prepared at the wait, frame after frame: the list's
    // segments must outlive neither the frames whose bands were skipped nor those drawn whole.
    sr_backbuffer_t* sprite_image = sr_pixmap_create(4, 4, NULL, a, a);
    sr_clear(sprite_image, SR_PIXEL_WHITE);
    const sr_sprite_sheet_t sheet = { .image = sprite_image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet };
    const auto groups_frame = [&](int32_t angle) {
        sr_backbuffer_t* bb = display->backbuffer;
        sr_3d_transform_t model;
        sr_3d_placement_t place = { { 0, SR_FLOAT_TO_FIXED(1.6f), 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 4, SR_FIXED_1 / 4, SR_FIXED_1 / 4 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30 + angle), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_clear(bb, z_buffer, SR_PIXEL_BLACK);
        sr_3d_draw_mesh(bb, z_buffer, &camera, &light, cube_mesh(), NULL, &model);
        const sr_3d_sprite_instance_t instance = { &sprite, { 0, 0, 0 }, 0, 0 };
        sr_3d_draw_sprites(bb, z_buffer, &camera, &instance, 1);
        place.position[1] = -SR_FLOAT_TO_FIXED(1.6f);
        sr_3d_transform_from_placement(&model, &place);
        sr_3d_draw_mesh(bb, z_buffer, &camera, &light, cube_mesh(), NULL, &model);
        sr_display_wait(display);
        const uint32_t sends = check.sends;
        sr_display_present(display);
        return check.sends - sends;
    };
    const int32_t angles[] = { 0, 0, 0, 20, 20, 40, 40, 40 };
    for (int32_t angle : angles) { groups_frame(angle); }
    expect("meshes and a sprite, the same frame again", groups_frame(40), 0);
    sr_backbuffer_destroy(sprite_image);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_display_destroy(display);
}

// Presents the frame begin_frame began for a setting's scene and adds its hash to theirs.
static uint64_t present(sr_display_t* display, uint32_t setting, uint32_t scene)
{
    check.frames[setting][scene]++;
    char id[128];
    snprintf(id, sizeof(id), "%s", frame_id);
    const bool capture = check_frame_selected;
    if (capture)
    {
        memset(check.capture, 0, CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT * 3);
    }
    uint8_t* const capture_buffer = check.capture;
    check.capture = capture ? capture_buffer : NULL;
    sr_display_present(display);
    check_frame_selected = false;
    check_frame_id = "";
    // The whole screen, in the rects of a display that sends every band.
    check.frame_hash = fnv_offset;
    const int32_t width = display->backbuffer->width;
    const int32_t height = display->backbuffer->height;
    const int32_t rows = display->band_rows == 0 ? height : display->band_rows;
    for (int32_t y = 0; y < height; y += rows)
    {
        hash_screen(0, y, width, y + rows <= height ? rows : height - y);
    }
    check.capture = capture_buffer;

    if (capture)
    {
        dump(id, display->backbuffer->width, display->backbuffer->height);
    }
    if (check.print_frames)
    {
        printf("%s %016llx\n", id, (unsigned long long)check.frame_hash);
    }
    if (!check.used[setting][scene])
    {
        check.used[setting][scene] = true;
        check.folded[setting][scene] = fnv_offset;
    }
    check.folded[setting][scene] = fnv(check.folded[setting][scene], &check.frame_hash, sizeof(check.frame_hash));
    return check.frame_hash;
}

// An allocator that fails its countdown'th allocation (0: the first) and no other, or with
// exhausted every one from then on, as a heap that has run out; it counts the blocks it has
// handed out and not had back, and the allocations it refused. Atomic: meshes are prepared on
// threads.
static struct
{
    std::atomic<int32_t> countdown;
    std::atomic<int32_t> live;
    std::atomic<bool> exhausted;
    std::atomic<int32_t> refused;
} failing;

static void* failing_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    const int32_t left = failing.countdown.fetch_sub(1);
    if (left == 0 || (left < 0 && failing.exhausted))
    {
        ++failing.refused;
        return NULL;
    }
    ++failing.live;
    return malloc(size);
}

static void failing_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    if (p != NULL)
    {
        --failing.live;
        free(p);
    }
}

static void fail(const char* what, int32_t allocation)
{
    fprintf(stderr, "%s, failing allocation %d: %d blocks not freed\n", what, (int)allocation, (int)failing.live.load());
    check.failed = true;
}

// Whether the allocation set to fail was made.
static bool allocation_failed(void)
{
    return failing.countdown < 0;
}

// Makes an object with each of its allocations failing in turn, until one is made with none
// failing: it comes back NULL having freed what it took, or made, and destroying it frees the
// rest.
template <typename Create, typename Destroy> static void check_allocation_failures(const char* what, Create create, Destroy destroy)
{
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = allocation;
        failing.live = 0;
        auto* object = create();
        const bool failed = allocation_failed();
        if (object != NULL) { destroy(object); }
        if (failing.live != 0) { fail(what, allocation); }
        if (!failed) { return; }
    }
}

// An allocator that counts its blocks, for its usage: used is the blocks not yet freed, peak
// every block it has allocated.
typedef struct
{
    int32_t allocations;
    int32_t live;
} counted_t;

static void* counted_allocate(sr_handle_t data, size_t size)
{
    counted_t* counted = (counted_t*)data.ptr;
    ++counted->allocations;
    ++counted->live;
    return malloc(size);
}

static void counted_free(sr_handle_t data, void* p)
{
    if (p == NULL) { return; }
    --((counted_t*)data.ptr)->live;
    free(p);
}

static bool counted_usage(sr_handle_t data, sr_allocator_usage_t* usage)
{
    const counted_t* counted = (const counted_t*)data.ptr;
    usage->size = 0;
    usage->used = (size_t)counted->live;
    usage->largest = 0;
    usage->peak = (size_t)counted->allocations;
    return true;
}

static int32_t waits;

static void count_wait(sr_display_t* display)
{
    SR_UNUSED(display);
    ++waits;
}

static void ignore_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    SR_UNUSED(pixels);
    SR_UNUSED(pitch);
    SR_UNUSED(x);
    SR_UNUSED(y);
    SR_UNUSED(w);
    SR_UNUSED(h);
}

// Whether an animator's pose is the one expected, as frames and a blend in 1/4096ths.
static void expect_pose(const char* what, const sr_3d_animator_t* animator, uint32_t frame, uint32_t next_frame, sr_fixed_t blend)
{
    sr_3d_pose_t pose;
    sr_3d_animator_pose(animator, &pose);
    if (pose.frame != frame || pose.next_frame != next_frame || pose.blend != blend)
    {
        fprintf(stderr, "sr_3d_animator, %s: frames %u to %u, blend %d; expected %u to %u, %d\n", what,
                (unsigned)pose.frame, (unsigned)pose.next_frame, (int)pose.blend, (unsigned)frame, (unsigned)next_frame, (int)blend);
        check.failed = true;
    }
}

// Whether an animator's step reported what was expected.
static void expect_events(const char* what, uint32_t events, uint32_t expected)
{
    if (events != expected)
    {
        fprintf(stderr, "sr_3d_animator, %s: events %u, expected %u\n", what, (unsigned)events, (unsigned)expected);
        check.failed = true;
    }
}

// Whether an animator's last step passed each of times, as expected (a string of 0s and 1s).
static void expect_passed(const char* what, const sr_3d_animator_t* animator, const sr_fixed_t* times, uint32_t count, const char* expected)
{
    for (uint32_t i = 0; i < count; ++i)
    {
        if (sr_3d_animator_passed(animator, times[i]) != (expected[i] == '1'))
        {
            fprintf(stderr, "sr_3d_animator_passed, %s: time %d, expected %c\n", what, (int)times[i], expected[i]);
            check.failed = true;
        }
    }
}

// An animator through its cases, on three clips whose times are exact in fixed point: walk, 4 key
// frames at 2 a second, looping (frames 0 to 3); run, 8 at 4 a second, looping (4 to 11); jump,
// at 0, 0.25 and 1 s, not looping (12 to 14). The animator needs only the clips.
static void animator_checks(void)
{
    static const sr_fixed_t jump_times[] = { 0, SR_FIXED_1 / 4, SR_FIXED_1 };
    static const sr_3d_animation_clip_t clips[] = {
        { NULL, SR_INT32_TO_FIXED(2), 0, 4, true },
        { NULL, SR_INT32_TO_FIXED(4), 4, 8, true },
        { jump_times, 0, 12, 3, false },
    };
    enum { WALK, RUN, JUMP };
    const sr_fixed_t half = SR_FIXED_1 / 2;
    const sr_fixed_t quarter = SR_FIXED_1 / 4;
    const sr_fixed_t eighth = SR_FIXED_1 / 8;
    const sr_fixed_t sixteenth = SR_FIXED_1 / 16;

    sr_3d_animator_t a;
    sr_3d_animator_init(&a, clips, 3, WALK);
    expect_pose("init", &a, 0, 1, 0);
    sr_3d_animator_advance(&a, 3 * quarter);
    expect_pose("walk at 0.75 s", &a, 1, 2, half);

    // In step: walk is nearest its frame 2 of 4, so run starts at its frame 4 of 8, 1 s in, and
    // the blend holds walk's frame 2 meanwhile.
    sr_3d_animator_play(&a, RUN, quarter, SR_3D_PLAY_IN_STEP);
    expect_pose("blend into run, start", &a, 2, 8, 0);
    expect_events("blend into run, half way", sr_3d_animator_advance(&a, eighth), 0);
    expect_pose("blend into run, half way", &a, 2, 8, half);
    expect_events("blend into run, end", sr_3d_animator_advance(&a, 3 * sixteenth), SR_3D_ANIMATOR_BLENDED);
    expect_pose("run after the blend, with the step's rest", &a, 8, 9, quarter);
    a.paused = true;
    expect_events("paused", sr_3d_animator_advance(&a, SR_FIXED_1), 0);
    expect_pose("paused", &a, 8, 9, quarter);
    a.paused = false;
    a.speed = half;
    sr_3d_animator_advance(&a, eighth);
    expect_pose("half speed", &a, 8, 9, half);
    // Steps under 1/4096 s add up. A second at 8000 frames a second, 125 us each, turned into
    // seconds as the apps do (0 or 1 unit a frame, the rest carried), is a quarter second at a
    // quarter speed: to 1.375 s, and as long backwards comes back to 1.125 s.
    const auto second_at_8000_fps = [&a]()
    {
        uint32_t left = 0;
        for (uint32_t frame = 0; frame < 8000; ++frame)
        {
            const uint32_t steps = 125u * (uint32_t)SR_FIXED_1 + left;
            left = steps % 1000000u;
            sr_3d_animator_advance(&a, (sr_fixed_t)(steps / 1000000u));
        }
    };
    a.speed = quarter;
    second_at_8000_fps();
    expect_pose("8000 fps at a quarter speed", &a, 9, 10, half);
    a.speed = -quarter;
    second_at_8000_fps();
    expect_pose("8000 fps backwards at a quarter speed", &a, 8, 9, half);
    a.speed = SR_FIXED_1;

    // Once, from the start: jump plays to its last frame and holds it.
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_ONCE);
    expect_pose("jump, start", &a, 12, 13, 0);
    sr_3d_animator_advance(&a, eighth);
    expect_pose("jump at 0.125 s", &a, 12, 13, half);
    if (sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump finished early\n"); check.failed = true; }
    expect_events("jump to its end", sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2)), SR_3D_ANIMATOR_FINISHED);
    expect_pose("jump held at its end", &a, 14, 14, 0);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump didn't finish\n"); check.failed = true; }
    expect_events("jump held", sr_3d_animator_advance(&a, eighth), 0);

    // A looping clip played once ends back on its first frame; played normally, it wraps.
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_ONCE);
    sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2) + half);
    expect_pose("walk once, held at its end", &a, 0, 1, 0);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: walk played once didn't finish\n"); check.failed = true; }
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_FROM_START);
    expect_events("walk wrapping", sr_3d_animator_advance(&a, SR_INT32_TO_FIXED(2) + half), SR_3D_ANIMATOR_LOOPED);
    expect_pose("walk wrapped", &a, 1, 2, 0);
    if (a.previous_time != 0 || a.time != half) { fprintf(stderr, "sr_3d_animator: walk's times across its wrap\n"); check.failed = true; }
    expect_events("walk within its cycle", sr_3d_animator_advance(&a, quarter), 0);
    {
        // 0.5 to 0.75 s: after its start, up to and including its end.
        const sr_fixed_t times[] = { 0, half, half + sixteenth, 3 * quarter, 3 * quarter + sixteenth };
        expect_passed("walk 0.5 to 0.75 s", &a, times, 5, "00110");
    }
    sr_3d_animator_seek(&a, SR_FIXED_1 + 3 * quarter);
    expect_events("walk round its end", sr_3d_animator_advance(&a, half), SR_3D_ANIMATOR_LOOPED);
    {
        // 1.75 s round to 0.25 s.
        const sr_fixed_t times[] = { SR_FIXED_1, SR_FIXED_1 + 3 * quarter, SR_FIXED_1 + 7 * eighth, 0, quarter, half };
        expect_passed("walk 1.75 round to 0.25 s", &a, times, 6, "001110");
    }
    a.paused = true;
    sr_3d_animator_advance(&a, quarter);
    {
        const sr_fixed_t times[] = { 0, quarter, half };
        expect_passed("walk paused", &a, times, 3, "000");
    }
    a.paused = false;
    if (sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: a looping walk finished\n"); check.failed = true; }
    sr_3d_animator_seek(&a, -half);
    expect_pose("walk sought to -0.5 s", &a, 3, 0, 0);

    // Backwards, a clip that doesn't loop finishes at its start.
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_FROM_START);
    sr_3d_animator_seek(&a, half);
    a.speed = -SR_FIXED_1;
    sr_3d_animator_advance(&a, quarter);
    expect_pose("jump backwards to 0.25 s", &a, 13, 14, 0);
    {
        // 0.5 back to 0.25 s.
        const sr_fixed_t times[] = { half + sixteenth, half, 3 * eighth, quarter, eighth };
        expect_passed("jump 0.5 back to 0.25 s", &a, times, 5, "00110");
    }
    sr_3d_animator_advance(&a, SR_FIXED_1);
    if (!sr_3d_animator_finished(&a)) { fprintf(stderr, "sr_3d_animator: jump backwards didn't finish at its start\n"); check.failed = true; }

    // Backwards from the start: from the end, which a looping clip comes round to a cycle later.
    sr_3d_animator_play(&a, WALK, 0, SR_3D_PLAY_FROM_START);
    expect_pose("walk backwards, start", &a, 0, 1, 0);
    expect_events("walk backwards to 1.75 s", sr_3d_animator_advance(&a, quarter), 0);
    expect_pose("walk backwards at 1.75 s", &a, 3, 0, half);
    expect_events("walk backwards round its start", sr_3d_animator_advance(&a, SR_FIXED_1 + 3 * quarter), SR_3D_ANIMATOR_LOOPED);
    expect_pose("walk backwards round its start", &a, 0, 1, 0);
    {
        // From 1.75 s, not included, back round its start to 2 s.
        const sr_fixed_t times[] = { SR_FIXED_1 + 7 * eighth, SR_FIXED_1 + 3 * quarter, half, 0, SR_FIXED_1 * 2 };
        expect_passed("walk 1.75 s back round to 2 s", &a, times, 5, "00111");
    }
    sr_3d_animator_play(&a, JUMP, 0, SR_3D_PLAY_FROM_START);
    expect_pose("jump backwards, start", &a, 14, 14, 0);
    expect_events("jump backwards to 0.25 s", sr_3d_animator_advance(&a, 3 * quarter), 0);
    expect_pose("jump backwards at 0.25 s", &a, 13, 14, 0);
    expect_events("jump backwards to its start", sr_3d_animator_advance(&a, SR_FIXED_1), SR_3D_ANIMATOR_FINISHED);
    expect_pose("jump backwards at its start", &a, 12, 13, 0);
    a.speed = SR_FIXED_1;
}

// Whether blended values are the ones expected, exactly.
static void expect_values(const char* what, const sr_fixed_t* values, const sr_fixed_t* expected, uint32_t count)
{
    if (memcmp(values, expected, count * sizeof(sr_fixed_t)) != 0)
    {
        fprintf(stderr, "sr_3d_linear_interpolate, %s: not the values expected\n", what);
        check.failed = true;
    }
}

// sr_3d_linear_interpolate at its ends, half way, in place, for one value, far apart and for none.
static void blend_checks(void)
{
    const sr_fixed_t a[3] = { 0, SR_FIXED_1, SR_INT32_TO_FIXED(-3) };
    const sr_fixed_t b[3] = { SR_INT32_TO_FIXED(4), -SR_FIXED_1, SR_INT32_TO_FIXED(5) };
    const sr_fixed_t half[3] = { SR_INT32_TO_FIXED(2), 0, SR_FIXED_1 };
    sr_fixed_t result[3];
    sr_3d_linear_interpolate(result, a, b, 0, 3);
    expect_values("at 0", result, a, 3);
    sr_3d_linear_interpolate(result, a, b, SR_FIXED_1, 3);
    expect_values("at 1", result, b, 3);
    sr_3d_linear_interpolate(result, a, b, SR_FIXED_1 / 2, 3);
    expect_values("half way", result, half, 3);

    sr_fixed_t in_place[3] = { a[0], a[1], a[2] };
    sr_3d_linear_interpolate(in_place, in_place, b, SR_FIXED_1 / 2, 3);
    expect_values("in place", in_place, half, 3);

    const sr_fixed_t one_a = SR_FIXED_1, one_b = SR_INT32_TO_FIXED(2), one_quarter = SR_FIXED_1 + SR_FIXED_1 / 4;
    sr_fixed_t one;
    sr_3d_linear_interpolate(&one, &one_a, &one_b, SR_FIXED_1 / 4, 1);
    expect_values("one value", &one, &one_quarter, 1);

    // Further apart than sr_fixed_t holds: half way is the middle.
    const sr_fixed_t far_a = SR_INT32_TO_FIXED(-400000), far_b = SR_INT32_TO_FIXED(400000), middle = 0;
    sr_fixed_t far;
    sr_3d_linear_interpolate(&far, &far_a, &far_b, SR_FIXED_1 / 2, 1);
    expect_values("far apart", &far, &middle, 1);

    sr_fixed_t untouched = one_a;
    sr_3d_linear_interpolate(&untouched, &one_b, &one_b, SR_FIXED_1, 0);
    expect_values("none", &untouched, &one_a, 1);
}

// What draws no pixels: the attribute steppers, packing ARGB, the creation functions when
// allocations fail, a display resized when they do, the display's wait, a pixmap on the
// caller's pixels, and preparing and drawing meshes when allocations fail.
static void library_checks(void)
{
    // Each stepper against stepping one value at a time.
    for (uint16_t n = 1; n <= 8; ++n)
    {
        void (*const steppers[])(uint32_t, sr_fixed_t*, const sr_fixed_t*) = { sr_attributes_step1, sr_attributes_step2, sr_attributes_step3, sr_attributes_step4, sr_attributes_step5, sr_attributes_step6, sr_attributes_step7, sr_attributes_step8 };
        sr_fixed_t a[8], b[8], expected[8], step[8];
        for (uint32_t i = 0; i < n; ++i)
        {
            a[i] = b[i] = (sr_fixed_t)(i * 1000 - 3000);
            step[i] = (sr_fixed_t)(i * 37 - 100);
            expected[i] = a[i] + step[i];
        }
        steppers[n - 1](n, a, step);
        sr_attributes_step(n, b, step);
        if (memcmp(a, expected, n * sizeof(sr_fixed_t)) != 0 || memcmp(b, expected, n * sizeof(sr_fixed_t)) != 0)
        {
            fprintf(stderr, "sr_attributes_step%u or sr_attributes_step(%u) steps wrongly\n", (unsigned)n, (unsigned)n);
            check.failed = true;
        }
    }
    for (uint16_t n = 9; n <= SR_ATTRIBUTES_MAX_SIZE; n = (uint16_t)(n + 7))
    {
        sr_fixed_t a[SR_ATTRIBUTES_MAX_SIZE], step[SR_ATTRIBUTES_MAX_SIZE];
        for (uint32_t i = 0; i < n; ++i) { a[i] = (sr_fixed_t)i; step[i] = (sr_fixed_t)(2 * i + 1); }
        sr_attributes_step(n, a, step);
        for (uint32_t i = 0; i < n; ++i)
        {
            if (a[i] != (sr_fixed_t)(3 * i + 1))
            {
                fprintf(stderr, "sr_attributes_step(%u) steps wrongly\n", (unsigned)n);
                check.failed = true;
                break;
            }
        }
    }

    uint8_t r, g, b, alpha;
    sr_unpack_pixel_argb(sr_pack_pixel_argb(1, 2, 3, 4), &r, &g, &b, &alpha);
    if (r != 1 || g != 2 || b != 3 || alpha != 4)
    {
        fprintf(stderr, "sr_pack_pixel_argb and sr_unpack_pixel_argb don't round-trip\n");
        check.failed = true;
    }

    const sr_allocator_t f = { { NULL }, &failing_allocate, &failing_free };
    auto destroy_backbuffer = [](sr_backbuffer_t* backbuffer) { sr_backbuffer_destroy(backbuffer); };
    auto destroy_display = [](sr_display_t* display) { sr_display_destroy(display); };
    check_allocation_failures("sr_bitmap_create", [&] { return sr_bitmap_create(40, 30, NULL, f, f); }, destroy_backbuffer);
    check_allocation_failures("sr_pixmap_create", [&] { return sr_pixmap_create(40, 30, NULL, f, f); }, destroy_backbuffer);
    check_allocation_failures("sr_display_create", [&] { return sr_display_create(64, 48, 0, f, NULL, &ignore_send, NULL, f); }, destroy_display);
    check_allocation_failures("sr_display_create, banded", [&] { return sr_display_create(64, 48, 16, f, NULL, &ignore_send, NULL, f); }, destroy_display);
    check_allocation_failures("sr_3d_z_buffer_create", [&] { return sr_3d_z_buffer_create(64, 48, f); }, [](sr_3d_z_buffer_t* z_buffer) { sr_3d_z_buffer_destroy(z_buffer); });
    check_allocation_failures("sr_3d_triangle_list_create", [&] { return sr_3d_triangle_list_create(f, 2); }, [](sr_3d_triangle_list_t* list) { sr_3d_triangle_list_destroy(list); });

    // Sizes the library can't hold: a pixmap or display too wide for its pitch comes back NULL
    // (or isn't resized) with nothing left allocated, and the widest it can hold is made.
    const uint16_t widest = (uint16_t)(INT16_MAX / sizeof(sr_pixel_t));
    failing.countdown = INT32_MAX;
    failing.live = 0;
    sr_backbuffer_t* too_wide = sr_pixmap_create((uint16_t)(widest + 1), 2, NULL, f, f);
    sr_backbuffer_t* wide = sr_pixmap_create(widest, 2, NULL, f, f);
    sr_display_t* too_wide_display = sr_display_create((uint16_t)(widest + 1), 2, 0, f, NULL, &ignore_send, NULL, f);
    sr_display_t* resized_display = sr_display_create(64, 48, 16, f, NULL, &ignore_send, NULL, f);
    const bool resized_too_wide = sr_display_resize(resized_display, (uint16_t)(widest + 1), 48);
    if (too_wide != NULL || wide == NULL || too_wide_display != NULL || resized_too_wide || resized_display->backbuffer->width != 64)
    {
        fprintf(stderr, "sr_pixmap_create, sr_display_create or sr_display_resize: a width of %u at most %u wasn't refused, or %u was\n", (unsigned)(widest + 1), (unsigned)widest, (unsigned)widest);
        check.failed = true;
    }
    if (wide != NULL) { sr_backbuffer_destroy(wide); }
    sr_display_destroy(resized_display);
    if (failing.live != 0) { fail("too wide a pixmap or display", -1); }

    // The same for a z-buffer, and one with no pixels.
    const uint16_t widest_depths = (uint16_t)(INT16_MAX / sizeof(sr_3d_depth_t));
    sr_3d_z_buffer_t* too_wide_depths = sr_3d_z_buffer_create((uint16_t)(widest_depths + 1), 2, f);
    sr_3d_z_buffer_t* no_depths = sr_3d_z_buffer_create(0, 2, f);
    sr_3d_z_buffer_t* wide_depths = sr_3d_z_buffer_create(widest_depths, 2, f);
    if (too_wide_depths != NULL || no_depths != NULL || wide_depths == NULL)
    {
        fprintf(stderr, "sr_3d_z_buffer_create: a width of 0 or %u wasn't refused, or %u was\n", (unsigned)(widest_depths + 1), (unsigned)widest_depths);
        check.failed = true;
    }
    if (wide_depths != NULL) { sr_3d_z_buffer_destroy(wide_depths); }
    if (failing.live != 0) { fail("too wide a z-buffer", -1); }

    // Displays grown with each of the resize's allocations failing in turn: each failure
    // leaves the display as it was, still drawing and presenting.
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        failing.countdown = INT32_MAX;
        failing.live = 0;
        sr_display_t* display = sr_display_create(64, 48, band_rows, f, NULL, &ignore_send, NULL, f);
        for (int32_t allocation = 0;; ++allocation)
        {
            failing.countdown = allocation;
            const bool resized = sr_display_resize(display, 200, 150);
            const bool failed = allocation_failed();
            failing.countdown = INT32_MAX;
            if (!resized && (display->backbuffer->width != 64 || display->backbuffer->height != 48))
            {
                fprintf(stderr, "sr_display_resize, failing allocation %d, %s: the display changed size\n", (int)allocation, band_rows != 0 ? "banded" : "whole-frame");
                check.failed = true;
            }
            sr_clear(display->backbuffer, SR_PIXEL_BLUE);
            sr_fill_rect(display->backbuffer, SR_CLIP_CHECKED_NONE, 10, 10, 300, 300, SR_PIXEL_RED);
            sr_display_present(display);
            if (!failed) { break; }
        }
        sr_display_destroy(display);
        if (failing.live != 0) { fail("sr_display_resize", -1); }
    }

    // The display's wait: for a whole-frame display, by sr_display_wait and before each
    // present; for a banded one (whose send waits for itself) only when it is destroyed.
    sr_allocator_t a = { { NULL }, &allocate, &deallocate };
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        waits = 0;
        sr_display_t* display = sr_display_create(64, 48, band_rows, a, NULL, &ignore_send, &count_wait, a);
        sr_display_present(display);
        sr_display_wait(display);
        sr_display_destroy(display);
        if (waits != (band_rows == 0 ? 3 : 1))
        {
            fprintf(stderr, "sr_display_wait, %s: %d waits for a present, a wait and a destroy\n", band_rows != 0 ? "banded" : "whole-frame", (int)waits);
            check.failed = true;
        }
    }

    // A display keeps the pixel allocator it was given, whose usage tells what it holds, and
    // grows its pixels through it; an allocator without a usage function can't tell.
    for (uint16_t band_rows = 0; band_rows <= 16; band_rows = (uint16_t)(band_rows + 16))
    {
        counted_t counted = { 0, 0 };
        const sr_allocator_t c = { { &counted }, &counted_allocate, &counted_free, &counted_usage };
        sr_display_t* display = sr_display_create(64, 48, band_rows, c, NULL, &ignore_send, NULL, a);
        const size_t pixmaps = band_rows != 0 ? 2 : 1;
        sr_allocator_usage_t created = { 0, 0, 0, 0 };
        sr_allocator_usage_t resized = { 0, 0, 0, 0 };
        sr_allocator_usage_t other = { 1, 2, 3, 4 };
        const bool told = sr_allocator_usage(&display->pixel_allocator, &created);
        const bool grew = sr_display_resize(display, 200, 150);
        const bool told_resized = sr_allocator_usage(&display->pixel_allocator, &resized);
        const bool other_told = sr_allocator_usage(&display->allocator, &other);
        sr_display_destroy(display);
        if (!told || created.used != pixmaps || created.peak != pixmaps || !grew || !told_resized || resized.used != pixmaps || resized.peak != 2 * pixmaps ||
            other_told || other.size != 1 || other.peak != 4 || counted.live != 0)
        {
            fprintf(stderr, "sr_allocator_usage, %s: the display's pixel allocator isn't the one it was given, or usage is wrong\n", band_rows != 0 ? "banded" : "whole-frame");
            check.failed = true;
        }
    }

    // A pixmap drawing into the caller's pixels, which destroying it leaves alone.
    sr_pixel_t pixels[8 * 4];
    memset(pixels, 0, sizeof(pixels));
    sr_backbuffer_t* external = sr_pixmap_create(8, 4, (uint8_t*)pixels, a, a);
    sr_fill_rect(external, SR_CLIP_CHECKED_NONE, 2, 1, 3, 2, SR_PIXEL_RED);
    sr_backbuffer_destroy(external);
    if (pixels[1 * 8 + 2] != SR_PIXEL_RED || pixels[1 * 8 + 1] != 0)
    {
        fprintf(stderr, "sr_pixmap_create: a pixmap on the caller's pixels doesn't draw into them\n");
        check.failed = true;
    }

    // sr_3d_prepare_meshes and drawing the list with each of their allocations failing in turn:
    // they draw what fits, and destroying the list frees everything.
    sr_backbuffer_t* target = sr_pixmap_create(64, 48, NULL, a, a);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(64, 48, a);
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(32);
    camera.half_height = SR_INT32_TO_FIXED(24);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1 / 2, SR_INT32_TO_FIXED(100));
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(5));
    sr_3d_light_t light;
    light.color.r = light.color.g = light.color.b = SR_FIXED_1;
    sr_3d_transform_identity(&light.transform);
    sr_3d_mesh_instance_t instances[3];
    for (int32_t i = 0; i < 3; ++i)
    {
        instances[i].mesh = cube_mesh();
        instances[i].material = NULL;
        instances[i].fog = NULL;
        sr_3d_placement_t place = { { SR_INT32_TO_FIXED(i - 1), 0, 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&instances[i].model, &place);
    }
    // On threads, which the calls into the target name: a pixmap that isn't a display's has none.
    sr_run_parallel_t target_run = &platform_run_parallel;
    auto run_for = [&](const sr_backbuffer_t* backbuffer) { return backbuffer == target ? target_run : (sr_run_parallel_t)NULL; };
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = INT32_MAX;
        failing.live = 0;
        sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(f, 2);
        failing.countdown = allocation;
        sr_3d_z_buffer_clear(z_buffer);
        sr_3d_prepare_meshes(list, target, z_buffer, &camera, &light, instances, 3, .run = target_run);
        sr_3d_draw_triangle_list(list, target, .run = target_run);
        const bool failed = allocation_failed();
        sr_3d_triangle_list_destroy(list);
        if (failing.live != 0) { fail("sr_3d_prepare_meshes", allocation); }
        if (!failed) { break; }
    }

    // A list running out, as a heap does: every allocation fails from the allocation'th on,
    // with two teapots big enough that the list's blocks grow while they are prepared, each
    // split across the threads. The prepare draws what fits without asking the allocator
    // again for every triangle, and the next frame, with memory again, draws what a new list
    // does: nothing a failed grow left behind is used.
    sr_3d_mesh_instance_t teapots[2];
    for (int32_t i = 0; i < 2; ++i)
    {
        teapots[i].mesh = utah_teapot_mesh();
        teapots[i].material = NULL;
        teapots[i].fog = NULL;
        memset(&teapots[i].pose, 0, sizeof(teapots[i].pose));
        sr_3d_placement_t place = { { SR_INT32_TO_FIXED(i * 2 - 1) * 6 / 5, -SR_FIXED_1 * 4 / 5, 0 }, { 0, 0, 0, 0 }, { SR_FIXED_1 / 2, SR_FIXED_1 / 2, SR_FIXED_1 / 2 } };
        sr_3d_quaternion_rotation(&place.rotation, SR_INT32_TO_FIXED(40 + 50 * i), 0, SR_FIXED_1, 0);
        sr_3d_transform_from_placement(&teapots[i].model, &place);
    }
    const size_t target_bytes = (size_t)target->pitch * target->height;
    uint8_t* expected = (uint8_t*)malloc(target_bytes);
    auto draw_teapots = [&](sr_3d_triangle_list_t* list)
    {
        sr_clear(target, SR_PIXEL_BLACK);
        sr_3d_z_buffer_clear(z_buffer);
        sr_3d_prepare_meshes(list, target, z_buffer, &camera, &light, teapots, 2, .run = target_run);
        sr_3d_draw_triangle_list(list, target, .run = target_run);
    };
    failing.countdown = INT32_MAX;
    failing.exhausted = false;
    failing.live = 0;
    sr_3d_triangle_list_t* reference = sr_3d_triangle_list_create(f, 2);
    draw_teapots(reference);
    sr_3d_triangle_list_destroy(reference);
    memcpy(expected, target->buffer, target_bytes);
    // What a prepare and draw may ask for after a refusal: the bands' rows, the segments, the
    // jobs, and once for each block of each segment (a teapot's parts each take one).
    const int32_t most_refused = 3 + 5 * 2 * SR_3D_SPLIT_PARTS;
    for (int32_t allocation = 0;; ++allocation)
    {
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        failing.live = 0;
        sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(f, 2);
        failing.countdown = allocation;
        failing.exhausted = true;
        failing.refused = 0;
        draw_teapots(list);
        const bool failed = allocation_failed();
        const int32_t refused = failing.refused;
        failing.countdown = INT32_MAX;
        failing.exhausted = false;
        if (refused > most_refused)
        {
            fprintf(stderr, "sr_3d_prepare_meshes, out of memory from allocation %d: %d allocations refused, more than the %d a frame can ask for\n", (int)allocation, (int)refused, (int)most_refused);
            check.failed = true;
        }
        draw_teapots(list);
        if (memcmp(target->buffer, expected, target_bytes) != 0)
        {
            fprintf(stderr, "sr_3d_prepare_meshes, out of memory from allocation %d: the next frame draws other pixels than a new list\n", (int)allocation);
            check.failed = true;
        }
        sr_3d_triangle_list_destroy(list);
        if (failing.live != 0) { fail("sr_3d_prepare_meshes, out of memory", allocation); }
        if (!failed) { break; }
    }

    // sr_3d_draw_mesh into a display's backbuffer on threads defers its meshes: with 2D drawn
    // between them and the z-buffer cleared, it draws what a pixmap, which draws them at once,
    // does. Meshes still deferred when the display is resized or destroyed are dropped.
    auto draw_deferred = [&](sr_backbuffer_t* backbuffer)
    {
        sr_clear(backbuffer, SR_PIXEL_BLACK);
        sr_3d_z_buffer_clear(z_buffer);
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, teapots[0].mesh, &teapots[0].pose, &teapots[0].model, .run = run_for(backbuffer));
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 20, 10, 24, 12, SR_PIXEL_RED);
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, teapots[1].mesh, &teapots[1].pose, &teapots[1].model, .run = run_for(backbuffer));
        sr_3d_z_buffer_clear(z_buffer);
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, instances[1].mesh, NULL, &instances[1].model, .run = run_for(backbuffer));
    };
    draw_deferred(target);
    memcpy(expected, target->buffer, target_bytes);
    sr_display_t* deferring = sr_display_create(64, 48, 0, a, NULL, &ignore_send, NULL, a);
    deferring->run = &platform_run_parallel;
    draw_deferred(deferring->backbuffer);
    sr_display_present(deferring);
    if (memcmp(deferring->backbuffer->buffer, expected, target_bytes) != 0)
    {
        fprintf(stderr, "sr_3d_draw_mesh into a display: the meshes it defers draw other pixels than a pixmap's\n");
        check.failed = true;
    }
    sr_3d_draw_mesh(deferring->backbuffer, z_buffer, &camera, &light, instances[0].mesh, NULL, &instances[0].model);
    sr_display_resize(deferring, 80, 60);
    sr_display_resize(deferring, 64, 48);
    sr_3d_draw_mesh(deferring->backbuffer, z_buffer, &camera, &light, instances[0].mesh, NULL, &instances[0].model);
    sr_display_destroy(deferring);
    draw_deferred(target);

    // sr_3d_clear and sr_3d_draw_mesh into a display's backbuffer write no pixels until they are
    // drawn, so they can come before sr_display_wait, which prepares the meshes: a mesh drawn
    // after the wait and 2D over them all come out as a pixmap draws them, whole-frame on one
    // thread and on several, and banded.
    auto draw_cleared = [&](sr_backbuffer_t* backbuffer, sr_display_t* display)
    {
        sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(30, 34, 46));
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, teapots[0].mesh, &teapots[0].pose, &teapots[0].model, .run = run_for(backbuffer));
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, instances[1].mesh, NULL, &instances[1].model, .run = run_for(backbuffer));
        if (display != NULL) { sr_display_wait(display); }
        sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, teapots[1].mesh, &teapots[1].pose, &teapots[1].model, .run = run_for(backbuffer));
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 20, 10, 24, 12, SR_PIXEL_RED);
    };
    draw_cleared(target, NULL);
    memcpy(expected, target->buffer, target_bytes);
    const uint16_t cleared_band_rows[3] = { 0, 0, 16 };
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_display_t* display = sr_display_create(64, 48, cleared_band_rows[i], a, NULL, &send, &count_wait, a);
        sr_backbuffer_t* bb = display->backbuffer;
        if (i == 1) { display->run = &platform_run_parallel; }
        const char* what = i == 0 ? "on one thread" : i == 1 ? "on threads" : "banded";
        if (bb->buffer != NULL)
        {
            memset(bb->buffer, 0x5a, target_bytes);
            sr_3d_clear(bb, z_buffer, SR_PIXEL_BLACK);
            sr_3d_draw_mesh(bb, z_buffer, &camera, &light, teapots[0].mesh, &teapots[0].pose, &teapots[0].model);
            bool untouched = true;
            for (size_t b = 0; b < target_bytes; ++b) { untouched = untouched && bb->buffer[b] == 0x5a; }
            if (!untouched)
            {
                fprintf(stderr, "sr_3d_clear and sr_3d_draw_mesh into a display, %s: pixels written before sr_display_wait\n", what);
                check.failed = true;
            }
            sr_display_wait(display);
        }
        draw_cleared(bb, display);
        sr_display_present(display);
        bool same = true;
        for (int32_t row = 0; row < 48; ++row)
        {
            same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
        }
        if (!same)
        {
            fprintf(stderr, "sr_3d_clear and sr_3d_draw_mesh into a display, %s: other pixels than a pixmap's\n", what);
            check.failed = true;
        }
        sr_display_destroy(display);
    }

    // Without a z-buffer, meshes draw as if every material turned depth testing and writing off:
    // as copies of them that do, drawn with one. On a pixmap at once, on threads and through a
    // triangle list, and into a display whole-frame, on threads and banded, after sr_3d_clear.
    // The cubes overlap the teapot, so the order they are drawn in shows.
    struct undepthed_t
    {
        sr_3d_mesh_t mesh;
        std::vector<sr_3d_submesh_t> submeshes;
        std::vector<sr_3d_material_t> materials;
    };
    auto undepth = [](undepthed_t* copy, const sr_3d_mesh_t* mesh)
    {
        copy->mesh = *mesh;
        copy->submeshes.assign(mesh->submeshes, mesh->submeshes + mesh->submeshes_count);
        copy->materials.resize(mesh->submeshes_count);
        for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
        {
            if (mesh->submeshes[i].material == NULL) { continue; }
            copy->materials[i] = *mesh->submeshes[i].material;
            copy->materials[i].compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF;
            copy->submeshes[i].material = &copy->materials[i];
        }
        copy->mesh.submeshes = copy->submeshes.data();
    };
    undepthed_t undepthed_teapot;
    undepthed_t undepthed_cube;
    undepth(&undepthed_teapot, teapots[0].mesh);
    undepth(&undepthed_cube, instances[0].mesh);
    sr_3d_mesh_instance_t unbuffered[4] = { teapots[0], instances[0], instances[1], instances[2] };
    for (int32_t i = 1; i < 4; ++i) { memset(&unbuffered[i].pose, 0, sizeof(unbuffered[i].pose)); }
    auto draw_unbuffered = [&](sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* depth, bool undepthed)
    {
        sr_3d_clear(backbuffer, depth, sr_pack_pixel(30, 34, 46));
        for (int32_t i = 0; i < 4; ++i)
        {
            const sr_3d_mesh_t* mesh = !undepthed ? unbuffered[i].mesh : i == 0 ? &undepthed_teapot.mesh : &undepthed_cube.mesh;
            sr_3d_draw_mesh(backbuffer, depth, &camera, &light, mesh, &unbuffered[i].pose, &unbuffered[i].model, .run = run_for(backbuffer));
        }
    };
    // Drawn at once, a mesh may take another rasteriser than one drawn through a list, which the
    // rest are: each is compared with the copies drawn the same way.
    for (int32_t i = 0; i < 3; ++i)
    {
        target_run = i == 0 ? NULL : &platform_run_parallel;
        if (i < 2)
        {
            draw_unbuffered(target, z_buffer, false);
            memcpy(expected, target->buffer, target_bytes);
            draw_unbuffered(target, z_buffer, true);
            if (memcmp(target->buffer, expected, target_bytes) == 0)
            {
                fprintf(stderr, "sr_3d_draw_mesh without a z-buffer: the meshes checked don't overlap\n");
                check.failed = true;
            }
            memcpy(expected, target->buffer, target_bytes);
        }
        if (i < 2)
        {
            // Without a z-buffer or a display, sr_3d has no allocator: the draws above grew the
            // memory it shares to what these need.
            draw_unbuffered(target, NULL, false);
        }
        else
        {
            sr_3d_triangle_list_t* list = sr_3d_triangle_list_create(a, 2);
            sr_clear(target, sr_pack_pixel(30, 34, 46));
            sr_3d_prepare_meshes(list, target, NULL, &camera, &light, unbuffered, 4, .run = target_run);
            sr_3d_draw_triangle_list(list, target, .run = target_run);
            sr_3d_triangle_list_destroy(list);
        }
        if (memcmp(target->buffer, expected, target_bytes) != 0)
        {
            fprintf(stderr, "%s without a z-buffer: other pixels than materials without depth\n", i == 0 ? "sr_3d_draw_mesh" : i == 1 ? "sr_3d_draw_mesh on threads" : "sr_3d_prepare_meshes");
            check.failed = true;
        }
    }
    for (int32_t i = 0; i < 3; ++i)
    {
        sr_display_t* display = sr_display_create(64, 48, cleared_band_rows[i], a, NULL, &send, NULL, a);
        sr_backbuffer_t* bb = display->backbuffer;
        if (i == 1) { display->run = &platform_run_parallel; }
        draw_unbuffered(bb, NULL, false);
        sr_display_present(display);
        bool same = true;
        for (int32_t row = 0; row < 48; ++row)
        {
            same = same && memcmp(&screen[row * CAPTURE_MAX_WIDTH], expected + (size_t)row * target->pitch, 64 * sizeof(sr_pixel_t)) == 0;
        }
        if (!same)
        {
            fprintf(stderr, "sr_3d_draw_mesh without a z-buffer into a display, %s: other pixels than materials without depth\n", i == 0 ? "on one thread" : i == 1 ? "on threads" : "banded");
            check.failed = true;
        }
        sr_display_destroy(display);
    }
    free(expected);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(target);
}

static const sr_pixel_t background = SR_PIXEL_BLACK;

// Draws each scene the display can show in a frame of its own, in the scissor given (cleared
// outside it first, so that no frame keeps another's pixels).
static void scenes(sr_display_t* display, uint32_t setting, sr_backbuffer_t* bitmap, sr_backbuffer_t* pixmap, int32_t degrees, sr_fixed_t ox, sr_fixed_t oy, const int16_t* scissor, bool banded)
{
    sr_backbuffer_t* bb = display->backbuffer;
    frame_t f = { bb, bitmap, pixmap, degrees, 0, 0, ox, oy };
    sr_maths_trig(SR_INT32_TO_FIXED(degrees), &f.s, &f.c);
    uint64_t hashes[SCENE_COUNT] = {};
    for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
    {
        if (banded && scene_list[scene].whole_frame_only)
        {
            continue;
        }
        begin_frame(setting, scene);
        sr_scissor_reset(bb);
        sr_clear(bb, background);
        sr_scissor(bb, scissor[0], scissor[1], scissor[2], scissor[3]);
        sr_clear(bb, sr_pack_pixel(20, 24, 24));
#if SR_3D_PROFILE_COUNTERS
        sr_3d_profile_counters_reset();
#endif
        scene_list[scene].draw(&f);
        const uint64_t hash = present(display, setting, scene);
#if SR_3D_PROFILE_COUNTERS
        // After present: a banded display draws its meshes as it replays the bands.
        add_counters(&check.counters[setting][scene]);
#endif
        hashes[scene] = hash;
        const char* same_as = scene_list[scene].same_as;
        if (same_as != NULL)
        {
            uint32_t other = 0;
            while (strcmp(scene_list[other].name, same_as) != 0)
            {
                ++other;
            }
            assert(other < scene);
            if (hash != hashes[other])
            {
                fprintf(stderr, "%s: %s at %d degrees, pan (%d, %d), differs from %s\n", setting_names[setting], scene_list[scene].name, (int)degrees, (int)SR_FIXED_TO_INT32(ox), (int)SR_FIXED_TO_INT32(oy), same_as);
                check.failed = true;
            }
        }
    }
}

// A file opened as written: its size and bytes, from as many blocks of the allocator as given
// (1 for one read, 0 for one mapped), which closing frees.
static void expect_file(const char* what, platform_files_t where, const char* name, const uint8_t* expected, uint32_t expected_size, int32_t expected_blocks)
{
    counted_t counted = { 0, 0 };
    const sr_allocator_t c = { { &counted }, &counted_allocate, &counted_free, &counted_usage };
    platform_file_t file;
    const bool opened = platform_file_open(where, name, c, &file);
    if (!opened || file.data == NULL || file.size != expected_size || memcmp(file.data, expected, expected_size) != 0 || counted.allocations != expected_blocks)
    {
        fprintf(stderr, "platform_file_open: %s opens wrongly (%u bytes, %d blocks)\n", what, (unsigned)file.size, (int)counted.allocations);
        check.failed = true;
    }
    platform_file_close(&file);
    if (file.data != NULL || file.size != 0 || counted.live != 0)
    {
        fprintf(stderr, "platform_file_close: %s closes wrongly (%d blocks not freed)\n", what, (int)counted.live);
        check.failed = true;
    }
    platform_file_close(&file);
}

// A file that can't be opened: false, with no data, and nothing for closing to do.
static void expect_no_file(const char* what, platform_files_t where, const char* name, sr_allocator_t a)
{
    platform_file_t file;
    if (platform_file_open(where, name, a, &file) || file.data != NULL || file.size != 0)
    {
        fprintf(stderr, "platform_file_open opened %s\n", what);
        check.failed = true;
    }
    platform_file_close(&file);
}

// platform_file_open, platform_file_close, platform_file_write and platform_filesystem
// (platforms/desktop/platform_files.c), in folders beside the driver: <driver>.files/resources,
// data and cache.
static void file_checks(const char* driver, sr_allocator_t a)
{
    char folders[3][DESKTOP_PATH_SIZE];
    const char* const kinds[3] = { "resources", "data", "cache" };
    for (uint32_t i = 0; i < 3; ++i)
    {
        snprintf(folders[i], DESKTOP_PATH_SIZE, "%s.files/%s", driver, kinds[i]);
    }
    desktop_files_init(folders[0], folders[1], folders[2]);

    // Large enough to be mapped, and not a whole number of pages.
    std::vector<uint8_t> bytes(DESKTOP_FILE_MAP_MIN + 4099);
    for (size_t i = 0; i < bytes.size(); ++i) { bytes[i] = (uint8_t)(i * 7 + (i >> 9)); }
    const uint32_t large = (uint32_t)bytes.size();
    if (platform_file_write(PLATFORM_FILES_RESOURCES, "written.bin", bytes.data(), 300))
    {
        fprintf(stderr, "platform_file_write wrote a resource\n");
        check.failed = true;
    }
    expect_no_file("a missing resource", PLATFORM_FILES_RESOURCES, "missing.bin", a);
    const platform_files_t writable[2] = { PLATFORM_FILES_DATA, PLATFORM_FILES_CACHE };
    for (uint32_t i = 0; i < 2; ++i)
    {
        const platform_files_t where = writable[i];
        // Read, in folders the first write makes; replaced by a mapped one, then a read one
        // again; and an empty one.
        if (!platform_file_write(where, "nested/folders/file.bin", bytes.data(), 300))
        {
            fprintf(stderr, "platform_file_write failed in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a file in new folders", where, "nested/folders/file.bin", bytes.data(), 300, 1);
        if (!platform_file_write(where, "nested/folders/file.bin", bytes.data(), large))
        {
            fprintf(stderr, "platform_file_write failed to write a large file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a large file", where, "nested/folders/file.bin", bytes.data(), large, 0);
        if (!platform_file_write(where, "nested/folders/file.bin", bytes.data() + 100, 10))
        {
            fprintf(stderr, "platform_file_write failed to replace a file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("a replaced file", where, "nested/folders/file.bin", bytes.data() + 100, 10, 1);
        if (!platform_file_write(where, "empty.bin", NULL, 0))
        {
            fprintf(stderr, "platform_file_write failed to write an empty file in %s\n", kinds[where]);
            check.failed = true;
        }
        expect_file("an empty file", where, "empty.bin", bytes.data(), 0, 0);
        expect_no_file("a missing file", where, "never/written.bin", a);
    }

    // Each folder's file system: the resources' from the folder above, as nothing makes it.
    for (uint32_t i = 0; i < 3; ++i)
    {
        platform_filesystem_t filesystem;
        const bool told = platform_filesystem((platform_files_t)i, &filesystem);
        if (!told || filesystem.total == 0 || filesystem.free > filesystem.total || filesystem.available > filesystem.free || (i == PLATFORM_FILES_RESOURCES && filesystem.available != 0))
        {
            fprintf(stderr, "platform_filesystem: %s wrongly (%s)\n", kinds[i], told ? "sizes" : "false");
            check.failed = true;
        }
    }

    // Without folders, nothing is opened, written or measured.
    desktop_files_init(NULL, NULL, NULL);
    platform_filesystem_t filesystem;
    if (platform_filesystem(PLATFORM_FILES_DATA, &filesystem))
    {
        fprintf(stderr, "platform_filesystem measured without folders\n");
        check.failed = true;
    }
    expect_no_file("a file without folders", PLATFORM_FILES_DATA, "empty.bin", a);
    if (platform_file_write(PLATFORM_FILES_DATA, "empty.bin", NULL, 0))
    {
        fprintf(stderr, "platform_file_write wrote without folders\n");
        check.failed = true;
    }
}

int main(int argc, char** argv)
{
    bool print_hashes = false;
    bool print_counters = false;
    bool coverage = argc == 1;
    for (int i = 1; i < argc; ++i)
    {
        if (strcmp(argv[i], "--hashes") == 0)
        {
            print_hashes = true;
        }
        else if (strcmp(argv[i], "--frames") == 0)
        {
            check.print_frames = true;
        }
        else if (strcmp(argv[i], "--counters") == 0)
        {
#if SR_3D_PROFILE_COUNTERS
            print_counters = true;
#else
            fprintf(stderr, "%s: --counters needs SR_3D_PROFILE_COUNTERS (the profile configuration: tools/check/regression.sh --counters)\n", argv[0]);
            return 2;
#endif
        }
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
        {
            check.dump_dir = argv[i + 1];
            check.dump_ids = &argv[i + 2];
            check.dump_count = argc - (i + 2);
            break;
        }
        else
        {
            fprintf(stderr, "usage: %s [--hashes | --frames | --counters | --dump DIR ID...]\n", argv[0]);
            return 2;
        }
    }
    if (check.dump_count > 0)
    {
        check.capture = (uint8_t*)malloc(CAPTURE_MAX_WIDTH * CAPTURE_MAX_HEIGHT * 3);
    }

    sr_allocator_t a = { { NULL }, &allocate, &deallocate };
    check_band_skipping(a);
    sr_display_t* display = sr_display_create(536, 240, 0, a, NULL, &send, NULL, a);

    // The app's test images.
    sr_backbuffer_t* bitmap = sr_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits, a, a);
    sr_backbuffer_t* pixmap = sr_pixmap_create(gear_width + 4, gear_height + 4, NULL, a, a);
    pixmap->transparent = SR_PIXEL_MAGENTA;
    sr_clear(pixmap, pixmap->transparent);
    for (int32_t y = 1; y <= 3; ++y)
    {
        for (int32_t x = 1; x <= 3; ++x)
        {
            sr_draw_image(pixmap, SR_CLIP_CHECKED_ALL, (int16_t)x, (int16_t)y, bitmap->width, bitmap->height, bitmap, (x == 2 && y == 2) ? SR_PIXEL_CYAN : SR_PIXEL_BLACK);
        }
    }

    test_fixed();
    library_checks();
    animator_checks();
    blend_checks();
    file_checks(argv[0], a);

    // Every scene, at angles all the way round and pans near and far, in the app's scissor.
    static const int16_t app_scissor[4] = { 16, 16, 536 - 32, 240 - 32 };
    static const int32_t pans[][2] = { { 0, 0 }, { 60, 0 }, { -60, 0 }, { 0, 40 }, { 0, -40 }, { 300, 0 }, { -300, 0 }, { 0, 200 }, { 0, -110 }, { -250, -500 }, { 600, 300 } };
    for (int32_t degrees = 0; degrees < 360; degrees += 15)
    {
        for (size_t p = 0; p < sizeof(pans) / sizeof(*pans); ++p)
        {
            scenes(display, SETTING_FRAME, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]), app_scissor, false);
        }
    }

    // A small scissor, one a pixel high and an empty one.
    static const int16_t scissors[][4] = { { 100, 50, 200, 100 }, { 0, 120, 536, 1 }, { 10, 10, 0, 0 } };
    for (size_t k = 0; k < sizeof(scissors) / sizeof(*scissors); ++k)
    {
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            scenes(display, SETTING_SCISSORS, bitmap, pixmap, degrees, 0, 0, scissors[k], false);
        }
    }

    // The scenes on banded displays, recorded and drawn a band at a time.
    static const uint16_t band_rows[] = { 32, 7 };
    for (size_t r = 0; r < sizeof(band_rows) / sizeof(*band_rows); ++r)
    {
        sr_display_t* banded = sr_display_create(536, 240, band_rows[r], a, NULL, &send, NULL, a);
        // On threads: a mesh's pixels are the same on any (see sr_3d_draw_mesh_args_t::run).
        banded->run = &platform_run_parallel;
        for (int32_t degrees = 0; degrees < 360; degrees += 45)
        {
            for (size_t p = 0; p < 3; ++p)
            {
                scenes(banded, r == 0 ? SETTING_BANDED32 : SETTING_BANDED7, bitmap, pixmap, degrees, SR_INT32_TO_FIXED(pans[p][0]), SR_INT32_TO_FIXED(pans[p][1]), app_scissor, true);
            }
        }
        sr_display_destroy(banded);
    }

    // Displays resized between frames (as a desktop window's are), whole-frame and banded:
    // growing, shrinking, and shorter than a band.
    static const uint16_t sizes[][2] = { { 640, 300 }, { 320, 200 }, { 536, 20 }, { CAPTURE_MAX_WIDTH, CAPTURE_MAX_HEIGHT }, { 536, 240 } };
    for (size_t r = 0; r < 2; ++r)
    {
        sr_display_t* resized = sr_display_create(536, 240, r == 0 ? 0 : 32, a, NULL, &send, NULL, a);
        // The whole-frame one on threads, drawing its meshes straight away.
        if (r == 0) { resized->run = &platform_run_parallel; }
        for (size_t k = 0; k < sizeof(sizes) / sizeof(*sizes); ++k)
        {
            sr_display_resize(resized, sizes[k][0], sizes[k][1]);
            const int16_t scissor[4] = { 16, 16, (int16_t)(sizes[k][0] - 32), (int16_t)(sizes[k][1] - 32) };
            for (int32_t degrees = 0; degrees < 360; degrees += 90)
            {
                scenes(resized, r == 0 ? SETTING_RESIZED : SETTING_RESIZED_BANDED32, bitmap, pixmap, degrees, 0, 0, scissor, r != 0);
            }
        }
        sr_display_destroy(resized);
    }

    // The Nuklear demo, with the mouse moved and clicked across the screen.
    sr_backbuffer_t* bb = display->backbuffer;
    sr_scissor_reset(bb);
    test_nuklear_setup(proggy_clean_8pt_7b());
    for (int32_t frame = 0; frame < 400; ++frame)
    {
        const int32_t x = 16 + (frame * 37) % 504;
        const int32_t y = 16 + (frame * 23) % 208;
        nk_input_begin(&nk_ctx);
        nk_input_motion(&nk_ctx, x, y);
        nk_input_button(&nk_ctx, NK_BUTTON_LEFT, x, y, (frame & 1) != 0);
        if (frame % 50 == 0)
        {
            nk_input_scroll(&nk_ctx, nk_vec2(0, -1));
        }
        nk_input_end(&nk_ctx);
        begin_frame(SETTING_NUKLEAR, 0);
        const sr_pixel_t bg = test_nuklear_update();
        sr_clear(bb, bg);
        test_nuklear_render(bb);
        present(display, SETTING_NUKLEAR, 0);
    }
    // nk_backbuffer_changed: the same input frame after frame soon draws the same, which it
    // tells, and a context compared with nothing has changed.
    for (int32_t frame = 0; frame < 4; ++frame)
    {
        nk_input_begin(&nk_ctx);
        nk_input_motion(&nk_ctx, 1, 1);
        nk_input_end(&nk_ctx);
        test_nuklear_update();
        const bool changed = test_nuklear_changed();
        nk_clear(&nk_ctx);
        if (frame == 0 && !changed) { fprintf(stderr, "nk_backbuffer_changed: a frame after another input didn't change\n"); check.failed = true; }
        if (frame == 3 && changed) { fprintf(stderr, "nk_backbuffer_changed: the same input changed what was drawn\n"); check.failed = true; }
    }
    test_nuklear_teardown();

    // The perf suite, for coverage alone: what it draws isn't checked. Then on a banded display,
    // as the ESP32's are, in the app's scissor.
    if (coverage)
    {
        test_perf(display, bitmap, pixmap);
        sr_display_t* banded = sr_display_create(536, 240, 64, a, NULL, &send, NULL, a);
        sr_scissor(banded->backbuffer, app_scissor[0], app_scissor[1], app_scissor[2], app_scissor[3]);
        test_perf(banded, bitmap, pixmap);
        sr_display_destroy(banded);
    }

    if (print_hashes)
    {
        for (uint32_t setting = 0; setting < SETTING_COUNT; ++setting)
        {
            for (uint32_t scene = 0; scene < SCENE_COUNT; ++scene)
            {
                if (check.used[setting][scene])
                {
                    printf("%s %s %016llx\n", setting_names[setting], setting == SETTING_NUKLEAR ? "demo" : scene_list[scene].name, (unsigned long long)check.folded[setting][scene]);
                }
            }
        }
    }

#if SR_3D_PROFILE_COUNTERS
    if (print_counters)
    {
        print_scene_counters();
    }
#else
    SR_UNUSED(print_counters);
#endif

    free(check.capture);
    sr_backbuffer_destroy(pixmap);
    sr_backbuffer_destroy(bitmap);
    sr_display_destroy(display);
    return check.failed ? 1 : 0;
}
