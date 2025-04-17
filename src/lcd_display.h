#pragma once

#include "sr_display.h"

#ifdef  __cplusplus
extern "C" {
#endif

sr_display_t* lcd_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator);

#ifdef  __cplusplus
}
#endif
