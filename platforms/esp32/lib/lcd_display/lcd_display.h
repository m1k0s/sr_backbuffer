#pragma once

#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  Create an LCD backed display container.
 *  @param rotation  the display rotation, or the nearest the panel gives, which the
 *                   display's rotation says.
 *  @param allocator    the allocator to use.
 *  @return the newly allocated display container, or NULL if there is not enough memory
 *  for it or for its (DMA capable) backbuffer or band pixmaps (LCD_BAND_ROWS).
 */
sr_display_t* lcd_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator);

#ifdef  __cplusplus
}
#endif
