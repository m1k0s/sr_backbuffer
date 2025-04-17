#pragma once

#include "sr_display.h"

#ifdef  __cplusplus
extern "C" {
#endif

sr_display_t* lcd_display_create(sr_display_rotation_t rotation, sr_backbuffer_allocate_t alloc, sr_backbuffer_free_t free);

#ifdef  __cplusplus
}
#endif
