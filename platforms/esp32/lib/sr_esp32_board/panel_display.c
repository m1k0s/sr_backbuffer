// A display on a board's panel. Empty for another platform, whose build may take in the folder.
#if defined(ESP_PLATFORM)

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include "panel_display.h"
#include "sr_esp32.h"

// 0 for a backbuffer that holds the whole screen, in internal DMA capable RAM. Otherwise the
// display is banded (see sr_display_create): its backbuffer records what is drawn, and the
// present draws it this many rows at a time into two band pixmaps of that many rows, one
// drawn while the other is sent, which is all the internal RAM it takes (the recording
// goes through the app's allocator). Faster than a whole frame even where one fits (see
// platformio.ini, which sets it for every board). A multiple of 4: some panels (the SH8601 and
// CO5300) take windows on even rows only, and in landscape 4 rows at a time.
#ifndef LCD_BAND_ROWS
#define LCD_BAND_ROWS 0
#endif

#if LCD_BAND_ROWS < 0 || LCD_BAND_ROWS % 4 != 0
#error "LCD_BAND_ROWS is a multiple of 4, or 0 for a whole frame"
#endif

// Bytes of never-run code placed before the app's in flash, to move every flash function of
// the app and the libraries it compiles by that much (this object links before the app's):
// timing a build at several pads shows how much of a difference is where the code landed
// (tools/board.py ENV --flags "-DPLACEMENT_PAD=256"). A multiple of 4; the instruction
// cache's sets repeat every 2048.
#ifndef PLACEMENT_PAD
#define PLACEMENT_PAD 0
#endif

#if PLACEMENT_PAD
#define PLACEMENT_PAD_STRING_(x) #x
#define PLACEMENT_PAD_STRING(x) PLACEMENT_PAD_STRING_(x)
static volatile bool placement_pad_run = false;
// It reads the flag for a relocation: the linker puts code without one after the rest.
static SR_NOINLINE void placement_pad(void)
{
    if (placement_pad_run)
    {
        __asm__ volatile(".fill " PLACEMENT_PAD_STRING(PLACEMENT_PAD) ", 1, 0");
    }
}
#endif

static const char TAG[] = "panel_display";

// The display there is, as a board has one panel, that panel's driver, and what frees the display's
// own data (sr_display_t::data), which is sr_esp32's for a panel that esp_lcd drives.
static sr_display_t* s_display;
static const panel_driver_t* s_panel;
static sr_display_destroy_t s_destroy;

static const panel_driver_t* panel_of(const sr_display_t* display)
{
    assert(display != NULL && display == s_display);
    SR_UNUSED(display);
    return s_panel;
}

static void panel_display_destroy(sr_display_t* display)
{
    panel_of(display)->set_on(false);
    if (s_destroy != NULL) { s_destroy(display); }
    s_display = NULL;
}

// Sends whole rows (the frame, or a band of it). Returns while they are still being sent,
// once what was sent before has been: see panel_display_wait.
static void panel_display_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    // Rows back to back, as one transfer.
    assert(pitch == (int32_t)(sizeof(sr_pixel_t) * w));
    SR_UNUSED(pitch);
    panel_of(display)->send((sr_pixel_t*)pixels, (uint16_t)x, (uint16_t)y, w, h);
}

static void panel_display_wait(sr_display_t* display)
{
    panel_of(display)->wait();
}

// The frame's size on a panel turned by rotation, and whether its rows and columns are exchanged.
static bool panel_display_size(const panel_driver_t* panel, sr_display_rotation_t rotation, uint16_t* width, uint16_t* height)
{
    const bool exchanged = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_270;
    *width = exchanged ? panel->height : panel->width;
    *height = exchanged ? panel->width : panel->height;
    return exchanged;
}

sr_display_t* sr_esp32_panel_display_create(const panel_driver_t* panel, sr_display_rotation_t rotation, bool rotatable, sr_allocator_t allocator)
{
#if PLACEMENT_PAD
    if (placement_pad_run)
    {
        placement_pad();
    }
#endif
    assert(panel != NULL);
    uint16_t width;
    uint16_t height;
    const bool exchanged = panel_display_size(panel, rotation, &width, &height);
    const esp_err_t error = panel->start(exchanged || rotatable);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "the panel can't be started (%s)", esp_err_to_name(error));
        return NULL;
    }

    // A display that turns is made at its largest, then resized: buffers only grow, to twice
    // what they had, and on a Waveshare board two band pixmaps of twice a portrait band's don't
    // fit beside the two they replace.
    const uint16_t largest = width > height ? width : height;
    const uint16_t created_width = rotatable ? largest : width;
    const uint16_t created_height = rotatable ? largest : height;
    sr_display_t* display;
    if (panel->create_display != NULL)
    {
        display = panel->create_display(created_width, created_height, LCD_BAND_ROWS, allocator);
    }
    else
    {
        display = sr_display_create(created_width, created_height, LCD_BAND_ROWS, sr_esp32_pixel_allocator(), NULL, &panel_display_send, &panel_display_wait, allocator);
        if (display == NULL)
        {
            ESP_LOGE(TAG, "no memory for a %ux%u display: internal RAM for DMA has %u bytes free, %u in one block", (unsigned)width, (unsigned)height,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        }
    }
    if (display == NULL)
    {
        panel->set_on(false);
        return NULL;
    }
    s_display = display;
    s_panel = panel;
    s_destroy = display->destroy;
    display->destroy = &panel_display_destroy;
    if ((rotatable && !sr_display_resize(display, width, height)) || panel->turn(rotation) != ESP_OK)
    {
        ESP_LOGE(TAG, "the display can't be turned by %u degrees", (unsigned)rotation);
        sr_display_destroy(display);
        return NULL;
    }
    display->rotation = rotation;
    return display;
}

bool sr_esp32_panel_display_set_rotation(sr_display_t* display, sr_display_rotation_t rotation)
{
    const panel_driver_t* panel = panel_of(display);
    uint16_t width;
    uint16_t height;
    panel_display_size(panel, rotation, &width, &height);
    // Turned first: it takes less memory than the pixels, which may take what it needs.
    const bool turned = panel->turn(rotation) == ESP_OK && sr_display_resize(display, width, height);
    if (turned)
    {
        display->rotation = rotation;
    }
    else
    {
        // Back as it was, at the size it still has.
        panel->turn(display->rotation);
    }
    // The screen shows the last frame turned: send all of the next.
    sr_display_invalidate(display);
    return turned;
}

void sr_esp32_panel_display_set_on(sr_display_t* display, bool on)
{
    panel_of(display)->set_on(on);
    // A panel needn't keep its pixels while asleep: send all of the next frame.
    if (on) { sr_display_invalidate(display); }
}

void sr_esp32_panel_display_set_brightness(sr_display_t* display, int32_t level)
{
    panel_of(display)->set_brightness(level);
}

#endif
