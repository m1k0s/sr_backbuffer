#pragma once

#include <assert.h>
#include "backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

typedef enum
{
    display_rotation_0 = 0,
    display_rotation_90 = 90,
    display_rotation_180 = 180,
    display_rotation_270 = 270
} display_rotation_t;

typedef struct display_t
{
    void* data;
    backbuffer_t* backbuffer;
    display_rotation_t rotation;

    void (*destroy)(struct display_t*);
    void (*present)(struct display_t*);
} display_t;

typedef void (*display_destroy_t)(display_t*);
typedef void (*display_present_t)(display_t*);

display_t* display_alloc(display_destroy_t destroy, display_present_t present);
void display_destroy(display_t* display);
void display_present(display_t* display);

#ifdef  __cplusplus
}
#endif
