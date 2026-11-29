// The least an app does to draw a mesh with sr_3d, the same on every platform: a lit,
// textured cube that turns once every 6 seconds, and a line of text. The cube is the test
// app's (apps/demo/cube.c, which sources.txt adds). Build it with an app name after the
// configuration, such as platforms/macos/run.sh release hello_3d_world (see AGENTS.md).

// The libraries and the font are single headers: their code is compiled in one file, this one.
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define SR_3D_IMPLEMENTATION
#include "sr_3d.h"
#define FREE_SANS_9PT_7B_IMPLEMENTATION
#include "free_sans_9pt_7b.h"
#include "app.h"
#include "platform.h"

extern const sr_3d_mesh_t* cube_mesh(void);

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 320;
    config->height = 240;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
}

void app_frame(void)
{
    // Wait until the last frame has been sent, then draw this one. The backbuffer's size can
    // change between frames, so lay out from it every frame.
    sr_display_wait(display);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // A depth for every pixel, made again whenever the backbuffer's size changes.
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL)
        {
            sr_3d_z_buffer_destroy(z_buffer);
        }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
        assert(z_buffer != NULL);
    }

    // The camera 7 units back from the cube, which is 2 across: far enough that the cube fits
    // across a portrait panel too.
    sr_3d_camera_t camera;
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, SR_INT32_TO_FIXED(7));
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_DIV(camera.half_width, camera.half_height), SR_FIXED_1, SR_INT32_TO_FIXED(20));

    // A white light from above, to the right and in front.
    sr_3d_light_t light;
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    sr_fixed_t sina;
    sr_fixed_t cosa;
    sr_3d_transform_identity(&light.transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &sina, &cosa);
    sr_3d_transform_rotate_y(&light.transform, sina, cosa);
    sr_3d_transform_rotate_x(&light.transform, -sina, cosa);

    // The cube tipped towards the camera, turning about its vertical.
    const sr_fixed_t turn = SR_FIXED_DIV(SR_INT32_TO_FIXED(platform_millis() % 6000), SR_INT32_TO_FIXED(6000));
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_maths_trig(SR_INT32_TO_FIXED(25), &sina, &cosa);
    sr_3d_transform_rotate_x(&model, sina, cosa);
    sr_maths_trig(SR_FIXED_MUL(SR_FIXED_360, turn), &sina, &cosa);
    sr_3d_transform_rotate_y(&model, sina, cosa);

    sr_clear(backbuffer, sr_pack_pixel(30, 34, 46));
    sr_3d_z_buffer_clear(z_buffer);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, cube_mesh(), &model);

    // The text centred near the bottom.
    static const char text[] = "Hello, 3D world!";
    const sr_font_t* font = free_sans_9pt_7b();
    int16_t text_width;
    int16_t text_height;
    sr_font_text_size(font, sizeof(text) - 1, text, &text_width, &text_height);
    const int32_t text_top = backbuffer->height - text_height * 2;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, sizeof(text) - 1, text, (int16_t)((backbuffer->width - text_width) / 2), (int16_t)(text_top + font->baseline), 0, 0, font, SR_PIXEL_WHITE);

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
    if (z_buffer != NULL)
    {
        sr_3d_z_buffer_destroy(z_buffer);
        z_buffer = NULL;
    }
}

void app_event(const app_event_t* event)
{
    // A desktop's close button asks first: this app quits whenever it's asked to.
    if (event->type == APP_EVENT_QUIT_REQUESTED)
    {
        platform_quit();
    }
}
