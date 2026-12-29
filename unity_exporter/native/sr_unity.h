// What the C# bindings (package/Runtime, namespace SR) need of C beside the library's own API.
// make_bindings.py binds these functions as it does the library's, in generated/exports.c, whose
// functions are what C# calls: each catches a failed assert, returns whether one failed, and gives
// every allocator that the library asks for as sr_unity_allocator.
#ifndef SR_UNITY_H_
#define SR_UNITY_H_

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"

/** Returns what the last assert that failed on this thread was, as one line of text. */
const char* sr_unity_error(void);

/**
 *  Copies a pixmap's pixels as a BGRA32 texture of Unity's holds them: the bottom row first, and
 *  opaque.
 *  @param backbuffer   the pixmap.
 *  @param[out] pixels  the texture's memory, width * height pixels.
 */
void sr_unity_copy_pixels(const sr_backbuffer_t* backbuffer, uint32_t* pixels);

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
 *  Frees all that the library has allocated, whoever holds it. Nothing of the library can be used
 *  after it: it is for closing the library.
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
    sr_unity_thread_t* const sr_unity_this = sr_unity_thread(); \
    jmp_buf* const sr_unity_outer = sr_unity_this->called; \
    sr_unity_this->called = &sr_unity_here; \
    if (_setjmp(sr_unity_here) != 0) \
    { \
        sr_unity_this->called = sr_unity_outer; \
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
const sr_unity_library_t* sr_unity_library(void);

#endif // SR_UNITY_H_
