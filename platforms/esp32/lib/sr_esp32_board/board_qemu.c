#include "sr_esp32_board_internal.h"
#if SR_ESP32_BOARD_BUILT

// The window's size: the T-Display-S3-AMOLED's, unless the build flags set another, such as the
// Waveshare's (-DQEMU_WIDTH=368 -DQEMU_HEIGHT=448).
#ifndef QEMU_WIDTH
#define QEMU_WIDTH 240
#endif
#ifndef QEMU_HEIGHT
#define QEMU_HEIGHT 536
#endif

// QEMU's own limits are 800x600 and 10x10, and it cuts a larger window without a word.
#if QEMU_WIDTH < 10 || QEMU_WIDTH > 600 || QEMU_HEIGHT < 10 || QEMU_HEIGHT > 600
#error "QEMU_WIDTH and QEMU_HEIGHT go from 10 to 600, as the window can be turned"
#endif

static const sr_esp32_board_drivers_t drivers =
{
    .panel = &sr_esp32_panel_qemu,
    // QEMU emulates the USB Serial/JTAG port too, but its release of November 2026 connects it to
    // nothing.
    .serial = &sr_esp32_serial_uart,
};

const sr_esp32_board_t sr_esp32_board_qemu =
{
    .name = "QEMU",
    .width = QEMU_WIDTH,
    .height = QEMU_HEIGHT,
    .safe_inset = 16,   // The window has no rounded corners: the boards' inset, so that a program is laid out as on them.
    .te_pin = -1,
    .drivers = &drivers,
};

#endif
