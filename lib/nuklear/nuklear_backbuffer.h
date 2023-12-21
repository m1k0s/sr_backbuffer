#pragma once

#include "backbuffer.h"
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_STANDARD_VARARGS
#include "nuklear.h"

#ifdef  __cplusplus
extern "C" {
#endif

NK_API void nk_backbuffer_render(backbuffer_t* backbuffer, struct nk_context* context);
NK_API void nk_wrap_font(const font_t* const font, struct nk_user_font* user_font);

#ifdef  __cplusplus
}
#endif
