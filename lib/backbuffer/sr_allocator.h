#pragma once

/**
 *  @file
 *  Allocator definitions
 */

#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include "sr_fixed_point.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  The allocator.
 */
typedef struct
{
    void* (*allocate)(size_t);  ///< Function pointer used to allocate memory
    void (*free)(void*);        ///< Function pointer used to free any allocated memory
} sr_allocator_t;

#ifdef  __cplusplus
}
#endif
