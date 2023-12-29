#pragma once

#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

typedef enum
{
    sr_display_rotation_0 = 0,
    sr_display_rotation_90 = 90,
    sr_display_rotation_180 = 180,
    sr_display_rotation_270 = 270
} sr_display_rotation_t;

typedef struct sr_display_t
{
    void* data;
    sr_backbuffer_t* backbuffer;
    sr_display_rotation_t rotation;

    void (*destroy)(struct sr_display_t*);
    void (*present)(struct sr_display_t*);
} sr_display_t;

typedef void (*sr_display_destroy_t)(sr_display_t*);
typedef void (*sr_display_present_t)(sr_display_t*);

sr_display_t* sr_display_alloc(sr_display_destroy_t destroy, sr_display_present_t present);
void sr_display_destroy(sr_display_t* display);
void sr_display_present(sr_display_t* display);

#ifdef  __cplusplus
}
#endif
