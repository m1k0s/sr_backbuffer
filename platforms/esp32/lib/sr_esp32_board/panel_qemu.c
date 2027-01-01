#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// The display that QEMU adds to the chip (hw/display/esp_rgb.c in Espressif's QEMU): memory for its
// pixels, and registers, which take 32-bit accesses alone. A position or a size is x or the width in
// the high half and y or the height in the low one.
#define QEMU_PIXELS ((volatile uint16_t*)0x20000000)
#define QEMU_REGISTER(offset) (*(volatile uint32_t*)(0x21000000 + (offset)))
#define QEMU_WINDOW_SIZE QEMU_REGISTER(0x04)
#define QEMU_UPDATE_FROM QEMU_REGISTER(0x08)
#define QEMU_UPDATE_TO QEMU_REGISTER(0x0c)
#define QEMU_UPDATE_PIXELS QEMU_REGISTER(0x10)
#define QEMU_UPDATE_START QEMU_REGISTER(0x14)
#define QEMU_BITS_PER_PIXEL QEMU_REGISTER(0x18)

static uint32_t window_width;
static uint32_t window_height;

// Asks for the window to be drawn from QEMU_PIXELS, which QEMU does when it next refreshes it. It
// takes one area at a time, so the area is the whole window: a band's would replace that of the band
// before it.
static void window_update(void)
{
    QEMU_UPDATE_FROM = 0;
    QEMU_UPDATE_TO = (window_width << 16) | window_height;
    QEMU_UPDATE_PIXELS = (uint32_t)QEMU_PIXELS;
    QEMU_UPDATE_START = 1;
}

static esp_err_t panel_qemu_turn(sr_display_rotation_t rotation)
{
    const bool exchanged = rotation == sr_display_rotation_90 || rotation == sr_display_rotation_270;
    window_width = exchanged ? sr_esp32_board_qemu.height : sr_esp32_board_qemu.width;
    window_height = exchanged ? sr_esp32_board_qemu.width : sr_esp32_board_qemu.height;
    QEMU_WINDOW_SIZE = (window_width << 16) | window_height;
    return ESP_OK;
}

static esp_err_t panel_qemu_start(bool landscape)
{
    SR_UNUSED(landscape);
    QEMU_BITS_PER_PIXEL = 16;
    return panel_qemu_turn(sr_display_rotation_0);
}

// The boards' panels take RGB565 with its bytes swapped, and the window takes it as the CPU has it.
static void panel_qemu_send(sr_pixel_t* pixels, uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    for (uint32_t row = 0; row < h; ++row)
    {
        volatile uint16_t* to = QEMU_PIXELS + (y + row) * window_width + x;
        for (uint32_t i = 0; i < w; ++i) { to[i] = SR_BSWAP16(pixels[i]); }
        pixels += w;
    }
    window_update();
}

// The pixels have been copied by the time send returns.
static void panel_qemu_wait(void)
{
}

static void panel_qemu_set_on(bool on)
{
    if (on) { return; }
    for (uint32_t i = 0; i < window_width * window_height; ++i) { QEMU_PIXELS[i] = 0; }
    window_update();
}

static void panel_qemu_set_brightness(int32_t level)
{
    SR_UNUSED(level);
}

const panel_driver_t sr_esp32_panel_qemu =
{
    .start = &panel_qemu_start,
    .turn = &panel_qemu_turn,
    .send = &panel_qemu_send,
    .wait = &panel_qemu_wait,
    .set_on = &panel_qemu_set_on,
    .set_brightness = &panel_qemu_set_brightness,
};

#endif
