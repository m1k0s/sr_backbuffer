// What the desktop platforms share: see platform_desktop.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"

void platform_log(const char* text)
{
    fputs(text, stdout);
    fflush(stdout);
}

static void* default_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    return malloc(size);
}

static void default_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    free(p);
}

void desktop_app_name(const char* path, char* name, uint32_t size)
{
    const char* start = path;
    for (const char* c = path; *c != '\0'; ++c)
    {
        if (*c == '/' || *c == '\\') { start = c + 1; }
    }
    uint32_t length = (uint32_t)strlen(start);
    const char* exe = ".exe";
    if (length > 4)
    {
        bool matches = true;
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t c = (uint8_t)start[length - 4 + i];
            matches = matches && (c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) == (uint8_t)exe[i];
        }
        if (matches) { length -= 4; }
    }
    if (length == 0)
    {
        start = "app";
        length = 3;
    }
    if (length > size - 1) { length = size - 1; }
    memcpy(name, start, length);
    name[length] = '\0';
}

void desktop_config_init(app_config_t* config, const char* title, uint16_t width, uint16_t height, uint32_t pixel_size)
{
    config->title = title;
    config->width = width;
    config->height = height;
    config->rotation = sr_display_rotation_0;
    config->band_rows = 0;
    config->pixel_size = pixel_size;
    config->resize = APP_RESIZE_FIXED;
    config->vsync = true;
    config->allocator = (sr_allocator_t){ .data = { .ptr = NULL }, .allocate = &default_allocate, .free = &default_free };
}

void desktop_config_size(const app_config_t* config, uint32_t* width, uint32_t* height)
{
    const bool exchanged = config->rotation == sr_display_rotation_90 || config->rotation == sr_display_rotation_270;
    *width = exchanged ? config->height : config->width;
    *height = exchanged ? config->width : config->height;
}

void desktop_window_size(uint32_t width, uint32_t height, uint32_t pixel_size, uint32_t screen_width, uint32_t screen_height, uint32_t* window_width, uint32_t* window_height)
{
    uint32_t size = pixel_size;
    while (size > 1 && (width * size > screen_width || height * size > screen_height)) { --size; }
    *window_width = width * size;
    *window_height = height * size;
    if (*window_width > screen_width || *window_height > screen_height)
    {
        const double fit_width = (double)screen_width / width;
        const double fit_height = (double)screen_height / height;
        const double fit = (fit_width < fit_height ? fit_width : fit_height) * 0.9;
        *window_width = (uint32_t)(width * fit);
        *window_height = (uint32_t)(height * fit);
    }
}

void desktop_layout(desktop_layout_t* layout, uint32_t window_width, uint32_t window_height, uint32_t width, uint32_t height, uint32_t pixel_size, bool follow, uint32_t scale_limit)
{
    if (window_width == 0 || window_height == 0)
    {
        return;
    }
    if (follow)
    {
        const uint32_t max = (1u << 15) / sizeof(uint32_t) - 1;
        const uint32_t w = window_width / pixel_size;
        const uint32_t h = window_height / pixel_size;
        layout->target_width = w < 16 ? 16 : w > max ? max : w;
        layout->target_height = h < 16 ? 16 : h > max ? max : h;
        layout->scale = pixel_size;
    }
    else
    {
        const double fit_width = (double)window_width / width;
        const double fit_height = (double)window_height / height;
        const double fit = fit_width < fit_height ? fit_width : fit_height;
        layout->target_width = width;
        layout->target_height = height;
        layout->scale = fit >= 1.0 ? (double)(uint32_t)fit : fit;
        if (scale_limit != 0 && layout->scale > scale_limit)
        {
            layout->scale = scale_limit;
        }
    }
    layout->shown_width = (uint32_t)(layout->target_width * layout->scale + 0.5);
    layout->shown_height = (uint32_t)(layout->target_height * layout->scale + 0.5);
    if (layout->shown_width < 1) { layout->shown_width = 1; }
    if (layout->shown_height < 1) { layout->shown_height = 1; }
    layout->shown_x = ((int32_t)window_width - (int32_t)layout->shown_width) / 2;
    layout->shown_y = ((int32_t)window_height - (int32_t)layout->shown_height) / 2;
}

// v rounded down, as floor does, without libm.
static int32_t floor_whole(double v)
{
    const int32_t i = (int32_t)v;
    return v < (double)i ? i - 1 : i;
}

void desktop_layout_point(const desktop_layout_t* layout, double window_x, double window_y, int32_t* x, int32_t* y)
{
    *x = floor_whole((window_x - layout->shown_x) / layout->scale);
    *y = floor_whole((window_y - layout->shown_y) / layout->scale);
}

uint32_t desktop_grow(uint32_t size, uint32_t capacity)
{
    return size > capacity ? (size + 255) & ~255u : capacity;
}

void desktop_convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha)
{
    const uint32_t a = alpha << 24;
    for (uint32_t i = 0; i < width; ++i)
    {
#if defined(SR_PIXEL_XRGB8888)
        out[i] = a | (in[i] & 0xffffffu);
#else
        const uint32_t p = SR_PIXEL_FIX_BYTE_ORDER(in[i]);
        const uint32_t r = (p >> 11) & 0x1f;
        const uint32_t g = (p >> 5) & 0x3f;
        const uint32_t b = p & 0x1f;
        out[i] = a | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#endif
    }
}

uint32_t desktop_click(desktop_clicks_t* clicks, uint32_t button, uint32_t time, int32_t x, int32_t y, uint32_t interval, int32_t near_x, int32_t near_y)
{
    const bool again = clicks->count > 0 && button == clicks->button && time - clicks->time <= interval && abs(x - clicks->x) <= near_x && abs(y - clicks->y) <= near_y;
    clicks->count = again ? clicks->count + 1 : 1;
    clicks->button = button;
    clicks->time = time;
    clicks->x = x;
    clicks->y = y;
    return clicks->count;
}
