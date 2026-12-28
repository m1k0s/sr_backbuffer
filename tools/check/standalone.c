// A user's program, for standalone.sh: it has nothing of the repository but lib/, and is built as
// C99 and as C++20, so it initialises nothing out of order or by an array's index, as C++ can't.
//
// It draws shapes, an image and a scene of a lit cube into a pixmap, writes the image and the scene
// to an asset pack, loads the pack and draws what it holds, which must give the same pixels. It
// prints their hash, which standalone.sh compares between compilers and languages. Exit status 1,
// with a line on stderr, if something is wrong.
#define SR_ASSETS_WRITER 1
#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"
#include <stdio.h>
#include <stdlib.h>

enum { WIDTH = 160, HEIGHT = 120, IMAGE_SIZE = 8 };

static bool failed;
static int32_t live_blocks;

// Not assert(), which NDEBUG leaves out.
static void expect(bool right, const char* what)
{
    if (right) { return; }
    fprintf(stderr, "standalone.c: %s\n", what);
    failed = true;
}

static void* allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    ++live_blocks;
    return malloc(size);
}

static void release(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    if (block == NULL) { return; }
    --live_blocks;
    free(block);
}

static const sr_allocator_t allocator = { { NULL }, &allocate, &release, NULL };

// A cube 2 units across, as apps/hello_3d_world's.
#define ONE 16384
static const int16_t cube_positions[] =
{
    -ONE, -ONE, -ONE,   -ONE,  ONE, -ONE,    ONE, -ONE, -ONE,    ONE,  ONE, -ONE,   // back
     ONE, -ONE,  ONE,    ONE,  ONE,  ONE,   -ONE, -ONE,  ONE,   -ONE,  ONE,  ONE,   // front
     ONE,  ONE, -ONE,   -ONE,  ONE, -ONE,    ONE,  ONE,  ONE,   -ONE,  ONE,  ONE,   // top
    -ONE, -ONE, -ONE,    ONE, -ONE, -ONE,   -ONE, -ONE,  ONE,    ONE, -ONE,  ONE,   // bottom
    -ONE, -ONE,  ONE,   -ONE,  ONE,  ONE,   -ONE, -ONE, -ONE,   -ONE,  ONE, -ONE,   // left
     ONE, -ONE, -ONE,    ONE,  ONE, -ONE,    ONE, -ONE,  ONE,    ONE,  ONE,  ONE,   // right
};
static const int8_t cube_normals[] =
{
       0,    0, -127,      0,    0, -127,      0,    0, -127,      0,    0, -127,
       0,    0,  127,      0,    0,  127,      0,    0,  127,      0,    0,  127,
       0,  127,    0,      0,  127,    0,      0,  127,    0,      0,  127,    0,
       0, -127,    0,      0, -127,    0,      0, -127,    0,      0, -127,    0,
    -127,    0,    0,   -127,    0,    0,   -127,    0,    0,   -127,    0,    0,
     127,    0,    0,    127,    0,    0,    127,    0,    0,    127,    0,    0,
};
static const uint16_t cube_strips[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 };
static const uint16_t cube_strip_lengths[] = { 4, 4, 4, 4, 4, 4 };
static const uint8_t cube_colors[] = { 255, 80, 80, 255, 80, 255, 80, 255, 80, 80, 255, 255 };
static const uint8_t cube_triangle_colors[] = { 0, 0, 1, 1, 2, 2, 0, 0, 1, 1, 2, 2 };
static const sr_3d_material_t cube_material = { .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
static const sr_3d_submesh_t cube_submesh =
{
    .strips = cube_strips, .strips_count = 24,
    .strip_lengths = cube_strip_lengths, .strip_lengths_count = 6,
    .triangle_colors = cube_triangle_colors,
    .material = &cube_material,
};
static const sr_3d_mesh_t cube =
{
    .positions = cube_positions, .vertices_count = 24,
    .positions_range_log2 = 1,
    .positions_extents = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
    .normals = cube_normals,
    .colors = cube_colors, .colors_count = 3,
    .submeshes = &cube_submesh, .submeshes_count = 1,
};

// The cube, turned 32 degrees about its vertical (7, 24 and 25 make a right angle), in front of a
// camera and a light.
#define TURNED { 0, SR_3D_QUATERNION_ONE / 25 * 7, 0, SR_3D_QUATERNION_ONE / 25 * 24 }
enum { NODE_INSTANCE, NODE_CUBE, NODE_CAMERA, NODE_LIGHT, NODES_COUNT };
static const sr_3d_node_t nodes[NODES_COUNT] =
{
    { .id = 0 },
    { .placement = { .position = { 0, 0, SR_INT32_TO_FIXED(-5) }, .rotation = TURNED }, .kind = SR_3D_NODE_KIND_MESH },
    { .kind = SR_3D_NODE_KIND_CAMERA },
    { .kind = SR_3D_NODE_KIND_LIGHT },
};
static const sr_3d_mesh_t* const meshes[] = { &cube };
static const sr_3d_node_camera_t camera = { .fovy = SR_INT32_TO_FIXED(60), .near = SR_FIXED_1, .far = SR_INT32_TO_FIXED(20) };
static const sr_3d_node_light_t light = { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_prefab_t environment =
{
    .nodes = nodes, .meshes = meshes, .cameras = &camera, .lights = &light,
    .nodes_count = NODES_COUNT, .meshes_count = 1, .cameras_count = 1, .lights_count = 1,
};
static const sr_3d_scene_t scene =
{
    .environment = &environment, .camera = NODE_CAMERA,
    .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 0, 0, 255 },
};

// Draws a frame and returns its pixels' hash (FNV-1a).
static uint32_t draw(const sr_3d_scene_t* shown, const sr_3d_mesh_t* mesh, sr_backbuffer_t* image)
{
    static sr_pixel_t frame[HEIGHT][WIDTH];
    sr_backbuffer_t* backbuffer = sr_pixmap_create(WIDTH, HEIGHT, (uint8_t*)frame, allocator, allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, allocator);
    sr_3d_world_t* world = sr_3d_world_create(shown, allocator);
    if (backbuffer == NULL || z_buffer == NULL || world == NULL)
    {
        expect(false, "out of memory");
        exit(1);
    }

    // The scene, then the mesh again by itself, half faded in a corner.
    sr_3d_world_draw(world, backbuffer, z_buffer, .run = &sr_run_serial);
    const sr_pixel_t centre = frame[HEIGHT / 2][WIDTH / 2];
    expect(frame[0][WIDTH / 2] == SR_PIXEL_BLUE, "the scene's background isn't its colour");
    expect(centre != SR_PIXEL_BLUE && centre != SR_PIXEL_BLACK, "the scene's cube isn't drawn, or isn't lit");
    sr_3d_camera_t view;
    sr_3d_transform_identity(&view.transform);
    view.half_width = SR_INT32_TO_FIXED(WIDTH) / 2;
    view.half_height = SR_INT32_TO_FIXED(HEIGHT) / 2;
    sr_3d_perspective_init(&view.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(view.half_width, view.half_height), SR_FIXED_1, SR_INT32_TO_FIXED(20));
    sr_3d_lighting_t lighting = { .ambient = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(5), SR_INT32_TO_FIXED(-3), SR_INT32_TO_FIXED(-10));
    sr_3d_draw_mesh(backbuffer, z_buffer, &view, &lighting, mesh, NULL, &model, .run = &sr_run_serial, .fade = SR_FIXED_1 / 2);

    // Shapes and the image over it.
    static const int16_t star[] = { 140, 4, 146, 28, 126, 12, 154, 12, 134, 28 };
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, 4, 4, 20, 12, SR_PIXEL_YELLOW);
    expect(frame[4][4] == SR_PIXEL_YELLOW && frame[15][23] == SR_PIXEL_YELLOW, "a rect's corners aren't its colour");
    expect(frame[3][4] == SR_PIXEL_BLUE && frame[16][23] == SR_PIXEL_BLUE, "a rect is drawn past its edges");
    sr_draw_circle(backbuffer, SR_DRAW_ANTIALIAS, 4, 84, 32, 32, SR_PIXEL_WHITE, .thickness = 3);
    sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, star, 10, SR_PIXEL_RED);
    sr_draw_curve(backbuffer, SR_DRAW_ANTIALIAS, 40, 110, 60, 80, 90, 130, 120, 100, SR_PIXEL_GREEN);
    sr_draw_image(backbuffer, SR_DRAW_BILINEAR, 30, 4, 20, 20, image, 0);

    uint32_t pixels_hash = 2166136261u;
    for (int32_t y = 0; y < HEIGHT; ++y)
    {
        for (int32_t x = 0; x < WIDTH; ++x) { pixels_hash = (pixels_hash ^ frame[y][x]) * 16777619u; }
    }
    sr_3d_world_destroy(world);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(backbuffer);
    return pixels_hash;
}

