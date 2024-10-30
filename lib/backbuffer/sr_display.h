#pragma once

/**
 *  @file
 *  Basic display life-cycle management.
 */

#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *	Display rotation.
 */
typedef enum
{
    sr_display_rotation_0 = 0,      ///< 0 degree rotation.
    sr_display_rotation_90 = 90,    ///< 90 degree rotation.
    sr_display_rotation_180 = 180,  ///< 180 degree rotation.
    sr_display_rotation_270 = 270   ///< 270 degree rotation.
} sr_display_rotation_t;

/**
 *	Generic display container.
 */
typedef struct sr_display_t
{
    void* data;                             ///< Display internal data.
    sr_backbuffer_t* backbuffer;            ///< Display backbuffer.
    sr_display_rotation_t rotation;         ///< Display rotation.

    void (*destroy)(struct sr_display_t*);  ///< Internal function pointer used by sr_display_destroy.
    void (*present)(struct sr_display_t*);  ///< Internal function pointer used by sr_display_present.
    void (*free)(void*);                    ///< Internal function pointer used to free any allocated memory
} sr_display_t;

typedef void (*sr_display_destroy_t)(sr_display_t*);
typedef void (*sr_display_present_t)(sr_display_t*);

/**
 *	Allocate a display container and initialise the destroy & present function pointers.
 *  @param destroy  function pointer used by sr_display_destroy.
 *  @param present  function pointer used by sr_display_present.
 *  @param alloc  function pointer used to allocate memory.
 *  @param free  function pointer used to free memory.
 *  @return the newly allocated display container.
 */
sr_display_t* sr_display_create(sr_display_destroy_t destroy, sr_display_present_t present, sr_backbuffer_allocate_t alloc, sr_backbuffer_free_t free);

/**
 *	Destroy & de-allocate the supplied display.
 *  @param display  the display.
 */
void sr_display_destroy(sr_display_t* display);

/**
 *	Present the supplied display.
 *  @param display  the display.
 */
void sr_display_present(sr_display_t* display);

#ifdef  __cplusplus
}
#endif
