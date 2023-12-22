#pragma once

#include "display.h"

#ifdef  __cplusplus
extern "C" {
#endif

display_t* sdl_display_create(display_rotation_t rotation);
bool sdl_event_pump(void);

#ifdef  __cplusplus
}
#endif