int main(void)
{
    // Colours that every pixel format has, as a pack stores RGB565.
    sr_backbuffer_t* image = sr_pixmap_create(IMAGE_SIZE, IMAGE_SIZE, NULL, allocator, allocator);
    if (image == NULL)
    {
        expect(false, "out of memory");
        return 1;
    }
    sr_clear(image, SR_PIXEL_CYAN);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 2, 2, 3, 5, SR_PIXEL_RED);
    const uint32_t made = draw(&scene, &cube, image);
    const int32_t blocks = live_blocks;     // The image's, and the scratch that sr_3d_draw_mesh() keeps.

    const sr_assets_entry_t entries[] =
    {
        { SR_ASSETS_TYPE_TEXTURE, "image", image },
        { SR_ASSETS_TYPE_MESH, "cube", &cube },
        { SR_ASSETS_TYPE_SCENE, "scene", &scene },
    };
    void* pack = NULL;
    uint32_t size = 0;
    expect(sr_assets_write(entries, 3, allocator, &pack, &size), "the pack isn't written");
    sr_assets_error_t error;
    sr_assets_t* assets = pack == NULL ? NULL : sr_assets_load(pack, size, allocator, .error = &error);
    if (assets != NULL)
    {
        const sr_3d_scene_t* loaded_scene = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, sr_assets_hash("scene"));
        const sr_3d_mesh_t* loaded_cube = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash("cube"));
        sr_backbuffer_t* loaded_image = (sr_backbuffer_t*)sr_assets_get(assets, SR_ASSETS_TYPE_TEXTURE, sr_assets_hash("image"));
        const bool found = loaded_scene != NULL && loaded_cube != NULL && loaded_image != NULL;
        expect(found, "an asset isn't in the pack it was written to");
        expect(!found || draw(loaded_scene, loaded_cube, loaded_image) == made, "what the pack holds draws other pixels");
        sr_assets_unload(assets);
    }
    else if (pack != NULL)
    {
        char text[160];
        sr_assets_error_text(&error, text, sizeof(text));
        fprintf(stderr, "standalone.c: the pack doesn't load: %s\n", text);
        failed = true;
    }
    release(allocator.data, pack);
    expect(live_blocks == blocks, "the pack, or drawing it, leaves blocks allocated");
    sr_backbuffer_destroy(image);

    printf("%08x\n", (unsigned)made);
    return failed ? 1 : 0;
}
