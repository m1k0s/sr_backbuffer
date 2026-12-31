#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "panel_driver.h"
#include "sr_backbuffer.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 *  Creates a display on a board's panel, which it starts. Destroying the display turns the panel off.
 *  @param panel        the panel's driver.
 *  @param rotation     how the panel is turned.
 *  @param rotatable    true if sr_esp32_panel_display_set_rotation() will turn it: the display then
 *                      takes the memory that its largest shape needs from the start.
 *  @param allocator    the allocator for the display and its recording.
 *  @return the display, or NULL if the panel can't be started or there isn't enough memory for the
 *  display or for its (DMA-capable) pixels (LCD_BAND_ROWS), having logged which.
 */
sr_display_t* sr_esp32_panel_display_create(const panel_driver_t* panel, sr_display_rotation_t rotation, bool rotatable, sr_allocator_t allocator);

/**
 *  Turns a display between frames: the backbuffer takes the new shape (sr_display_resize()) and the
 *  next frame is sent whole. A display that wasn't made rotatable grows its buffers to twice what
 *  they were for a shape wider than any it had, in DMA-capable internal RAM, which may not have the
 *  room.
 *  @param display  the display.
 *  @param rotation the rotation.
 *  @return false if there isn't the memory for the new shape, which leaves the display as it was.
 */
bool sr_esp32_panel_display_set_rotation(sr_display_t* display, sr_display_rotation_t rotation);

/**
 *  Turns the panel off or on again between frames. Off, it shows nothing and draws next to no
 *  power, and an AMOLED panel's pixels don't wear: send no frames until it is on again. On, the
 *  next frame is sent whole.
 *  @param display  the display.
 *  @param on       true to turn it on, false to turn it off.
 */
void sr_esp32_panel_display_set_on(sr_display_t* display, bool on);

/**
 *  Sets the panel's brightness between frames, while it is on. It lasts while the panel is off.
 *  @param display  the display.
 *  @param level    0 (the darkest: a backlight is off) to 255, or negative for the panel's
 *                  default.
 */
void sr_esp32_panel_display_set_brightness(sr_display_t* display, int32_t level);

#ifdef __cplusplus
}
#endif
