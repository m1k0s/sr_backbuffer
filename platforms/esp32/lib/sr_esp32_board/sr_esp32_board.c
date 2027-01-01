// The board that a program runs on and the display on its panel (sr_esp32_board.h).
#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

#include <assert.h>
#include <stddef.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include "sr_esp32_internal.h"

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

static const char TAG[] = "sr_esp32_board";

// The board, once its panel has started, and that panel's driver.
static const sr_esp32_board_t* s_board;
static const panel_driver_t* s_panel;
// The display there is, as a board has one panel, and what frees the display's own data
// (sr_display_t::data), which is sr_esp32's for a panel that esp_lcd drives.
static sr_display_t* s_display;
static sr_display_destroy_t s_destroy;
// Whether the panel is on, and the brightness that was asked for while it was off, if any was.
static bool s_on;
static bool s_brightness_waiting;
static int32_t s_brightness;

static const panel_driver_t* panel_of(const sr_display_t* display)
{
    assert(display != NULL && display == s_display);
    SR_UNUSED(display);
    return s_panel;
}

// The panel has been turned on: sets the brightness that was asked for while it was off.
static void board_panel_is_on(void)
{
    s_on = true;
    if (!s_brightness_waiting) { return; }
    s_brightness_waiting = false;
    s_panel->set_brightness(s_brightness);
}

static void board_panel_off(void)
{
    if (!s_on) { return; }
    s_on = false;
    s_panel->set_on(false);
}

static void board_destroy(sr_display_t* display)
{
    SR_UNUSED(display);
    board_panel_off();
    if (s_destroy != NULL) { s_destroy(display); }
    s_display = NULL;
}

// Sends whole rows (the frame, or a band of it). Returns while they are still being sent, once what
// was sent before has been: see board_wait.
static void board_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    // Rows back to back, as one transfer.
    assert(pitch == (int32_t)(sizeof(sr_pixel_t) * w));
    SR_UNUSED(pitch);
    panel_of(display)->send((sr_pixel_t*)pixels, (uint16_t)x, (uint16_t)y, w, h);
}

static void board_wait(sr_display_t* display)
{
    panel_of(display)->wait();
}

// The frame's size on a panel turned by rotation, and whether its rows and columns are exchanged.
static bool board_size(const sr_esp32_board_t* board, sr_display_rotation_t rotation, uint16_t* width, uint16_t* height)
{
    const bool exchanged = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_270;
    *width = exchanged ? board->height : board->width;
    *height = exchanged ? board->width : board->height;
    return exchanged;
}

sr_display_t* sr_esp32_board_display_create_with_args(const sr_esp32_board_t* board, sr_esp32_board_args_t args)
{
#if PLACEMENT_PAD
    if (placement_pad_run)
    {
        placement_pad();
    }
#endif
    assert(board != NULL);
    if (s_display != NULL || (s_board != NULL && s_board != board))
    {
        ESP_LOGE(TAG, "%s can't be started: %s %s", board->name, s_board->name, s_display != NULL ? "has a display" : "was started before");
        return NULL;
    }
    // The SH8601 and CO5300 take windows on even rows only, and in landscape 4 rows at a time.
    const uint16_t band_rows = args.band_rows != 0 ? args.band_rows : SR_ESP32_BAND_ROWS;
    const uint16_t longer = board->width > board->height ? board->width : board->height;
    if (band_rows < longer && band_rows % 4 != 0)
    {
        ESP_LOGE(TAG, "bands of %u rows: they need a multiple of 4", (unsigned)band_rows);
        return NULL;
    }
    const sr_allocator_t allocator = args.allocator.allocate != NULL ? args.allocator : sr_esp32_allocator();

    uint16_t width;
    uint16_t height;
    const bool exchanged = board_size(board, args.rotation, &width, &height);
    const panel_driver_t* panel = board->drivers->panel;
    const esp_err_t error = panel->start(exchanged || args.rotatable);
    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "%s: the panel can't be started (%s)", board->name, esp_err_to_name(error));
        return NULL;
    }
    s_board = board;
    s_panel = panel;
    board_panel_is_on();

    // A display that turns is made at its largest, then resized: buffers only grow, to twice
    // what they had, and on a Waveshare board two band pixmaps of twice a portrait band's don't
    // fit beside the two they replace.
    const uint16_t created_width = args.rotatable ? longer : width;
    const uint16_t created_height = args.rotatable ? longer : height;
    sr_display_t* display;
    if (panel->create_display != NULL)
    {
        display = panel->create_display(created_width, created_height, band_rows, allocator);
    }
    else
    {
        display = sr_display_create(created_width, created_height, band_rows, sr_esp32_pixel_allocator(), NULL, &board_send, &board_wait, allocator);
        if (display == NULL)
        {
            ESP_LOGE(TAG, "no memory for a %ux%u display: internal RAM for DMA has %u bytes free, %u in one block", (unsigned)width, (unsigned)height,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        }
    }
    if (display == NULL)
    {
        board_panel_off();
        return NULL;
    }
    s_display = display;
    s_destroy = display->destroy;
    display->destroy = &board_destroy;
    if ((args.rotatable && !sr_display_resize(display, width, height)) || panel->turn(args.rotation) != ESP_OK)
    {
        ESP_LOGE(TAG, "the display can't be turned by %u degrees", (unsigned)args.rotation);
        sr_display_destroy(display);
        return NULL;
    }
    display->rotation = args.rotation;
    if (!args.one_core) { sr_esp32_display_use_worker(display); }
    sr_esp32_board_start_input(args.motion_rate);
    return display;
}

bool sr_esp32_board_set_rotation(sr_display_t* display, sr_display_rotation_t rotation)
{
    const panel_driver_t* panel = panel_of(display);
    uint16_t width;
    uint16_t height;
    board_size(s_board, rotation, &width, &height);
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

void sr_esp32_board_set_panel_on(sr_display_t* display, bool on)
{
    const panel_driver_t* panel = panel_of(display);
    if (!on)
    {
        board_panel_off();
        return;
    }
    if (s_on) { return; }
    panel->set_on(true);
    board_panel_is_on();
    // A panel needn't keep its pixels while asleep: send all of the next frame.
    sr_display_invalidate(display);
}

void sr_esp32_board_set_brightness(sr_display_t* display, int32_t level)
{
    assert(level <= 255);
    const panel_driver_t* panel = panel_of(display);
    if (s_on)
    {
        panel->set_brightness(level);
        return;
    }
    s_brightness = level;
    s_brightness_waiting = true;
}

const sr_esp32_board_t* sr_esp32_board(void)
{
    return s_board;
}

const sr_display_t* sr_esp32_board_display(void)
{
    return s_display;
}

#endif
