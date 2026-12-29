// The live view's side in C (package/Editor/LiveView.cs): loads the pack that the exporter makes of
// what is open in Unity, and draws it as a board would. build.sh (build.bat on Windows) builds it with the
// library into one file, in the boards' SR_PIXEL_RGB565.
//
// None of the library's structs cross into C#: only what is declared here does, which
// NativeView.cs repeats. A const char* returned is NULL if all went well, or else what went
// wrong, which stays valid until the next call. That includes a failed assert (assert.h), after
// which what the call was making is leaked and the view can still be used. One thread calls all of it.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"
#include "system.h"

typedef struct sr_view_t sr_view_t;

// A camera to look through, in the library's axes. 17 numbers of 32 bits, with no gaps.
typedef struct
{
    sr_fixed_t rotation[3][3];  // From view space to the world: [row][column].
    sr_fixed_t position[3];
    sr_fixed_t fovy;            // The degrees seen from top to bottom, or 0 for an orthographic camera.
    sr_fixed_t height;          // The world units that an orthographic one sees from top to bottom.
    sr_fixed_t near, far;
    int32_t fog;                // Whether the scene's fog is drawn, or 0.
} sr_view_camera_t;

SR_UNITY_EXPORT sr_view_t* sr_view_create(void);
SR_UNITY_EXPORT void sr_view_destroy(sr_view_t* view);
SR_UNITY_EXPORT const char* sr_view_load(sr_view_t* view, const void* pack, uint32_t size);
SR_UNITY_EXPORT bool sr_view_has_camera(const sr_view_t* view);
SR_UNITY_EXPORT const char* sr_view_restart(sr_view_t* view);
SR_UNITY_EXPORT const char* sr_view_advance(sr_view_t* view, sr_fixed_t seconds);
SR_UNITY_EXPORT const char* sr_view_draw(sr_view_t* view, int32_t width, int32_t height, const sr_view_camera_t* camera, uint32_t* pixels);

struct sr_view_t
{
    void* pack;                     // The loaded pack's bytes, which its assets point into.
    sr_assets_t* assets;
    sr_3d_world_t* world;           // Its first scene, or else its first prefab. NULL until a pack loads.
    const sr_3d_fog_t* fog;         // The world's.
    sr_3d_node_light_t lights[2];   // A prefab's that has none of its own.
    sr_fixed_t seconds;             // How far its animations have played.
    sr_backbuffer_t* backbuffer;
    sr_3d_z_buffer_t* z_buffer;
};

static jmp_buf called;
static char error[512];

void sr_unity_assert_failed(const char* expression, const char* file, int32_t line)
{
    snprintf(error, sizeof(error), "%s:%d: assertion failed: %s", sr_unity_file_name(file), (int)line, expression);
    SR_UNITY_JUMP(called);
}

// Starts a function that Unity calls and that returns what went wrong.
#define SR_VIEW_CATCH_ASSERTS() if (_setjmp(called) != 0) { return error; }

static void* sr_view_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void sr_view_free(sr_handle_t data, void* block)
{
    SR_UNUSED(data);
    free(block);
}

static const sr_allocator_t allocator = { .allocate = sr_view_allocate, .free = sr_view_free };

// Adds pack_viewer's lights, which shine on a prefab that has none but ambient ones.
static void sr_view_add_lights(sr_view_t* view, sr_3d_world_t* world)
{
    view->lights[0] = (sr_3d_node_light_t){ .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
    view->lights[1] = (sr_3d_node_light_t){ .color = { SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 5 }, .type = SR_3D_NODE_LIGHT_AMBIENT };
    const sr_3d_world_node_handle_t sun = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &view->lights[0], world->root);
    sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &view->lights[1], world->root);
    if (sun == SR_3D_WORLD_NODE_NONE) { return; }
    sr_3d_quaternion_t down, round;
    sr_3d_quaternion_rotation(&down, SR_INT32_TO_FIXED(-40), SR_FIXED_1, 0, 0);
    sr_3d_quaternion_rotation(&round, SR_INT32_TO_FIXED(-120), 0, SR_FIXED_1, 0);
    sr_3d_quaternion_multiply(&sr_3d_world_node(world, sun)->placement.rotation, &round, &down);
}

