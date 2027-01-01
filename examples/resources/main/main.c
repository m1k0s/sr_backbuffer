// Draws from files in flash: a mesh, which turns, and a caption under it. Both are in resources/, which
// the build packs and flashes with the program. Change resources/caption.txt and flash again, and the
// caption changes.
//
// The mesh is read where it is in flash, so its bytes take no RAM. The display draws it on both cores.
//
// menuconfig chooses the board, under Example.

#include <inttypes.h>
#include <stdio.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_assets.h"
#include "sr_esp32.h"
#include "sr_esp32_board.h"
#include "noto_sans_regular_8pt_7b.h"
#include "teapot_assets.h"

#if defined(CONFIG_EXAMPLE_BOARD_WAVESHARE_S3_TOUCH_AMOLED_1_8)
#define BOARD sr_esp32_board_waveshare_s3_touch_amoled_1_8
#elif defined(CONFIG_EXAMPLE_BOARD_T_DISPLAY_S3)
#define BOARD sr_esp32_board_lilygo_t_display_s3
#elif defined(CONFIG_EXAMPLE_BOARD_T_DISPLAY_S3_AMOLED)
#define BOARD sr_esp32_board_lilygo_t_display_s3_amoled
#else
#define BOARD sr_esp32_board_lilygo_t_display_s3_amoled_touch
#endif

#define TURN_MS 8000    // how long the mesh takes to turn once

// The files. They stay open, as the mesh and the caption are read in place.
static sr_esp32_resources_t resources;
static const sr_3d_mesh_t* mesh;
static const char* caption;
static uint32_t caption_length;

static sr_3d_z_buffer_t* z_buffer;
static sr_3d_camera_t camera;
static sr_3d_lighting_t lighting;

// Opens the pack and finds what is in it. Returns false, having said why, if something is missing.
static bool load(void)
{
    // The partition's label, as in partitions.csv.
    const esp_err_t error = sr_esp32_resources_open("resources", &resources);
    if (error != ESP_OK)
    {
        ESP_LOGE("example", "the resources partition can't be opened: %s", esp_err_to_name(error));
        return false;
    }

    // An asset pack is one of the files. Loading it makes a few small structs, which point into it.
    uint32_t size;
    const void* pack = sr_esp32_resources_find(&resources, "teapot.srpack", &size);
    sr_assets_t* assets = pack != NULL ? sr_assets_load(pack, size, sr_esp32_allocator()) : NULL;
    mesh = assets != NULL ? sr_assets_get(assets, SR_ASSETS_TYPE_MESH, TEAPOT_MESH_UTAH_TEAPOT) : NULL;
    if (mesh == NULL)
    {
        ESP_LOGE("example", "teapot.srpack is missing, or isn't a pack with the teapot");
        return false;
    }

    // A text file is its bytes alone, with no 0 after them.
    caption = sr_esp32_resources_find(&resources, "caption.txt", &caption_length);
    while (caption_length > 0 && (caption[caption_length - 1] == '\n' || caption[caption_length - 1] == '\r')) { --caption_length; }
    printf("caption.txt: %.*s\n", (int)caption_length, caption != NULL ? caption : "");
    return true;
}

// Places the camera and the light. Returns false if there is no memory for the depths.
static bool start_scene(const sr_display_t* display)
{
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, sr_esp32_allocator());
    if (z_buffer == NULL)
    {
        ESP_LOGE("example", "there isn't enough memory for the depths");
        return false;
    }

    // The teapot is 6.4 units long and 3.2 high.
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(40), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1, SR_INT32_TO_FIXED(20));
    const sr_fixed_t eye[3] = { 0, SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(8) };
    const sr_fixed_t center[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, center, up);

    // A white light from above, to the right and in front.
    lighting.ambient = (sr_3d_color_t){ SR_FIXED_1 / 3, SR_FIXED_1 / 3, SR_FIXED_1 / 3 };
    lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    const sr_fixed_t light[3] = { SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(3), SR_INT32_TO_FIXED(3) };
    sr_3d_transform_look_at(&lighting.lights[0].transform, light, center, up);
    return true;
}

static void draw(sr_backbuffer_t* backbuffer, uint32_t ms)
{
    const sr_fixed_t turn = SR_FIXED_DIV(SR_INT32_TO_FIXED(ms % TURN_MS), SR_INT32_TO_FIXED(TURN_MS));
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_maths_trig(SR_FIXED_MUL(SR_FIXED_360, turn), &sina, &cosa);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    // About its own middle, rather than its base's.
    sr_3d_transform_translate(&model, -mesh->positions_center[0], -mesh->positions_center[1], -mesh->positions_center[2]);

    sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(30, 34, 46));
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, NULL, &model);

    if (caption_length == 0) { return; }
    const sr_font_t* font = &noto_sans_regular_8pt_7b;
    int16_t width;
    int16_t height;
    sr_font_text_size(font, caption_length, caption, &width, &height);
    const int32_t x = (backbuffer->width - width) / 2;
    const int32_t y = backbuffer->height - sr_esp32_board()->safe_inset - height + font->baseline;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, caption_length, caption, (int16_t)x, (int16_t)y, 0, 0, font, SR_PIXEL_WHITE);
}

static void draw_task(void* unused)
{
    SR_UNUSED(unused);
    sr_display_t* display = sr_esp32_board_display_create(&BOARD, sr_display_rotation_90);
    // The display has logged why, if there is none.
    if (display == NULL || !load() || !start_scene(display))
    {
        vTaskDelete(NULL);
        return;
    }

    uint32_t last_second = 0;
    uint32_t frames = 0;
    for (;;)
    {
        const uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000);
        sr_display_wait(display);
        draw(display->backbuffer, ms);
        sr_display_present(display);
        ++frames;

        if (ms / 1000 != last_second)
        {
            last_second = ms / 1000;
            printf("%" PRIu32 " frames a second, drawn on %" PRIu32 " cores\n", frames, sr_esp32_thread_count());
            frames = 0;
            // ESP-IDF's idle task must run now and then, or its watchdog complains: a program that
            // draws all the time may never leave it any.
            vTaskDelay(1);
        }
    }
}

// Called by app_main(), or by setup() (arduino.cpp).
void start_drawing(void)
{
    // A task of its own, as 3D takes more stack than app_main()'s has by default. It stays on one core:
    // the display's worker thread has the other.
    if (xTaskCreatePinnedToCore(&draw_task, "draw", 8192, NULL, 1, NULL, 1) != pdPASS)
    {
        ESP_LOGE("example", "there isn't enough memory for the task that draws");
    }
}

#if !defined(ARDUINO)
void app_main(void)
{
    start_drawing();
}
#endif
