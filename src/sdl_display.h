#pragma once

#include "display.h"

#ifdef  __cplusplus
extern "C" {
#endif

display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height);

#ifdef  __cplusplus
}
#endif
