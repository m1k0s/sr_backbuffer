#pragma once

#include <stdbool.h>
#include "sr_backbuffer.h"
#include "app.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Create an LCD backed display container.
 *  @param rotation     the display rotation, or the nearest the panel gives, which the
 *                      display's rotation says.
 *  @param orientation  the shape it takes (app_config_t::orientation): 90 degrees further than
 *                      rotation where rotation gives the other.
 *  @param rotatable    whether lcd_display_set_rotation will turn it (app_config_t::rotatable):
 *                      the display then takes the memory its largest shape needs from the start.
 *  @param allocator    the allocator to use.
 *  @return the newly allocated display container, or NULL if there is not enough memory
 *  for it or for its (DMA capable) backbuffer or band pixmaps (LCD_BAND_ROWS).
 */
sr_display_t* lcd_display_create(sr_display_rotation_t rotation, app_orientation_t orientation, bool rotatable, sr_allocator_t allocator);

/**
 *  Turns a display between frames, as lcd_display_create does: the backbuffer takes the new
 *  shape (sr_display_resize) and the next frame is sent whole. A display not made rotatable
 *  grows its buffers to twice what they were for a shape wider than any it had, in DMA capable
 *  internal RAM, which may not have the room.
 *  @param display   the display.
 *  @param rotation  the rotation, or the nearest the panel gives, which the display's rotation
 *                   says.
 *  @return false if the display couldn't take the new size, which leaves it as it was.
 */
bool lcd_display_set_rotation(sr_display_t* display, sr_display_rotation_t rotation);

/**
 *  Turns the panel off or on again between frames. Off, it shows nothing and draws next to no
 *  power, and an AMOLED panel's pixels don't wear: send no frames until it is on again. On, it
 *  shows the last frame it was sent, and the next frame is sent whole.
 *  @param display  the display.
 *  @param on       true to turn it on, false to turn it off.
 */
void lcd_display_set_power(sr_display_t* display, bool on);

/**
 *  Sets the panel's brightness between frames, while it is on. It lasts across
 *  lcd_display_set_power.
 *  @param display  the display.
 *  @param level    0 (the darkest: a backlight is off) to 255, or negative for the panel's
 *                  default.
 */
void lcd_display_set_brightness(sr_display_t* display, int32_t level);

#ifdef  __cplusplus
}
#endif
