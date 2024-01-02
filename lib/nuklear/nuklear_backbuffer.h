#pragma once

#include "sr_backbuffer.h"
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_STANDARD_VARARGS
#include "nuklear.h"

#ifdef  __cplusplus
extern "C" {
#endif

NK_API void nk_backbuffer_render(struct nk_context* context, sr_backbuffer_t* backbuffer);
NK_API void nk_backbuffer_font(struct nk_user_font* user_font, const sr_font_t* const font);

#ifdef  __cplusplus
}
#endif