// Makes the world of a pack's first scene, or else of its first prefab, played to seconds. Returns
// NULL and sets error if it has neither, or if memory runs out.
static sr_3d_world_t* sr_view_make_world(sr_view_t* view, const sr_assets_t* assets, sr_fixed_t seconds)
{
    uint32_t id;
    const sr_3d_scene_t* scene = (const sr_3d_scene_t*)sr_assets_at(assets, SR_ASSETS_TYPE_SCENE, 0, &id);
    const sr_3d_prefab_t* prefab = scene != NULL ? NULL : (const sr_3d_prefab_t*)sr_assets_at(assets, SR_ASSETS_TYPE_PREFAB, 0, &id);
    if (scene == NULL && prefab == NULL)
    {
        snprintf(error, sizeof(error), "the pack has no scene and no prefab");
        return NULL;
    }
    sr_3d_world_t* world = sr_3d_world_create(scene, allocator);
    if (world != NULL && prefab != NULL && sr_3d_world_instantiate(world, prefab, world->root) == SR_3D_WORLD_NODE_NONE)
    {
        sr_3d_world_destroy(world);
        world = NULL;
    }
    if (world == NULL)
    {
        snprintf(error, sizeof(error), "out of memory");
        return NULL;
    }
    if (prefab != NULL)
    {
        const uint8_t background[3] = { 30, 34, 46 };
        memcpy(world->background_color, background, sizeof(background));
        bool lit = false;
        for (uint32_t i = 0; i < prefab->lights_count; ++i) { lit = lit || prefab->lights[i].type != SR_3D_NODE_LIGHT_AMBIENT; }
        if (!lit) { sr_view_add_lights(view, world); }
    }
    else if (world->clear != SR_3D_SCENE_CLEAR_COLOR)
    {
        // It draws over the game's picture, which isn't here.
        memset(world->background_color, 0, sizeof(world->background_color));
    }
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    sr_3d_world_advance(world, seconds);
    return world;
}

// Frees what a view draws into.
static void sr_view_destroy_target(sr_view_t* view)
{
    if (view->backbuffer != NULL) { sr_backbuffer_destroy(view->backbuffer); }
    sr_3d_z_buffer_destroy(view->z_buffer);
    view->backbuffer = NULL;
    view->z_buffer = NULL;
}

// Makes a view, which draws nothing until a pack is loaded. Returns NULL if memory runs out.
sr_view_t* sr_view_create(void)
{
    return (sr_view_t*)calloc(1, sizeof(sr_view_t));
}

// Destroys a view, or does nothing if it is NULL.
void sr_view_destroy(sr_view_t* view)
{
    if (view == NULL || _setjmp(called) != 0) { return; }
    sr_3d_world_destroy(view->world);
    sr_assets_unload(view->assets);
    free(view->pack);
    sr_view_destroy_target(view);
    free(view);
}

// Loads a pack, which is copied, in place of the last, and plays its animations as far as the last's
// had got, so that they go on through an edit. If it can't be loaded, the last one stays.
const char* sr_view_load(sr_view_t* view, const void* pack, uint32_t size)
{
    SR_VIEW_CATCH_ASSERTS();
    void* bytes = malloc(size);
    if (bytes == NULL) { return "out of memory"; }
    memcpy(bytes, pack, size);
    sr_assets_error_t refused;
    sr_assets_t* assets = sr_assets_load(bytes, size, allocator, .error = &refused);
    if (assets == NULL) { sr_assets_error_text(&refused, error, sizeof(error)); }
    sr_3d_world_t* world = assets != NULL ? sr_view_make_world(view, assets, view->seconds) : NULL;
    if (world == NULL)
    {
        sr_assets_unload(assets);
        free(bytes);
        return error;
    }
    sr_3d_world_destroy(view->world);
    sr_assets_unload(view->assets);
    free(view->pack);
    view->world = world;
    view->fog = world->fog;
    view->assets = assets;
    view->pack = bytes;
    return NULL;
}

