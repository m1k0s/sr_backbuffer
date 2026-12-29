// What the C# bindings (package/Runtime, namespace SR) need of C beside the library's own API.
// make_bindings.py binds these functions as it does the library's, in generated/exports.c, whose
// functions are what C# calls: each catches a failed assert, returns whether one failed, and gives
// every allocator that the library asks for as sr_unity_allocator.
#ifndef SR_UNITY_H_
#define SR_UNITY_H_

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"
#include "system.h"

/** Returns what the last assert that failed on this thread was, as one line of text. */
const char* sr_unity_error(void);

/**
 *  Creates the display that an SR.Display is in C, whose backbuffer holds the whole frame. 3D drawn
 *  into it is queued, then drawn on sr_unity_threads() threads. sr_display_destroy() destroys it.
 *  @param width    the width in pixels.
 *  @param height   the height in pixels.
 *  @return the display, or NULL if there was no memory for it.
 */
sr_display_t* sr_unity_display_create(uint16_t width, uint16_t height);

/**
 *  Draws what is queued in a display that sr_unity_display_create() created, then copies its pixels
 *  as a BGRA32 texture of Unity's holds them: the bottom row first, and opaque.
 *  @param display      the display.
 *  @param[out] pixels  the texture's memory, width * height pixels.
 */
void sr_unity_display_present(sr_display_t* display, uint32_t* pixels);

/**
 *  Draws the 3D that is queued in a display's backbuffer, if any is. Call it before destroying or
 *  changing what that may use, and before reading its pixels or depths. A banded display's stays
 *  queued, as it can only be drawn as the frame is presented.
 */
void sr_unity_draw_queued(void);

/** Returns how many threads 3D is drawn on, the calling one included: as many as there are processors, until sr_unity_set_threads(). On the Web it is always 1. */
uint32_t sr_unity_threads(void);

/**
 *  Sets how many threads 3D is drawn on, except on the Web, where it does nothing. A display's work is
 *  split to suit them from its next frame on.
 *  @param count    how many, the calling one included: 1 to SR_UNITY_THREADS_MAX.
 */
void sr_unity_set_threads(uint32_t count);

/** The most threads that sr_unity_set_threads() takes. */
#define SR_UNITY_THREADS_MAX 64

/**
 *  Loads an asset pack from a copy of its bytes, which it keeps with it.
 *  @param pack         the pack's bytes.
 *  @param size         how many there are.
 *  @param[out] error   receives why the pack was refused, as one line of text.
 *  @param error_size   the size of error in bytes.
 *  @return the pack, or NULL if it was refused.
 */
sr_assets_t* sr_unity_assets_load(const void* pack, uint32_t size, char* error, uint32_t error_size);

/**
 *  Unloads a pack that sr_unity_assets_load() loaded, and frees its bytes.
 *  @param assets   the pack.
 */
void sr_unity_assets_unload(sr_assets_t* assets);

/** Returns a small font that is always there: Minogram, 6 by 10 pixels. */
const sr_font_t* sr_unity_font(void);

/**
 *  Frees a block that the library allocated for its caller, as sr_assets_write()'s pack.
 *  @param block    the block, or NULL to do nothing.
 */
void sr_unity_free(void* block);

/**
 *  Stops the library's threads and frees all that it has allocated, whoever holds it. Nothing of the
 *  library can be used after it: it is for closing the library.
 */
void sr_unity_free_all(void);

// The rest is generated/exports.c's.

/** The allocator of all that the bindings make. */
extern const sr_allocator_t sr_unity_allocator;

/** What each thread that C# calls from has of its own. */
typedef struct sr_unity_thread_t
{
    struct sr_unity_thread_t* next;     ///< Internal: another thread's.
    jmp_buf* called;                    ///< Where a failed assert jumps back to: the last function that C# called.
    char error[512];                    ///< What the last assert that failed was.
} sr_unity_thread_t;

/** Returns the calling thread's. */
sr_unity_thread_t* sr_unity_thread(void);

// What exports.c calls in place of the functions they are named after (make_bindings.py's
// EXPORTED_AS), as C# can't keep to what those ask of their callers: 3D drawn into a display's
// backbuffer is drawn later. A material or fog that C# passes by value is gone once the call
// returns, so it is copied. What is queued for another backbuffer is drawn first, as that one may be
// the texture of what is drawn here.
void sr_unity_draw_mesh(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_3d_draw_mesh_args_t args);
void sr_unity_draw_sprites(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_draw_sprites_args_t args);
void sr_unity_draw_triangle_list(sr_3d_triangle_list_t* list, sr_3d_draw_triangle_list_args_t args);
void sr_unity_draw_world(sr_3d_world_t* world, sr_backbuffer_t* backbuffer, sr_3d_world_draw_args_t args);

/** Returns the backbuffer that has 3D queued, or NULL. */
sr_backbuffer_t* sr_unity_queued(void);

/**
 *  Forgets what was being drawn from the queue as an assert failed, so that more can be queued.
 *  What is still only queued stays.
 *  @param queued   what sr_unity_queued() returned before the call that failed.
 */
void sr_unity_queue_failed(sr_backbuffer_t* queued);

/**
 *  @def SR_UNITY_ENTER
 *  Starts a function that C# calls, which returns 1 if an assert fails in it, and otherwise 0, by
 *  SR_UNITY_LEAVE(). One that calls back into C# may be entered again before it returns. Without
 *  asserts (NDEBUG) there is nothing to catch.
 */
/**
 *  @def SR_UNITY_LEAVE
 *  Ends a function that SR_UNITY_ENTER() started.
 */
#if defined(NDEBUG)
#define SR_UNITY_ENTER()
#define SR_UNITY_LEAVE() return 0
#else
#define SR_UNITY_ENTER() \
    jmp_buf sr_unity_here; \
    sr_backbuffer_t* const sr_unity_queued_before = sr_unity_queued(); \
    sr_unity_thread_t* const sr_unity_this = sr_unity_thread(); \
    jmp_buf* const sr_unity_outer = sr_unity_this->called; \
    sr_unity_this->called = &sr_unity_here; \
    if (SR_UNITY_SET_JUMP(sr_unity_here) != 0) \
    { \
        sr_unity_this->called = sr_unity_outer; \
        sr_unity_queue_failed(sr_unity_queued_before); \
        return 1; \
    }

#define SR_UNITY_LEAVE() \
    sr_unity_this->called = sr_unity_outer; \
    return 0
#endif

typedef void (*sr_unity_function_t)(void);

/** What C# reads as it loads the library. */
typedef struct
{
    uint32_t hash;                          ///< Of every declaration that was bound: C#'s must be the same.
    uint32_t functions_count;               ///< How many functions there are.
    const sr_unity_function_t* functions;   ///< The functions, in Native.cs's order.
    uint32_t layouts_count;                 ///< How many numbers layouts has.
    const uint32_t* layouts;                ///< Each struct's size, then its fields' offsets, in Layouts.cs's order.
} sr_unity_library_t;

/** The one function that C# finds by its name. */
SR_UNITY_EXPORT const sr_unity_library_t* sr_unity_library(void);

#endif // SR_UNITY_H_