// Whether what is loaded has a camera of its own to look through.
bool sr_view_has_camera(const sr_view_t* view)
{
    return view->world != NULL && view->world->camera != SR_3D_WORLD_NODE_NONE;
}

// Puts the animations back to their start.
const char* sr_view_restart(sr_view_t* view)
{
    SR_VIEW_CATCH_ASSERTS();
    view->seconds = 0;
    if (view->world == NULL) { return NULL; }
    sr_3d_world_t* world = sr_view_make_world(view, view->assets, 0);
    if (world == NULL) { return error; }
    sr_3d_world_destroy(view->world);
    view->world = world;
    view->fog = world->fog;
    return NULL;
}

// Plays the animations on by seconds.
const char* sr_view_advance(sr_view_t* view, sr_fixed_t seconds)
{
    SR_VIEW_CATCH_ASSERTS();
    // From the start again after a day, long before the seconds overflow.
    if (view->seconds > SR_INT32_TO_FIXED(24 * 60 * 60)) { return sr_view_restart(view); }
    view->seconds += seconds;
    if (view->world != NULL) { sr_3d_world_advance(view->world, seconds); }
    return NULL;
}

// Draws what is loaded, seen through camera, or through its own if that is NULL, into width * height
// pixels as a BGRA32 texture of Unity's holds them: the bottom row first and opaque.
const char* sr_view_draw(sr_view_t* view, int32_t width, int32_t height, const sr_view_camera_t* camera, uint32_t* pixels)
{
    SR_VIEW_CATCH_ASSERTS();
    if (view->world == NULL) { return "nothing is loaded"; }
    if (camera == NULL && !sr_view_has_camera(view)) { return "the scene has no camera"; }
    if (view->backbuffer == NULL || view->backbuffer->width != width || view->backbuffer->height != height)
    {
        sr_view_destroy_target(view);
        view->backbuffer = sr_pixmap_create((uint16_t)width, (uint16_t)height, NULL, allocator, allocator);
        view->z_buffer = sr_3d_z_buffer_create((uint16_t)width, (uint16_t)height, allocator);
        if (view->backbuffer == NULL || view->z_buffer == NULL)
        {
            sr_view_destroy_target(view);
            return "out of memory";
        }
    }
    sr_3d_camera_t through;
    if (camera != NULL)
    {
        memcpy(through.transform.m, camera->rotation, sizeof(through.transform.m));
        memcpy(through.transform.t, camera->position, sizeof(through.transform.t));
        through.half_width = SR_INT32_TO_FIXED(width) / 2;
        through.half_height = SR_INT32_TO_FIXED(height) / 2;
        const sr_fixed_t aspect = SR_FIXED_DIV(through.half_width, through.half_height);
        if (camera->fovy != 0) { sr_3d_perspective_init(&through.projection, camera->fovy, aspect, camera->near, camera->far); }
        else { sr_3d_orthographic_init(&through.projection, SR_FIXED_MUL(camera->height, aspect), camera->height, camera->near, camera->far); }
    }
    view->world->fog = camera != NULL && !camera->fog ? NULL : view->fog;
    sr_3d_world_draw(view->world, view->backbuffer, view->z_buffer, .camera = camera != NULL ? &through : NULL, .run = sr_run_serial);

    for (int32_t y = 0; y < height; ++y)
    {
        const uint16_t* row = (const uint16_t*)(view->backbuffer->buffer + (height - 1 - y) * view->backbuffer->pitch);
        for (int32_t x = 0; x < width; ++x)
        {
            const uint32_t red = row[x] >> 11, green = (row[x] >> 5) & 63, blue = row[x] & 31;
            pixels[y * width + x] = 0xff000000u | (red << 3 | red >> 2) << 16 | (green << 2 | green >> 4) << 8 | (blue << 3 | blue >> 2);
        }
    }
    return NULL;
}
