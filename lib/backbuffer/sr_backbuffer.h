// SPDX-License-Identifier: Zlib
// Copyright (c) 2023-2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_BACKBUFFER_H_
#define SR_BACKBUFFER_H_

/**
 *  @file
 *  A fixed-point software rasteriser for small screens, in a single header.
 *
 *  - **Backbuffers:** pixmaps (one sr_pixel_t per pixel) and 1-bit bitmaps, in memory the
 *    library allocates or the caller's own. Each has a scissor rect that clips what is drawn.
 *    Images drawn from can also be keyed pixmaps, or alpha pixmaps of premultiplied texels
 *    with an 8-bit alpha, which blend.
 *  - **2D drawing:** pixels, lines and antialiased lines, rects (outlined, filled, rounded or
 *    with a gradient), circles and ellipses, arcs and sectors, their outlines at any thickness,
 *    triangles, polygons, polylines, Bezier curves, scaled images, sprites (frames of a sheet
 *    laid out as a grid, flipped or scaled) and text in bitmap fonts.
 *  - **Interpolation:** triangles and polygons whose vertices carry attributes, drawn a span
 *    at a time by a scanline function. The built-in functions draw gradients; callers can supply
 *    functions for other effects. sr_3d.h uses them for texturing and depth testing. Callers can
 *    also use the library's dithering and blending helpers (sr_dither_offsets,
 *    sr_blend_alpha_texel()).
 *  - **Displays:** a backbuffer the size of the screen and the functions that send frames to
 *    it. A frame is sent whole, or a band of rows at a time for a screen whose frame doesn't
 *    fit in RAM, sending only the bands that changed. Sending can overlap drawing the next
 *    frame.
 *  - **Utilities:** 20.12 fixed point, sine and cosine from tables, pixel packing for the
 *    build's pixel format, a hash of a string (sr_hash_string()), the allocator and job-runner
 *    types the library takes and probes
 *    that time parts of a function (SR_PROBE_BEGIN()) or give them to a profiler
 *    (sr_probe_hook_begin()).
 *
 *  Include it the same way everywhere, with the same configuration macros (see below). In
 *  exactly one C or C++20 file, define SR_BACKBUFFER_IMPLEMENTATION first:
 *  @code
 *  #define SR_PIXEL_RGB565 // optional: the pixel format, SR_PIXEL_RGB565_SWAPPED by default
 *  #define SR_BACKBUFFER_IMPLEMENTATION
 *  #include "sr_backbuffer.h"
 *  @endcode
 *
 *  **Drawing.** Every draw call takes the target backbuffer, flags and its shape:
 *  - Coordinates are pixels, with x to the right and y down from the top-left corner. A rect
 *    (x, y, w, h) covers columns x to x + w - 1 and rows y to y + h - 1. A rect with a width
 *    or height of 0 or less draws nothing. Both ends of a line are drawn.
 *  - What is drawn is clipped to the backbuffer's scissor (sr_scissor()).
 *  - The clip mask is normally SR_CLIP_CHECKED_NONE. To skip clipping tests for many calls
 *    inside one rect, test the rect once with sr_scissor_check_rect() and pass its mask.
 *  - Draw flags go in the same argument: SR_DRAW_ANTIALIAS antialiases a shape's edges. Without
 *    them nothing is spent on antialiasing, and SR_ANTIALIAS 0 leaves it out of the build.
 *    SR_DRAW_BILINEAR smooths a pixmap scaled by sr_draw_image() or sr_draw_sprite().
 *  - Draw calls target a pixmap. Bitmaps are only sources for sr_draw_image() and bitmap fonts.
 *  - A banded display records draw calls when the frame is presented. Any data referenced by
 *    those calls must remain unchanged until then (sr_display_create()).
 *  - Drawing into a backbuffer changes its version. Code that writes its pixels any other way
 *    adds 1 to it (sr_backbuffer_t::version).
 *
 *  **Memory** comes from the sr_allocator_t passed to each creation function. Nothing is
 *  allocated as a frame is drawn, except as a banded display's recording grows.
 *  sr_allocator_usage() tells what an allocator holds, where the allocator can tell.
 *
 *  **Without a screen.** A display is only for sending frames to a screen. To draw into an image,
 *  texture or test instead, make a pixmap with your own pixels using sr_pixmap_create() and draw
 *  into it. The pixels must use the build's format. sr_backbuffer_destroy() does not free them;
 *  they remain yours.
 *
 *  The pixmap can be a region of a larger buffer, such as a view in a frame or a thumbnail in an
 *  atlas. Give it the region's top-left pixel and set its pitch to the larger buffer's row in
 *  bytes. What is drawn into it is clipped to the region, so it never touches the pixels around
 *  it. The pitch is at most INT16_MAX bytes, so the larger buffer is at most 16383 pixels wide in
 *  565 and 8191 in 888.
 *  @code
 *  static sr_pixel_t frame[1080][1920];
 *  // A 320x240 view at column 200, row 100 of the frame.
 *  sr_backbuffer_t* view = sr_pixmap_create(320, 240, (uint8_t*)&frame[100][200],
 *                                           allocator, allocator);
 *  view->pitch = 1920 * sizeof(sr_pixel_t);
 *  sr_clear(view, SR_PIXEL_BLACK);
 *  sr_fill_circle(view, SR_CLIP_CHECKED_NONE, 100, 60, 120, 120, SR_PIXEL_YELLOW);
 *  sr_backbuffer_destroy(view);    // the frame now holds the picture
 *  @endcode
 *  Nothing has to be allocated: a pixmap can also be an sr_backbuffer_t of your own, on the stack
 *  or static, with its fields set as sr_backbuffer_t describes and nothing to destroy.
 *  @code
 *  // A 64x64 thumbnail at column 0, row 0 of the frame.
 *  sr_backbuffer_t thumbnail = { .buffer = (uint8_t*)&frame[0][0], .width = 64, .height = 64,
 *                                .pitch = 1920 * sizeof(sr_pixel_t),
 *                                .type = sr_backbuffer_type_pixmap };
 *  sr_scissor_reset(&thumbnail);   // the scissor: the whole pixmap
 *  sr_clear(&thumbnail, SR_PIXEL_BLACK);
 *  @endcode
 *  An image source can be opaque, keyed (sr_backbuffer_type_keyed) or an alpha pixmap
 *  (sr_backbuffer_type_alpha). Alpha pixmap texels carry an alpha value and blend over the
 *  destination:
 *  @code
 *  static const sr_alpha_texel_t glow_texels[16 * 16] = { sr_alpha_texel(255, 200, 80, 0), ... };
 *  static const sr_backbuffer_t glow = { .buffer = (uint8_t*)glow_texels, .width = 16,
 *      .height = 16, .pitch = 16 * sizeof(sr_alpha_texel_t), .scissor_x1 = 15, .scissor_y1 = 15,
 *      .type = sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external };
 *  sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, x, y, 32, 32, (sr_backbuffer_t*)&glow, 0);
 *  @endcode
 *
 *  **Versions** follow semantic versioning (SR_BACKBUFFER_VERSION). sr_backbuffer.h, sr_3d.h,
 *  sr_3d_scene.h, sr_assets.h and nuklear_backbuffer.h are released together with one version.
 *  Code written for one release compiles with every later release of the same major version. A
 *  minor release may add a field at the end of a public structure, where 0 means what the
 *  structure did without the field, so zero the fields that you don't set. The fields before it
 *  keep their order, since fonts and images initialise them positionally. Every release of a
 *  major version loads the asset packs that its earlier releases wrote. The API does not
 *  guarantee the sizes of structures or the exact pixels drawn; a minor release may change them.
 *  Internal details are not part of the API.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>

/**
 *  @defgroup sr_config Configuration
 *  The library's version, and the switches that configure a build. Define a switch
 *  before the header is included, the same way in every file, or leave it to its
 *  default.
 *  @{
 */

/**
 *  The library's major version. It changes when a release breaks code or data written for the
 *  one before.
 */
#define SR_BACKBUFFER_VERSION_MAJOR 1

/**
 *  The library's minor version. It changes when a release adds to the API without breaking it,
 *  which includes a field at the end of a structure.
 */
#define SR_BACKBUFFER_VERSION_MINOR 2

/**
 *  The library's patch version. It changes when a release only fixes bugs.
 */
#define SR_BACKBUFFER_VERSION_PATCH 0

/**
 *  The library's version as one number, 0xMMmmpp: major, minor and patch a byte each. Compare it
 *  to require a version:
 *  @code
 *  #if SR_BACKBUFFER_VERSION < 0x010000
 *  #error "needs sr_backbuffer 1.0"
 *  #endif
 *  @endcode
 */
#define SR_BACKBUFFER_VERSION ((SR_BACKBUFFER_VERSION_MAJOR << 16) | (SR_BACKBUFFER_VERSION_MINOR << 8) | SR_BACKBUFFER_VERSION_PATCH)

// ---------------------------------------------------------------------------------------
// Configuration. Each of these can be defined before this file is included (or in the
// build flags) to change it. Define the pixel format the same way in every translation
// unit, as it changes the types and the layout of the structures. The fixed-point format
// (SR_FIXED_SHIFT, below) is not a switch: it is changed by editing it.

/**
 *  The pixel format. Define one of these; SR_PIXEL_RGB565_SWAPPED is the default. The byte
 *  layouts shown are for little-endian processors such as ESP32, x86 and ARM.
 *  @code
 *  format                    sr_pixel_t  bits                     bytes in memory
 *  SR_PIXEL_XRGB8888         uint32_t    0 R8 G8 B8 (top byte 0)  B, G, R, 0
 *  SR_PIXEL_RGB565           uint16_t    R5 G6 B5                 low byte, high byte
 *  SR_PIXEL_RGB565_SWAPPED   uint16_t    R5 G6 B5, bytes swapped  high byte, low byte
 *  @endcode
 *  SR_PIXEL_RGB565_SWAPPED is the order SPI panels take. An XRGB8888 pixel's top byte is 0, so
 *  as ARGB it is transparent.
 */
#if !defined(SR_PIXEL_XRGB8888) && !defined(SR_PIXEL_RGB565) && !defined(SR_PIXEL_RGB565_SWAPPED)
#define SR_PIXEL_RGB565_SWAPPED
#endif

// 0.9's names. Without this, a build that defines one would draw in the default format.
#if defined(SR_PIXEL_888) || defined(SR_PIXEL_565) || defined(SR_PIXEL_565_SWAP16)
#error "SR_PIXEL_888 is SR_PIXEL_XRGB8888, SR_PIXEL_565 is SR_PIXEL_RGB565 and SR_PIXEL_565_SWAP16 is SR_PIXEL_RGB565_SWAPPED"
#endif

/**
 *  The most edges of a polygon that can cross any one row in sr_fill_polygon() and
 *  sr_interpolate_polygon(), 64 by default. A convex polygon has 2 on every row, so any number
 *  of points fits. A polygon with up to this many points is drawn fastest; one with more costs
 *  a pass over its points for each row that an edge starts on. A polygon keeps arrays of this
 *  size on the stack: about 32 bytes per edge, 40 antialiased.
 */
#ifndef SR_MAX_POLY_EDGES_PER_ROW
#define SR_MAX_POLY_EDGES_PER_ROW 64
#endif

/**
 *  The most attributes a vertex can have besides x and y in sr_interpolate_triangle(),
 *  sr_interpolate_polygon() and sr_set_up_triangle(), which keep arrays of this size. 9 by
 *  default and at least 8. sr_3d.h needs at least 9: a perspective-correct material with specular
 *  whose texture has mipmaps uses them all.
 */
#ifndef SR_ATTRIBUTES_MAX_SIZE
#define SR_ATTRIBUTES_MAX_SIZE 9
#endif

/**
 *  How a banded display records text (see sr_display_create()), 32 by default. Text of up to
 *  this many glyphs is laid out once and recorded as its glyphs, 6 bytes each, so that each
 *  band draws only the glyphs in its rows. Longer text is recorded as its characters and where
 *  each line starts, 16 bytes a line. Each band lays out only the lines in its rows. Both
 *  draw the same pixels.
 */
#ifndef SR_RECORD_TEXT_GLYPHS
#define SR_RECORD_TEXT_GLYPHS 32
#endif

/**
 *  1 (the default) to dither gradients and blends into 565 pixels, with a 4x4 ordered (Bayer)
 *  pattern fixed to the screen. A gradient then shows no bands where a channel steps to the
 *  next 565 value and truncation no longer darkens it by half a step on average. 0 truncates.
 *  It applies to sr_fill_rect_multi_color(), sr_interpolate_scanline_RGB(),
 *  sr_interpolate_scanline_RGBA_premult(), images drawn with SR_DRAW_BILINEAR and code built
 *  on the library that dithers with sr_dither_offsets. Solid opaque colours are never dithered
 *  and SR_PIXEL_XRGB8888 has nothing to dither.
 */
#ifndef SR_DITHER
#define SR_DITHER 1
#endif

/**
 *  1 (the default) to build antialiased drawing, which draw calls given SR_DRAW_ANTIALIAS do. 0
 *  leaves it out of the build: SR_DRAW_ANTIALIAS is then ignored and its shapes are drawn with
 *  hard edges.
 */
#ifndef SR_ANTIALIAS
#define SR_ANTIALIAS 1
#endif

/**
 *  1 to count the time between each SR_PROBE_BEGIN() and its SR_PROBE_END(), 0 (the default) to
 *  build them as nothing. sr_probe() reads the counts.
 */
#ifndef SR_PROBES
#define SR_PROBES 0
#endif

/**
 *  1 to call sr_probe_hook_begin() and sr_probe_hook_end(), which the program defines, at each
 *  SR_PROBE_BEGIN() and its SR_PROBE_END(), as for a profiler that shows a timeline. 0 (the
 *  default) not to. It works with SR_PROBES or without. MSVC's cl can't build it (SR_CLEANUP()).
 */
#ifndef SR_PROBE_HOOKS
#define SR_PROBE_HOOKS 0
#endif

/**
 *  @def SR_HOT
 *  Places the rasterizer's per-triangle and per-span functions where code runs fastest. Empty
 *  by default. Where code runs from flash through a small cache, as on the ESP32, define
 *  SR_HOT_SECTION to name a section in internal RAM (`-DSR_HOT_SECTION=\".iram1.sr_hot\"`, as
 *  IRAM_ATTR does), or define SR_HOT itself.
 */
#ifndef SR_HOT
#if defined(SR_HOT_SECTION)
#define SR_HOT __attribute__((section(SR_HOT_SECTION)))
#else
#define SR_HOT
#endif
#endif

#ifndef PROGMEM
/**
 *  Places constant data, such as fonts and images, in program memory on embedded targets.
 *  Empty unless the platform defines it, as Arduino does.
 */
#define PROGMEM
#endif

// ---------------------------------------------------------------------------------------

#ifdef  __cplusplus
extern "C" {
#endif

// Compiler shims, not settings: what the library and code built on it need from the compiler
// beyond C99, as GCC's and clang's attributes and built-ins or MSVC's. Each is documented with
// @def, as Doxygen reads only one of the branches that define it.

/** @} */

/**
 *  @defgroup sr_compiler Compiler shims
 *  Compiler features the library and code built on it need beyond C99, with definitions for GCC,
 *  Clang and MSVC. Define a shim before including the header to provide it for another compiler.
 *  @{
 */

/**
 *  @def SR_ALWAYS_INLINE
 *  Inlines a function the compiler might not, such as a per-pixel helper in a large function:
 *  always_inline, or MSVC's __forceinline. Define it to spell it for another compiler.
 */
#ifndef SR_ALWAYS_INLINE
#if defined(__GNUC__) || defined(__clang__)
#define SR_ALWAYS_INLINE inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define SR_ALWAYS_INLINE __forceinline
#else
#define SR_ALWAYS_INLINE inline
#endif
#endif

/**
 *  @def SR_ALWAYS_INLINE_LARGE
 *  SR_ALWAYS_INLINE for large functions whose callers pass constant flags. Each caller then gets
 *  a specialised copy. On MSVC's cl and in unoptimised builds, this is plain inline instead:
 *  cl's optimiser can take minutes to compile the copies, while unoptimised builds keep every
 *  copy intact. Neither case is suitable for performance measurements. Define it for another
 *  compiler as needed.
 */
#ifndef SR_ALWAYS_INLINE_LARGE
#if defined(_MSC_VER) && !defined(__clang__)
// Forced, as on the other compilers. The plain inline below draws 3D 10-40% slower, but cl
// compiles sr_3d_implementation.c in 1.5 CPU-seconds rather than 125.
// #define SR_ALWAYS_INLINE_LARGE SR_ALWAYS_INLINE
#define SR_ALWAYS_INLINE_LARGE inline
#elif !defined(__OPTIMIZE__)
// At -O0 nothing prunes a forced copy's untaken flags: clang compiles sr_3d_implementation.c in
// 29 seconds into 43 MB of code, rather than 0.3 seconds into 0.3 MB.
#define SR_ALWAYS_INLINE_LARGE inline
#else
#define SR_ALWAYS_INLINE_LARGE SR_ALWAYS_INLINE
#endif
#endif

/**
 *  @def SR_NOINLINE
 *  Keeps a function out of line, such as a rarely taken path out of a loop: noinline, or
 *  MSVC's __declspec(noinline). Define it to spell it for another compiler.
 */
#ifndef SR_NOINLINE
#if defined(__GNUC__) || defined(__clang__)
#define SR_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define SR_NOINLINE __declspec(noinline)
#else
#define SR_NOINLINE
#endif
#endif

/**
 *  @def SR_NOIPA
 *  Keeps a function out of line and compiles it as if its callers were unknown. GCC's noipa
 *  prevents a function called only through a wrapper from being specialised for that one caller;
 *  elsewhere this uses SR_NOINLINE. Define it for another compiler as needed.
 */
#ifndef SR_NOIPA
#if defined(__GNUC__) && !defined(__clang__)
#define SR_NOIPA __attribute__((noipa))
#else
#define SR_NOIPA SR_NOINLINE
#endif
#endif

/**
 *  @def SR_NEVER_TAKEN
 *  A condition the compiler lays out code as if it were never true, for a branch that a caller
 *  removes by passing a constant: GCC's and clang's __builtin_expect_with_probability with
 *  probability 0, which leaves the other branches' estimates as they would be without it.
 *  Elsewhere the condition as it is. Define it to spell it for another compiler.
 */
#ifndef SR_NEVER_TAKEN
#if defined(__GNUC__) || defined(__clang__)
#define SR_NEVER_TAKEN(condition) __builtin_expect_with_probability(!!(condition), 1, 0.0)
#else
#define SR_NEVER_TAKEN(condition) (condition)
#endif
#endif

/**
 *  @def SR_UNROLL
 *  Written before a loop of up to 8 iterations, their number a constant once the function is inlined,
 *  has the compiler write them out one after another: GCC's unroll pragma. Elsewhere it is empty, and
 *  the compiler decides. Define it to spell it for another compiler.
 */
#ifndef SR_UNROLL
#if defined(__GNUC__) && !defined(__clang__)
#define SR_UNROLL _Pragma("GCC unroll 8")
#else
#define SR_UNROLL
#endif
#endif

/**
 *  @def SR_UNLIKELY
 *  A condition the compiler lays out code as if it were seldom true: GCC's and clang's
 *  __builtin_expect. Elsewhere the condition as it is. Define it to spell it for another
 *  compiler.
 */
#ifndef SR_UNLIKELY
#if defined(__GNUC__) || defined(__clang__)
#define SR_UNLIKELY(condition) __builtin_expect(!!(condition), 0)
#else
#define SR_UNLIKELY(condition) (condition)
#endif
#endif

/**
 *  @def SR_EVEN_ODDS
 *  A condition the compiler lays out code as if it were true half the time: GCC's and clang's
 *  __builtin_expect_with_probability with probability 0.5. Elsewhere the condition as it is.
 *  Define it to spell it for another compiler.
 */
#ifndef SR_EVEN_ODDS
#if defined(__GNUC__) || defined(__clang__)
#define SR_EVEN_ODDS(condition) __builtin_expect_with_probability(!!(condition), 1, 0.5)
#else
#define SR_EVEN_ODDS(condition) (condition)
#endif
#endif

/**
 *  @def SR_MAY_ALIAS
 *  Lets a type's stores reach memory of any other type, as a char's do: may_alias. MSVC, which
 *  doesn't assume that types don't alias, needs nothing. Define it to spell it for another
 *  compiler.
 */
#ifndef SR_MAY_ALIAS
#if defined(__GNUC__) || defined(__clang__)
#define SR_MAY_ALIAS __attribute__((may_alias))
#else
#define SR_MAY_ALIAS
#endif
#endif

/**
 *  @def SR_CLEANUP(function)
 *  Calls a function with a local variable's address when the variable's block is left, however
 *  it is left: GCC's and clang's cleanup attribute, written before the variable's type. MSVC's cl
 *  has none, so there it is empty and nothing is called.
 *  @param function     the function, which takes a pointer to the variable's type.
 */
#ifndef SR_CLEANUP
#if defined(__GNUC__) || defined(__clang__)
#define SR_CLEANUP(function) __attribute__((cleanup(function)))
#else
#define SR_CLEANUP(function)
#if SR_PROBE_HOOKS
#error "SR_PROBE_HOOKS needs SR_CLEANUP(), which this compiler doesn't have: build with clang-cl"
#endif
#endif
#endif

/**
 *  @def SR_CLZ32(x)
 *  Counts a 32-bit value's leading zero bits: __builtin_clz, or MSVC's _BitScanReverse.
 *  @param x    the value (uint32_t), not 0.
 *  @return how many zero bits are above its highest one bit, 0 to 31.
 */
/**
 *  @def SR_CLZ64(x)
 *  Counts a 64-bit value's leading zero bits: __builtin_clzll, or MSVC's _BitScanReverse on
 *  each half.
 *  @param x    the value (uint64_t), not 0.
 *  @return how many zero bits are above its highest one bit, 0 to 63.
 */
/**
 *  @def SR_CTZ32(x)
 *  Counts a 32-bit value's trailing zero bits: __builtin_ctz, or MSVC's _BitScanForward.
 *  @param x    the value (uint32_t), not 0.
 *  @return how many zero bits are below its lowest one bit, 0 to 31.
 */
/**
 *  @def SR_POPCOUNT32(x)
 *  Counts a 32-bit value's one bits: __builtin_popcount, or on MSVC shifts and masks, which
 *  unlike its __popcnt don't need the POPCNT instruction.
 *  @param x    the value (uint32_t).
 *  @return how many of its bits are one, 0 to 32.
 */
/**
 *  @def SR_BSWAP16(x)
 *  Swaps a 16-bit value's bytes as a constant expression, so that sr_pixel() can initialise
 *  static data: __builtin_bswap16, or on MSVC shifts. MSVC's evaluates x twice.
 *  @param x    the value (uint16_t).
 *  @return the value with its bytes swapped.
 */
/**
 *  @def SR_ATOMIC_INCREMENT32(p)
 *  Adds 1 to a 32-bit counter that several threads may add to at once, so that each gets a
 *  value of its own: __atomic_add_fetch, relaxed, or MSVC's _InterlockedIncrement.
 *  @param p    the counter (uint32_t*).
 *  @return the counter's value after the addition (uint32_t).
 */
/**
 *  @def SR_ATOMIC_ADD32(p, n)
 *  Adds to a 32-bit counter that several threads may add to at once: __atomic_add_fetch, relaxed,
 *  or MSVC's _InterlockedExchangeAdd. MSVC's evaluates n twice.
 *  @param p    the counter (uint32_t*).
 *  @param n    what to add (uint32_t).
 *  @return the counter's value after the addition (uint32_t).
 */
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
static SR_ALWAYS_INLINE int32_t sr_clz32(uint32_t x) { unsigned long i; _BitScanReverse(&i, x); return 31 - (int32_t)i; }
static SR_ALWAYS_INLINE int32_t sr_clz64(uint64_t x) { return (x >> 32) != 0 ? sr_clz32((uint32_t)(x >> 32)) : 32 + sr_clz32((uint32_t)x); }
static SR_ALWAYS_INLINE int32_t sr_ctz32(uint32_t x) { unsigned long i; _BitScanForward(&i, x); return (int32_t)i; }
static SR_ALWAYS_INLINE int32_t sr_popcount32(uint32_t x)
{
    x = x - ((x >> 1) & 0x55555555u);
    x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
    return (int32_t)((((x + (x >> 4)) & 0x0f0f0f0fu) * 0x01010101u) >> 24);
}
#define SR_CLZ32(x) sr_clz32(x)
#define SR_CLZ64(x) sr_clz64(x)
#define SR_CTZ32(x) sr_ctz32(x)
#define SR_POPCOUNT32(x) sr_popcount32(x)
#define SR_BSWAP16(x) ((uint16_t)(((uint16_t)(x) << 8) | ((uint16_t)(x) >> 8)))
#define SR_ATOMIC_INCREMENT32(p) ((uint32_t)_InterlockedIncrement((volatile long*)(p)))
#define SR_ATOMIC_ADD32(p, n) ((uint32_t)_InterlockedExchangeAdd((volatile long*)(p), (long)(n)) + (uint32_t)(n))
#else
#define SR_CLZ32(x) __builtin_clz(x)
#define SR_CLZ64(x) __builtin_clzll(x)
#define SR_CTZ32(x) __builtin_ctz(x)
#define SR_POPCOUNT32(x) __builtin_popcount(x)
#define SR_BSWAP16(x) __builtin_bswap16(x)
#define SR_ATOMIC_INCREMENT32(p) __atomic_add_fetch((p), 1u, __ATOMIC_RELAXED)
#define SR_ATOMIC_ADD32(p, n) __atomic_add_fetch((p), (n), __ATOMIC_RELAXED)
#endif

/**
 *  @def SR_PROBE_TICKS()
 *  Counter read by probes in SR_PROBES builds. It runs at a fixed rate and wraps. The default is
 *  the core cycle count on Xtensa (CCOUNT), the TSC on x86, or the virtual counter on 64-bit ARM
 *  (at the rate reported by CNTFRQ_EL0). Define this for other cores. On an unsupported core, it
 *  defaults to 0; enabling SR_PROBES then causes a build error.
 *  @return the count (uint32_t).
 *  @ingroup sr_probes
 */
#ifndef SR_PROBE_TICKS
#if defined(__XTENSA__)
static SR_ALWAYS_INLINE uint32_t sr_probe_ticks(void) { uint32_t ticks; __asm__ volatile("rsr.ccount %0" : "=a"(ticks) : : "memory"); return ticks; }
#define SR_PROBE_TICKS() sr_probe_ticks()
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
#define SR_PROBE_TICKS() ((uint32_t)__builtin_ia32_rdtsc())
#elif defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#define SR_PROBE_TICKS() ((uint32_t)__rdtsc())
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__aarch64__)
static SR_ALWAYS_INLINE uint32_t sr_probe_ticks(void) { uint64_t ticks; __asm__ volatile("mrs %0, cntvct_el0" : "=r"(ticks) : : "memory"); return (uint32_t)ticks; }
#define SR_PROBE_TICKS() sr_probe_ticks()
#elif SR_PROBES
#error "SR_PROBES needs SR_PROBE_TICKS() defined for this core"
#else
#define SR_PROBE_TICKS() 0u
#endif
#endif

/** @} */

/**
 *  @defgroup sr_memory Memory and threads
 *  The allocator every creation function takes, and the job runner that lets a call
 *  spread its work over several cores.
 *  @{
 */

/**
 *  A pointer or an integer of the caller's, passed through the library to the caller's own
 *  functions: an allocator's state, a scanline function's data or a display's.
 */
typedef union
{
    void* ptr;  ///< As a pointer.
    size_t id;  ///< As an integer.
} sr_handle_t;

/**
 *  Allocator usage, in bytes, as reported by sr_allocator_usage(). used and peak include only
 *  blocks allocated through this allocator. size and largest describe the memory it allocates
 *  from; for a shared heap, they describe the whole heap.
 */
typedef struct
{
    size_t size;    ///< All the memory it allocates from, used and free; 0 if it can't tell.
    size_t used;    ///< Its blocks not yet freed, each at least the size asked for.
    size_t largest; ///< The largest block it could allocate now; 0 if it can't tell.
    size_t peak;    ///< The most used has been; 0 if it can't tell.
} sr_allocator_usage_t;

/**
 *  An allocator supplied by the caller. The library uses it for all allocations instead of
 *  malloc, so memory can come from internal RAM, PSRAM or DMA-capable RAM. The library may call
 *  allocate and free from the worker threads used by sr_run_parallel_t.
 */
typedef struct
{
    sr_handle_t data;                                   ///< Passed to allocate, free and usage: the allocator's own state, if it has any.
    void* (*allocate)(sr_handle_t, size_t);             ///< Returns a block of at least the size given, aligned as malloc's are, or NULL if it can't.
    void (*free)(sr_handle_t, void*);                   ///< Frees a block that allocate returned.
    bool (*usage)(sr_handle_t, sr_allocator_usage_t*);  ///< Fills in what the allocator holds and returns true, or returns false if it can't tell. NULL if it never can.
} sr_allocator_t;

/**
 *  Reads what an allocator holds, for an app to show or log. The library never calls it.
 *  @code
 *  sr_allocator_usage_t pixels;
 *  if (sr_allocator_usage(&display->pixel_allocator, &pixels))
 *  {
 *      // pixels.used of pixels.size bytes, the largest free block pixels.largest
 *  }
 *  @endcode
 *  @param allocator    the allocator.
 *  @param[out] usage   filled in with what it holds.
 *  @return false, leaving usage as it was, if the allocator has no usage function or it can't
 *  tell.
 */
bool sr_allocator_usage(const sr_allocator_t* allocator, sr_allocator_usage_t* usage);

/** @} */

/**
 *  @defgroup sr_fixed Fixed point and maths
 *  20.12 fixed-point numbers, their constants and conversions, and the sine, cosine and
 *  reciprocal square root the library computes without libm.
 *  @{
 */

/**
 *  A fixed-point number: signed 20.12, with SR_FIXED_SHIFT fraction bits. Convert to and from
 *  it with SR_INT32_TO_FIXED() and SR_FIXED_TO_INT32(). Multiply and divide with SR_FIXED_MUL()
 *  and SR_FIXED_DIV().
 */
typedef int32_t sr_fixed_t;

/**
 *  How many fraction bits sr_fixed_t has. Not a configuration switch: change it by editing it.
 */
#define SR_FIXED_SHIFT 12

/**
 *  The mask of sr_fixed_t's fraction bits.
 */
#define SR_FIXED_FRAC_MASK (((sr_fixed_t)1 << SR_FIXED_SHIFT) - 1)

/**
 *  Multiplies two fixed-point numbers, through a 64-bit product.
 *  @param a    the first number.
 *  @param b    the second number.
 *  @return a * b, rounded down.
 */
#define SR_FIXED_MUL(a, b) ((sr_fixed_t)(((int64_t)(a) * (int64_t)(b)) >> SR_FIXED_SHIFT))

/**
 *  Divides two fixed-point numbers, through a 64-bit numerator.
 *  @param a    the numerator.
 *  @param b    the denominator, not 0.
 *  @return a / b, rounded towards zero.
 */
#define SR_FIXED_DIV(a, b) ((sr_fixed_t)(((int64_t)(a) * ((int64_t)1 << SR_FIXED_SHIFT)) / (int64_t)(b)))

/**
 *  Rounds a fixed-point number down to a whole number.
 *  @param n    the number.
 *  @return the largest whole number not above n, in fixed point.
 */
#define SR_FIXED_FLOOR(n) (((sr_fixed_t)(n) & ~SR_FIXED_FRAC_MASK))

/**
 *  Rounds a fixed-point number up to a whole number.
 *  @param n    the number.
 *  @return the smallest whole number not below n, in fixed point.
 */
#define SR_FIXED_CEILING(n) ((((sr_fixed_t)(n) + SR_FIXED_FRAC_MASK) & ~SR_FIXED_FRAC_MASK))

/**
 *  Rounds a fixed-point number towards zero to a whole number.
 *  @param n    the number.
 *  @return its whole part, in fixed point.
 */
#define SR_FIXED_TRUNCATE(n) (((sr_fixed_t)(n) / ((sr_fixed_t)1 << SR_FIXED_SHIFT)) * ((sr_fixed_t)1 << SR_FIXED_SHIFT))

/**
 *  SR_FIXED_ROUND() as a function, so that n is evaluated once.
 *  @param n    the number.
 *  @return the nearest whole number, in fixed point, with halves rounded away from zero.
 */
static inline sr_fixed_t sr_fixed_round(sr_fixed_t n)
{
    sr_fixed_t half = ((sr_fixed_t)1 << (SR_FIXED_SHIFT - 1));
    if (n < 0)
    {
        return -SR_FIXED_FLOOR(-n + half);
    }
    return SR_FIXED_FLOOR(n + half);
}

/**
 *  Rounds a fixed-point number to the nearest whole number, with halves away from zero.
 *  @param n    the number.
 *  @return the nearest whole number, in fixed point.
 */
#define SR_FIXED_ROUND(n) sr_fixed_round((sr_fixed_t)(n))

/**
 *  Converts an integer to fixed point.
 *  @param n    the integer, from -2^19 to 2^19 - 1.
 *  @return n in fixed point.
 */
#define SR_INT32_TO_FIXED(n) ((sr_fixed_t)((uint32_t)(n) << SR_FIXED_SHIFT))

/**
 *  Converts a fixed-point number to an integer, rounding down.
 *  @param n    the number.
 *  @return the largest integer not above n.
 */
#define SR_FIXED_TO_INT32(n) ((int32_t)((sr_fixed_t)(n) >> SR_FIXED_SHIFT))

/**
 *  Converts a float to fixed point, rounding towards zero. Meant for constants: the library
 *  does no float maths as it draws.
 *  @param n    the float.
 *  @return n in fixed point.
 */
#define SR_FLOAT_TO_FIXED(n) ((sr_fixed_t)((int32_t)((n) * (float)(1 << SR_FIXED_SHIFT))))

/**
 *  Converts a fixed-point number to a float.
 *  @param n    the number.
 *  @return n as a float.
 */
#define SR_FIXED_TO_FLOAT(n) ((float)((sr_fixed_t)(n)) * (1.0f / (float)(1 << SR_FIXED_SHIFT)))

/**
 *  The largest sr_fixed_t, just under 2^19.
 */
#define SR_FIXED_MAX ((sr_fixed_t)0x7fffffff)

/**
 *  The smallest positive sr_fixed_t, 2^-12.
 */
#define SR_FIXED_EPSILON ((sr_fixed_t)0x00000001)

/**
 *  The fixed-point value for 1.
 */
#define SR_FIXED_1 SR_INT32_TO_FIXED(1)

/**
 *  The fixed-point value for 0.5.
 */
#define SR_FIXED_HALF SR_FLOAT_TO_FIXED(0.5f)

/**
 *  The fixed-point value for 180.
 */
#define SR_FIXED_180 SR_INT32_TO_FIXED(180)

/**
 *  The fixed-point value for 255.
 */
#define SR_FIXED_255 SR_INT32_TO_FIXED(255)

/**
 *  The fixed-point value for 360.
 */
#define SR_FIXED_360 SR_INT32_TO_FIXED(360)

/**
 *  The fixed-point value for PI.
 */
#define SR_FIXED_PI SR_FLOAT_TO_FIXED(3.1415926535f)

/**
 *  The fixed-point value for TAU.
 */
#define SR_FIXED_TAU SR_FLOAT_TO_FIXED(3.1415926535f * 2.0f)

/**
 *  The fixed-point value for converting degrees to radians.
 */
#define SR_FIXED_TO_RAD SR_FLOAT_TO_FIXED(3.1415926535f / 180.0f)

/**
 *  The fixed-point value for converting radians to degrees.
 */
#define SR_FIXED_TO_DEG SR_FLOAT_TO_FIXED(180.0f / 3.1415926535f)

/**
 *  The fixed-point value for 1 / sqrt(2).
 */
#define SR_FIXED_RECIPROCAL_SQRT_2 SR_FLOAT_TO_FIXED(0.70711f)

/**
 *  The fixed-point value for 1 / sqrt(3).
 */
#define SR_FIXED_RECIPROCAL_SQRT_3 SR_FLOAT_TO_FIXED(0.57735f)

/**
 *  Works out the sine and cosine of an angle from tables, to 1/64 of a degree.
 *  @param a            the angle in degrees, at least 0 and under 360.
 *  @param[out] sina    the sine.
 *  @param[out] cosa    the cosine.
 */
void sr_maths_trig(sr_fixed_t a, sr_fixed_t* sina, sr_fixed_t* cosa);

/**
 *  Works out 1 / sqrt(n) with integer multiplies, without dividing. The result is the nearest
 *  sr_fixed_t to it, or for a few inputs one unit off (under 0.001% of them).
 *  @param n    the number, 0 or more.
 *  @return 1 / sqrt(n), or SR_FIXED_MAX if n is 0.
 */
sr_fixed_t sr_maths_reciprocal_sqrt(sr_fixed_t n);

/**
 *  Returns the 32-bit FNV-1a hash of a string, to find something by a number rather than its name:
 *  an asset's id (sr_assets.h) is its name's.
 *  @param text the string, null-terminated. Its bytes are hashed as they are.
 *  @return the hash.
 */
uint32_t sr_hash_string(const char* text);

/** @} */

/**
 *  @defgroup sr_pixels Pixels and colours
 *  Pixel formats, ARGB colours and alpha texels, with functions to pack and unpack them.
 *  @{
 */

/**
 *  A colour as 0xAARRGGBB, 8 bits a channel, whatever the pixel format.
 */
typedef uint32_t sr_pixel_argb_t;

/**
 *  Packs 8-bit channels into an ARGB colour.
 *  @param r    red.
 *  @param g    green.
 *  @param b    blue.
 *  @param a    alpha, 255 for opaque.
 *  @return the colour.
 */
static inline sr_pixel_argb_t sr_pack_pixel_argb(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return ((sr_pixel_argb_t)a << 24) | ((sr_pixel_argb_t)r << 16) | ((sr_pixel_argb_t)g << 8) | ((sr_pixel_argb_t)b << 0);
}

/**
 *  Unpacks an ARGB colour into 8-bit channels.
 *  @param p        the colour.
 *  @param[out] r   red.
 *  @param[out] g   green.
 *  @param[out] b   blue.
 *  @param[out] a   alpha.
 */
static inline void sr_unpack_pixel_argb(sr_pixel_argb_t p, uint8_t* r, uint8_t* g, uint8_t* b, uint8_t* a)
{
    assert(a != NULL);
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    *a = (p & 0xff000000) >> 24;
    *r = (p & 0x00ff0000) >> 16;
    *g = (p & 0x0000ff00) >> 8;
    *b = (p & 0x000000ff) >> 0;
}

/**
 *  Unpacks an ARGB colour into fixed-point channels from 0 to 255.
 *  @param p        the colour.
 *  @param[out] r   red.
 *  @param[out] g   green.
 *  @param[out] b   blue.
 *  @param[out] a   alpha.
 */
static inline void sr_unpack_pixel_argb_fixed(sr_pixel_argb_t p, sr_fixed_t* r, sr_fixed_t* g, sr_fixed_t* b, sr_fixed_t* a)
{
    assert(a != NULL);
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    *a = SR_INT32_TO_FIXED((p & 0xff000000) >> 24);
    *r = SR_INT32_TO_FIXED((p & 0x00ff0000) >> 16);
    *g = SR_INT32_TO_FIXED((p & 0x0000ff00) >> 8);
    *b = SR_INT32_TO_FIXED((p & 0x000000ff) >> 0);
}

/**
 *  A pixel in the build's pixel format, stored as the screen takes it: a uint16_t for RGB565 and
 *  a uint32_t for XRGB8888. Make one with sr_pixel() or sr_pack_pixel().
 */
#if defined(SR_PIXEL_XRGB8888)
typedef uint32_t sr_pixel_t;
#elif defined(SR_PIXEL_RGB565) || defined(SR_PIXEL_RGB565_SWAPPED)
typedef uint16_t sr_pixel_t;
#else
#error Define a pixel format
#endif

/**
 *  The layout of sr_pixel_t in the build's pixel format: each channel's mask, shift and size in
 *  bits. Nothing has this type; it only names the constants. RGB565 has red in bits 11-15,
 *  green in 5-10 and blue in 0-4, before SR_PIXEL_FIX_BYTE_ORDER() swaps its bytes for
 *  SR_PIXEL_RGB565_SWAPPED. XRGB8888 has red in bits 16-23, green in 8-15 and blue in 0-7.
 */
enum sr_pixel_layout
{
#if defined(SR_PIXEL_XRGB8888)
    sr_pixel_mask_r = 0b111111110000000000000000u,  ///< The red channel's mask.
    sr_pixel_mask_g = 0b000000001111111100000000u,  ///< The green channel's mask.
    sr_pixel_mask_b = 0b000000000000000011111111u,  ///< The blue channel's mask.
    sr_pixel_shift_r = 16,                          ///< How far up the red channel is shifted.
    sr_pixel_shift_g = 8,                           ///< How far up the green channel is shifted.
    sr_pixel_shift_b = 0,                           ///< How far up the blue channel is shifted.
    sr_pixel_size_r = 8,                            ///< The red channel's size in bits.
    sr_pixel_size_g = 8,                            ///< The green channel's size in bits.
    sr_pixel_size_b = 8,                            ///< The blue channel's size in bits.
#elif defined(SR_PIXEL_RGB565) || defined(SR_PIXEL_RGB565_SWAPPED)
    sr_pixel_mask_r = 0b1111100000000000u,          ///< The red channel's mask.
    sr_pixel_mask_g = 0b0000011111100000u,          ///< The green channel's mask.
    sr_pixel_mask_b = 0b0000000000011111u,          ///< The blue channel's mask.
    sr_pixel_shift_r = 11,                          ///< How far up the red channel is shifted.
    sr_pixel_shift_g = 5,                           ///< How far up the green channel is shifted.
    sr_pixel_shift_b = 0,                           ///< How far up the blue channel is shifted.
    sr_pixel_size_r = 5,                            ///< The red channel's size in bits.
    sr_pixel_size_g = 6,                            ///< The green channel's size in bits.
    sr_pixel_size_b = 5,                            ///< The blue channel's size in bits.
#endif
    /** The pixel's size in bits, without padding. */
    sr_pixel_bits = sr_pixel_size_r + sr_pixel_size_g + sr_pixel_size_b
};

/**
 *  Whether this build dithers: SR_DITHER is on and the pixel format's channels are narrower
 *  than 8 bits. A constant expression, so that code that doesn't dither compiles away.
 */
#define SR_DITHERING (SR_DITHER != 0 && sr_pixel_size_g < 8)

/**
 *  How far green's dither offsets are shifted down from red's and blue's, as green's steps are
 *  smaller.
 */
#define SR_DITHER_GREEN_SHIFT (sr_pixel_size_g - sr_pixel_size_r)

/**
 *  For a scanline function of the caller's that dithers as the library's do: the offsets to
 *  add to a red or blue channel, a fixed-point value from 0 to 255, before truncating it. For
 *  a span from column x on row y, pixel i takes (sr_dither_offsets[y & 3] + (x & 3))[i & 3].
 *  Green takes the same offsets shifted down by SR_DITHER_GREEN_SHIFT.
 */
extern const sr_fixed_t sr_dither_offsets[4][8];

/**
 *  @def SR_PIXEL_FIX_BYTE_ORDER(p)
 *  Converts a pixel between the order of its channels (sr_pixel_layout) and the order of its
 *  bytes in memory. With SR_PIXEL_RGB565_SWAPPED it swaps the two bytes; otherwise it does
 *  nothing. A swap undoes itself, so the same macro converts either way.
 *  @param p    the pixel (sr_pixel_t).
 *  @return the pixel in the other order.
 */
#if defined(SR_PIXEL_RGB565_SWAPPED)
#define SR_PIXEL_FIX_BYTE_ORDER(p) ((sr_pixel_t)SR_BSWAP16((uint16_t)(p)))
#else
#define SR_PIXEL_FIX_BYTE_ORDER(p) ((sr_pixel_t)(p))
#endif

/**
 *  Converts an ARGB colour to a pixel, dropping alpha. A constant expression for a constant
 *  colour, so it can initialise static data.
 *  @param p    the colour (sr_pixel_argb_t).
 *  @return the pixel.
 */
#define sr_pixel(p) SR_PIXEL_FIX_BYTE_ORDER( \
    ((sr_pixel_t)(((sr_pixel_argb_t)(p) >> (16 + 8 - sr_pixel_size_r)) << sr_pixel_shift_r) & sr_pixel_mask_r) | \
    ((sr_pixel_t)(((sr_pixel_argb_t)(p) >> ( 8 + 8 - sr_pixel_size_g)) << sr_pixel_shift_g) & sr_pixel_mask_g) | \
    ((sr_pixel_t)(((sr_pixel_argb_t)(p) >> ( 0 + 8 - sr_pixel_size_b)) << sr_pixel_shift_b) & sr_pixel_mask_b))

/**
 *  Packs 8-bit channels into a pixel. A constant expression for constant channels.
 *  @param r    red.
 *  @param g    green.
 *  @param b    blue.
 *  @return the pixel.
 */
#define sr_pack_pixel(r, g, b) SR_PIXEL_FIX_BYTE_ORDER( \
    ((sr_pixel_t)((uint8_t)(r) >> (8 - sr_pixel_size_r)) << sr_pixel_shift_r) | \
    ((sr_pixel_t)((uint8_t)(g) >> (8 - sr_pixel_size_g)) << sr_pixel_shift_g) | \
    ((sr_pixel_t)((uint8_t)(b) >> (8 - sr_pixel_size_b)) << sr_pixel_shift_b))

/**
 *  A texel in an alpha pixmap (sr_backbuffer_type_alpha). It stores an 8-bit alpha and a colour
 *  premultiplied by that alpha, packed in the build's pixel format. Both are read in one load.
 *  Over a pixel, the result is colour + (1 - alpha) * pixel, with each channel saturated. Alpha
 *  255 replaces the pixel. sr_draw_image() skips texels with alpha 0; sr_blend_alpha_texel()
 *  treats them as additive.
 *  @code
 *  bit          31      24 23      16 15                0
 *  565 builds:  |   0    |  alpha   |      pixel       |   pixel byte-swapped in
 *                                                           SR_PIXEL_RGB565_SWAPPED builds
 *  XRGB8888:    |  alpha |          pixel              |
 *  @endcode
 *  Make texels with sr_alpha_texel(). The bits marked 0 must be 0.
 */
typedef uint32_t sr_alpha_texel_t;

/**
 *  @def SR_ALPHA_TEXEL_SHIFT
 *  Where an alpha pixmap's texel (sr_alpha_texel_t) holds its alpha: its lowest bit. 24 in
 *  XRGB8888 builds, 16 in 565 builds.
 */
#if defined(SR_PIXEL_XRGB8888)
#define SR_ALPHA_TEXEL_SHIFT 24
#else
#define SR_ALPHA_TEXEL_SHIFT 16
#endif

/**
 *  Packs 8-bit red, green, blue and alpha channels into an alpha-pixmap texel
 *  (sr_alpha_texel_t). It premultiplies the colour channels by alpha, rounding before packing
 *  them as sr_pack_pixel() does. The result is a constant expression when all channels are
 *  constant, so it can initialise static data. Each argument is evaluated more than once.
 *  @param r    red.
 *  @param g    green.
 *  @param b    blue.
 *  @param a    alpha: 0 transparent to 255 opaque.
 *  @return the texel.
 */
#define sr_alpha_texel(r, g, b, a) ((sr_alpha_texel_t)sr_pack_pixel( \
    ((uint32_t)(uint8_t)(r) * (uint8_t)(a) + 127u) / 255u, \
    ((uint32_t)(uint8_t)(g) * (uint8_t)(a) + 127u) / 255u, \
    ((uint32_t)(uint8_t)(b) * (uint8_t)(a) + 127u) / 255u) | \
    (sr_alpha_texel_t)(uint8_t)(a) << SR_ALPHA_TEXEL_SHIFT)

/**
 *  Marks a variable or parameter as unused on purpose, which silences the compiler's warning.
 *  It takes the address, as some compilers generate code for a cast of the value to void.
 *  @ingroup sr_compiler
 */
#define SR_UNUSED(var) ((void)&(var))

/** @} */

// ---------------------------------------------------------------------------------------

/**
 *  @defgroup sr_blend Blending
 *  Helpers for caller-supplied scanline functions that need to blend like the library's draw
 *  calls, such as sr_3d.h's sprite renderer. sr_blend_alpha_texel() and
 *  sr_blend_alpha_store() blend an alpha texel over a pixel. For other blends, spread colours
 *  with sr_coverage_spread(), scale them with sr_spread_scale() and add them with
 *  sr_spread_add(), which returns a pixel. Each pixel format has its own layout of a spread
 *  colour, so make one with sr_coverage_spread() rather than by hand.
 *  @{
 */

/**
 *  The bits of a weight when the library blends on 565: an antialiased edge's coverage, or an
 *  alpha texel's weight on the pixel behind it. XRGB8888 weighs alpha with 8 bits.
 */
#define SR_COVERAGE_BITS 5

/**
 *  The weight of a whole pixel on 565: 1 << SR_COVERAGE_BITS.
 */
#define SR_COVERAGE_FULL (1 << SR_COVERAGE_BITS)

/**
 *  The bits of red and blue in a pixel, which XRGB8888 weighs in one multiply.
 */
#define SR_COVERAGE_MASK_RB ((uint32_t)sr_pixel_mask_r | (uint32_t)sr_pixel_mask_b)

/**
 *  The bits of green in a pixel, which XRGB8888 weighs on its own.
 */
#define SR_COVERAGE_MASK_G ((uint32_t)sr_pixel_mask_g)

/**
 *  @def SR_COVERAGE_MASK
 *  The bits of a spread colour, whose layout depends on the pixel format. On 565 each channel has
 *  SR_COVERAGE_BITS clear bits above it, for a multiply by a weight. On XRGB8888, the bits are
 *  the pixel's three channels.
 *  @code
 *  bit                 31    27 26   22 21    17 16  11 10     6 5     1  0
 *  RGB565_SWAPPED:     |   0   |  blue |   0   | green |   0   |  red  | 0 |
 *
 *  bit                 31    27 26   21 20    16 15  11 10     5 4        0
 *  RGB565:             |   0   | green |   0   |  red  |   0   |   blue    |
 *  @endcode
 */
#if defined(SR_PIXEL_XRGB8888)
#define SR_COVERAGE_MASK (SR_COVERAGE_MASK_RB | SR_COVERAGE_MASK_G)
#elif defined(SR_PIXEL_RGB565_SWAPPED)
// Where a swapped pixel's two copies, side by side, hold each channel whole, moved down 2 bits
// so that blue has its clear bits: no byte swap either way.
#define SR_COVERAGE_MASK ((uint32_t)0x1f << 22 | (uint32_t)0x3f << 11 | (uint32_t)0x1f << 1)
#else
#define SR_COVERAGE_MASK ((uint32_t)sr_pixel_mask_g << 16 | (uint32_t)sr_pixel_mask_r | (uint32_t)sr_pixel_mask_b)
#endif

/**
 *  Rotates bits right.
 *  @param x    the bits.
 *  @param n    how far: 1 to 31.
 *  @return x rotated right by n bits.
 */
static SR_ALWAYS_INLINE uint32_t sr_rotate_right(uint32_t x, uint32_t n)
{
    // Two instructions on Xtensa: an ssai and an src.
    return (x >> n) | (x << (32u - n));
}

/**
 *  Spreads a pixel out for blending, so that one multiply weighs all its channels. On 565 the
 *  channels move apart, as SR_COVERAGE_MASK shows. On XRGB8888 the pixel stays as it is.
 *  @param color    the pixel, or an alpha texel (sr_alpha_texel_t), whose alpha is ignored.
 *  @return the spread colour, for sr_spread_scale() and sr_spread_add().
 */
static SR_ALWAYS_INLINE uint32_t sr_coverage_spread(uint32_t color)
{
#if defined(SR_PIXEL_XRGB8888)
    return color;
#elif defined(SR_PIXEL_RGB565_SWAPPED)
    // An alpha texel's alpha lands above blue, where the mask clears it.
    return (((color & 0xffffu) >> 2) | (color << 14)) & SR_COVERAGE_MASK;
#else
    return ((color & 0xffffu) | (color << 16)) & SR_COVERAGE_MASK;
#endif
}

/**
 *  Weighs a spread colour, rounding each channel to the nearest. On 565 the weight is cut to
 *  SR_COVERAGE_BITS bits after offset is added to it, so that dithered offsets average to the
 *  weight given. Weights of 0 and 256 are exact whatever the offset. XRGB8888 weighs with all 8
 *  bits and ignores the offset.
 *  @param spread   the colour, from sr_coverage_spread() or sr_spread_scale().
 *  @param weight   0 for black to 256 for the colour as it is.
 *  @param offset   the pixel's dither offset, from sr_alpha_dither_offsets(): 0 to 31.
 *  @return the weighed colour, still spread.
 */
static SR_ALWAYS_INLINE uint32_t sr_spread_scale(uint32_t spread, uint32_t weight, uint32_t offset)
{
    assert(weight <= 256 && offset < 32);
#if defined(SR_PIXEL_XRGB8888)
    SR_UNUSED(offset);
    // Half of each channel's lowest bit, in the product.
    const uint32_t half_rb = (SR_COVERAGE_MASK_RB & ~(SR_COVERAGE_MASK_RB << 1)) << 7;
    const uint32_t half_g = (SR_COVERAGE_MASK_G & ~(SR_COVERAGE_MASK_G << 1)) << 7;
    return (((spread & SR_COVERAGE_MASK_RB) * weight + half_rb) >> 8 & SR_COVERAGE_MASK_RB) | (((spread & SR_COVERAGE_MASK_G) * weight + half_g) >> 8 & SR_COVERAGE_MASK_G);
#else
    const uint32_t w = ((weight << 2) + offset) >> (8 + 2 - SR_COVERAGE_BITS);
    // Half of each channel's lowest bit, in the product, which has room for it. Truncated, every
    // blend took up to a step off the pixel behind, and many faint ones turned it dark green.
    // Not dithered: a pixel takes the same offset in every blend, so its errors would add up
    // to a coarse pattern.
    const uint32_t half = (SR_COVERAGE_MASK & ~(SR_COVERAGE_MASK << 1)) << (SR_COVERAGE_BITS - 1);
    return (spread * w + half) >> SR_COVERAGE_BITS & SR_COVERAGE_MASK;
#endif
}

#if !defined(SR_PIXEL_XRGB8888)
// A spread colour folded back into a 565 pixel in memory's byte order, in a word's low 16 bits.
// The bits above them are junk.
static SR_ALWAYS_INLINE uint32_t sr_spread_fold(uint32_t c)
{
#if defined(SR_PIXEL_RGB565_SWAPPED)
    // sr_coverage_spread's shifts undone. The two parts share no bit of the low 16, so an add,
    // which Xtensa does in one instruction with the shift by 2, joins them as an or would.
    return (c << 2) + (c >> 14);
#else
    return c | (c >> 16);
#endif
}
#endif

/**
 *  Adds two spread colours as sr_spread_add() does, but returns the pixel in a word whose other
 *  bits are undefined. For code that only stores the pixel, this saves an instruction on 565,
 *  the one that clears them. Convert the word to sr_pixel_t before comparing it or packing it with
 *  anything else.
 *  @param a    a spread colour, from sr_coverage_spread() or sr_spread_scale().
 *  @param b    another.
 *  @return the sum. Its low bits, as many as sr_pixel_t has, are the pixel.
 */
static SR_ALWAYS_INLINE uint32_t sr_spread_add_bits(uint32_t a, uint32_t b)
{
#if defined(SR_PIXEL_XRGB8888)
    // The bit above each channel, which a sum past the channel's top carries into.
    const uint32_t carry_rb = (SR_COVERAGE_MASK_RB << 1) & ~SR_COVERAGE_MASK_RB;
    const uint32_t carry_g = (SR_COVERAGE_MASK_G << 1) & ~SR_COVERAGE_MASK_G;
    uint32_t rb = (a & SR_COVERAGE_MASK_RB) + (b & SR_COVERAGE_MASK_RB);
    uint32_t g = (a & SR_COVERAGE_MASK_G) + (b & SR_COVERAGE_MASK_G);
    // A channel that carried fills with ones: the carry less the carry shifted down to the
    // channel's lowest bit.
    const uint32_t over_rb = rb & carry_rb;
    const uint32_t over_g = g & carry_g;
    rb = (rb | (over_rb - (over_rb >> 8))) & SR_COVERAGE_MASK_RB;
    g = (g | (over_g - (over_g >> 8))) & SR_COVERAGE_MASK_G;
    return rb | g;
#else
    const uint32_t carry = (SR_COVERAGE_MASK << 1) & ~SR_COVERAGE_MASK;
    uint32_t c = a + b;
    // A channel that carried fills with ones: the carry less the carry shifted down to the
    // channel's lowest bit.
    const uint32_t over = c & carry;
#if defined(SR_PIXEL_RGB565_SWAPPED)
    // Shifted down by green's width, red's and blue's carries reach the spare bit below their
    // lowest, which the mask clears.
    c = (c | (over - (over >> sr_pixel_size_g))) & SR_COVERAGE_MASK;
#else
    // Blue has no spare bit below it. Shifted down by red's and blue's width, the carry reaches
    // all but green's lowest bit, which the carry shifted down by green's width sets.
    c = (c | (over - (over >> sr_pixel_size_r)) | (over >> sr_pixel_size_g)) & SR_COVERAGE_MASK;
#endif
    return sr_spread_fold(c);
#endif
}

/**
 *  Adds two spread colours, saturating each channel, and packs the sum as a pixel.
 *  @param a    a spread colour, from sr_coverage_spread() or sr_spread_scale().
 *  @param b    another.
 *  @return the sum, a pixel in the build's format.
 */
static SR_ALWAYS_INLINE sr_pixel_t sr_spread_add(uint32_t a, uint32_t b)
{
    return (sr_pixel_t)sr_spread_add_bits(a, b);
}

/**
 *  An alpha texel's alpha.
 *  @param texel    the texel, an sr_alpha_texel_t.
 *  @return its alpha: 0 for transparent to 255 for opaque.
 */
#define SR_ALPHA_TEXEL_ALPHA(texel) (((texel) >> SR_ALPHA_TEXEL_SHIFT) & 0xffu)

/**
 *  The dither offsets that weigh a span's pixels with sr_spread_scale(), so that its blends
 *  dither as the library's do. Pixel i of a span from column x on row y takes offsets[i & 3].
 *  Each is 0 to 31, and all are 0 when SR_DITHERING is 0.
 *  @param x            the span's first column.
 *  @param y            its row.
 *  @param[out] offsets the offsets of its first four pixels, which then repeat.
 */
static SR_ALWAYS_INLINE void sr_alpha_dither_offsets(int32_t x, int32_t y, uint32_t offsets[4])
{
    // Red's offsets: on 565 the weight loses 3 bits, as red does.
    assert(!SR_DITHERING || sr_pixel_size_r == SR_COVERAGE_BITS);
    const sr_fixed_t* row = &sr_dither_offsets[y & 3][x & 3];
    for (uint32_t k = 0; k < 4; ++k)
    {
        offsets[k] = SR_DITHERING ? (uint32_t)(row[k] >> (SR_FIXED_SHIFT - 2)) : 0u;
    }
    SR_UNUSED(row);
}

/**
 *  Blends an alpha texel over a pixel: texel + (1 - alpha) * pixel, each channel saturated. An
 *  alpha of 255 replaces the pixel. One of 0 adds the texel's colour to the pixel, so a texel
 *  with its alpha cleared is additive. sr_blend_alpha_store() draws no texel of alpha 0.
 *  @param texel    the texel.
 *  @param pixel    the pixel behind it.
 *  @param offset   the pixel's dither offset, from sr_alpha_dither_offsets().
 *  @return the blended pixel.
 */
static SR_ALWAYS_INLINE sr_pixel_t sr_blend_alpha_texel(sr_alpha_texel_t texel, sr_pixel_t pixel, uint32_t offset)
{
    // The alpha goes from 0-255 to 0-256, so that 255 covers the pixel exactly. The pixel less
    // what the texel covers of it takes fewer instructions than weighing it by 1 - alpha.
    const uint32_t a = SR_ALPHA_TEXEL_ALPHA(texel);
    const uint32_t behind = sr_coverage_spread(pixel);
    return sr_spread_add(sr_coverage_spread(texel), behind - sr_spread_scale(behind, a + (a >> 7), offset));
}

/**
 *  Draws an alpha texel over a pixel as sr_draw_image() does. A texel of alpha 0 isn't drawn,
 *  and one of 255 is copied without reading the pixel. The rest blend as
 *  sr_blend_alpha_texel() blends them, but on 565 a pixel can come out a step apart.
 *  @param[in,out] dst  the pixel.
 *  @param texel        the texel.
 *  @param offset       the pixel's dither offset, from sr_alpha_dither_offsets().
 */
static SR_ALWAYS_INLINE void sr_blend_alpha_store(sr_pixel_t* dst, sr_alpha_texel_t texel, uint32_t offset)
{
    const uint32_t a = SR_ALPHA_TEXEL_ALPHA(texel);
    if (a == 0) { return; }
    // One store for both cases: an alpha of 255 branches forward over the blend to it, rather
    // than to a store and a jump back out of line, whose alignment moves with unrelated code.
#if defined(SR_PIXEL_XRGB8888)
    uint32_t pixel = texel & ((1u << SR_ALPHA_TEXEL_SHIFT) - 1u);
#else
    uint32_t pixel = texel;
#endif
    if (a != 0xffu)
    {
        // As sr_blend_alpha_texel, but on 565 the alpha isn't taken to 0-256: 255 doesn't come
        // here, and the 256th that the others lose is an eighth of a step of the weight. The two
        // instructions it saves pay for rounding in loops that have no register to spare.
        const uint32_t behind = sr_coverage_spread(*dst);
        const uint32_t cover = sizeof(sr_pixel_t) == 2 ? a : a + (a >> 7);
        pixel = sr_spread_add_bits(sr_coverage_spread(texel), behind - sr_spread_scale(behind, cover, offset));
    }
    *dst = (sr_pixel_t)pixel;
}

/**
 *  Fades an alpha texel and fogs it. Its colour and alpha are weighed by keep. Then its colour
 *  moves by share towards the fog's colour times its new alpha, so a translucent texel stays as
 *  translucent in fog. An additive texel takes black fog, which fades it towards adding nothing.
 *  @code
 *  alpha' = alpha * keep
 *  color' = color * keep * (1 - share) + fog * alpha' * share
 *  @endcode
 *  The colour's weights are dithered as sr_spread_scale() dithers them.
 *  @param texel    the texel.
 *  @param keep     how much of it stays: 0 for none to 256 for all.
 *  @param fog      the fog's colour, a pixel.
 *  @param share    the fog's share: 0 for none to 256 for all.
 *  @param offset   the pixel's dither offset, from sr_alpha_dither_offsets().
 *  @return the faded and fogged texel.
 */
static SR_ALWAYS_INLINE sr_alpha_texel_t sr_alpha_texel_fade(sr_alpha_texel_t texel, uint32_t keep, sr_pixel_t fog, uint32_t share, uint32_t offset)
{
    assert(keep <= 256 && share <= 256);
    const uint32_t a = (SR_ALPHA_TEXEL_ALPHA(texel) * keep) >> 8;
    const uint32_t color_weight = (keep * (256u - share)) >> 8;
    const uint32_t fog_weight = ((a + (a >> 7)) * share) >> 8;
    const sr_pixel_t color = sr_spread_add(sr_spread_scale(sr_coverage_spread(texel), color_weight, offset), sr_spread_scale(sr_coverage_spread(fog), fog_weight, offset));
    return (sr_alpha_texel_t)color | (sr_alpha_texel_t)a << SR_ALPHA_TEXEL_SHIFT;
}

/** @} */

/**
 *  @addtogroup sr_pixels
 *  @{
 */

/**
 *  Unpacks a pixel into 8-bit channels, with 0 in the low bits a channel of the format lacks.
 *  @param p        the pixel.
 *  @param[out] r   red.
 *  @param[out] g   green.
 *  @param[out] b   blue.
 */
static inline void sr_unpack_pixel(sr_pixel_t p, uint8_t* r, uint8_t* g, uint8_t* b)
{
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    sr_pixel_t color =  SR_PIXEL_FIX_BYTE_ORDER(p);
    sr_pixel_t R = (color & sr_pixel_mask_r) >> sr_pixel_shift_r;
    sr_pixel_t G = (color & sr_pixel_mask_g) >> sr_pixel_shift_g;
    sr_pixel_t B = (color & sr_pixel_mask_b) >> sr_pixel_shift_b;
    *r = R << (8 - sr_pixel_size_r);
    *g = G << (8 - sr_pixel_size_g);
    *b = B << (8 - sr_pixel_size_b);
}

/**
 *  Packs fixed-point channels into a pixel, clamping each to 0 to 255.
 *  @param r    red.
 *  @param g    green.
 *  @param b    blue.
 *  @return the pixel.
 */
static inline sr_pixel_t sr_pack_pixel_fixed(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b)
{
    if (r < 0) { r = 0; } else if (r > SR_FIXED_255) { r = SR_FIXED_255; }
    if (g < 0) { g = 0; } else if (g > SR_FIXED_255) { g = SR_FIXED_255; }
    if (b < 0) { b = 0; } else if (b > SR_FIXED_255) { b = SR_FIXED_255; }
    sr_pixel_t R = r >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_r);
    sr_pixel_t G = g >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_g);
    sr_pixel_t B = b >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_b);
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
    return SR_PIXEL_FIX_BYTE_ORDER(color);
}

/**
 *  Unpacks a pixel into fixed-point channels from 0 to 255.
 *  @param p        the pixel.
 *  @param[out] r   red.
 *  @param[out] g   green.
 *  @param[out] b   blue.
 */
static inline void sr_unpack_pixel_fixed(sr_pixel_t p, sr_fixed_t* r, sr_fixed_t* g, sr_fixed_t* b)
{
    assert(r != NULL);
    assert(g != NULL);
    assert(b != NULL);
    sr_pixel_t color =  SR_PIXEL_FIX_BYTE_ORDER(p);
    sr_pixel_t R = (color & sr_pixel_mask_r) >> sr_pixel_shift_r;
    sr_pixel_t G = (color & sr_pixel_mask_g) >> sr_pixel_shift_g;
    sr_pixel_t B = (color & sr_pixel_mask_b) >> sr_pixel_shift_b;
    *r = (sr_fixed_t)R << (SR_FIXED_SHIFT + 8 - sr_pixel_size_r);
    *g = (sr_fixed_t)G << (SR_FIXED_SHIFT + 8 - sr_pixel_size_g);
    *b = (sr_fixed_t)B << (SR_FIXED_SHIFT + 8 - sr_pixel_size_b);
}

/**
 *  Blends a colour with premultiplied alpha over a pixel: each channel becomes c * a + p * (1 - a).
 *  @param r_a      red times alpha, fixed point from 0 to 255.
 *  @param g_a      green times alpha.
 *  @param b_a      blue times alpha.
 *  @param inv_a    1 - alpha, fixed point from 0 to 256: 256 keeps the pixel and 0 replaces it.
 *  @param src      the pixel to blend over.
 *  @return the blended pixel.
 */
static inline sr_pixel_t sr_pack_pixel_fixed_blend_premult_alpha(sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src)
{
    uint8_t src_r;
    uint8_t src_g;
    uint8_t src_b;
    sr_unpack_pixel(src, &src_r, &src_g, &src_b);
    uint32_t inv_A = SR_FIXED_TO_INT32(inv_a);
    uint32_t src_R = ((uint32_t)src_r * inv_A) >> 8;
    uint32_t src_G = ((uint32_t)src_g * inv_A) >> 8;
    uint32_t src_B = ((uint32_t)src_b * inv_A) >> 8;
    sr_pixel_t R = (sr_pixel_t)SR_FIXED_TO_INT32(r_a);
    sr_pixel_t G = (sr_pixel_t)SR_FIXED_TO_INT32(g_a);
    sr_pixel_t B = (sr_pixel_t)SR_FIXED_TO_INT32(b_a);
    R += (sr_pixel_t)src_R;
    G += (sr_pixel_t)src_G;
    B += (sr_pixel_t)src_B;
    R >>= 8 - sr_pixel_size_r;
    G >>= 8 - sr_pixel_size_g;
    B >>= 8 - sr_pixel_size_b;
    sr_pixel_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
    return SR_PIXEL_FIX_BYTE_ORDER(color);
}

/**
 *  Black as a packed pixel.
 */
#define SR_PIXEL_BLACK sr_pixel(0xff000000)

/**
 *  Red as a packed pixel.
 */
#define SR_PIXEL_RED sr_pixel(0xffff0000)

/**
 *  Green as a packed pixel.
 */
#define SR_PIXEL_GREEN sr_pixel(0xff00ff00)

/**
 *  Blue as a packed pixel.
 */
#define SR_PIXEL_BLUE sr_pixel(0xff0000ff)

/**
 *  Yellow as a packed pixel.
 */
#define SR_PIXEL_YELLOW sr_pixel(0xffffff00)

/**
 *  Magenta as a packed pixel.
 */
#define SR_PIXEL_MAGENTA sr_pixel(0xffff00ff)

/**
 *  Cyan as a packed pixel.
 */
#define SR_PIXEL_CYAN sr_pixel(0xff00ffff)

/**
 *  White as a packed pixel.
 */
#define SR_PIXEL_WHITE sr_pixel(0xffffffff)

/** @} */

/**
 *  @defgroup sr_text Fonts and text
 *  Bitmap fonts, measuring text and drawing it.
 *  @{
 */

/**
 *  How a font's glyph images are stored.
 */
typedef enum
{
    sr_font_pixmap = 0,         ///< In a pixmap, each glyph in its own colours. sr_font_t::data is an sr_backbuffer_t*.
    sr_font_bitmap = 1,         ///< In a bitmap, drawn in the text's colour. sr_font_t::data is an sr_backbuffer_t*.
    sr_font_concat_bitmaps = 2, ///< As Adafruit GFX fonts are: each glyph's bits one after another. sr_font_t::data is a uint8_t*.
} sr_font_data_format_t;

/**
 *  A glyph's image position and advance relative to the pen, which sits on the baseline.
 *  @code
 *        x_offset
 *     |<-------->|
 *                +--------+  ---
 *                | image  |   |  -y_offset
 *     o----------|--------|---+------ baseline
 *    pen         +--------+
 *     |<------- x_advance ------->|
 *  @endcode
 */
typedef struct
{
    uint16_t x;         ///< Its left column in the font's pixmap or bitmap, or its first byte with sr_font_concat_bitmaps.
    uint16_t y;         ///< Its top row in the font's pixmap or bitmap; 0 with sr_font_concat_bitmaps.
    uint16_t width;     ///< Its width in pixels.
    uint16_t height;    ///< Its height in pixels.
    uint16_t x_advance; ///< How far the pen moves right after it.
    int16_t x_offset;   ///< From the pen to the image's left edge.
    int16_t y_offset;   ///< From the baseline to the image's top edge: negative above it.
} sr_glyph_t;

/**
 *  A bitmap font: a glyph for each character code from first to last. To define your own, set its
 *  fields from data through format and leave serial zero. If its memory can have held another
 *  font, call sr_font_identify() too.
 */
typedef struct
{
    void* data;                     ///< The glyphs' images: see format.
    sr_glyph_t *glyphs;             ///< last - first + 1 glyphs, from first on.
    uint16_t first;                 ///< The first character code. A font must have the space.
    uint16_t last;                  ///< The last character code.
    uint16_t y_advance;             ///< How far apart lines are.
    uint16_t baseline;              ///< How far the baseline is below the top of a line.
    sr_font_data_format_t format;   ///< How the images are stored.
    uint32_t serial;                ///< Internal: a number no other font has, so that a font is told from another that was at its address. 0 for a font of your own until sr_font_identify().
} sr_font_t;

/** @} */

/**
 *  @addtogroup sr_memory
 *  @{
 */

/**
 *  A job for sr_run_parallel_t, called once for each index of a run.
 *  @param data     the run's data.
 *  @param index    the index, from 0 to the run's count - 1.
 */
typedef void (*sr_job_t)(void* data, uint32_t index);

/**
 *  Runs job(data, index) for every index from 0 to count - 1, then returns. With several cores,
 *  jobs run concurrently on multiple threads, including the calling thread, and in any order;
 *  they must not depend on one another. With one core, jobs run in order on the calling thread.
 */
typedef void (*sr_run_parallel_t)(sr_job_t job, void* data, uint32_t count);

/**
 *  An sr_run_parallel_t implementation that runs jobs on the calling thread, in index order.
 *  @param job      the job.
 *  @param data     the run's data.
 *  @param count    how many times to run it.
 */
void sr_run_serial(sr_job_t job, void* data, uint32_t count);

/** @} */

/**
 *  @defgroup sr_probes Probes
 *  Timing parts of a function: counting the time in SR_PROBES builds, and reading what was
 *  counted, or giving each run to functions of the program's in SR_PROBE_HOOKS builds.
 *  @{
 */

/**
 *  The most probes sr_probe() lists. A probe that first runs after this many others still
 *  counts, but isn't listed.
 */
#define SR_PROBES_MAX 64

/**
 *  A probe: where it is, and what it has counted since the last sr_probes_reset(). Each
 *  SR_PROBE_BEGIN() has one of its own.
 */
typedef struct sr_probe_t
{
    const char* name;                                   ///< The name given to SR_PROBE_BEGIN().
    const char* function;                               ///< The function its SR_PROBE_BEGIN() is in.
    const char* file;                                   ///< The source file its SR_PROBE_BEGIN() is in, as the compiler was given it.
    uint32_t line;                                      ///< The line its SR_PROBE_BEGIN() is on.
    uint32_t index;                                     ///< Its index in sr_probe(), from its first run on. It is SR_PROBES_MAX or more if sr_probe() doesn't list it.
    uint64_t ticks;                                     ///< SR_PROBE_TICKS() counted, as of the sr_probe() call that returned it.
    uint32_t calls;                                     ///< How many times it has run.
    uint32_t claimed;                                   ///< Internal: not 0 once a thread has started giving it its index.
    uint32_t ticks_low;                                 ///< Internal: the low half of the ticks counted.
    uint32_t ticks_high;                                ///< Internal: the high half of the ticks counted.
} sr_probe_t;

/**
 *  One run of a probe, from its SR_PROBE_BEGIN() to its end. It is on the stack of the thread
 *  that runs it.
 */
typedef struct sr_probe_scope_t
{
    sr_probe_t* probe;                                  ///< The probe, or NULL once the run has ended.
    uint32_t start;                                     ///< SR_PROBE_TICKS() when the run started, in SR_PROBES builds.
    uint64_t hook[2];                                   ///< For the hooks to keep what they like in from sr_probe_hook_begin() to sr_probe_hook_end(). It starts as zeros.
} sr_probe_scope_t;

/**
 *  @def SR_PROBE_BEGIN(name)
 *  Starts timing a section of a function, in SR_PROBES and SR_PROBE_HOOKS builds. End it with
 *  SR_PROBE_END() using the same name, in the same block. In other builds, both macros do
 *  nothing.
 *  @code
 *  SR_PROBE_BEGIN(text_measure);
 *  ... // the part to time
 *  SR_PROBE_END(text_measure);
 *  @endcode
 *  Leaving the block early, as with a return or a break, ends the probe there. So does the end
 *  of the block if SR_PROBE_END() is missing. MSVC's cl can't do either (SR_CLEANUP()): the run
 *  then isn't counted.
 *
 *  Several threads can run a probe at once, and none of their counts are lost. The same name in
 *  two places gives two probes. Don't use probes in an interrupt handler.
 *  @param name     the probe's name, an identifier.
 */
/**
 *  @def SR_PROBE_END(name)
 *  Ends the SR_PROBE_BEGIN() of the same name and adds the time between them to the probe's
 *  count (sr_probe_t).
 *  @param name     the probe's name, an identifier.
 */
#if SR_PROBES || SR_PROBE_HOOKS
#define SR_PROBE_BEGIN(name)                                                                    \
    static sr_probe_t sr_probe_static_##name = { #name, __func__, __FILE__, __LINE__, UINT32_MAX, 0, 0, 0, 0, 0 }; \
    SR_CLEANUP(sr_probe_leave) sr_probe_scope_t sr_probe_run_##name;                            \
    sr_probe_begin(&sr_probe_run_##name, &sr_probe_static_##name)
#define SR_PROBE_END(name) sr_probe_end(&sr_probe_run_##name)
#else
#define SR_PROBE_BEGIN(name) ((void)0)
#define SR_PROBE_END(name) ((void)0)
#endif

/**
 *  Starts a run of a probe. Normally, use SR_PROBE_BEGIN() instead.
 *  @param[out] scope   the run, which this function fills in.
 *  @param probe        the probe. It must stay valid for as long as the program runs.
 */
void sr_probe_begin(sr_probe_scope_t* scope, sr_probe_t* probe);

/**
 *  Ends a run of a probe and counts it. Normally, use SR_PROBE_END() instead.
 *  @param scope    the run, which must not have ended.
 */
void sr_probe_end(sr_probe_scope_t* scope);

#if SR_PROBES || SR_PROBE_HOOKS
// Ends a run whose block is left before its SR_PROBE_END() (SR_CLEANUP).
static inline void sr_probe_leave(sr_probe_scope_t* scope)
{
    if (scope->probe != NULL) { sr_probe_end(scope); }
}
#endif

#if SR_PROBE_HOOKS || defined(SR_DOCS)
/**
 *  Called as a run of a probe starts, in SR_PROBE_HOOKS builds, on the thread that runs it. The
 *  library only declares this function and sr_probe_hook_end(): the program defines them, to
 *  send the runs to a profiler or to record them.
 *
 *  On each thread, runs nest: one that starts within another ends before it. A run's time
 *  doesn't include its own hooks, but does include those of the runs within it. The hooks must
 *  not run probes themselves.
 *  @code
 *  void sr_probe_hook_begin(sr_probe_scope_t* scope) { scope->hook[0] = my_profiler_begin(scope->probe->name); }
 *  void sr_probe_hook_end(sr_probe_scope_t* scope) { my_profiler_end(scope->hook[0]); }
 *  @endcode
 *  @param scope    the run. Its probe's name, function, file, line and index are set, and stay as
 *                  they are for as long as the program runs.
 */
void sr_probe_hook_begin(sr_probe_scope_t* scope);

/**
 *  Called as a run of a probe ends, in SR_PROBE_HOOKS builds, on the thread that started it. The
 *  program defines it (sr_probe_hook_begin()).
 *  @param scope    the run, with what sr_probe_hook_begin() left in its hook.
 */
void sr_probe_hook_end(sr_probe_scope_t* scope);
#endif

/**
 *  Gets a probe that has run, in the order probes first ran, in SR_PROBES builds, and brings its
 *  ticks up to date. Read probes only when none is running. In builds with SR_PROBE_HOOKS alone,
 *  probes are listed but count nothing.
 *  @code
 *  const sr_probe_t* probe;
 *  for (uint32_t i = 0; (probe = sr_probe(i)) != NULL; ++i)
 *  {
 *      if (probe->calls != 0) { printf("%s: %u calls, %u ticks each\n", probe->name,
 *          (unsigned)probe->calls, (unsigned)(probe->ticks / probe->calls)); }
 *  }
 *  sr_probes_reset();
 *  @endcode
 *  @param index    0 for the first probe.
 *  @return the probe, or NULL past the last one listed (SR_PROBES_MAX), and always without
 *  SR_PROBES and SR_PROBE_HOOKS.
 */
const sr_probe_t* sr_probe(uint32_t index);

/**
 *  Resets every probe's count to 0. Call this only when no probe is running. Probes remain listed.
 */
void sr_probes_reset(void);

/**
 *  @def SR_ARGS
 *  Builds a struct value from designated initialisers, as used for calls with optional named
 *  arguments. In C99 it expands to a compound literal; in C++, it expands to a braced
 *  initialiser, which uses members in declaration order and requires C++20.
 *  @code
 *  SR_ARGS(sr_3d_draw_mesh_args_t){ .model = &model, .run = &sr_run_serial }
 *  @endcode
 *  @ingroup sr_drawing
 */
#ifdef __cplusplus
#define SR_ARGS(type) type
#else
#define SR_ARGS(type) (type)
#endif

/**
 *  Measures text in a font, including all its lines.
 *
 *  The result is the text's layout box, not the bounds of its drawn pixels:
 *  - the width is the widest line's sum of glyph x_advance values;
 *  - the height is the number of lines times the font's y_advance.
 *
 *  Use the box to position and align text. A glyph's pixels can lie outside it: left of the pen
 *  (a negative x_offset), past its advance, above the line or below it. So don't use the box as
 *  a bound on what will be drawn, such as to skip clipping. sr_draw_text() clips each glyph.
 *  @todo UTF-8: text is Latin-1.
 *  @param font     the font.
 *  @param length   the text's length in bytes.
 *  @param text     the text, with `'\n'` between lines.
 *  @param[out] w   the width in pixels.
 *  @param[out] h   the height in pixels.
 *  @ingroup sr_text
 */
void sr_font_text_size(const sr_font_t* const font, uint32_t length, const char* text, int16_t* w, int16_t* h);

/**
 *  Gives a font that you define yourself an identity: a serial number that no other font has.
 *  Without an identity, a font in memory that held another font can be mistaken for the other one.
 *  A banded display then leaves text in the other font on the screen, and nk_backbuffer_changed()
 *  reports no change.
 *
 *  Call this function once for each font, after setting its other fields and before drawing with
 *  it. Call it again after changing the font's glyphs or their images, which the library does not
 *  notice otherwise. Do not call it every frame, because each call makes a banded display redraw
 *  the bands that show text in the font. A copy of the struct keeps the identity of the original:
 *  call this function for the copy if its glyphs or their images will differ.
 *
 *  Fonts from sr_assets_load() already have an identity. Constant fonts, such as generated ones
 *  in program memory, do not need one. Threads may call this function at the same time for
 *  different fonts.
 *  @code
 *  // A level's font, in memory that may have held the last level's.
 *  level->font = (sr_font_t){ .data = bits, .glyphs = glyphs, .first = ' ', .last = '~',
 *      .y_advance = 13, .baseline = 9, .format = sr_font_concat_bitmaps };
 *  sr_font_identify(&level->font);
 *  @endcode
 *  @param font     the font.
 *  @ingroup sr_text
 */
void sr_font_identify(sr_font_t* font);

/** @} */

/**
 *  @defgroup sr_backbuffers Backbuffers and scissor
 *  Pixmaps and bitmaps, the scissor that clips what is drawn into them, and the clip mask
 *  and draw flags every draw call takes.
 *  @{
 */

/**
 *  What a backbuffer holds and who owns its memory.
 */
typedef enum
{
    sr_backbuffer_type_pixmap = 1 << 0,     ///< One sr_pixel_t per pixel. Only pixmaps are drawn into.
    sr_backbuffer_type_bitmap = 1 << 1,     ///< One bit per pixel, its set bits drawn in one colour. Rows are padded to whole bytes, bit 0 leftmost.
    sr_backbuffer_type_keyed = 1 << 2,      ///< With sr_backbuffer_type_pixmap, a keyed pixmap: its pixels equal to its key (sr_backbuffer_t::key) aren't drawn when it is drawn from. Without it, a pixmap is opaque and all its pixels are drawn.
    sr_backbuffer_type_alpha = 1 << 3,      ///< With sr_backbuffer_type_pixmap, an alpha pixmap: one sr_alpha_texel_t per pixel in place of an sr_pixel_t, blended over what it is drawn on by its alpha. It is only drawn from, and its pitch counts the texels' bytes.
    sr_backbuffer_type_bitmap_msb = 1 << 6, ///< With sr_backbuffer_type_bitmap, Adafruit GFX's layout: bits from the most significant, rows back to back without padding and the pitch in bits.
    sr_backbuffer_type_external = 1 << 7    ///< The pixels are the caller's and sr_backbuffer_destroy() doesn't free them.
} sr_backbuffer_type_t;

/**
 *  What a banded display's backbuffer records into. Internal.
 */
typedef struct sr_recorder_t sr_recorder_t;

struct sr_backbuffer_t;

typedef struct sr_display_t sr_display_t;

/**
 *  What a display's backbuffer asks a library to do with a deferred draw
 *  (sr_deferred_draw_t).
 */
typedef enum
{
    sr_deferred_mode_draw,                  ///< Draw it, then forget it.
    sr_deferred_mode_discard,               ///< Forget it without drawing it, as the frame is being discarded.
    sr_deferred_mode_prepare                ///< Do work that writes no pixels, then keep the draw deferred. sr_display_wait() requests this before waiting so the work overlaps sending the previous frame.
} sr_deferred_mode_t;

/**
 *  A library's function that draws, discards or prepares what it deferred into a display's
 *  backbuffer (see sr_backbuffer_defer()).
 *  @param backbuffer   the backbuffer.
 *  @param mode         what to do (sr_deferred_mode_t).
 */
typedef void (*sr_deferred_draw_t)(struct sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode);

/**
 *  A pixmap or bitmap and the scissor rectangle that clips drawing into it. Create one with
 *  sr_pixmap_create() or sr_bitmap_create(), or define your own sr_backbuffer_t for data such as
 *  an image in program memory or pixels on the stack. Set its fields from buffer through key and
 *  leave the remaining fields zero. Before drawing into it, initialise its scissor with
 *  sr_scissor_reset(). If its memory can have held another image, call sr_backbuffer_identify()
 *  too. Do not call sr_backbuffer_destroy() on this caller-defined struct.
 */
typedef struct sr_backbuffer_t
{
    uint8_t* buffer;                        ///< The pixels, row by row. A banded display's backbuffer has none: it records.

    uint16_t width;                         ///< The width in pixels.
    uint16_t height;                        ///< The height in pixels.
    uint16_t pitch;                         ///< How far apart rows are: in bytes, or in bits for sr_backbuffer_type_bitmap_msb. Set it for the caller's pixels with wider rows (see sr_pixmap_create()).

    int16_t scissor_x0;                     ///< The scissor's left column. Set the scissor with sr_scissor().
    int16_t scissor_y0;                     ///< The scissor's top row.
    int16_t scissor_x1;                     ///< The scissor's right column, inclusive.
    int16_t scissor_y1;                     ///< The scissor's bottom row, inclusive.

    sr_backbuffer_type_t type;              ///< What it holds and whose its memory is.

    sr_pixel_t key;                         ///< A keyed pixmap's chroma key (sr_backbuffer_type_keyed): pixels with exactly this value are not drawn. Defaults to SR_PIXEL_MAGENTA and is ignored for opaque pixmaps. This is the last field initialised positionally by generated images, including fonts.

    int16_t band_first_row;                 ///< Internal: a band pixmap's first row. 0 otherwise.
    uint16_t band_row_count;                ///< Internal: how many rows a band pixmap holds. 0 otherwise.

    uint32_t version;                       ///< Changes when the library creates the backbuffer and each time something is drawn into it. Increment it after changing pixels by other means. A banded display redraws an image only if its version or drawing parameters change; nk_backbuffer_changed() uses the same rule. Set to 0 for a backbuffer you define yourself, or by sr_backbuffer_identify().
    sr_display_t* display;                  ///< The display whose backbuffer it is, or NULL.
    uint32_t serial;                        ///< Internal: a number no other backbuffer has, so that one created at a destroyed one's address is told from it whatever their versions. 0 for a backbuffer of your own until sr_backbuffer_identify().

    uint8_t mipmaps_count;                  ///< How many smaller copies of the image follow its rows in buffer (see sr_pixmap_create_with_args()), or 0 for none. Setting it to 0 draws the image without them.
} sr_backbuffer_t;

/**
 *  Returns the address of a row's first pixel for code that writes pixels directly, such as a
 *  scanline function. Use this instead of buffer + pitch * y: a band pixmap stores only its own
 *  rows. A banded display's backbuffer has no pixels to write.
 *  @param backbuffer   the backbuffer.
 *  @param y            the row, inside the scissor.
 *  @return the address of the row's first pixel.
 */
static inline uint8_t* sr_backbuffer_row(const sr_backbuffer_t* backbuffer, int32_t y)
{
    assert(backbuffer != NULL && backbuffer->buffer != NULL);
    // A pitch the caller set for its own pixels (see sr_pixmap_create()).
    assert(backbuffer->pitch >= sizeof(sr_pixel_t) * backbuffer->width && backbuffer->pitch % sizeof(sr_pixel_t) == 0 && backbuffer->pitch <= INT16_MAX);
    assert(y >= backbuffer->band_first_row && y < backbuffer->height && (backbuffer->band_row_count == 0 || y < backbuffer->band_first_row + backbuffer->band_row_count));
    return backbuffer->buffer + (int32_t)backbuffer->pitch * (y - backbuffer->band_first_row);
}

/**
 *  Clip mask: nothing known about the shape, so the draw call tests it against every side of the
 *  scissor. What draw calls are normally given.
 */
#define SR_CLIP_CHECKED_NONE    0x0

/**
 *  Clip mask bit: the shape is known to be inside the scissor's left edge.
 */
#define SR_CLIP_CHECKED_LEFT    0x1

/**
 *  Clip mask bit: the shape is known to be inside the scissor's top edge.
 */
#define SR_CLIP_CHECKED_TOP     0x2

/**
 *  Clip mask bit: the shape is known to be inside the scissor's right edge.
 */
#define SR_CLIP_CHECKED_RIGHT   0x4

/**
 *  Clip mask bit: the shape is known to be inside the scissor's bottom edge.
 */
#define SR_CLIP_CHECKED_BOTTOM  0x8

/**
 *  Clip mask: the shape is known to be inside the scissor, so the draw call doesn't clip it.
 */
#define SR_CLIP_CHECKED_ALL     (SR_CLIP_CHECKED_LEFT | SR_CLIP_CHECKED_TOP | SR_CLIP_CHECKED_RIGHT | SR_CLIP_CHECKED_BOTTOM)

/**
 *  Draw flag, combined with the clip mask: antialias the shape's edges. Each pixel an edge
 *  crosses is blended with the colour by how much of it the shape covers, in 32 steps. Shapes
 *  without slanted or curved edges look the same with it. sr_draw_line(), the outlines built from
 *  lines (sr_draw_triangle(), sr_draw_polyline(), sr_draw_polygon(), sr_draw_curve()),
 *  sr_fill_triangle(), sr_fill_polygon(), the circles, the rounded rects and the arcs take it;
 *  other draw calls ignore it. Built only with SR_ANTIALIAS, and ignored without.
 *
 *  The argument's bits: the low byte is the clip mask's, whose values sr_3d.h's clip codes share
 *  and extend (its near plane is 0x10); 0x0100 to 0x0800 are draw flags; the top four bits are
 *  the library's own, never passed in.
 */
#define SR_DRAW_ANTIALIAS       0x0800

/**
 *  Draw flag, combined with the clip mask: sample a scaled pixmap bilinearly. Each pixel blends
 *  the four pixels of the image nearest it, so a magnified image is smooth rather than blocky.
 *  The blend weighs in 32nds of a pixel on 565 and in 256ths on XRGB8888: magnified more than
 *  about 16 times, a 565 image shows faint steps within each of its pixels.
 *  Shrunk to less than half its size, an image still skips pixels. Only sr_draw_image() and
 *  sr_draw_sprite() take it, for a pixmap drawn at another size; they ignore it for a bitmap
 *  and at the image's own size, and other draw calls ignore it.
 */
#define SR_DRAW_BILINEAR        0x0400

/**
 *  Creates a bitmap, one bit per pixel, to draw from with sr_draw_image() or to use as a font.
 *  Nothing can draw into it. Its scissor is the whole bitmap.
 *  @param w                    the width in pixels.
 *  @param h                    the height in pixels.
 *  @param bitmap_data          the bits, rows padded to whole bytes and bit 0 leftmost, which stay
 *                              the caller's; or NULL to allocate them, uninitialised.
 *  @param allocator            the allocator for the sr_backbuffer_t.
 *  @param backbuffer_allocator the allocator for the bits when bitmap_data is NULL.
 *  @return the bitmap, or NULL if w or h is 0 or an allocation fails, which leaves nothing
 *  allocated.
 */
sr_backbuffer_t* sr_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator);

/**
 *  sr_pixmap_create()'s last argument and the optional ones after it, given by name. Those left
 *  out are zero, which means their defaults.
 */
typedef struct
{
    sr_allocator_t pixel_allocator; ///< The allocator for the pixels when pixmap_data is NULL, such as DMA-capable memory a display can send from: sr_pixmap_create()'s last positional argument.
    bool mipmapped;                 ///< Whether the buffer has room for the image's mipmaps after its pixels. False by default.
} sr_pixmap_create_args_t;

/**
 *  Creates a pixmap, one sr_pixel_t per pixel, to draw into or draw from. Its scissor is the
 *  whole pixmap. It is opaque: to leave out its pixels of one colour when it is drawn from, add
 *  sr_backbuffer_type_keyed to its type. Its key (sr_backbuffer_t::key) is SR_PIXEL_MAGENTA.
 *  An alpha pixmap (sr_backbuffer_type_alpha) is an sr_backbuffer_t of your own: its texels
 *  are wider than pixels.
 *
 *  Its rows are w * sizeof(sr_pixel_t) bytes apart. For the caller's pixels with wider rows, such
 *  as a region of a larger buffer, set its pitch to their stride before drawing into it or from
 *  it. The stride must be a multiple of sizeof(sr_pixel_t), from w * sizeof(sr_pixel_t) to
 *  INT16_MAX bytes (asserted as rows are drawn).
 *
 *  **Mipmaps** are smaller copies of an image. sr_3d.h's materials draw a texture that is far away
 *  from the copy whose texels are about the size of a pixel, so that its details do not shimmer.
 *  Everything else, sr_draw_image() and sprites included, draws from the image itself. The copies
 *  are ordinary pixels in the same buffer, and sr_backbuffer_destroy() frees them with it. Each
 *  level is half as wide and half as high as the one before, but at least 1 pixel, and the last is
 *  1 by 1. The levels follow each other with no padding:
 *  @code
 *  buffer                    level 0, the image:  w     by h
 *  buffer + pitch * h        level 1:             w / 2 by h / 2
 *  then                      level 2:             w / 4 by h / 4, and so on to 1 by 1
 *  @endcode
 *  The width and height must be powers of two and the pitch exactly the width of a row (asserted).
 *  sr_backbuffer_t::mipmaps_count is then the number of levels after the image: 8 for 256 by 256
 *  pixels. All the levels of a square image take a third more memory than the image alone, and at
 *  most twice as much for a row of pixels. Creating the pixmap leaves them uninitialised, as it
 *  leaves the image. Draw the image, then call sr_pixmap_update_mipmaps(), or fill the levels
 *  yourself through sr_pixmap_mipmap(). An sr_backbuffer_t of your own, such as a constant image or
 *  an alpha pixmap, can have mipmaps too: lay its texels out in this way and set mipmaps_count.
 *  @param w            the width in pixels, at most 32767 bytes of pixels: 16383 pixels in
 *                      RGB565, 8191 in XRGB8888.
 *  @param h            the height in pixels.
 *  @param pixmap_data  the pixels, which stay the caller's; or NULL to allocate them,
 *                      uninitialised. With mipmapped, they include every level's.
 *  @param allocator    the allocator for the sr_backbuffer_t.
 *  @param args         the allocator for the pixels and the optional arguments
 *                      (sr_pixmap_create_args_t).
 *  @return the pixmap, or NULL if w or h is 0, w is too wide or an allocation fails, which
 *  leaves nothing allocated.
 */
sr_backbuffer_t* sr_pixmap_create_with_args(uint16_t w, uint16_t h, uint8_t* pixmap_data, sr_allocator_t allocator, sr_pixmap_create_args_t args);

/**
 *  Creates a pixmap: sr_pixmap_create_with_args() with the allocator for its pixels last, then any
 *  optional arguments by name (sr_pixmap_create_args_t). In C++, which needs C++20, they go in the
 *  order they are declared.
 *  @code
 *  sr_backbuffer_t* canvas = sr_pixmap_create(320, 240, NULL, allocator, pixel_allocator);
 *
 *  sr_backbuffer_t* tiles = sr_pixmap_create(256, 256, NULL, allocator, allocator, .mipmapped = true);
 *  draw_tiles(tiles);
 *  sr_pixmap_update_mipmaps(tiles);
 *  @endcode
 */
#define sr_pixmap_create(w, h, pixmap_data, allocator, ...) \
    sr_pixmap_create_with_args(w, h, pixmap_data, allocator, SR_ARGS(sr_pixmap_create_args_t){ .pixel_allocator = __VA_ARGS__ })

/**
 *  Makes a pixmap's mipmaps from its pixels. Each texel is the average of the 2 by 2 texels that it
 *  covers in the level before. A keyed pixmap's texel is the key if at least 3 of those 4 are, and
 *  otherwise the average of the others. An alpha pixmap's colours and alphas are averaged as they
 *  are stored, premultiplied.
 *
 *  Call this function after drawing into a mipmapped pixmap or changing its pixels by other means:
 *  until then, its mipmaps show what they held before. It allocates nothing. It changes the
 *  pixmap's version, so that a banded display draws the image again. It does nothing to a pixmap
 *  without mipmaps.
 *  @param pixmap   the pixmap, whose pixels can be written.
 */
void sr_pixmap_update_mipmaps(sr_backbuffer_t* pixmap);

/**
 *  Returns one level of a pixmap's mipmaps as a pixmap of its own, to draw into or from. It shares
 *  the pixmap's pixels, so it is valid while they are, and it must not be passed to
 *  sr_backbuffer_destroy(). Its scissor is the whole level.
 *
 *  After writing to a level, increment the version of the pixmap itself (sr_backbuffer_t::version)
 *  so that a banded display draws the image again. As with any other image, a level drawn into a
 *  display's backbuffer must stay valid until the frame is presented.
 *  @code
 *  // Tint each level, to see where each is drawn.
 *  for (uint8_t i = 1; i <= tiles->mipmaps_count; ++i)
 *  {
 *      sr_backbuffer_t level = sr_pixmap_mipmap(tiles, i);
 *      sr_clear(&level, tints[i]);
 *  }
 *  ++tiles->version;
 *  @endcode
 *  @param pixmap   the pixmap.
 *  @param level    the level: 0 for the image itself, up to the pixmap's mipmaps_count for the
 *                  smallest.
 *  @return the level.
 */
sr_backbuffer_t sr_pixmap_mipmap(const sr_backbuffer_t* pixmap, uint8_t level);

/**
 *  Gives a backbuffer that you define yourself an identity: a serial number that no other
 *  backbuffer has, and a new version. Without an identity, an image in memory that held another
 *  image can be mistaken for the other one. A banded display then leaves the other image's
 *  pixels on the screen, and nk_backbuffer_changed() reports no change.
 *
 *  Call this function once for each image, after setting its other fields and before drawing
 *  from it. Do not call it every frame, because each call makes a banded display redraw the bands
 *  that show the image. After changing the pixels of the same image, increment its version
 *  instead (sr_backbuffer_t::version). A copy of the struct keeps the identity of the original:
 *  call this function for the copy if its pixels will differ.
 *
 *  Backbuffers from sr_pixmap_create() and sr_bitmap_create(), and textures from
 *  sr_assets_load(), already have an identity. Constant images, such as fonts and icons in
 *  program memory, do not need one. Threads may call this function at the same time for different
 *  backbuffers.
 *  @code
 *  // An alpha pixmap and its texels in one block, which may be where the last icon was.
 *  icon_t* icon = (icon_t*)allocator.allocate(allocator.data, sizeof(icon_t));
 *  fill_texels(icon->texels);
 *  icon->image = (sr_backbuffer_t){ .buffer = (uint8_t*)icon->texels, .width = 32, .height = 32,
 *      .pitch = 32 * sizeof(sr_alpha_texel_t), .scissor_x1 = 31, .scissor_y1 = 31,
 *      .type = sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external };
 *  sr_backbuffer_identify(&icon->image);
 *  @endcode
 *  @param backbuffer   the backbuffer.
 */
void sr_backbuffer_identify(sr_backbuffer_t* backbuffer);

/**
 *  Returns the number of rows drawn at a time: a banded display's band_rows, or the full height
 *  for any other backbuffer. Bands run consecutively from row 0; the last may be shorter. Use
 *  this when splitting work by band, as sr_3d.h's triangle lists do.
 *  @param backbuffer   the backbuffer.
 *  @return the rows in a band.
 */
uint16_t sr_backbuffer_band_rows(const sr_backbuffer_t* backbuffer);

/**
 *  Lets a library batch drawing, as sr_3d.h's sr_3d_draw_mesh() does. The callback is called to
 *  draw before anything else is drawn into the display backbuffer or it is drawn from as an
 *  image, and before the display presents. Resizing the display or destroying the backbuffer
 *  calls it to discard the draw instead. After drawing or discarding, the callback is forgotten;
 *  defer again to schedule more work. sr_display_wait() calls it to prepare work, then keeps it
 *  deferred. The library retains the data it needs and can draw or discard the work sooner by
 *  clearing sr_display_t::deferred and handling it itself.
 *
 *  Apps do not call this function. Their output is unchanged by deferred draws, provided they
 *  write pixels only through draw calls, including sr_draw_callback(), as required for banded
 *  displays.
 *  @param backbuffer   the backbuffer.
 *  @param draw         the library's function.
 *  @return false, deferring nothing, for a backbuffer that isn't a display's or one with another
 *  function deferred: draw at once instead.
 */
bool sr_backbuffer_defer(sr_backbuffer_t* backbuffer, sr_deferred_draw_t draw);

/**
 *  Destroys a backbuffer and its pixels unless they are external.
 *  @param backbuffer   the backbuffer.
 */
void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer);

/**
 *  Resets the scissor to the whole backbuffer.
 *  @param backbuffer   the backbuffer.
 */
void sr_scissor_reset(sr_backbuffer_t* backbuffer);

/**
 *  Sets the scissor rectangle to which every draw call into the backbuffer is clipped. The
 *  rectangle is clamped to the backbuffer. A negative width or height extends in the opposite
 *  direction from x or y, so (x, w) and (x + w, -w) describe the same rectangle. A rectangle with
 *  no area, or wholly outside the backbuffer, produces an empty scissor. Until it is set again,
 *  nothing can be drawn into the backbuffer or drawn from it as an image.
 *  @param backbuffer   the backbuffer.
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 */
void sr_scissor(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h);

/**
 *  Whether the scissor is empty, in which case nothing is drawn. An empty scissor has its right
 *  edge left of its left one, or its bottom above its top, so check for it before clamping
 *  anything to it.
 *  @param backbuffer   the backbuffer.
 *  @return true if the scissor is empty.
 */
static inline bool sr_scissor_is_empty(const sr_backbuffer_t* backbuffer)
{
    return backbuffer->scissor_x0 > backbuffer->scissor_x1 || backbuffer->scissor_y0 > backbuffer->scissor_y1;
}

/**
 *  Tests a rectangle against the scissor once. Pass the returned mask to draw calls whose shapes
 *  are all inside it; they can then skip the checks already done. Passing the mask to a call that
 *  draws outside the rectangle triggers an assertion or, without assertions, writes outside the
 *  scissor.
 *  @code
 *  uint16_t checked = sr_scissor_check_rect(backbuffer, x, y, w, h);
 *  sr_fill_rect(backbuffer, checked, x, y, w, h, face);
 *  sr_draw_rect(backbuffer, checked, x, y, w, h, border);
 *  sr_draw_line(backbuffer, checked, x, y, x + w - 1, y + h - 1, border);
 *  @endcode
 *  @param backbuffer   the backbuffer.
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width, at least 1.
 *  @param h            the rect's height, at least 1.
 *  @return a clip mask with a bit set for each side of the scissor the rect is inside.
 */
uint16_t sr_scissor_check_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h);

/**
 *  Fills the scissor with a colour.
 *  @param backbuffer   the backbuffer.
 *  @param color        the colour.
 */
void sr_clear(sr_backbuffer_t* backbuffer, sr_pixel_t color);

/** @} */

/**
 *  @defgroup sr_drawing 2D drawing
 *  Lines, rects, circles and ellipses, arcs and sectors, triangles, polygons, polylines
 *  and Bezier curves, outlined or filled, and drawing with a function of the caller's.
 *  @{
 */

/**
 *  Draws a pixel.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the pixel's column.
 *  @param y            the pixel's row.
 *  @param color        the colour.
 */
void sr_draw_pixel(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, sr_pixel_t color);

/**
 *  Draws a one-pixel-wide line from (x0, y0) to (x1, y1), including both endpoints. With
 *  SR_DRAW_ANTIALIAS, pixels are blended according to how much of each the line covers. Pixels
 *  beside the line may also be blended; the endpoints are drawn solid.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect()),
 *                      with SR_DRAW_ANTIALIAS to antialias the line.
 *  @param x0           the start's column.
 *  @param y0           the start's row.
 *  @param x1           the end's column.
 *  @param y1           the end's row.
 *  @param color        the colour.
 */
void sr_draw_line(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color);

/**
 *  Draws a horizontal line, from column x0 to column x1, both included, in either order.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x0           the start's column.
 *  @param y0           the row.
 *  @param x1           the end's column.
 *  @param color        the colour.
 */
void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color);

/**
 *  Draws a vertical line, from row y0 to row y1, both included, in either order.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x0           the column.
 *  @param y0           the start's row.
 *  @param y1           the end's row.
 *  @param color        the colour.
 */
void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color);

/**
 *  The last argument of the outline calls, sr_draw_rect(), sr_draw_circle(),
 *  sr_draw_rect_rounded() and sr_draw_arc(), and the optional ones after it, given by name. Those
 *  left out are zero, which means their defaults.
 */
typedef struct
{
    sr_pixel_t color;               ///< The colour: the outline calls' last positional argument.
    int16_t thickness;              ///< The outline's width in pixels, in from the shape's edge.
                                    ///< 1 or less, 0 by default, is one pixel.
} sr_draw_outline_args_t;

/**
 *  Draws a rect's outline on the rect's outermost pixels, args.thickness pixels wide: a
 *  thickness of half the rect's shorter side or more fills it. A rect with a width or height of
 *  0 or less draws nothing.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param args         the colour and the optional arguments (sr_draw_outline_args_t).
 */
void sr_draw_rect_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_draw_outline_args_t args);

/**
 *  Draws a rect's outline: sr_draw_rect_with_args() with the colour last, then any optional
 *  arguments by name (sr_draw_outline_args_t). In C++, which needs C++20, they go in the order
 *  they are declared.
 *  @code
 *  sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, color);
 *  sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, color, .thickness = 3);
 *  @endcode
 */
#define sr_draw_rect(backbuffer, flags, x, y, w, h, ...) \
    sr_draw_rect_with_args(backbuffer, flags, x, y, w, h, SR_ARGS(sr_draw_outline_args_t){ .color = __VA_ARGS__ })

/**
 *  Fills a rect with a colour: columns x to x + w - 1 and rows y to y + h - 1. A rect with a
 *  width or height of 0 or less draws nothing.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param color        the colour.
 */
void sr_fill_rect(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color);

/**
 *  Fills a rect with a gradient between colours at its four corners. Where they aren't opaque,
 *  the gradient is blended over what is there. Gradients and blends are dithered (SR_DITHER);
 *  one opaque colour at all four corners is a plain sr_fill_rect().
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param tl           the top-left colour.
 *  @param tr           the top-right colour.
 *  @param bl           the bottom-left colour.
 *  @param br           the bottom-right colour.
 */
void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br);

/**
 *  Draws the outline of the circle or ellipse that fits the rectangle. The outline is
 *  args.thickness pixels wide; a thickness of half the shorter side or more fills the ellipse.
 *  With SR_DRAW_ANTIALIAS, it covers the band between the ellipse's edge and the ellipse inset by
 *  the outline thickness. Both edges of the band are blended, as in sr_fill_circle(). Without
 *  antialiasing, it covers pixels whose centres lie in that band. If the rectangle is no more than
 *  two pixels across, a one-pixel outline fills it instead.
 *  @code
 *    11 x 7, thickness 2, aliased:   ...#####...
 *                                    .#########.
 *                                    ###.....###
 *                                    ##.......##
 *                                    ###.....###
 *                                    .#########.
 *                                    ...#####...
 *  @endcode
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param args         the colour and the optional arguments (sr_draw_outline_args_t).
 */
void sr_draw_circle_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_draw_outline_args_t args);

/**
 *  Draws the outline of a circle or ellipse: sr_draw_circle_with_args() with the colour last,
 *  then any optional arguments by name (sr_draw_outline_args_t). In C++, which needs C++20, they
 *  go in the order they are declared.
 *  @code
 *  sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, color);
 *  sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, color, .thickness = 3);
 *  @endcode
 */
#define sr_draw_circle(backbuffer, flags, x, y, w, h, ...) \
    sr_draw_circle_with_args(backbuffer, flags, x, y, w, h, SR_ARGS(sr_draw_outline_args_t){ .color = __VA_ARGS__ })

/**
 *  Fills the circle or ellipse that fits the rectangle. With SR_DRAW_ANTIALIAS, its edge touches
 *  the rectangle's outer sides at the pixels' outer edges, not their centres. Each pixel crossed
 *  by the edge is blended according to how much of it lies inside.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param color        the colour.
 */
void sr_fill_circle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color);

/**
 *  Draws a rounded rectangle's outline, args.thickness pixels wide and inset from its outermost
 *  pixels. The radius is limited to half the shorter side. A radius of 0 or less gives square
 *  corners, as in sr_draw_rect(). The inner and outer corners share a centre; when the outline
 *  thickness reaches the radius, the inner corners are square. With SR_DRAW_ANTIALIAS, both edges
 *  of the outline band are blended, following sr_fill_rect_rounded(). Without antialiasing, the
 *  outline covers pixels whose centres lie in the band. A thickness of half the shorter side or
 *  more fills the rectangle.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param radius       the corners' radius, at the outside edge.
 *  @param args         the colour and the optional arguments (sr_draw_outline_args_t).
 */
void sr_draw_rect_rounded_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, sr_draw_outline_args_t args);

/**
 *  Draws a rect's outline with rounded corners: sr_draw_rect_rounded_with_args() with the colour
 *  last, then any optional arguments by name (sr_draw_outline_args_t). In C++, which needs C++20,
 *  they go in the order they are declared.
 *  @code
 *  sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, 8, color);
 *  sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, x, y, w, h, 8, color, .thickness = 3);
 *  @endcode
 */
#define sr_draw_rect_rounded(backbuffer, flags, x, y, w, h, radius, ...) \
    sr_draw_rect_rounded_with_args(backbuffer, flags, x, y, w, h, radius, SR_ARGS(sr_draw_outline_args_t){ .color = __VA_ARGS__ })

/**
 *  Fills a rounded rectangle. The radius is limited to half the shorter side; a radius of 0 or
 *  less gives square corners. With SR_DRAW_ANTIALIAS, each corner follows a quarter-circle whose
 *  radius reaches the pixels' outer edges. Pixels crossed by the curve are blended.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width.
 *  @param h            the rect's height.
 *  @param radius       the corners' radius.
 *  @param color        the colour.
 */
void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, sr_pixel_t color);

/**
 *  Draws the part of a circle's outline between two angles. The circle is 2 * radius + 1 pixels
 *  across; its outline width is args.thickness. Angles are in degrees: 0 points right, and angles
 *  increase clockwise on screen because y points down. The arc runs clockwise from a_min to
 *  a_max, modulo 360, so it can cross 0. Equal angles draw the whole circle. Its ends are cut
 *  along lines from the centre pixel's centre to each angle, as for sr_fill_arc().
 *
 *  Without SR_DRAW_ANTIALIAS, a one-pixel arc covers the same pixels as sr_fill_arc(), so arcs
 *  sharing an angle draw each pixel once. With antialiasing, its sides and ends are blended. A
 *  thicker, non-antialiased arc covers pixels whose centres lie in the band blended by
 *  SR_DRAW_ANTIALIAS. Radii over 16383 are drawn as one-pixel polylines.
 *  @code
 *            270
 *             |
 *     180 ----+---- 0
 *             |
 *             90
 *  @endcode
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param cx           the centre's column.
 *  @param cy           the centre's row.
 *  @param radius       the radius in pixels; 0 or less draws nothing. The circle's box, cx and cy
 *                      plus and minus radius, must fit in int16_t.
 *  @param a_min        the start angle in degrees.
 *  @param a_max        the end angle in degrees.
 *  @param args         the colour and the optional arguments (sr_draw_outline_args_t).
 */
void sr_draw_arc_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_draw_outline_args_t args);

/**
 *  Draws an arc of a circle: sr_draw_arc_with_args() with the colour last, then any optional
 *  arguments by name (sr_draw_outline_args_t). In C++, which needs C++20, they go in the order
 *  they are declared.
 *  @code
 *  sr_draw_arc(backbuffer, SR_CLIP_CHECKED_NONE, cx, cy, 40, SR_INT32_TO_FIXED(0), SR_INT32_TO_FIXED(90), color);
 *  sr_draw_arc(backbuffer, SR_CLIP_CHECKED_NONE, cx, cy, 40, SR_INT32_TO_FIXED(0), SR_INT32_TO_FIXED(90), color, .thickness = 3);
 *  @endcode
 */
#define sr_draw_arc(backbuffer, flags, cx, cy, radius, a_min, a_max, ...) \
    sr_draw_arc_with_args(backbuffer, flags, cx, cy, radius, a_min, a_max, SR_ARGS(sr_draw_outline_args_t){ .color = __VA_ARGS__ })

/**
 *  Draws a sector's outline: the arc from sr_draw_arc(), plus lines from the centre to both arc
 *  ends. SR_DRAW_ANTIALIAS also antialiases these lines. Equal angles draw the whole circle and
 *  one line from the centre to a_min.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param cx           the centre's column.
 *  @param cy           the centre's row.
 *  @param radius       the radius in pixels; 0 or less draws nothing. The circle's box, cx and cy
 *                      plus and minus radius, must fit in int16_t.
 *  @param a_min        the start angle in degrees.
 *  @param a_max        the end angle in degrees.
 *  @param color        the colour.
 */
void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

/**
 *  Fills a sector of a circle, with the angles of sr_draw_arc(): the part of sr_fill_circle()'s
 *  circle, 2 * radius + 1 pixels across, between the angles, with its sides from the centre of
 *  the centre pixel. Equal angles fill the whole circle. Without SR_DRAW_ANTIALIAS, sectors that
 *  share an angle fill each pixel once; with it, every pixel an edge crosses is blended. A
 *  radius over 16383 is filled as a polygon, aliased.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param cx           the centre's column.
 *  @param cy           the centre's row.
 *  @param radius       the radius in pixels; 0 or less draws nothing. The circle's box, cx and cy
 *                      plus and minus radius, must fit in int16_t.
 *  @param a_min        the start angle in degrees.
 *  @param a_max        the end angle in degrees.
 *  @param color        the colour.
 */
void sr_fill_arc(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color);

/**
 *  Draws a triangle's outline, one pixel wide: three lines as sr_draw_line() draws them, so
 *  antialiased with SR_DRAW_ANTIALIAS, the corners solid.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x0           the first corner's column.
 *  @param y0           the first corner's row.
 *  @param x1           the second corner's column.
 *  @param y1           the second corner's row.
 *  @param x2           the third corner's column.
 *  @param y2           the third corner's row.
 *  @param color        the colour.
 */
void sr_draw_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);

/**
 *  Fills a triangle, in either winding. Pixel centres on its left and top edges are inside and
 *  those on its right and bottom edges outside, so triangles that share an edge fill each pixel
 *  once.
 *
 *  With SR_DRAW_ANTIALIAS a corner (x, y) is the top-left corner of pixel (x, y), and each pixel
 *  is blended with the colour by how much of it the triangle covers. A rect's corners cover the
 *  same pixels as without. Triangles that share an edge each blend the pixels along it, so the
 *  background shows faintly through: fill a shape made of them as one polygon.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x0           the first corner's column.
 *  @param y0           the first corner's row.
 *  @param x1           the second corner's column.
 *  @param y1           the second corner's row.
 *  @param x2           the third corner's column.
 *  @param y2           the third corner's row.
 *  @param color        the colour.
 */
void sr_fill_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color);

/**
 *  Draws a cubic Bezier curve from (x0, y0) to (x3, y3), pulled towards (x1, y1) and (x2, y2),
 *  as a polyline of 25 points (sr_draw_polyline()).
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param x0           the start's column.
 *  @param y0           the start's row.
 *  @param x1           the first control point's column.
 *  @param y1           the first control point's row.
 *  @param x2           the second control point's column.
 *  @param y2           the second control point's row.
 *  @param x3           the end's column.
 *  @param y3           the end's row.
 *  @param color        the colour.
 */
void sr_draw_curve(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color);

/**
 *  Draws lines between consecutive points, as sr_draw_line() does. With SR_DRAW_ANTIALIAS, the
 *  shared endpoints are drawn solid.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param coords       the points, as x0, y0, x1, y1 and so on.
 *  @param count        how many values coords has: twice the number of points.
 *  @param color        the colour.
 */
void sr_draw_polyline(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color);

/**
 *  Draws a polygon's outline: sr_draw_polyline() plus a line from the last point back to the
 *  first.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param coords       the points, as x0, y0, x1, y1 and so on.
 *  @param count        how many values coords has: twice the number of points.
 *  @param color        the colour.
 */
void sr_draw_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color);

/**
 *  Fills a polygon, which can be concave or cross itself, by the even-odd rule. Its edges are
 *  filled as sr_fill_triangle() fills them: pixel centres on its left and top edges are inside.
 *  With SR_DRAW_ANTIALIAS they are antialiased as sr_fill_triangle()'s are, exactly except in
 *  the pixels where two edges cross.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param coords       the points, as x0, y0, x1, y1 and so on.
 *  @param count        how many values coords has: twice the number of points. At most
 *                      SR_MAX_POLY_EDGES_PER_ROW edges can cross any row (asserted; without
 *                      asserts, the rest are left out).
 *  @param color        the colour.
 */
void sr_fill_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color);

/** @} */

/**
 *  @defgroup sr_images Images and sprites
 *  Drawing pixmaps and bitmaps scaled, and the frames of a sprite sheet.
 *  @{
 */

/**
 *  Draws the part of an image inside its scissor, scaled to fill a rectangle. By default, scaling
 *  samples the nearest pixel. With SR_DRAW_BILINEAR, a pixmap's four nearest pixels are blended.
 *  Pixels in a keyed pixmap that match its key (sr_backbuffer_type_keyed) are not drawn; during
 *  bilinear scaling they blend with the existing backbuffer colour, smoothing the image's
 *  outline. Blending is dithered when SR_DITHER is enabled.
 *
 *  Alpha-pixmap texels (sr_backbuffer_type_alpha) blend over the backbuffer according to their
 *  alpha (sr_alpha_texel_t); SR_DITHER also dithers the blend weights. With SR_DRAW_BILINEAR, the
 *  colours and alphas of the four nearest texels are blended before the result is composited over
 *  the backbuffer. A bitmap's set bits are drawn in the given colour; its clear bits are skipped.
 *  @param backbuffer   the backbuffer, not the image.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_BILINEAR).
 *  @param x            the rect's left column.
 *  @param y            the rect's top row.
 *  @param w            the rect's width; 0 or less draws nothing.
 *  @param h            the rect's height; 0 or less draws nothing.
 *  @param image        the image: a pixmap or a bitmap. A pixmap must not share pixels with the
 *                      backbuffer.
 *  @param color        the colour of a bitmap's set bits.
 */
void sr_draw_image(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_backbuffer_t* image, sr_pixel_t color);

/**
 *  Describes one frame of a sprite sheet that has a frame table (sr_sprite_sheet_t::frames). It
 *  gives the rectangle of the image that holds the frame's pixels, and the position of that
 *  rectangle in the whole frame.
 *
 *  All the frames of an animation have the same size, so most of them have empty space around their
 *  pixels. With a frame table, the image does not have to store that space, and drawing skips it.
 *  In this diagram, the whole frame is sr_sprite_sheet_t::w by sr_sprite_sheet_t::h pixels:
 *  @code
 *      in the image                 in the whole frame
 *
 *      (x, y)                       +--------------------+
 *         +------+                  |   (offset_x,       |
 *         |      |                  |    offset_y)       |
 *         |      | h                |       +------+     |
 *         |      |                  |       |      |     |
 *         +------+                  |       |      |     |
 *            w                      +-------+------+-----+
 *  @endcode
 *  A sprite's position, size and mirroring always apply to the whole frame. The frames of an
 *  animation therefore stay aligned with each other, however much their rectangles differ. Empty
 *  space in the whole frame uses no memory and takes no time to draw, so the whole frame can be as
 *  large as necessary. For example, the offsets can place a character's feet at the middle of the
 *  bottom edge in every frame.
 */
typedef struct
{
    int16_t x;                      ///< The left column of the rectangle in the image.
    int16_t y;                      ///< The top row of the rectangle in the image.
    int16_t w;                      ///< The width of the rectangle, or 0 if the frame has no pixels. Such a frame draws nothing.
    int16_t h;                      ///< The height of the rectangle.
    int16_t offset_x;               ///< The distance from the left edge of the whole frame to the left edge of the rectangle.
    int16_t offset_y;               ///< The distance from the top edge of the whole frame to the top edge of the rectangle.
} sr_sprite_frame_t;

/**
 *  Describes a sprite sheet: an image that contains the frames of a sprite. sr_draw_sprite() and
 *  the sprites of sr_3d.h draw from sprite sheets. All the frames of a sheet have the same size.
 *
 *  By default, the frames are stored in a grid. They run along each row, then continue on the next
 *  row, starting with frame 0 at (x, y):
 *  @code
 *  (x, y)
 *     +----+ +----+ +----+ +----+    columns = 4
 *     | 0  | | 1  | | 2  | | 3  |    stride_x = w + gap
 *     +----+ +----+ +----+ +----+
 *     +----+ +----+ +----+ +----+    stride_y = h + gap
 *     | 4  | | 5  | | 6  | | 7  |
 *     +----+ +----+ +----+ +----+
 *  @endcode
 *  A single image can be treated as a one-frame sheet, using its scissor rectangle:
 *  { .image = image }. If an image contains several animations, with one animation per row, make
 *  a separate sheet for each and give it the appropriate y coordinate.
 *
 *  A sheet can have a frame table instead of a grid. In that case, frames points to an array of
 *  sr_sprite_frame_t that gives the position of each frame's pixels. The frames can then be
 *  anywhere in the image, in any order, and several frames can use the same pixels. The members x,
 *  y, stride_x, stride_y and columns are ignored. Several sheets can share one table, with each
 *  sheet starting at a different entry:
 *  @code
 *  static const sr_sprite_frame_t hero_frames[] = { { 16, 11, 79, 104, 30, 28 }, { 110, 10, 79, 105, 30, 27 }, ... };
 *  static const sr_sprite_sheet_t idle = { .image = &hero, .w = 138, .h = 132, .count = 10, .frames = hero_frames };
 *  static const sr_sprite_sheet_t walk = { .image = &hero, .w = 138, .h = 132, .count = 11, .frames = hero_frames + 10 };
 *  @endcode
 *  A frame drawn from a table looks the same as it would if the image stored the whole frame. The
 *  table's rectangle can leave out only texels that are never drawn: the key colour of a keyed
 *  pixmap, texels with an alpha of 0, and the clear bits of a bitmap. There are two exceptions:
 *  - When sr_3d.h draws a sprite whose edges are not on whole pixels, some pixels can show the
 *    texel next to the one that they would otherwise show.
 *  - SR_DRAW_BILINEAR does not read texels outside the rectangle. To keep the soft outline of a
 *    whole frame, the rectangle must include a border of empty texels, one texel wide.
 *
 *  Every frame must lie within the image, and every rectangle in a table must lie within the whole
 *  frame (asserted). Sheet metadata is read when drawing. Keep the image's pixels unchanged until
 *  the frame is presented.
 */
typedef struct
{
    const sr_backbuffer_t* image;       ///< The image: a pixmap or a bitmap.
    int16_t x;                          ///< Frame 0's left column in the image.
    int16_t y;                          ///< Frame 0's top row in the image.
    int16_t w;                          ///< A frame's width, or 0 for a single frame that covers the image's scissor rectangle. With a frame table, this is the whole frame's width and must not be 0.
    int16_t h;                          ///< A frame's height.
    int16_t stride_x;                   ///< From one frame's left column to the next one's, or 0 for w.
    int16_t stride_y;                   ///< From one row of frames' top row to the next one's, or 0 for h.
    uint16_t columns;                   ///< How many frames a row has, or 0 for every frame in one row.
    uint16_t count;                     ///< How many frames there are, or 0 for 1.
    const sr_sprite_frame_t* frames;    ///< The frame table, which has count entries, or NULL if the frames are in a grid. The table must stay valid and unchanged for as long as the sheet.
} sr_sprite_sheet_t;

/// Mirrors a sprite left to right.
#define SR_SPRITE_FLIP_X 0x1
/// Mirrors a sprite top to bottom.
#define SR_SPRITE_FLIP_Y 0x2

/**
 *  Gets the size of a sheet's frames, for example to place a sprite or to test whether a point is
 *  inside a sprite. If the sheet has a frame table (sr_sprite_sheet_t::frames), this is the size of
 *  the whole frame, not the size of the rectangle that holds its pixels.
 *  @param sheet    the sprite sheet.
 *  @param[out] w   receives the width of a frame, in pixels.
 *  @param[out] h   receives the height of a frame, in pixels.
 */
void sr_sprite_sheet_frame_size(const sr_sprite_sheet_t* sheet, int16_t* w, int16_t* h);

/**
 *  Returns the rectangle of the image that holds a frame's pixels, and the position of that
 *  rectangle in the whole frame. If the sheet has no frame table (sr_sprite_sheet_t::frames), the
 *  rectangle is the whole frame and both offsets are 0.
 *  @param sheet    the sprite sheet.
 *  @param frame    the index of the frame. It must be less than the sheet's count (asserted).
 *  @return         the frame's rectangle and offsets.
 */
sr_sprite_frame_t sr_sprite_sheet_frame(const sr_sprite_sheet_t* sheet, uint32_t frame);

/**
 *  sr_draw_sprite()'s last argument and the optional ones after it, given by name. Those left out
 *  are zero, which means their defaults.
 */
typedef struct
{
    uint32_t frame;                 ///< The frame: sr_draw_sprite()'s last positional argument.
    int16_t w;                      ///< The width to draw it at, or 0 for the frame's.
    int16_t h;                      ///< The height to draw it at, or 0 for the frame's.
    uint8_t flags;                  ///< SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y, or 0.
    sr_pixel_t color;               ///< The colour of a bitmap's set bits.
} sr_draw_sprite_args_t;

/**
 *  Draws a sprite-sheet frame with its top-left corner at (x, y), as sr_draw_image() would draw
 *  an image cropped to that frame. Keyed pixels and clear bits in bitmaps are skipped; alpha
 *  pixmaps are blended. Scaling samples the nearest pixel, or blends the four nearest with
 *  SR_DRAW_BILINEAR, without reading outside the frame. SR_SPRITE_FLIP_X and
 *  SR_SPRITE_FLIP_Y mirror the frame at no extra cost. The image's scissor is ignored unless the
 *  sheet contains a single frame. If the sheet has a frame table (sr_sprite_sheet_t::frames), the
 *  position and the size are those of the whole frame, and only the pixels in the frame's rectangle
 *  are drawn.
 *  @param backbuffer   the backbuffer, not the sheet's image.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_BILINEAR).
 *  @param x            the left column.
 *  @param y            the top row.
 *  @param sheet        the sprite sheet. Only read by this call: it can change after it. Its
 *                      image, as sr_draw_image()'s, must not share pixels with the backbuffer.
 *  @param args         the frame and the optional arguments (sr_draw_sprite_args_t).
 */
void sr_draw_sprite_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, const sr_sprite_sheet_t* sheet, sr_draw_sprite_args_t args);

/**
 *  Draws a frame of a sprite sheet: sr_draw_sprite_with_args() with the frame last, then any
 *  optional arguments by name (sr_draw_sprite_args_t). In C++, which needs C++20, they go in the
 *  order they are declared.
 *  @code
 *  sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &explosion_sheet, frame);
 *  sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &hero_sheet, frame, .flags = SR_SPRITE_FLIP_X);
 *  sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, x, y, &icon_sheet, 3, .w = 64, .h = 64);
 *  @endcode
 */
#define sr_draw_sprite(backbuffer, checked, x, y, sheet, ...) \
    sr_draw_sprite_with_args(backbuffer, checked, x, y, sheet, SR_ARGS(sr_draw_sprite_args_t){ .frame = __VA_ARGS__ })

/**
 *  Draws text in a font. The pen starts at (x, y), on the baseline of the first line, so the
 *  text's layout box (sr_font_text_size()) has its top-left corner at (x, y - font->baseline).
 *  Each `'\n'` starts a new line font->y_advance below, back at x.
 *  @todo UTF-8: text is Latin-1.
 *  @param backbuffer   the backbuffer.
 *  @param flags        the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                      with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param length       the text's length in bytes.
 *  @param text         the text.
 *  @param x            where the text starts: its layout box's left column.
 *  @param y            the first line's baseline: font->baseline rows below the box's top.
 *  @param w            a width to clip the text to, from the box's left edge; 0 for none.
 *  @param h            a height to clip the text to, from the box's top edge; 0 for none.
 *  @param font         the font.
 *  @param color        the colour of a bitmap font's glyphs.
 *  @ingroup sr_text
 */
void sr_draw_text(sr_backbuffer_t* backbuffer, uint16_t flags, uint32_t length, const char* text, int16_t x, int16_t y, int16_t w, int16_t h, const sr_font_t* const font, sr_pixel_t color);

/** @} */

/**
 *  @addtogroup sr_drawing
 *  @{
 */

/**
 *  A function of the caller's that draws, for sr_draw_callback().
 *  @param backbuffer   where to draw, only inside its scissor: a pixmap, or a band pixmap when a
 *                      banded display's recording is drawn.
 *  @param data         the data sr_draw_callback() was given, or its copy if it was recorded.
 */
typedef void (*sr_draw_callback_t)(sr_backbuffer_t* backbuffer, const void* data);

/**
 *  Draws with a caller-supplied function as a single draw call. Use it for content the library
 *  does not draw, such as sr_3d.h's triangle lists, or to record several operations as one.
 *
 *  For a pixmap, draw is called immediately. A banded display instead records a copy of data.
 *  When the frame is presented, it calls draw with that copy once for each band intersecting
 *  rows y0 through y1. The callback receives the band's pixmap and this call's scissor clipped
 *  to the band. It must draw only within those rows and the scissor, and produce the same pixels
 *  whether drawing all its rows at once or one band at a time. A band is skipped when its
 *  recorded calls match the previous frame's (see sr_display_create()). Change data whenever
 *  the output changes, and zero its padding; otherwise padding differences alone can force a
 *  redraw.
 *  @param backbuffer   the backbuffer.
 *  @param y0           the first row draw can draw in.
 *  @param y1           the last row draw can draw in.
 *  @param draw         the function.
 *  @param data         the data to pass to draw. A recording copies size bytes, but not anything
 *                      data points to; pointed-to data must remain unchanged until presentation.
 *                      The copy is compared with the previous frame's data.
 *  @param size         the data's size in bytes.
 *  @return false if a banded display's backbuffer didn't record the call, because the rows are
 *  outside the scissor or there was no room. draw is then never called.
 */
bool sr_draw_callback(sr_backbuffer_t* backbuffer, int16_t y0, int16_t y1, sr_draw_callback_t draw, const void* data, uint32_t size);

/** @} */

/**
 *  @defgroup sr_interpolation Interpolation
 *  Triangles and polygons whose vertices carry attributes, drawn a span at a time by a
 *  scanline function: the library's gradients, or the caller's own.
 *  @{
 */

/**
 *  Adds each attribute's step to it, for a scanline function moving on to the next pixel.
 *  sr_attributes_step1() to sr_attributes_step8() do the same, faster, for a count known when
 *  compiling.
 *  @param n        how many attributes.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
void sr_attributes_step(uint16_t n, sr_fixed_t* a, const sr_fixed_t* a_step);

/**
 *  sr_attributes_step() for 1 attribute.
 *  @param n        how many attributes, at least 1.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step1(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 1);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 2 attributes.
 *  @param n        how many attributes, at least 2.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step2(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 2);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 3 attributes.
 *  @param n        how many attributes, at least 3.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step3(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 3);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 4 attributes.
 *  @param n        how many attributes, at least 4.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step4(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 4);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 5 attributes.
 *  @param n        how many attributes, at least 5.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step5(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 5);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 6 attributes.
 *  @param n        how many attributes, at least 6.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step6(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 6);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 7 attributes.
 *  @param n        how many attributes, at least 7.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step7(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 7);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  sr_attributes_step() for 8 attributes.
 *  @param n        how many attributes, at least 8.
 *  @param a        the attributes.
 *  @param a_step   their steps.
 */
static inline void sr_attributes_step8(uint32_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n >= 8);
    SR_UNUSED(n);
    assert(a != NULL);
    assert(a_step != NULL);
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a++ += *a_step++;
    *a   += *a_step;
}

/**
 *  A scanline function: draws pixels x to x + width - 1 of row y, from attributes that start at a
 *  and change by a_step from one pixel to the next. sr_interpolate_triangle() and
 *  sr_interpolate_polygon() call it for each row they cover, with only pixels inside the scissor,
 *  so it doesn't clip. Its parameters are 32-bit, unlike the draw calls' coordinates, as it runs
 *  for every row of every triangle.
 *  @param backbuffer   the backbuffer. Find rows with sr_backbuffer_row().
 *  @param x            the first pixel's column.
 *  @param y            the row.
 *  @param width        how many pixels, at least 1.
 *  @param n            how many attributes.
 *  @param a            the attributes at the first pixel.
 *  @param a_step       how much they change from one pixel to the next.
 *  @param data         the data the triangle or polygon was drawn with.
 */
typedef void (*sr_interpolate_scanline_t)(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data);

/**
 *  A scanline function that blends a gradient over the backbuffer, dithered (SR_DITHER). Its
 *  attributes are red, green and blue times alpha, fixed point from 0 to 255, then 1 - alpha from
 *  0 to 256, as sr_pack_pixel_fixed_blend_premult_alpha() takes them.
 *  @param backbuffer   the backbuffer.
 *  @param x            the first pixel's column.
 *  @param y            the row.
 *  @param width        how many pixels, at least 1.
 *  @param n            how many attributes: 4.
 *  @param a            the attributes at the first pixel.
 *  @param a_step       how much they change from one pixel to the next.
 *  @param data         unused.
 */
void sr_interpolate_scanline_RGBA_premult(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data);

/**
 *  A scanline function that draws a gradient, dithered (SR_DITHER). Its attributes are red, green
 *  and blue, fixed point from 0 to 255.
 *  @param backbuffer   the backbuffer.
 *  @param x            the first pixel's column.
 *  @param y            the row.
 *  @param width        how many pixels, at least 1.
 *  @param n            how many attributes: 3.
 *  @param a            the attributes at the first pixel.
 *  @param a_step       how much they change from one pixel to the next.
 *  @param data         unused.
 */
void sr_interpolate_scanline_RGB(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data);

/**
 *  A scanline function that fills with one colour, without attributes.
 *  @param backbuffer   the backbuffer.
 *  @param x            the first pixel's column.
 *  @param y            the row.
 *  @param width        how many pixels, at least 1.
 *  @param n            how many attributes: unused.
 *  @param a            unused.
 *  @param a_step       unused.
 *  @param data         the colour, as data.id.
 */
void sr_interpolate_scanline_color(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data);

/**
 *  Draws a triangle with per-vertex attributes, one row at a time, using a scanline function.
 *  That function calculates each pixel from the interpolated attributes. A vertex contains n
 *  fixed-point values: screen-space x and y (which may be fractional), followed by its attributes.
 *  @code
 *  sr_fixed_t v0[] = { SR_INT32_TO_FIXED(10), SR_INT32_TO_FIXED(10), SR_FIXED_255, 0, 0 };
 *  sr_fixed_t v1[] = { SR_INT32_TO_FIXED(90), SR_INT32_TO_FIXED(20), 0, SR_FIXED_255, 0 };
 *  sr_fixed_t v2[] = { SR_INT32_TO_FIXED(40), SR_INT32_TO_FIXED(80), 0, 0, SR_FIXED_255 };
 *  sr_handle_t none = { 0 };
 *  sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, v0, v1, v2,
 *                          &sr_interpolate_scanline_RGB, none);
 *  @endcode
 *  Pixel centres lie at whole coordinates. Centres on left or flat-top edges are inside; those on
 *  right or bottom edges are outside. Triangles that share an edge therefore draw each pixel
 *  once, regardless of winding. Pixels outside the scissor are skipped. Clipping does not change
 *  which other pixels are drawn or their attributes.
 *  @note A triangle so thin that an attribute's gradient doesn't fit in sr_fixed_t isn't drawn.
 *  It covers next to no pixel centres anyway.
 *  @param backbuffer           the backbuffer.
 *  @param flags                the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                              with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param n                    the vertex size: 2 plus the number of attributes, which is at most
 *                              SR_ATTRIBUTES_MAX_SIZE.
 *  @param v0                   the first vertex.
 *  @param v1                   the second vertex.
 *  @param v2                   the third vertex.
 *  @param interpolate_scanline the scanline function.
 *  @param data                 data for the scanline function.
 */
void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data);

/**
 *  Performs the part of sr_interpolate_triangle() that does not need the backbuffer: sorting the
 *  vertices and calculating attribute gradients. Set up a triangle once if it will be drawn
 *  several times, across several row bands, or before it can be drawn. Draw it with
 *  sr_interpolate_set_up_triangle().
 *  @param[out] triangle    where to store the set-up triangle. It uses as many values as the three
 *                          input vertices: the top vertex, the other two vertices' x and y, then
 *                          the attributes' gradients along x and y.
 *  @param n                the vertex size, as for sr_interpolate_triangle().
 *  @param v0               the first vertex.
 *  @param v1               the second vertex.
 *  @param v2               the third vertex.
 *  @return false if the triangle draws nothing anywhere: it has no area, it lies between two
 *  columns or two rows of pixel centres, or a gradient doesn't fit in sr_fixed_t. triangle is
 *  then undefined.
 */
bool sr_set_up_triangle(sr_fixed_t* triangle, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2);

/**
 *  Draws a triangle set up by sr_set_up_triangle(). Its pixels and attributes are those
 *  sr_interpolate_triangle() draws.
 *  @param backbuffer           the backbuffer.
 *  @param flags                the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                              with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param n                    the vertex size.
 *  @param triangle             the set-up triangle.
 *  @param interpolate_scanline the scanline function.
 *  @param data                 data for the scanline function.
 */
void sr_interpolate_set_up_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t* triangle, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data);

/**
 *  Draws an attributed polygon in one operation, using the same edge rule and clipping as
 *  sr_interpolate_triangle(). The polygon may be concave or self-intersecting; it is filled using
 *  the even-odd rule.
 *
 *  Attributes must lie on a plane and vary linearly with x and y over the polygon, as they do on
 *  a triangle; this is asserted, allowing for rounding. The function derives their gradients from
 *  the first vertex and two other vertices that form a large triangle with it. Attributes on the
 *  remaining vertices are ignored.
 *  @note A sliver of a polygon, or one whose gradients don't fit in sr_fixed_t, isn't drawn.
 *  @param backbuffer           the backbuffer.
 *  @param flags                the clip mask (SR_CLIP_CHECKED_NONE, or see sr_scissor_check_rect())
 *                              with any draw flags (SR_DRAW_ANTIALIAS).
 *  @param n                    the vertex size, as for sr_interpolate_triangle().
 *  @param count                how many vertices. At most SR_MAX_POLY_EDGES_PER_ROW edges can cross
 *                              any row (asserted; without asserts, the rest are left out).
 *  @param vertices             the vertices, in order around the polygon.
 *  @param interpolate_scanline the scanline function.
 *  @param data                 data for the scanline function.
 */
void sr_interpolate_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, uint16_t count, const sr_fixed_t* const* vertices, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data);

/** @} */

/**
 *  @defgroup sr_display Displays
 *  A screen, the backbuffer its frames are drawn into and sending frames to it, whole or a
 *  band of rows at a time.
 *  @{
 */

/**
 *  How a display's screen is turned, for the display's own functions. The library doesn't use it.
 */
typedef enum
{
    sr_display_rotation_0 = 0,      ///< Not turned.
    sr_display_rotation_90 = 90,    ///< Turned 90 degrees.
    sr_display_rotation_180 = 180,  ///< Turned 180 degrees.
    sr_display_rotation_270 = 270   ///< Turned 270 degrees.
} sr_display_rotation_t;

/**
 *  A display's function that frees its own data (sr_display_t::data). sr_display_destroy() calls
 *  it, then frees the backbuffer and band pixmaps itself.
 *  @param display  the display.
 */
typedef void (*sr_display_destroy_t)(sr_display_t* display);

/**
 *  Starts sending a rectangle of pixels to the screen for sr_display_present(): either the whole
 *  frame or one band. It may return before this transfer finishes, but the pixels from its
 *  previous call must have finished sending before it is called again. A banded display reuses
 *  the band pixmap after sending its pixels.
 *  @param display  the display.
 *  @param pixels   the rect's top-left pixel.
 *  @param pitch    how many bytes apart its rows are.
 *  @param x        the screen column its left edge goes to.
 *  @param y        the screen row its top edge goes to.
 *  @param w        its width in pixels.
 *  @param h        its height in pixels.
 */
typedef void (*sr_display_send_t)(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h);

/**
 *  Waits for the last pixel transfer to finish. Use this when the display's send function may
 *  return before the transfer completes.
 *  @param display  the display.
 */
typedef void (*sr_display_wait_t)(sr_display_t* display);

/**
 *  A screen, the backbuffer its frames are drawn into, and the functions that send them to the
 *  screen. Create it with sr_display_create().
 */
struct sr_display_t
{
    sr_handle_t data;               ///< The display's own data, for its functions. Starts cleared.
    sr_backbuffer_t* backbuffer;    ///< Draw each frame into this: a pixmap, or for a banded display a backbuffer that records. The display's.
    sr_display_rotation_t rotation; ///< How the screen is turned, for the display's functions. Starts as sr_display_rotation_0.
    uint16_t band_rows;             ///< 0 for a display whose backbuffer holds the whole frame; for a banded display, how many rows a band has.

    sr_allocator_t allocator;       ///< The allocator for the display and a banded display's recording.
    sr_allocator_t pixel_allocator; ///< The allocator for the backbuffer's pixels or the band pixmaps'.

    sr_display_destroy_t destroy;   ///< Frees the display's own data, or NULL.
    sr_display_send_t send;         ///< Starts sending pixels to the screen.
    sr_display_wait_t wait;         ///< Waits for what send started, or NULL if send returns once its pixels have been sent.

    sr_run_parallel_t run;          ///< The threads that work drawn into the backbuffer can share, such as sr_3d.h's meshes: set it once, as the platform makes the display. NULL, the default, for the calling thread alone.
    uint32_t run_threads;           ///< How many threads run runs jobs on, the calling one included: set it with run. The work is split to suit that many. 0, the default, if the number isn't known, which counts as 2.

    sr_backbuffer_t* bands[2];      ///< Internal: a banded display's band pixmaps, drawn into in turn.
    uint8_t next_band;              ///< Internal: the band pixmap the next band is drawn into.
    uint32_t pixel_capacity;        ///< Internal: how many bytes of pixels the backbuffer, or each band pixmap, has room for.
    bool redraw;                    ///< Internal: whether a banded display's next frame draws and sends every band, changed or not.
    sr_recorder_t* recorder;        ///< Internal: a banded display's recording, which its backbuffer records into. NULL otherwise.
    sr_deferred_draw_t deferred;    ///< Internal: what a library deferred into the backbuffer (sr_backbuffer_defer()), or NULL.
    uint32_t presents;              ///< Internal: how many frames a banded display has presented, each discarding its recording, so that a library that recorded calls knows their data is done with even where their bands were skipped.
    uint32_t serial;                ///< Internal: a number no other display has, never 0, so that a library that remembers a display can tell it from one created later at its address.
    int16_t changed_first_row;      ///< Internal: while a banded display presents, the first row of the bands that it draws, so that a library can get ready to draw in them, and no others, once.
    int16_t changed_last_row;       ///< Internal: the last row of those bands.
    sr_draw_callback_t tentative_draw; ///< Internal: the function that a library's tentative calls are recorded with (sr_draw_callback()), which is how the display recognises them: those recorded before the library knows which bands they draw in. NULL if this frame has none.
    bool (*tentative_draws_in_band)(const sr_backbuffer_t* band, const void* data); ///< Internal: tells whether such a callback, given its data, draws anything within the scissor of a band pixmap. A banded display calls it just before it draws a band, and leaves out the callbacks that don't.
    uint32_t all_changed_frames;    ///< Internal: how many frames in a row every band that such callbacks were recorded in has changed, so that the library needn't work out which bands change while they all do.
};

/**
 *  Whether a backbuffer records what is drawn into it instead of holding pixels, as a banded
 *  display's does (see sr_display_create()).
 *  @param backbuffer   the backbuffer.
 *  @return true if it records.
 */
static inline bool sr_backbuffer_is_recording(const sr_backbuffer_t* backbuffer)
{
    return backbuffer->display != NULL && backbuffer->display->recorder != NULL;
}

/**
 *  Creates a display with a backbuffer for drawing frames and functions for sending them to the
 *  screen through sr_display_present(). data starts cleared and rotation starts at 0; the caller
 *  can set both.
 *
 *  If the whole frame fits in memory, the backbuffer is a pixmap (band_rows is 0). Frames are
 *  drawn into it and sent as a whole.
 *
 *  A banded display is for a screen that keeps the frame in its own memory when the full frame
 *  does not fit in the backbuffer. Like LVGL's partial rendering, it draws and sends one band of
 *  band_rows rows at a time. Its backbuffer stores no pixels: draw calls are recorded with their
 *  scissors and assigned to the bands they can affect. sr_display_present() draws each band's
 *  calls into one of two band pixmaps, clipped to that band, then sends it while drawing the next
 *  band into the other pixmap. The resulting pixels match those from drawing into a full-frame
 *  pixmap. If a band's calls and arguments match the previous frame, it is neither drawn nor sent
 *  because the screen already shows it. A static interface therefore costs only the recording.
 *  @code
 *  draw:   band 0 into A | band 1 into B | band 2 into A | ...
 *  send:                 | A (band 0)    | B (band 1)    | A (band 2) ...
 *  @endcode
 *  @note A banded display records each call's arguments, but not the data they point to. For
 *  images, it records the scissor, chroma key and version, but not the pixels. It also does not
 *  copy fonts, data referenced by sr_draw_callback(), or data passed to a scanline function.
 *  Keep these resources unchanged until the frame is presented. The display detects changed
 *  bands by comparing recorded calls. When referenced content changes, increment an image's
 *  version or call sr_display_invalidate() to redraw every band. The backbuffer cannot be read
 *  back, and band pixmaps do not retain pixels between frames, so draw every screen pixel each
 *  frame.
 *  @param width            the screen width in pixels, at most sr_pixmap_create()'s limit.
 *  @param height           the screen's height in pixels.
 *  @param band_rows        0 or height or more for a full-frame backbuffer; otherwise, the
 *                          number of rows in each band.
 *  @param pixel_allocator  the allocator for the backbuffer pixels or band pixmaps. Use memory
 *                          the screen can be sent from, such as DMA-capable RAM.
 *  @param destroy          frees the display's own data, for sr_display_destroy(); or NULL.
 *  @param send             starts sending pixels to the screen.
 *  @param wait             waits for what send started; NULL if send returns once its pixels have
 *                          been sent.
 *  @param allocator        the allocator for the display and a banded display's recording.
 *  @return the display, or NULL if width is too wide or an allocation fails, which leaves
 *  nothing allocated.
 */
sr_display_t* sr_display_create(uint16_t width, uint16_t height, uint16_t band_rows, sr_allocator_t pixel_allocator, sr_display_destroy_t destroy, sr_display_send_t send, sr_display_wait_t wait, sr_allocator_t allocator);

/**
 *  Changes a display's frame size between frames, as when a desktop window is resized. It waits
 *  for any transfer to finish, then resizes the backbuffer and, for a banded display, its band
 *  pixmaps and recording. display->backbuffer remains the same object, but its pixels become
 *  undefined. The recording and any deferred work are discarded, and the scissor is reset to the
 *  whole frame. A banded display remains banded at every size.
 *
 *  Buffers only grow, to the larger of the new size required or twice their previous capacity.
 *  They retain their memory when the display shrinks, so resizing a window allocates occasionally
 *  rather than at every step.
 *  @param display  the display.
 *  @param width    the new width in pixels, at most sr_pixmap_create()'s.
 *  @param height   the new height in pixels.
 *  @return true if the display has the new size, or false if width is too wide or an allocation
 *  failed, which leaves it as it was.
 */
bool sr_display_resize(sr_display_t* display, uint16_t width, uint16_t height);

/**
 *  Destroys a display: waits for what it is sending, frees its own data with its destroy function,
 *  then frees its backbuffer and band pixmaps.
 *  @param display  the display.
 */
void sr_display_destroy(sr_display_t* display);

/**
 *  Sends the frame in a display's backbuffer to the screen, after the previous frame has finished
 *  sending. If the display has a wait function, this call may return while the frame is still
 *  being sent. You can then overlap the transfer with work that does not draw, such as preparing
 *  meshes for the next frame. Call sr_display_wait() before drawing into the backbuffer again.
 *  Work deferred by a library, such as sr_3d.h's mesh draws, is performed first
 *  (sr_backbuffer_defer()).
 *
 *  A banded display draws its recording from the top, one band at a time. It sends each band while
 *  drawing the next, then discards the recording. Bands unchanged from the previous frame are
 *  skipped. The first frame, and the first frame after sr_display_resize() or
 *  sr_display_invalidate(), draw and send every band. This call may return while the last band is
 *  still being sent.
 *  @param display  the display.
 */
void sr_display_present(sr_display_t* display);

/**
 *  Makes the next sr_display_present() draw and send every band, even if unchanged. Use this if
 *  the screen has lost its contents, for example after sleeping or changing rotation. A display
 *  with a full-frame backbuffer already sends the whole frame every time.
 *  @param display  the display.
 */
void sr_display_invalidate(sr_display_t* display);

/**
 *  Waits until the last presented frame has finished sending, so the backbuffer can be drawn into
 *  again. It returns immediately if the display has no wait function, is not sending a frame, or
 *  is banded; a banded display's backbuffer records calls and is always available for drawing.
 *  Before waiting, it performs any deferred work that writes no pixels, such as preparing
 *  sr_3d.h's meshes, so that work overlaps the previous frame's transfer.
 *  @param display  the display.
 */
void sr_display_wait(sr_display_t* display);

/** @} */

/// @cond SR_INTERNAL
// What sr_3d.h shares with this library's implementation. It is not part of the API: apps don't call it,
// the documentation leaves it out, and any release can change it. It is declared here, rather than in
// sr_3d.h too, so that the compiler checks both sides against one declaration.

// Finds which pixels of a scaled sprite to draw when its sheet has a frame table. See its definition.
bool sr_internal_sprite_cut(sr_fixed_t edges[2], sr_fixed_t texels[2], int32_t size, int32_t first, int32_t count);
/// @endcond

#ifdef  __cplusplus
}
#endif

#endif // SR_BACKBUFFER_H_

// Compiled once in the file that defines SR_BACKBUFFER_IMPLEMENTATION, however many of its
// includes reach this header (through a font or sr_3d.h, say).
#if defined(SR_BACKBUFFER_IMPLEMENTATION) && !defined(SR_BACKBUFFER_IMPLEMENTED_)
#define SR_BACKBUFFER_IMPLEMENTED_

// The implementation may come after the including file's own code: its parameters and locals can
// then share names with that file's globals (display, font, camera), which cl warns of (C4459).
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4459)
#endif

#include <string.h>

// What the scissor rect test returns for a rect wholly outside the scissor. It is apart from the
// SR_CLIP_CHECKED_* bits, so that a rect that overhangs all four sides (SR_CLIP_CHECKED_ALL) is
// not mistaken for a rejected one. It is one of the top four bits, which callers never pass
// (see SR_DRAW_ANTIALIAS).
#define SR_CLIP_REJECTED 0x8000

// The last row a backbuffer's buffer holds: its last row, or a band pixmap's band's.
static inline int16_t sr_backbuffer_band_last_row(const sr_backbuffer_t* backbuffer)
{
    int32_t y1 = backbuffer->band_row_count == 0 ? backbuffer->height - 1 : backbuffer->band_first_row + backbuffer->band_row_count - 1;
    if (y1 >= backbuffer->height) { y1 = backbuffer->height - 1; }
    return (int16_t)y1;
}

typedef struct
{
    sr_backbuffer_t* image;
    sr_pixel_t color;
    int32_t src_x0, src_y0;             // The part of the image drawn, which samples stay inside.
    int32_t src_x1, src_y1;             // Inclusive.
    // SR_DRAW_BILINEAR's dither offsets (sr_bilinear_dither_build), set up once a draw: by screen
    // row mod 4, for a row whose first pixel's address in pixels is a multiple of 4. Row 0 alone
    // without dithering, where all four are the same.
    uint32_t bilinear_dither[4][4];
} sr_image_interpolation_info_t;

void sr_attributes_step(uint16_t n, sr_fixed_t* a, const sr_fixed_t* a_step)
{
    assert(n > 0);
    assert(a != NULL);
    assert(a_step != NULL);
    for (uint32_t i = 0; i < n; ++i)
    {
        a[i] += a_step[i];
    }
}

static inline void sr_floor_div_mod(int32_t numerator, int32_t denominator, int32_t* floor, int32_t* mod)
{
    assert(denominator > 0);
    if (numerator >= 0)
    {
        *floor = numerator / denominator;
        *mod = numerator % denominator;
    }
    else
    {
        // Numerator is negative, adjust for floor division
        numerator = -numerator;

        *floor = -(numerator / denominator);
        *mod = numerator % denominator;

        if (*mod != 0)
        {
            --(*floor);
            *mod = denominator - *mod;
        }
    }
}

// As sr_floor_div_mod, for a numerator that needs more than 32 bits (the results still fit).
static inline void sr_floor_div_mod64(int64_t numerator, int32_t denominator, int32_t* floor, int32_t* mod)
{
    assert(denominator > 0);
    int64_t f = numerator / denominator;
    int64_t m = numerator % denominator;
    if (m < 0)
    {
        --f;
        m += denominator;
    }
    *floor = (int32_t)f;
    *mod = (int32_t)m;
}

// Adds two interpolants modulo 2^32. An edge of a clipped triangle can start far outside
// the scissor, where the running sums may pass through values that don't fit (signed
// overflow is undefined); they are back in range by the pixels that get drawn.
#define SR_FIXED_ADD_WRAP(a, b) ((sr_fixed_t)((uint32_t)(a) + (uint32_t)(b)))

// Edges are walked on a grid of 1 / (1 << SR_SUBPIXEL_BITS) pixels.
#define SR_SUBPIXEL_BITS 4

// The high 64 bits of a 64 x 64-bit product, from four 32 x 32-bit products (a pair of
// multiply instructions each on a 32-bit core).
static inline uint64_t sr_mul_hi_u64(uint64_t a, uint64_t b)
{
    uint64_t a_lo = (uint32_t)a;
    uint64_t a_hi = a >> 32;
    uint64_t b_lo = (uint32_t)b;
    uint64_t b_hi = b >> 32;
    uint64_t lo_lo = a_lo * b_lo;
    uint64_t hi_lo = a_hi * b_lo;
    uint64_t lo_hi = a_lo * b_hi;
    uint64_t hi_hi = a_hi * b_hi;
    uint64_t cross = (lo_lo >> 32) + (uint32_t)hi_lo + lo_hi;
    return hi_hi + (hi_lo >> 32) + (cross >> 32);
}

// A divisor prepared for dividing many numerators by it: a 64-bit division is a library
// call on a 32-bit core (several hundred cycles on the ESP32), multiplies are not.
typedef struct
{
    uint64_t magnitude;     ///< |divisor|.
    uint64_t reciprocal;    ///< floor((2^64 - 1) / magnitude).
    bool negative;          ///< The divisor is negative.
} sr_divisor_t;

static inline void sr_divisor_initialize(sr_divisor_t* divisor, int64_t d)
{
    assert(d != 0);
    divisor->negative = d < 0;
    divisor->magnitude = d < 0 ? (uint64_t)0 - (uint64_t)d : (uint64_t)d;
    divisor->reciprocal = UINT64_MAX / divisor->magnitude;
}

// numerator / divisor, truncated towards zero as C's / does, exactly. The quotient's magnitude
// must be under 2^31. The reciprocal makes the quotient at most 2 short, which the remainder
// puts right.
static inline int32_t sr_divide(int64_t numerator, const sr_divisor_t* divisor)
{
    bool negative = (numerator < 0) != divisor->negative;
    uint64_t n = numerator < 0 ? (uint64_t)0 - (uint64_t)numerator : (uint64_t)numerator;
    uint64_t q = sr_mul_hi_u64(n, divisor->reciprocal);
    uint64_t r = n - q * divisor->magnitude;
    while (r >= divisor->magnitude)
    {
        ++q;
        r -= divisor->magnitude;
    }
    assert(q <= INT32_MAX);
    return negative ? -(int32_t)q : (int32_t)q;
}

// A divisor from 1 to 2^32 - 1 as a 32-bit reciprocal, for sr_reciprocal_divide: the
// divisor shifted up until its top bit is set (d, from 2^31 to 2^32 - 1) and 2^63 / d
// rounded up, which is under 2^32 unless d is 2^31 (a power of two, divided by shifting).
typedef struct
{
    uint64_t magnitude;     ///< |divisor|.
    uint32_t reciprocal;    ///< 2^63 / (magnitude << shift), rounded up; 0 for a power of two.
    uint8_t shift;          ///< The shift that sets magnitude's top bit (as a 32-bit value).
    bool negative;          ///< The divisor is negative.
} sr_reciprocal_t;

static inline void sr_reciprocal_initialize(sr_reciprocal_t* reciprocal, int64_t d)
{
    assert(d != 0);
    reciprocal->negative = d < 0;
    reciprocal->magnitude = d < 0 ? (uint64_t)0 - (uint64_t)d : (uint64_t)d;
    assert(reciprocal->magnitude <= UINT32_MAX);
    const uint32_t m = (uint32_t)reciprocal->magnitude;
    reciprocal->shift = (uint8_t)SR_CLZ32(m);   // one instruction (NSAU on the Xtensa)
    const uint32_t normalised = m << reciprocal->shift;
    reciprocal->reciprocal = normalised == 0x80000000u ? 0 : (uint32_t)(((uint64_t)INT64_MAX) / normalised + 1);
}

// numerator / divisor, truncated towards zero, into *quotient, or false if it doesn't fit in
// an int32_t. Two 32 x 32-bit products, where a 64-bit division takes several times as long:
// the numerator's magnitude, shifted up as the divisor was (it fits in 63 bits whenever the
// quotient fits in 31), times the reciprocal, shifted down by 63. With the reciprocal rounded
// up that is never below the exact quotient's magnitude and at most 1 above it. It is exact
// whenever the division is (as for a gradient of a whole number of units per pixel). For
// quotients the size of gradients the 1 above is rare: the drawn pixels are those of exact
// division in every scene.
static inline bool sr_reciprocal_divide(int64_t numerator, const sr_reciprocal_t* reciprocal, int32_t* quotient)
{
    const bool negative = (numerator < 0) != reciprocal->negative;
    const uint64_t n = numerator < 0 ? (uint64_t)0 - (uint64_t)numerator : (uint64_t)numerator;
    if (n >= (reciprocal->magnitude << 31)) { return false; }
    // n << shift, in 32-bit halves: shift is under 32, which the compiler can't tell.
    const uint32_t shift = reciprocal->shift;
    const uint32_t hi = ((uint32_t)(n >> 32) << shift) | (((uint32_t)n >> 1) >> (31 - shift));
    const uint32_t lo = (uint32_t)n << shift;
    uint32_t q;
    if (reciprocal->reciprocal != 0)
    {
        const uint64_t product = (uint64_t)hi * reciprocal->reciprocal + (((uint64_t)lo * reciprocal->reciprocal) >> 32);
        q = (uint32_t)(product >> 31);
    }
    else
    {
        // A power of two: hi:lo >> 31.
        q = (hi << 1) | (lo >> 31);
    }
    *quotient = negative ? (int32_t)(0u - q) : (int32_t)q;
    return true;
}

typedef struct
{
    sr_fixed_t da_dx[SR_ATTRIBUTES_MAX_SIZE];   ///< da / dx;
    sr_fixed_t da_dy[SR_ATTRIBUTES_MAX_SIZE];   ///< da / dy;
} sr_gradients_t;

// Returns the triangle's handedness: 1 or -1, or 0 if it is degenerate.
static SR_HOT int16_t sr_gradients_initialize(sr_gradients_t* gradients, uint16_t n, const sr_fixed_t *top, const sr_fixed_t *middle, const sr_fixed_t *bottom)
{
    assert(gradients != NULL);
    assert(n >= 2);
    assert(top != NULL);
    assert(middle != NULL);
    assert(bottom != NULL);

    // Use the vertex positions snapped (down) to the subpixel grid the edges are walked
    // on (see sr_dda_initialize). Otherwise the plane the attributes are interpolated
    // on isn't the plane of the triangle that gets drawn, and on a thin triangle, where
    // the gradients are steep, the difference puts the drawn pixels far outside the
    // range of the vertex attributes.
    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    sr_fixed_t x0_x2 = (top[0] & snap) - (bottom[0] & snap);
    sr_fixed_t y0_y2 = (top[1] & snap) - (bottom[1] & snap);
    sr_fixed_t x1_x2 = (middle[0] & snap) - (bottom[0] & snap);
    sr_fixed_t y1_y2 = (middle[1] & snap) - (bottom[1] & snap);

    // Cross products are kept in 64 bits at full precision (twice SR_FIXED_SHIFT
    // fraction bits): cut down to sr_fixed_t they overflow for large triangles (e.g. a
    // 320x480 triangle's area, or an attribute delta of 1024 over 128 pixels). Dividing
    // such a numerator by the area, which has SR_FIXED_SHIFT fraction bits, yields the
    // gradient directly.
    int64_t area = ((int64_t)x1_x2 * y0_y2 - (int64_t)x0_x2 * y1_y2) >> SR_FIXED_SHIFT;

    const sr_fixed_t epsilon = SR_FLOAT_TO_FIXED(1.0f / 256.0f);
    if (-epsilon < area && area < epsilon)
    {
        return 0;
    }

    n -= 2;
    if (n > 0)
    {
        top += 2;
        middle += 2;
        bottom += 2;

        assert(n <= SR_ATTRIBUTES_MAX_SIZE);
        sr_fixed_t* da_dx = gradients->da_dx;
        sr_fixed_t* da_dy = gradients->da_dy;

        // Each gradient is a numerator divided by the area (or minus the area). For an area
        // under 2^32 (in sr_fixed_t: about 2^20 square pixels, a quarter of a 1024x1024
        // screen) with its 32-bit reciprocal: exact, or 1/4096 above the exact gradient.
        const uint64_t area_magnitude = area < 0 ? (uint64_t)0 - (uint64_t)area : (uint64_t)area;
        if (area_magnitude <= UINT32_MAX)
        {
            sr_reciprocal_t dx;
            sr_reciprocal_initialize(&dx, area);
            sr_reciprocal_t dy = dx;
            dy.negative = !dx.negative;
            while (n--)
            {
                const sr_fixed_t a2 = bottom[0];
                const sr_fixed_t a0_a2 = *top++ - a2;
                const sr_fixed_t a1_a2 = *middle++ - a2;
                ++bottom;
                int32_t a_dx;
                int32_t a_dy;
                // A triangle so thin that a gradient doesn't fit can't be interpolated. It
                // covers next to no pixel centres, so drop it as degenerate rather than
                // draw those few pixels with meaningless attributes.
                if (!sr_reciprocal_divide((int64_t)a1_a2 * y0_y2 - (int64_t)a0_a2 * y1_y2, &dx, &a_dx) ||
                    !sr_reciprocal_divide((int64_t)a1_a2 * x0_x2 - (int64_t)a0_a2 * x1_x2, &dy, &a_dy))
                {
                    return 0;
                }
                *da_dx++ = a_dx;
                *da_dy++ = a_dy;
            }
            return area > 0 ? 1 : -1;
        }

        // A bigger area (a huge triangle, most of it off screen) by exact 64-bit division.
        // Its gradients always fit: a numerator is the difference of two products of 32-bit
        // values, under 2^63, and the area is at least 2^32.
        sr_divisor_t dx;
        sr_divisor_t dy;
        sr_divisor_initialize(&dx, area);
        dy = dx;
        dy.negative = !dx.negative;
        while (n--)
        {
            sr_fixed_t a0 = *top++;
            sr_fixed_t a1 = *middle++;
            sr_fixed_t a2 = *bottom++;
            sr_fixed_t a0_a2 = a0 - a2;
            sr_fixed_t a1_a2 = a1 - a2;
            *da_dx++ = sr_divide((int64_t)a1_a2 * y0_y2 - (int64_t)a0_a2 * y1_y2, &dx);
            *da_dy++ = sr_divide((int64_t)a1_a2 * x0_x2 - (int64_t)a0_a2 * x1_x2, &dy);
        }
    }

    // Only the sign (triangle handedness) and zero (degenerate) are needed.
    return area > 0 ? 1 : -1;
}

typedef int32_t sr_fixed_28_4_t;

// The x of an edge, a scanline at a time. The edge covers the scanlines y with
// ceil(y_top) <= y < ceil(y_bottom), and on each one x is ceil() of the edge's exact x
// there (on the subpixel grid). See sr_dda_initialize for the fill rule that gives.
typedef struct
{
    int32_t x;              ///< The x coordinate (can be far outside the backbuffer).
    int32_t x_step;         ///< The x coordinate step.
    int32_t numerator;      ///< The DDA numerator.
    int32_t denominator;    ///< The DDA denominator.
    int32_t error_term;     ///< The DDA error term.
    int32_t y;              ///< The first scanline (can be far outside the backbuffer).
    int32_t y_end;          ///< One past the last scanline.
} sr_dda_t;

// The first scanline at or below a y coordinate snapped to the subpixel grid: an edge
// from top to bottom covers the scanlines [sr_dda_row(top), sr_dda_row(bottom)).
static SR_ALWAYS_INLINE int32_t sr_dda_row(sr_fixed_t y)
{
    sr_fixed_28_4_t y_snapped = y >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS);
    return (y_snapped + (1 << SR_SUBPIXEL_BITS) - 1) >> SR_SUBPIXEL_BITS;
}

// Sets the DDA up at the edge's first scanline and returns the number of scanlines it
// spans. If that is 0 the DDA is left untouched.
//
// The edge covers the scanlines y with ceil(y_top) <= y < ceil(y_bottom), and on each
// one its x is ceil() of the edge's exact x there (on the subpixel grid), so a span
// [x_left, x_right) holds the pixel centres with x_left_exact <= x < x_right_exact.
// That is the top-left fill rule: a pixel centre exactly on a shared edge belongs to
// the triangle on its right (or below it, for a horizontal edge), and the edge is
// walked identically by both triangles whatever their vertex order. So the triangles
// of a mesh cover each pixel exactly once.
static SR_HOT int32_t sr_dda_initialize(sr_dda_t* e, const sr_fixed_t* top, const sr_fixed_t* bottom)
{
    assert(e != NULL);
    assert(top != NULL);
    assert(bottom != NULL);

    sr_fixed_28_4_t y0 = top[1] >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS);
    sr_fixed_28_4_t y1 = bottom[1] >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS);

    int32_t y = sr_dda_row(top[1]);
    int32_t y_end = sr_dda_row(bottom[1]);
    assert(y_end >= y);
    int32_t height = y_end - y;

    if (height == 0)
    {
        return 0;
    }

    sr_fixed_28_4_t x0 = top[0] >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS);
    sr_fixed_28_4_t x1 = bottom[0] >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS);

    sr_fixed_28_4_t dN = y1 - y0;
    sr_fixed_28_4_t dM = x1 - x0;
    // Multiply rather than shift: dM is negative for left-leaning edges, and left
    // shifting a negative value is undefined (the compiler emits a shift either way).
    int32_t dN_ = (int32_t)dN * 16;
    int32_t dM_ = (int32_t)dM * 16;
    // The products need 64 bits once a vertex is far outside the backbuffer (a clipped
    // triangle is not cut down to the scissor before it gets here); the quotient fits.
    int64_t initial_numerator = (int64_t)dM_ * y - (int64_t)dM * y0 + (int64_t)dN * x0 - 1 + dN_;

    if (initial_numerator == (int32_t)initial_numerator)
    {
        sr_floor_div_mod((int32_t)initial_numerator, dN_, &e->x, &e->error_term);
    }
    else
    {
        sr_floor_div_mod64(initial_numerator, dN_, &e->x, &e->error_term);
    }
    sr_floor_div_mod(dM_, dN_, &e->x_step, &e->numerator);

    e->denominator = dN_;
    e->y = y;
    e->y_end = y_end;

    return height;
}

static inline void sr_dda_step(sr_dda_t* e)
{
    assert(e != NULL);

    e->x += e->x_step;
    e->error_term += e->numerator;
    if (e->error_term >= e->denominator)
    {
        ++e->x;
        e->error_term -= e->denominator;
    }
}

// Advances a DDA by a number of scanlines in one go, leaving it exactly as that many
// calls to sr_dda_step would (apart from y, which isn't stepped). Returns the number of
// carries into x on the way.
static SR_HOT int32_t sr_dda_skip(sr_dda_t* e, int32_t rows)
{
    assert(e != NULL);
    assert(rows > 0);

    // Each step adds numerator (< denominator) to the error term and carries into x
    // when it reaches denominator, so the number of carries is a single division (a
    // 64-bit one, a library call on the ESP32, only for an edge far outside the scissor).
    int64_t error = (int64_t)e->error_term + (int64_t)rows * e->numerator;
    int32_t carries;
    if (error == (int32_t)error)
    {
        sr_floor_div_mod((int32_t)error, e->denominator, &carries, &e->error_term);
    }
    else
    {
        sr_floor_div_mod64(error, e->denominator, &carries, &e->error_term);
    }
    e->x = (int32_t)(e->x + (int64_t)rows * e->x_step + carries);
    return carries;
}

// One table of dither offsets serves every channel: red's, blue's the same and green's shifted
// down. A pixel format that dithers with blue a size other than red's, or green narrower, fails
// to compile here.
typedef char sr_dither_channels_check[!SR_DITHERING || (sr_pixel_size_b == sr_pixel_size_r && sr_pixel_size_g >= sr_pixel_size_r) ? 1 : -1];

// The dither offsets are a 4x4 Bayer matrix's thresholds b, each as (2b + 1) / 32 of a step of
// the channel, so that they average half a step (truncation's bias) and stay under one. Green
// takes them shifted down by SR_DITHER_GREEN_SHIFT, to 32nds of its own steps. Row y & 3 is for
// screen rows y and holds its four offsets twice, so that row + (x & 3) holds those of a span's
// pixels from column x on.
#define SR_DITHER_OFFSET(b) ((sr_fixed_t)(2 * (b) + 1) << (SR_FIXED_SHIFT + 8 - sr_pixel_size_r - 5))
#define SR_DITHER_ROW(b0, b1, b2, b3) \
    { SR_DITHER_OFFSET(b0), SR_DITHER_OFFSET(b1), SR_DITHER_OFFSET(b2), SR_DITHER_OFFSET(b3), \
      SR_DITHER_OFFSET(b0), SR_DITHER_OFFSET(b1), SR_DITHER_OFFSET(b2), SR_DITHER_OFFSET(b3) }
const sr_fixed_t sr_dither_offsets[4][8] = {
    SR_DITHER_ROW(0, 8, 2, 10),
    SR_DITHER_ROW(12, 4, 14, 6),
    SR_DITHER_ROW(3, 11, 1, 9),
    SR_DITHER_ROW(15, 7, 13, 5)
};
#undef SR_DITHER_ROW
#undef SR_DITHER_OFFSET

// The most a colour channel (sr_fixed_t, 0 to 255) can be for its value, dithered, to need no
// clamping: 256 less a step of red or blue. Clamping a channel to it loses nothing: from
// there up, any offset takes it to the top value.
#define SR_DITHER_COLOR_MAX SR_INT32_TO_FIXED(256 - (1 << (8 - sr_pixel_size_r)))

// Whether a channel that starts at start and steps by step stays within 0 to
// SR_DITHER_COLOR_MAX over count pixels: being linear, it does if it is at both ends.
static inline bool sr_dither_span_within(sr_fixed_t start, sr_fixed_t step, int32_t count)
{
    const int64_t end = (int64_t)start + (int64_t)(count - 1) * step;
    return start >= 0 && start <= SR_DITHER_COLOR_MAX && end >= 0 && end <= SR_DITHER_COLOR_MAX;
}

// The most a colour channel can be, undithered, to need no clamping: anything under 256
// truncates to a value of the channel.
#define SR_SPAN_COLOR_MAX ((uint32_t)SR_INT32_TO_FIXED(256) - 1u)

// The fewest pixels an undithered span checks for needing no clamping: a shorter one costs
// more to check than the clamps it would save.
#define SR_SPAN_CHECKED 8

// Whether a channel that starts at start and steps by step stays within 0 to
// SR_SPAN_COLOR_MAX over count pixels: being linear, it does if it is at both ends. Cheaper
// than sr_dither_span_within: with a step under 2^20 and fewer than 2^11 pixels the end fits
// in 32 bits (anything else just takes the clamped path), and an unsigned compare tests both
// bounds at once. The dithered spans keep the 64-bit check, which was faster there.
static inline bool sr_span_within(sr_fixed_t start, sr_fixed_t step, int32_t count)
{
    if ((uint32_t)step + (1u << 20) >= (2u << 20) || count > (1 << 11))
    {
        return false;
    }
    const uint32_t end = (uint32_t)start + (uint32_t)(count - 1) * (uint32_t)step;
    return (uint32_t)start <= SR_SPAN_COLOR_MAX && end <= SR_SPAN_COLOR_MAX;
}

// Whether a channel that starts at start and steps by step (wrapping, as the scanline steps
// it) stays at 0 or more over count pixels. It does if both ends are within 0 to INT32_MAX,
// worked out without wrapping: then nothing in between wraps either.
static inline bool sr_dither_span_nonnegative(sr_fixed_t start, sr_fixed_t step, int32_t count)
{
    const int64_t end = (int64_t)start + (int64_t)(count - 1) * step;
    return start >= 0 && end >= 0 && end <= INT32_MAX;
}

// sr_pack_pixel_fixed_blend_premult_alpha with offset (one of sr_dither_offsets) added to
// the colour's red and blue, and shifted down by SR_DITHER_GREEN_SHIFT to its green, before
// the blend is truncated, and the sum clamped: an offset can take a channel at its top past
// it.
static inline sr_pixel_t sr_pack_pixel_fixed_blend_premult_alpha_dither(sr_fixed_t r_a, sr_fixed_t g_a, sr_fixed_t b_a, sr_fixed_t inv_a, sr_pixel_t src, sr_fixed_t offset)
{
    uint8_t src_r;
    uint8_t src_g;
    uint8_t src_b;
    sr_unpack_pixel(src, &src_r, &src_g, &src_b);
    const uint32_t inv_A = (uint32_t)SR_FIXED_TO_INT32(inv_a);
    uint32_t R = (uint32_t)SR_FIXED_TO_INT32(r_a + offset) + (((uint32_t)src_r * inv_A) >> 8);
    uint32_t G = (uint32_t)SR_FIXED_TO_INT32(g_a + (offset >> SR_DITHER_GREEN_SHIFT)) + (((uint32_t)src_g * inv_A) >> 8);
    uint32_t B = (uint32_t)SR_FIXED_TO_INT32(b_a + offset) + (((uint32_t)src_b * inv_A) >> 8);
    R >>= 8 - sr_pixel_size_r;
    G >>= 8 - sr_pixel_size_g;
    B >>= 8 - sr_pixel_size_b;
    const uint32_t max_r = (1u << sr_pixel_size_r) - 1u;
    const uint32_t max_g = (1u << sr_pixel_size_g) - 1u;
    const uint32_t max_b = (1u << sr_pixel_size_b) - 1u;
    R = R > max_r ? max_r : R;
    G = G > max_g ? max_g : G;
    B = B > max_b ? max_b : B;
    const uint32_t color = (R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b);
    return SR_PIXEL_FIX_BYTE_ORDER((sr_pixel_t)color);
}

// A pixel of a dithered span: r, g and b with offset (one of sr_dither_offsets) added to red
// and blue, and shifted down by SR_DITHER_GREEN_SHIFT to green, truncated. Neither clamp for
// channels known to be within 0 to SR_DITHER_COLOR_MAX, which need no clamping, offset or not.
// clamp_high alone for channels known to be at 0 or more: each sum is clamped to at most 255,
// which takes a channel offset past its top back to it. clamp_low with it for any channels:
// sr_pack_pixel_fixed clamps the sums to 0 to 255.
static SR_ALWAYS_INLINE sr_pixel_t sr_pack_pixel_fixed_dither(sr_fixed_t r, sr_fixed_t g, sr_fixed_t b, sr_fixed_t offset, bool clamp_high, bool clamp_low)
{
    if (clamp_low)
    {
        return sr_pack_pixel_fixed(r + offset, g + (offset >> SR_DITHER_GREEN_SHIFT), b + offset);
    }
    uint32_t R = (uint32_t)(r + offset);
    uint32_t G = (uint32_t)(g + (offset >> SR_DITHER_GREEN_SHIFT));
    uint32_t B = (uint32_t)(b + offset);
    if (clamp_high)
    {
        // One limit for every channel, held in a single register.
        R = R > (uint32_t)SR_FIXED_255 ? (uint32_t)SR_FIXED_255 : R;
        G = G > (uint32_t)SR_FIXED_255 ? (uint32_t)SR_FIXED_255 : G;
        B = B > (uint32_t)SR_FIXED_255 ? (uint32_t)SR_FIXED_255 : B;
    }
    R >>= SR_FIXED_SHIFT + 8 - sr_pixel_size_r;
    G >>= SR_FIXED_SHIFT + 8 - sr_pixel_size_g;
    B >>= SR_FIXED_SHIFT + 8 - sr_pixel_size_b;
    return SR_PIXEL_FIX_BYTE_ORDER((sr_pixel_t)((R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b)));
}

// The loop of a dithered span: pixel(offset) draws a pixel (*dst, from a_) with the given
// dither offset and steps on to the next. The span starts at column x of a row whose offsets
// are row (one of sr_dither_offsets' rows). A span of SR_DITHER_SPAN_GROUPED pixels or more
// draws the pixels up to the first column that is a multiple of 4 one at a time, then groups
// of four, which take row[0] to row[3] in order (no index to work out and mask for each
// pixel), then the rest one at a time; a shorter one, where those three loops cost more
// than they save, takes each pixel's offset from row by its column.
#define SR_DITHER_SPAN_GROUPED 16
#define SR_DITHER_SPAN(x, width, row, pixel) \
    do \
    { \
        if ((width) < SR_DITHER_SPAN_GROUPED) \
        { \
            const sr_fixed_t* offsets_ = &(row)[(x) & 3]; \
            for (int32_t i_ = 0; i_ < (width); ++i_) { pixel(offsets_[i_ & 3]); } \
            break; \
        } \
        const int32_t lead_ = -(x) & 3; \
        for (int32_t i_ = 0; i_ < lead_; ++i_) { pixel((row)[((x) + i_) & 3]); } \
        const int32_t groups_ = ((width) - lead_) >> 2; \
        for (int32_t i_ = 0; i_ < groups_; ++i_) { pixel((row)[0]); pixel((row)[1]); pixel((row)[2]); pixel((row)[3]); } \
        const int32_t rest_ = (width) - lead_ - (groups_ << 2); \
        for (int32_t i_ = 0; i_ < rest_; ++i_) { pixel((row)[i_]); } \
    } while (false)

void sr_interpolate_scanline_RGBA_premult(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(data);
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    assert(n >= 4);
    assert(a != NULL);
    assert(a_step != NULL);
    sr_fixed_t a_[] = { a[0], a[1], a[2], a[3] };

    sr_pixel_t* dst = (sr_pixel_t*)buffer;
    if (SR_DITHERING)
    {
        const sr_fixed_t* offsets = &sr_dither_offsets[y & 3][x & 3];
        for (int32_t i = 0; i < width; ++i, ++dst)
        {
            *dst = sr_pack_pixel_fixed_blend_premult_alpha_dither(a_[0], a_[1], a_[2], a_[3], *dst, offsets[i & 3]);
            sr_attributes_step4(n, a_, a_step);
        }
        return;
    }


    for (int32_t i = 0; i < width; ++i)
    {
        *dst = sr_pack_pixel_fixed_blend_premult_alpha(a_[0], a_[1], a_[2], a_[3], *dst); sr_attributes_step4(n, a_, a_step); ++dst;
    }
}

// The dithered spans of sr_interpolate_scanline_RGB that leave 0 to SR_DITHER_COLOR_MAX and so
// need clamping (most of a gradient to white, few of any other). Out of line, so that its
// loops leave the unclamped ones' code as it was.
static SR_NOINLINE void sr_interpolate_scanline_RGB_dither_clamped(sr_pixel_t* dst, int32_t x, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, const sr_fixed_t* row)
{
    sr_fixed_t a_[] = { a[0], a[1], a[2] };
    // Past the top somewhere, but never below 0: the clamp to 255 alone, with one limit for
    // every channel.
    if (sr_dither_span_nonnegative(a_[0], a_step[0], width) && sr_dither_span_nonnegative(a_[1], a_step[1], width) && sr_dither_span_nonnegative(a_[2], a_step[2], width))
    {
        #define SR_DITHER_PIXEL(offset) \
            do { *dst++ = sr_pack_pixel_fixed_dither(a_[0], a_[1], a_[2], offset, true, false); sr_attributes_step3(n, a_, a_step); } while (false)
        SR_DITHER_SPAN(x, width, row, SR_DITHER_PIXEL);
        #undef SR_DITHER_PIXEL
        return;
    }
    #define SR_DITHER_PIXEL(offset) \
        do { *dst++ = sr_pack_pixel_fixed_dither(a_[0], a_[1], a_[2], offset, true, true); sr_attributes_step3(n, a_, a_step); } while (false)
    SR_DITHER_SPAN(x, width, row, SR_DITHER_PIXEL);
    #undef SR_DITHER_PIXEL
}

// The spans of sr_interpolate_scanline_RGB without dithering. Out of line, so that the
// dithered build's code is the same with them as without.
static SR_NOINLINE void sr_interpolate_scanline_RGB_undithered(sr_pixel_t* dst, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step)
{
    sr_fixed_t a_[] = { a[0], a[1], a[2] };
    // Every channel within 0 to SR_SPAN_COLOR_MAX at both ends of the span is within it at every
    // pixel: no clamping (sr_pack_pixel_fixed_dither with no offset just truncates).
    if (width >= SR_SPAN_CHECKED && sr_span_within(a_[0], a_step[0], width) && sr_span_within(a_[1], a_step[1], width) && sr_span_within(a_[2], a_step[2], width))
    {
        for (int32_t i = 0; i < width; ++i)
        {
            *dst++ = sr_pack_pixel_fixed_dither(a_[0], a_[1], a_[2], 0, false, false); sr_attributes_step3(n, a_, a_step);
        }
        return;
    }
    for (int32_t i = 0; i < width; ++i)
    {
        *dst++ = sr_pack_pixel_fixed(a_[0], a_[1], a_[2]); sr_attributes_step3(n, a_, a_step);
    }
}

void sr_interpolate_scanline_RGB(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    assert(n >= 3);
    assert(a != NULL);
    assert(a_step != NULL);
    sr_fixed_t a_[] = { a[0], a[1], a[2] };

    sr_pixel_t* dst = (sr_pixel_t*)buffer;
    if (SR_DITHERING)
    {
        const sr_fixed_t* offsets = &sr_dither_offsets[y & 3][x & 3];
        if (a_step[0] == 0 && a_step[1] == 0 && a_step[2] == 0)
        {
            // One colour along the span (a vertical gradient's): four pixels, one for each
            // offset, repeated.
            sr_pixel_t pixels[4];
            for (int32_t i = 0; i < 4; ++i)
            {
                pixels[i] = sr_pack_pixel_fixed(a_[0] + offsets[i], a_[1] + (offsets[i] >> SR_DITHER_GREEN_SHIFT), a_[2] + offsets[i]);
            }
            for (int32_t i = 0; i < width; ++i)
            {
                *dst++ = pixels[i & 3];
            }
            return;
        }
        // Every channel within 0 to SR_DITHER_COLOR_MAX at both ends of the span is within it at
        // every pixel: no clamping.
        const sr_fixed_t* row = sr_dither_offsets[y & 3];
        if (sr_dither_span_within(a_[0], a_step[0], width) && sr_dither_span_within(a_[1], a_step[1], width) && sr_dither_span_within(a_[2], a_step[2], width))
        {
            #define SR_DITHER_PIXEL(offset) \
                do { *dst++ = sr_pack_pixel_fixed_dither(a_[0], a_[1], a_[2], offset, false, false); sr_attributes_step3(n, a_, a_step); } while (false)
            SR_DITHER_SPAN(x, width, row, SR_DITHER_PIXEL);
            #undef SR_DITHER_PIXEL
            return;
        }
        sr_interpolate_scanline_RGB_dither_clamped(dst, x, width, n, a_, a_step, row);
        return;
    }
    sr_interpolate_scanline_RGB_undithered(dst, width, n, a, a_step);
}

#undef SR_DITHER_SPAN
#undef SR_DITHER_SPAN_GROUPED

// Fills width pixels from dst with one colour. 16-bit pixels go two to a 32-bit store from the
// first 4-byte boundary on (the Xtensa can't store 32 bits unaligned).
static inline void sr_fill_span(sr_pixel_t* dst, uint32_t width, sr_pixel_t color)
{
    assert(dst != NULL);
    if (sizeof(sr_pixel_t) == 2 && width >= 4)
    {
        typedef uint32_t SR_MAY_ALIAS sr_pixel_pair_t;
        if (((uintptr_t)dst & 2) != 0)
        {
            *dst++ = color;
            --width;
        }
        sr_pixel_pair_t pair = (uint32_t)color * 0x10001u;
        sr_pixel_pair_t* pairs = (sr_pixel_pair_t*)(void*)dst;
        for (uint32_t i = 0; i < width >> 1; ++i)
        {
            pairs[i] = pair;
        }
        dst += width & ~1u;
        width &= 1;
    }
    for (uint32_t i = 0; i < width; ++i)
    {
        dst[i] = color;
    }
}

void sr_interpolate_scanline_color(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);

    sr_pixel_t color = (sr_pixel_t)data.id;

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    sr_fill_span((sr_pixel_t*)buffer, (uint32_t)width, color);
}

bool sr_allocator_usage(const sr_allocator_t* allocator, sr_allocator_usage_t* usage)
{
    assert(allocator != NULL);
    assert(usage != NULL);
    return allocator->usage != NULL && allocator->usage(allocator->data, usage);
}

// The last serial sr_backbuffer_identify gave, which the version starts at too. Drawing into a
// backbuffer adds 1 to its version alone, so another's can reach the same: the serial tells them
// apart.
// Atomic, as threads may create backbuffers at once: two given the same serial would let banded
// replay take one image for the other and skip a band it should redraw.
static uint32_t sr_backbuffer_serials = 0;

void sr_backbuffer_identify(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);
    backbuffer->serial = SR_ATOMIC_INCREMENT32(&sr_backbuffer_serials);
    backbuffer->version = backbuffer->serial;
}

// Runs what a library deferred into a backbuffer. To draw or discard, it forgets it first, so that
// its drawing doesn't run it again; to prepare, it keeps it. Kept out of line: the draw functions
// only test for it.
static SR_NOINLINE void sr_backbuffer_run_deferred(sr_backbuffer_t* backbuffer, sr_deferred_mode_t mode)
{
    sr_display_t* display = backbuffer->display;
    const sr_deferred_draw_t draw = display->deferred;
    if (mode != sr_deferred_mode_prepare) { display->deferred = NULL; }
    draw(backbuffer, mode);
}

// Whether a library deferred drawing into a backbuffer: only a display's can have it.
static SR_ALWAYS_INLINE bool sr_backbuffer_has_deferred(const sr_backbuffer_t* backbuffer)
{
    return backbuffer->display != NULL && backbuffer->display->deferred != NULL;
}

// What every public draw function starts with: the backbuffer's pixels change, after what was
// deferred into it.
static SR_ALWAYS_INLINE void sr_backbuffer_drawing(sr_backbuffer_t* backbuffer)
{
    // An alpha pixmap is only drawn from.
    assert((backbuffer->type & sr_backbuffer_type_alpha) == 0);
    ++backbuffer->version;
    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_draw); }
}

bool sr_backbuffer_defer(sr_backbuffer_t* backbuffer, sr_deferred_draw_t draw)
{
    assert(backbuffer != NULL && draw != NULL);
    sr_display_t* display = backbuffer->display;
    if (display == NULL) { return false; }
    if (display->deferred != NULL && display->deferred != draw) { return false; }
    display->deferred = draw;
    return true;
}

// A backbuffer a create function made, with the allocators sr_backbuffer_destroy() frees it
// and its pixels through. Out of sr_backbuffer_t, whose copies (sr_3d.h's, a band's) never
// free anything.
typedef struct
{
    sr_backbuffer_t backbuffer;
    sr_allocator_t allocator;           // The allocator this block came from.
    sr_allocator_t pixel_allocator;     // The allocator its pixels came from, unless they are external.
} sr_backbuffer_created_t;

// Allocates a backbuffer w by h of the type given and sets every field but its buffer, pitch
// and scissor: no band, no display, a new serial and version. NULL if the allocation fails.
static sr_backbuffer_t* sr_backbuffer_allocate(uint16_t w, uint16_t h, sr_backbuffer_type_t type, sr_allocator_t allocator, sr_allocator_t pixel_allocator)
{
    assert(allocator.allocate != NULL);
    sr_backbuffer_created_t* created = (sr_backbuffer_created_t*)allocator.allocate(allocator.data, sizeof(sr_backbuffer_created_t));
    if (created == NULL) { return NULL; }
    created->allocator = allocator;
    created->pixel_allocator = pixel_allocator;
    sr_backbuffer_t* backbuffer = &created->backbuffer;
    backbuffer->buffer = NULL;
    backbuffer->width = w;
    backbuffer->height = h;
    backbuffer->type = type;
    backbuffer->key = SR_PIXEL_MAGENTA;
    backbuffer->band_first_row = 0;
    backbuffer->band_row_count = 0;
    backbuffer->display = NULL;
    backbuffer->mipmaps_count = 0;
    sr_backbuffer_identify(backbuffer);
    return backbuffer;
}

sr_backbuffer_t* sr_bitmap_create(uint16_t w, uint16_t h, uint8_t* bitmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator)
{
    if (w == 0 || h == 0) { return NULL; }

    sr_backbuffer_t* bitmap = sr_backbuffer_allocate(w, h, sr_backbuffer_type_bitmap, allocator, backbuffer_allocator);
    if (bitmap == NULL) { return NULL; }

    bitmap->pitch = (bitmap->width + 7) / 8;

    if (bitmap_data != NULL)
    {
        bitmap->buffer = bitmap_data;
        bitmap->type = (sr_backbuffer_type_t)((uint32_t)bitmap->type | (uint32_t)sr_backbuffer_type_external);
    }
    else
    {
        assert(backbuffer_allocator.allocate != NULL);
        bitmap->buffer = (uint8_t*)backbuffer_allocator.allocate(backbuffer_allocator.data, (size_t)bitmap->pitch * bitmap->height);
        if (bitmap->buffer == NULL)
        {
            assert(allocator.free != NULL);
            allocator.free(allocator.data, bitmap);
            return NULL;
        }
    }

    sr_scissor_reset(bitmap);

    return bitmap;
}

// A band pixmap: a pixmap of the specified size whose buffer holds only some of its rows, a
// band of rows rows (rows == h gives a plain pixmap), moved by setting band_first_row. It
// is drawn into in the pixmap's coordinates, and its scissor never extends past its band, so
// everything drawn outside the band is clipped away. The band starts at row 0. mipmaps_bytes more
// are allocated after the rows.
static sr_backbuffer_t* sr_pixmap_create_band(uint16_t w, uint16_t h, uint16_t rows, size_t mipmaps_bytes, uint8_t* pixmap_data, sr_allocator_t allocator, sr_allocator_t backbuffer_allocator)
{
    // A pitch of at most INT16_MAX keeps any row's offset, pitch times a uint16_t row, within
    // an int32_t.
    const uint32_t pitch = (uint32_t)sizeof(sr_pixel_t) * w;
    if (w == 0 || h == 0 || pitch > INT16_MAX) { return NULL; }
    assert(rows >= 1 && rows <= h);

    sr_backbuffer_t* pixmap = sr_backbuffer_allocate(w, h, sr_backbuffer_type_pixmap, allocator, backbuffer_allocator);
    if (pixmap == NULL) { return NULL; }

    pixmap->pitch = (uint16_t)pitch;
    // A band of every row is a plain pixmap.
    pixmap->band_row_count = rows == h ? 0 : rows;

    if (pixmap_data != NULL)
    {
        pixmap->buffer = pixmap_data;
        pixmap->type = (sr_backbuffer_type_t)((uint32_t)pixmap->type | (uint32_t)sr_backbuffer_type_external);
    }
    else
    {
        assert(backbuffer_allocator.allocate != NULL);
        pixmap->buffer = (uint8_t*)backbuffer_allocator.allocate(backbuffer_allocator.data, (size_t)pixmap->pitch * rows + mipmaps_bytes);
        if (pixmap->buffer == NULL)
        {
            assert(allocator.free != NULL);
            allocator.free(allocator.data, pixmap);
            return NULL;
        }
    }

    sr_scissor_reset(pixmap);

    return pixmap;
}

sr_backbuffer_t* sr_pixmap_create_with_args(uint16_t w, uint16_t h, uint8_t* pixmap_data, sr_allocator_t allocator, sr_pixmap_create_args_t args)
{
    size_t mipmaps_bytes = 0;
    uint8_t mipmaps_count = 0;
    if (args.mipmapped && w != 0 && h != 0)
    {
        assert((w & (w - 1)) == 0 && (h & (h - 1)) == 0);
        uint32_t width = w;
        uint32_t height = h;
        while (width > 1 || height > 1)
        {
            width = width > 1 ? width / 2 : 1;
            height = height > 1 ? height / 2 : 1;
            mipmaps_bytes += sizeof(sr_pixel_t) * width * height;
            ++mipmaps_count;
        }
    }
    sr_backbuffer_t* pixmap = sr_pixmap_create_band(w, h, h, mipmaps_bytes, pixmap_data, allocator, args.pixel_allocator);
    if (pixmap != NULL) { pixmap->mipmaps_count = mipmaps_count; }
    return pixmap;
}

sr_backbuffer_t sr_pixmap_mipmap(const sr_backbuffer_t* pixmap, uint8_t level)
{
    assert(pixmap != NULL && pixmap->buffer != NULL);
    assert((pixmap->type & sr_backbuffer_type_pixmap) != 0 && pixmap->band_row_count == 0);
    assert(level <= pixmap->mipmaps_count);
    sr_backbuffer_t mipmap = *pixmap;
    if (level > 0)
    {
        const uint32_t texel_bytes = (pixmap->type & sr_backbuffer_type_alpha) != 0 ? (uint32_t)sizeof(sr_alpha_texel_t) : (uint32_t)sizeof(sr_pixel_t);
        uint32_t width = pixmap->width;
        uint32_t height = pixmap->height;
        assert((width & (width - 1)) == 0 && (height & (height - 1)) == 0 && pixmap->pitch == width * texel_bytes);
        for (uint32_t i = 0; i < level; ++i)
        {
            assert(width > 1 || height > 1);
            mipmap.buffer += (size_t)width * height * texel_bytes;
            width = width > 1 ? width / 2 : 1;
            height = height > 1 ? height / 2 : 1;
        }
        mipmap.width = (uint16_t)width;
        mipmap.height = (uint16_t)height;
        mipmap.pitch = (uint16_t)(width * texel_bytes);
    }
    mipmap.type = (sr_backbuffer_type_t)((uint32_t)mipmap.type | (uint32_t)sr_backbuffer_type_external);
    mipmap.display = NULL;
    mipmap.mipmaps_count = 0;
    sr_scissor_reset(&mipmap);
    return mipmap;
}

// The sum of count values, 2 to 4, over count, to the nearest whole number. A half goes to the even
// one: rounded up, each level would be brighter than the one before.
static inline uint32_t sr_mipmap_average(uint32_t sum, uint32_t count)
{
    const uint32_t quotient = sum / count;
    const uint32_t remainder = sum - quotient * count;
    return quotient + (2 * remainder + (quotient & 1u) > count ? 1u : 0u);
}

// The average of the texels (a pixmap's pixels, or an alpha pixmap's texels), 2 to 4 of them. The
// channels keep their own sizes: widened to 8 bits and cut again, they would darken.
static uint32_t sr_mipmap_texel(const uint32_t* texels, uint32_t count, bool alpha)
{
    uint32_t r = 0;
    uint32_t g = 0;
    uint32_t b = 0;
    uint32_t a = 0;
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t color = (uint32_t)SR_PIXEL_FIX_BYTE_ORDER((sr_pixel_t)texels[i]);
        r += (color & sr_pixel_mask_r) >> sr_pixel_shift_r;
        g += (color & sr_pixel_mask_g) >> sr_pixel_shift_g;
        b += (color & sr_pixel_mask_b) >> sr_pixel_shift_b;
        if (alpha) { a += SR_ALPHA_TEXEL_ALPHA(texels[i]); }
    }
    const sr_pixel_t color = SR_PIXEL_FIX_BYTE_ORDER((sr_mipmap_average(r, count) << sr_pixel_shift_r) |
        (sr_mipmap_average(g, count) << sr_pixel_shift_g) | (sr_mipmap_average(b, count) << sr_pixel_shift_b));
    return (uint32_t)color | (alpha ? (uint32_t)sr_mipmap_average(a, count) << SR_ALPHA_TEXEL_SHIFT : 0u);
}

void sr_pixmap_update_mipmaps(sr_backbuffer_t* pixmap)
{
    assert(pixmap != NULL);
    if (pixmap->mipmaps_count == 0) { return; }
    const bool alpha = (pixmap->type & sr_backbuffer_type_alpha) != 0;
    const bool keyed = !alpha && (pixmap->type & sr_backbuffer_type_keyed) != 0;
    const size_t texel_bytes = alpha ? sizeof(sr_alpha_texel_t) : sizeof(sr_pixel_t);
    sr_backbuffer_t from = sr_pixmap_mipmap(pixmap, 0);
    for (uint8_t level = 1; level <= pixmap->mipmaps_count; ++level)
    {
        const sr_backbuffer_t to = sr_pixmap_mipmap(pixmap, level);
        // A level 1 texel wide or high is halved the other way alone: its texels count twice.
        const size_t right = from.width > 1 ? texel_bytes : 0;
        const size_t below = from.height > 1 ? from.pitch : 0;
        for (uint32_t y = 0; y < to.height; ++y)
        {
            const uint8_t* in = from.buffer + 2 * below * y;
            uint8_t* out = to.buffer + (size_t)to.pitch * y;
            for (uint32_t x = 0; x < to.width; ++x, in += 2 * right, out += texel_bytes)
            {
                const uint8_t* const covered[4] = { in, in + right, in + below, in + below + right };
                uint32_t texels[4];
                uint32_t count = 0;
                for (uint32_t i = 0; i < 4; ++i)
                {
                    const uint32_t texel = alpha ? *(const sr_alpha_texel_t*)(const void*)covered[i] : *(const sr_pixel_t*)(const void*)covered[i];
                    if (!keyed || texel != pixmap->key) { texels[count++] = texel; }
                }
                uint32_t texel = count < 2 ? pixmap->key : sr_mipmap_texel(texels, count, alpha);
                // An average that is the key would be cut out: its blue moves by one step.
                if (keyed && count >= 2 && texel == pixmap->key) { texel ^= SR_PIXEL_FIX_BYTE_ORDER((sr_pixel_t)1 << sr_pixel_shift_b); }
                if (alpha) { *(sr_alpha_texel_t*)(void*)out = texel; }
                else { *(sr_pixel_t*)(void*)out = (sr_pixel_t)texel; }
            }
        }
        from = to;
    }
    ++pixmap->version;
}

// ---------------------------------------------------------------------------------------
// Recording backbuffers: recording. A recording is the calls drawn into a recording
// backbuffer, one after another, each an sr_record_t followed by its arguments (one of the
// sr_record_*_t below, then any arrays it has), and for each band the offsets of the calls
// that can draw in it. Everything in it is aligned to SR_RECORD_ALIGNMENT bytes, so that
// pointers and sr_fixed_t can be read in place. sr_recording_replay (further down, with the
// text it needs) draws them.

#define SR_RECORD_ALIGNMENT 8
#define SR_RECORD_ALIGN(n) (((uint32_t)(n) + (SR_RECORD_ALIGNMENT - 1)) & ~(uint32_t)(SR_RECORD_ALIGNMENT - 1))

typedef enum
{
    sr_record_type_clear,
    sr_record_type_pixel,
    sr_record_type_line,
    sr_record_type_line_horizontal,
    sr_record_type_line_vertical,
    sr_record_type_rect,
    sr_record_type_fill_rect,
    sr_record_type_fill_rect_multi_color,
    sr_record_type_circle,
    sr_record_type_fill_circle,
    sr_record_type_rect_rounded,
    sr_record_type_fill_rect_rounded,
    sr_record_type_arc,
    sr_record_type_arc_closed,
    sr_record_type_fill_arc,
    sr_record_type_triangle,
    sr_record_type_fill_triangle,
    sr_record_type_curve,
    sr_record_type_polyline,
    sr_record_type_polygon,
    sr_record_type_fill_polygon,
    sr_record_type_image,
    sr_record_type_image_scaled,
    sr_record_type_image_frame,
    sr_record_type_text_glyphs,
    sr_record_type_text_lines,
    sr_record_type_interpolate_triangle,
    sr_record_type_interpolate_set_up_triangle,
    sr_record_type_interpolate_polygon,
    sr_record_type_callback
} sr_record_type_t;

// A recorded call.
typedef struct
{
    uint32_t size;                      // In bytes, this header and its arguments.
    uint8_t type;                       // An sr_record_type_t.
    uint8_t reserved;
    uint16_t checked;                   // The clip mask and draw flags it was given.
    int16_t y0;                         // The rows it can draw in (all of them, and maybe more:
    int16_t y1;                         // it can reach outside the scissor).
    int16_t scissor_x0;                 // The scissor it was made with (never empty).
    int16_t scissor_y0;
    int16_t scissor_x1;
    int16_t scissor_y1;
} sr_record_t;

#define SR_RECORD_HEADER_SIZE SR_RECORD_ALIGN(sizeof(sr_record_t))

// The arguments of the calls that take a few coordinates and a colour: pixels, lines, rects,
// circles, rounded rects (radius after the rect), triangles and curves, in the order they're
// given; then the outlines' thickness.
typedef struct
{
    int16_t v[8];
    sr_pixel_t color;
} sr_record_shape_t;

typedef struct
{
    int16_t x, y, w, h;
    sr_pixel_argb_t tl, tr, bl, br;
} sr_record_multi_color_t;

typedef struct
{
    sr_fixed_t a_min, a_max;
    int16_t cx, cy, radius;
    int16_t thickness;  // sr_draw_arc's; 0 for the others
    sr_pixel_t color;
} sr_record_arc_t;

// Followed by count int16_t.
typedef struct
{
    uint16_t count;
    sr_pixel_t color;
} sr_record_poly_t;

typedef struct
{
    sr_backbuffer_t image;              // As it was when drawn (its chroma key), with the part drawn as its scissor.
    int16_t x, y, w, h;
    sr_pixel_t color;
    uint8_t flags;                      // SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y.
} sr_record_image_t;

// The whole frame of a scaled sprite whose sheet has a table: it fills the rect on the screen, and the
// part of the image drawn is a rect of it.
typedef struct
{
    int16_t offset_x, offset_y;         // The part's corner in the frame.
    int16_t w, h;                       // The frame's size.
} sr_image_frame_t;

typedef struct
{
    sr_record_image_t image;            // Its rect on the screen is the whole frame's.
    sr_image_frame_t frame;
} sr_record_image_frame_t;

// Followed by count sr_record_glyph_t.
typedef struct
{
    const sr_font_t* font;
    uint32_t font_serial;               // Tells the font from another that was at its address.
    uint16_t count;
    sr_pixel_t color;
} sr_record_text_glyphs_t;

typedef struct
{
    uint16_t glyph;                     // Its index in the font's glyphs.
    int16_t x, y;                       // The cursor (y the baseline) it is drawn at.
} sr_record_glyph_t;

// Followed by line_count sr_record_text_line_t, then the text.
typedef struct
{
    const sr_font_t* font;
    uint32_t font_serial;               // As sr_record_text_glyphs_t's.
    uint32_t length;
    uint16_t line_count;
    int16_t x;                          // Where each line starts.
    sr_pixel_t color;
} sr_record_text_lines_t;

// A line of text with glyphs to draw.
typedef struct
{
    uint32_t start;                     // Its first character in the text,
    uint32_t length;                    // and how many it has.
    int16_t y;                          // Its baseline.
    int16_t y0, y1;                     // The rows its glyphs draw in.
} sr_record_text_line_t;

// Followed by count * n sr_fixed_t: a triangle's three vertices, a set-up triangle (count 3),
// or a polygon's vertices.
typedef struct
{
    sr_interpolate_scanline_t scanline;
    sr_handle_t data;
    uint16_t n;
    uint16_t count;
} sr_record_interpolate_t;

// Followed by size bytes of data.
typedef struct
{
    sr_draw_callback_t draw;
    uint32_t size;
} sr_record_callback_t;

typedef struct
{
    uint32_t* calls;                    // The offsets of the calls that can draw in the band, in order.
    uint32_t count;
    uint32_t capacity;
    uint64_t hash;                      // The last frame's calls' (sr_recorder_band_hash).
    uint64_t shown_hash;                // Of those that the band on the screen was drawn from: the hash without the callbacks that drew nothing (sr_display_t::tentative_draws_in_band).
    bool changed;                       // Whether the frame being presented draws it.
} sr_recorder_band_t;

struct sr_recorder_t
{
    uint8_t* data;                      // The calls.
    uint32_t size;
    uint32_t capacity;
    sr_recorder_band_t* bands;
    uint16_t band_count;
    uint16_t band_capacity;             // How many bands has room for (sr_display_resize keeps them).
    uint16_t band_rows;
    uint8_t band_shift;                 // A row's band is (row * band_multiplier) >> band_shift
    uint32_t band_multiplier;           // (sr_recorder_set_band_rows).
    bool overflowed;                    // Whether a call didn't fit.
    sr_allocator_t allocator;
};

// Sets the rows a band has, and the reciprocal that finds a row's band without dividing:
// shift 15 + ceil(log2(band_rows)) and multiplier 2^shift / band_rows rounded up. The multiplier
// overshoots by less than band_rows / 2^shift, which over a row below 2^15 adds less than
// 1 / band_rows, so the quotient is exact for every row a scissor (int16_t) can reach, and the
// product, under 2^15 * 2^16, stays in 32 bits.
static void sr_recorder_set_band_rows(sr_recorder_t* recorder, uint16_t band_rows)
{
    assert(band_rows > 0);
    const uint32_t log2_ceil = band_rows == 1 ? 0 : 32 - (uint32_t)SR_CLZ32((uint32_t)band_rows - 1);
    const uint32_t shift = 15 + log2_ceil;
    recorder->band_rows = band_rows;
    recorder->band_shift = (uint8_t)shift;
    recorder->band_multiplier = (((uint32_t)1 << shift) - 1) / band_rows + 1;
}

static inline int16_t sr_record_clamp16(int32_t value)
{
    return (int16_t)(value < INT16_MIN ? INT16_MIN : value > INT16_MAX ? INT16_MAX : value);
}

static inline int32_t sr_record_min3(int32_t a, int32_t b, int32_t c) { return a < b ? (a < c ? a : c) : (b < c ? b : c); }
static inline int32_t sr_record_max3(int32_t a, int32_t b, int32_t c) { return a > b ? (a > c ? a : c) : (b > c ? b : c); }

// Makes room for size more bytes of calls where there isn't, doubling the room (4 KB at first,
// kept for the next recording) until they fit. Apart from the check, which every call makes, so
// that recording calls nothing until it fills.
static SR_NOINLINE bool sr_recorder_grow(sr_recorder_t* recorder, uint32_t size)
{
    uint32_t capacity = recorder->capacity != 0 ? recorder->capacity : 4096;
    while (capacity - recorder->size < size)
    {
        if (capacity > UINT32_MAX / 2) { return false; }
        capacity *= 2;
    }
    uint8_t* data = (uint8_t*)recorder->allocator.allocate(recorder->allocator.data, capacity);
    if (data == NULL) { return false; }
    if (recorder->data != NULL)
    {
        memcpy(data, recorder->data, recorder->size);
        recorder->allocator.free(recorder->allocator.data, recorder->data);
    }
    recorder->data = data;
    recorder->capacity = capacity;
    return true;
}

// Doubles the room of a band that is full (64 calls at first, kept for the next recording).
static SR_NOINLINE bool sr_recorder_band_grow(sr_recorder_t* recorder, sr_recorder_band_t* band)
{
    // Doubled, its bytes still fit a uint32_t, and so a size_t.
    if (band->capacity > UINT32_MAX / sizeof(uint32_t) / 2) { return false; }
    const uint32_t capacity = band->capacity != 0 ? band->capacity * 2 : 64;
    uint32_t* calls = (uint32_t*)recorder->allocator.allocate(recorder->allocator.data, sizeof(uint32_t) * capacity);
    if (calls == NULL) { return false; }
    if (band->calls != NULL)
    {
        memcpy(calls, band->calls, sizeof(uint32_t) * band->count);
        recorder->allocator.free(recorder->allocator.data, band->calls);
    }
    band->calls = calls;
    band->capacity = capacity;
    return true;
}

// Records a call of the given type, that can draw in columns x0 to x1 and rows y0 to y1,
// with the given scissor, filing it under the bands its rows within the scissor cross:
// returns where its arguments (size bytes) go, which stays valid until the next call is
// recorded, or NULL if it draws nothing (it lies outside the scissor) or doesn't fit.
// Inlined into sr_record_call, which reads the backbuffer's scissor itself, and
// sr_record_call_scissor, which takes another: as one function its 12 arguments put 6 on
// Xtensa's stack.
static SR_ALWAYS_INLINE void* sr_record_call_in_scissor(
    sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked,
    int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t size,
    int32_t scissor_x0, int32_t scissor_y0, int32_t scissor_x1, int32_t scissor_y1)
{
    sr_recorder_t* recorder = backbuffer->display->recorder;
    assert(recorder != NULL);

    if (scissor_x0 > scissor_x1 || scissor_y0 > scissor_y1) { return NULL; }
    if (x1 < scissor_x0 || x0 > scissor_x1 || y1 < scissor_y0 || y0 > scissor_y1) { return NULL; }

    const int32_t top = y0 < scissor_y0 ? scissor_y0 : y0;
    const int32_t bottom = y1 > scissor_y1 ? scissor_y1 : y1;
    assert(top >= 0 && bottom < backbuffer->height);
    const uint32_t first = ((uint32_t)top * recorder->band_multiplier) >> recorder->band_shift;
    const uint32_t last = ((uint32_t)bottom * recorder->band_multiplier) >> recorder->band_shift;
    assert(first == (uint32_t)top / recorder->band_rows && last == (uint32_t)bottom / recorder->band_rows);
    assert(last < recorder->band_count);

    const uint32_t bytes = SR_RECORD_HEADER_SIZE + SR_RECORD_ALIGN(size);
    bool room = recorder->capacity - recorder->size >= bytes || sr_recorder_grow(recorder, bytes);
    for (uint32_t band = first; band <= last && room; ++band)
    {
        sr_recorder_band_t* b = &recorder->bands[band];
        room = b->count < b->capacity || sr_recorder_band_grow(recorder, b);
    }
    if (!room)
    {
        recorder->overflowed = true;
        return NULL;
    }

    // Zeroed, padding and all, so that the same call records the same bytes each frame
    // (sr_recorder_band_hash). A word at a time, as bytes is a multiple of 8, through a type
    // whose stores the call's own fields' can't be reordered before. Not memset, a call, which
    // GCC makes of the loop unless the value stored is hidden from it.
    sr_record_t* call = (sr_record_t*)(recorder->data + recorder->size);
    typedef uint32_t SR_MAY_ALIAS sr_record_word_t;
    sr_record_word_t* words = (sr_record_word_t*)call;
    uint32_t zero = 0;
#if defined(__GNUC__) || defined(__clang__)
    __asm__("" : "+r"(zero));
#endif
    for (uint32_t i = 0; i < bytes / sizeof(sr_record_word_t); i += 2)
    {
        words[i] = zero;
        words[i + 1] = zero;
    }
    call->size = bytes;
    call->type = (uint8_t)type;
    call->checked = checked;
    call->y0 = sr_record_clamp16(y0);
    call->y1 = sr_record_clamp16(y1);
    call->scissor_x0 = (int16_t)scissor_x0;
    call->scissor_y0 = (int16_t)scissor_y0;
    call->scissor_x1 = (int16_t)scissor_x1;
    call->scissor_y1 = (int16_t)scissor_y1;
    for (uint32_t band = first; band <= last; ++band)
    {
        sr_recorder_band_t* b = &recorder->bands[band];
        b->calls[b->count++] = recorder->size;
    }
    recorder->size += bytes;
    return (uint8_t*)call + SR_RECORD_HEADER_SIZE;
}

// sr_record_call_in_scissor with the backbuffer's scissor.
static void* sr_record_call(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t size)
{
    return sr_record_call_in_scissor(backbuffer, type, checked, x0, y0, x1, y1, size,
        backbuffer->scissor_x0, backbuffer->scissor_y0, backbuffer->scissor_x1, backbuffer->scissor_y1);
}

// sr_record_call_in_scissor with another scissor than the backbuffer's (a text's rect).
static void* sr_record_call_scissor(
    sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked,
    int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t size,
    int32_t scissor_x0, int32_t scissor_y0, int32_t scissor_x1, int32_t scissor_y1)
{
    return sr_record_call_in_scissor(backbuffer, type, checked, x0, y0, x1, y1, size,
        scissor_x0, scissor_y0, scissor_x1, scissor_y1);
}

// Records a call that takes count coordinates (in v) and a colour, and draws within the box
// from (x0, y0) to (x1, y1), corners in any order. Inlined, so that each caller's count
// unrolls the copy.
static SR_ALWAYS_INLINE void sr_record_shape(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color, uint16_t count, const int16_t* v)
{
    assert(count <= 8);
    if (x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int32_t t = y0; y0 = y1; y1 = t; }
    sr_record_shape_t* shape = (sr_record_shape_t*)sr_record_call(backbuffer, type, checked, x0, y0, x1, y1, sizeof(sr_record_shape_t));
    if (shape == NULL) { return; }
    // The record is zeroed, the coordinates past count with it.
    for (uint32_t i = 0; i < count; ++i) { shape->v[i] = v[i]; }
    shape->color = color;
}

// Records a call that takes a rect (and a radius, for the rounded ones, and a thickness, for the
// outlines) and a colour. Out of line, so that the six draw functions calling it keep their
// size: inlined into them, their replay in scene test_shapes took 3% longer on the ESP32.
static SR_NOINLINE void sr_record_rect(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, int16_t thickness, sr_pixel_t color)
{
    const int16_t v[6] = { x, y, w, h, radius, thickness };
    sr_record_shape(backbuffer, type, checked, x, y, (int32_t)x + w - 1, (int32_t)y + h - 1, color, 6, v);
}

// Records a call that takes count coordinates (x, y pairs) and a colour.
static void sr_record_poly(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    if (coords == NULL || count < 2) { return; }
    int32_t x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    for (uint32_t i = 0; i + 1 < count; i += 2)
    {
        if (coords[i] < x0) { x0 = coords[i]; }
        if (coords[i] > x1) { x1 = coords[i]; }
        if (coords[i + 1] < y0) { y0 = coords[i + 1]; }
        if (coords[i + 1] > y1) { y1 = coords[i + 1]; }
    }
    // Antialiased outlines can blend a pixel either side of a segment.
    const int32_t pad = (SR_ANTIALIAS && (checked & SR_DRAW_ANTIALIAS) != 0) ? 1 : 0;
    uint8_t* p = (uint8_t*)sr_record_call(backbuffer, type, checked, x0 - pad, y0 - pad, x1 + pad, y1 + pad, SR_RECORD_ALIGN(sizeof(sr_record_poly_t)) + sizeof(int16_t) * count);
    if (p == NULL) { return; }
    sr_record_poly_t* poly = (sr_record_poly_t*)p;
    poly->count = count;
    poly->color = color;
    memcpy(p + SR_RECORD_ALIGN(sizeof(sr_record_poly_t)), coords, sizeof(int16_t) * count);
}

static void sr_record_multi_color(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br)
{
    int32_t x0 = x, y0 = y, x1 = (int32_t)x + w - 1, y1 = (int32_t)y + h - 1;
    if (x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int32_t t = y0; y0 = y1; y1 = t; }
    sr_record_multi_color_t* rect = (sr_record_multi_color_t*)sr_record_call(backbuffer, sr_record_type_fill_rect_multi_color, checked, x0, y0, x1, y1, sizeof(sr_record_multi_color_t));
    if (rect == NULL) { return; }
    rect->x = x;
    rect->y = y;
    rect->w = w;
    rect->h = h;
    rect->tl = tl;
    rect->tr = tr;
    rect->bl = bl;
    rect->br = br;
}

static void sr_record_arc(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, int16_t thickness, sr_pixel_t color)
{
    const int32_t r = (radius < 0 ? -(int32_t)radius : radius) + 1;
    sr_record_arc_t* arc = (sr_record_arc_t*)sr_record_call(backbuffer, type, checked, cx - r, cy - r, cx + r, cy + r, sizeof(sr_record_arc_t));
    if (arc == NULL) { return; }
    arc->a_min = a_min;
    arc->a_max = a_max;
    arc->cx = cx;
    arc->cy = cy;
    arc->radius = radius;
    arc->thickness = thickness;
    arc->color = color;
}

// Where a scaled image is drawn: its edges on the screen, whole pixels, and the texel coordinate at each.
typedef struct
{
    sr_fixed_t x[2];
    sr_fixed_t y[2];
    sr_fixed_t u[2];
    sr_fixed_t v[2];
} sr_image_placed_t;

void sr_sprite_sheet_frame_size(const sr_sprite_sheet_t* sheet, int16_t* w, int16_t* h)
{
    assert(sheet != NULL && sheet->image != NULL);
    if (sheet->w == 0)
    {
        const sr_backbuffer_t* image = sheet->image;
        *w = (int16_t)(image->scissor_x1 - image->scissor_x0 + 1);
        *h = (int16_t)(image->scissor_y1 - image->scissor_y0 + 1);
        return;
    }
    *w = sheet->w;
    *h = sheet->h;
}

// sr_sprite_sheet_frame() for a sheet that has a table: its entry for the frame.
static inline const sr_sprite_frame_t* sr_sprite_table_frame(const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    assert(sheet->frames != NULL && sheet->w > 0 && sheet->h > 0);
    assert(frame < (sheet->count != 0 ? sheet->count : 1u));
    const sr_sprite_frame_t* rect = &sheet->frames[frame];
    assert(rect->w >= 0 && rect->h >= 0 && rect->offset_x >= 0 && rect->offset_y >= 0);
    assert((int32_t)rect->offset_x + rect->w <= sheet->w && (int32_t)rect->offset_y + rect->h <= sheet->h);
    assert(rect->x >= 0 && (int32_t)rect->x + rect->w <= sheet->image->width);
    assert(rect->y >= 0 && (int32_t)rect->y + rect->h <= sheet->image->height);
    return rect;
}

// sr_sprite_sheet_frame() for a sheet that has no table.
static inline sr_sprite_frame_t sr_sprite_grid_frame(const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    const sr_backbuffer_t* image = sheet->image;
    const uint32_t count = sheet->count != 0 ? sheet->count : 1u;
    assert(sheet->frames == NULL && frame < count);
    sr_sprite_frame_t rect;
    rect.offset_x = 0;
    rect.offset_y = 0;
    sr_sprite_sheet_frame_size(sheet, &rect.w, &rect.h);
    if (sheet->w == 0)
    {
        assert(count == 1);
        rect.x = image->scissor_x0;
        rect.y = image->scissor_y0;
        return rect;
    }
    const uint32_t columns = sheet->columns != 0 ? sheet->columns : count;
    const int32_t stride_x = sheet->stride_x != 0 ? sheet->stride_x : sheet->w;
    const int32_t stride_y = sheet->stride_y != 0 ? sheet->stride_y : sheet->h;
    const int32_t frame_x = sheet->x + (int32_t)(frame % columns) * stride_x;
    const int32_t frame_y = sheet->y + (int32_t)(frame / columns) * stride_y;
    assert(frame_x >= 0 && frame_x + sheet->w <= image->width);
    assert(frame_y >= 0 && frame_y + sheet->h <= image->height);
    rect.x = (int16_t)frame_x;
    rect.y = (int16_t)frame_y;
    return rect;
}

sr_sprite_frame_t sr_sprite_sheet_frame(const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    assert(sheet != NULL && sheet->image != NULL);
    if (sheet->frames != NULL) { return *sr_sprite_table_frame(sheet, frame); }
    return sr_sprite_grid_frame(sheet, frame);
}

// The interpolators' step in texels from one pixel to the next (sr_gradients_initialize), for a
// sprite's rect: size texels over extent, the distance between its edges snapped to the subpixel
// grid, rounded down. The extent's low bits are 0, so 32 bits hold what is divided.
static inline int32_t sr_sprite_step(int32_t size, sr_fixed_t extent)
{
    const uint32_t down = SR_FIXED_SHIFT - SR_SUBPIXEL_BITS;
    return (int32_t)(((uint32_t)size << (2 * SR_FIXED_SHIFT - down)) / ((uint32_t)extent >> down));
}

// Finds which pixels of a scaled sprite to draw when its sheet has a frame table, along one axis.
// sr_draw_sprite() and sr_3d.h's sprites call it once for the columns and once for the rows.
//
// A sprite's position and size on the screen are those of the whole frame, but the image stores only
// a rectangle of the frame. The function moves the whole frame's edges inwards, until they enclose
// only the pixels that show the stored rectangle, and works out the texel coordinates there. The
// result is on whole pixels and keeps the whole frame's scale. Scaling the rectangle by itself would
// round its edges differently in each frame, and an animation would jitter.
//
// For example, a frame is 16 texels wide, and the image stores 8 of its columns, from column 2. It is
// drawn at twice its size, from x = 100:
//
//      x       100     104             120         132
//               +-------+---------------+-----------+
//               | empty |    stored     |   empty   |
//               +-------+---------------+-----------+
//      texel    0       2               10          16
//
// Pixels are sampled at their centres, a quarter of a texel in here. edges go in as 100 and 132 and
// texels as 0.25 and 16.25, with size 16, first 2 and count 8. They come back as 104 and 120, and 2.25
// and 10.25.
//
// edges:   the whole frame's edges on the screen, left and right or top and bottom, in that order. They
//          are replaced by the edges of the part to draw.
// texels:  the texel coordinate at each edge, measured from the corner of the whole frame. The two differ
//          by size, and the first is the greater one if the sprite is mirrored along this axis. They are
//          replaced by the coordinates at the new edges.
// size:    the whole frame's width or height, in texels.
// first:   the first column or row that the image stores: the frame's offset_x or offset_y.
// count:   how many columns or rows the image stores: the frame's w or h.
//
// Returns false, and changes nothing, if no pixel shows the stored rectangle. Rounding can put a pixel's
// coordinate just outside the rectangle at the sprite's edges, so the scanline functions clamp to it.
bool sr_internal_sprite_cut(sr_fixed_t edges[2], sr_fixed_t texels[2], int32_t size, int32_t first, int32_t count)
{
    assert(edges != NULL && texels != NULL && edges[0] <= edges[1]);
    assert(size > 0 && size <= INT16_MAX && first >= 0 && first + count <= size);
    if (count <= 0) { return false; }
    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    const sr_fixed_t edge = edges[0] & snap;
    const int32_t pixel = sr_dda_row(edges[0]);
    const int32_t pixels = sr_dda_row(edges[1]) - pixel;
    if (pixels <= 0) { return false; }

    // The first pixel's texel coordinate, as sr_attribute_plane_row works it out, then a step a pixel.
    const int32_t step = sr_sprite_step(size, (edges[1] & snap) - edge);
    const bool mirrored = texels[1] < texels[0];
    const sr_fixed_t signed_step = mirrored ? -step : step;
    const sr_fixed_t start = texels[0] + SR_FIXED_MUL(-(edge & SR_FIXED_FRAC_MASK), signed_step) + (pixel - SR_FIXED_TO_INT32(edge)) * signed_step;

    // How far the rect's near and far ends are from there. A side of the rect that is the frame's own
    // cuts nothing, as rounding can take a sample past the frame, where the scanline functions
    // keep it inside.
    const sr_fixed_t low = SR_INT32_TO_FIXED(first);
    const sr_fixed_t high = SR_INT32_TO_FIXED(first + count) - 1;
    const sr_fixed_t to_near = mirrored ? start - high : low - start;
    const sr_fixed_t to_far = mirrored ? start - low : high - start;
    const bool cuts_near = mirrored ? first + count < size : first > 0;
    const bool cuts_far = mirrored ? first > 0 : first + count < size;
    int32_t skipped = 0;
    int32_t end = pixels;
    if (cuts_near && to_near > 0)
    {
        // Magnified so far that every pixel samples one texel.
        if (step == 0) { return false; }
        skipped = (to_near - 1) / step + 1;
    }
    if (cuts_far)
    {
        if (to_far < 0) { return false; }
        if (step != 0 && to_far / step < end - 1) { end = to_far / step + 1; }
    }
    if (skipped >= end) { return false; }
    edges[0] = SR_INT32_TO_FIXED(pixel + skipped);
    edges[1] = SR_INT32_TO_FIXED(pixel + end);
    texels[0] = start + skipped * signed_step;
    texels[1] = start + end * signed_step;
    return true;
}

// Places a scaled image: its part of src_w by src_h texels from src_x0, src_y0, or the frame that it
// is a rect of unless that is NULL, fills the rect at x, y, mirrored as flags say (SR_SPRITE_FLIP_X,
// SR_SPRITE_FLIP_Y). Returns false if no pixel samples the part.
static bool sr_image_place(sr_image_placed_t* placed, int16_t x, int16_t y, int16_t w, int16_t h,
    int32_t src_x0, int32_t src_y0, int32_t src_w, int32_t src_h, uint32_t flags, const sr_image_frame_t* frame)
{
    placed->x[0] = SR_INT32_TO_FIXED(x);
    placed->x[1] = SR_INT32_TO_FIXED(x + w);
    placed->y[0] = SR_INT32_TO_FIXED(y);
    placed->y[1] = SR_INT32_TO_FIXED(y + h);
    // Sample at destination pixel centres: offset U/V by half a destination
    // pixel's worth of source, so fixed-point rounding can't tip a sample
    // across a texel boundary (which made texel widths uneven). The far edges are
    // exclusive on the screen, so the texel coordinates there must be too (otherwise the
    // last source column/row gets no coverage). Mirrored, U or V runs the other way from the
    // far edge, still sampling at destination pixel centres.
    const sr_fixed_t size_u = SR_INT32_TO_FIXED(frame != NULL ? frame->w : src_w);
    const sr_fixed_t size_v = SR_INT32_TO_FIXED(frame != NULL ? frame->h : src_h);
    const sr_fixed_t half_u = size_u / (2 * w);
    const sr_fixed_t half_v = size_v / (2 * h);
    const bool flip_x = (flags & SR_SPRITE_FLIP_X) != 0;
    const bool flip_y = (flags & SR_SPRITE_FLIP_Y) != 0;
    placed->u[0] = flip_x ? size_u - half_u : half_u;
    placed->u[1] = flip_x ? -half_u : size_u + half_u;
    placed->v[0] = flip_y ? size_v - half_v : half_v;
    placed->v[1] = flip_y ? -half_v : size_v + half_v;
    if (frame != NULL)
    {
        if (src_w != frame->w && !sr_internal_sprite_cut(placed->x, placed->u, frame->w, frame->offset_x, src_w)) { return false; }
        if (src_h != frame->h && !sr_internal_sprite_cut(placed->y, placed->v, frame->h, frame->offset_y, src_h)) { return false; }
        src_x0 -= frame->offset_x;
        src_y0 -= frame->offset_y;
    }
    // From the frame to the image.
    const sr_fixed_t to_image_u = SR_INT32_TO_FIXED(src_x0);
    const sr_fixed_t to_image_v = SR_INT32_TO_FIXED(src_y0);
    for (int32_t i = 0; i < 2; ++i)
    {
        placed->u[i] += to_image_u;
        placed->v[i] += to_image_v;
    }
    return true;
}

// Fills in the record of an image's part from src_x0, src_y0 to src_x1, src_y1 (inclusive).
static inline void sr_record_image_set(sr_record_image_t* call, int16_t x, int16_t y, int16_t w, int16_t h, const sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags)
{
    // Copied byte for byte, so that its padding is the same each frame too.
    memcpy(&call->image, image, sizeof(*image));
    call->image.scissor_x0 = (int16_t)src_x0;
    call->image.scissor_y0 = (int16_t)src_y0;
    call->image.scissor_x1 = (int16_t)src_x1;
    call->image.scissor_y1 = (int16_t)src_y1;
    call->x = x;
    call->y = y;
    call->w = w;
    call->h = h;
    call->color = color;
    call->flags = (uint8_t)flags;
}

// Whether an image's part of src_w by src_h texels, drawn w by h and mirrored as flags say
// (SR_SPRITE_FLIP_X, SR_SPRITE_FLIP_Y), takes sr_draw_image_scaled. sr_draw_image_blit draws the
// others, at their own size, but has no way to mirror a bitmap.
static inline bool sr_image_is_scaled(const sr_backbuffer_t* image, int32_t w, int32_t h, int32_t src_w, int32_t src_h, uint32_t flags)
{
    return w != src_w || h != src_h || (flags != 0 && (image->type & sr_backbuffer_type_pixmap) == 0);
}

// Records drawing the part of image from src_x0, src_y0 to src_x1, src_y1 (inclusive). Inlined, as
// it has 13 arguments, 7 of them on Xtensa's stack.
static SR_ALWAYS_INLINE void sr_record_image(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, const sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags)
{
    const int32_t src_w = src_x1 - src_x0 + 1;
    const int32_t src_h = src_y1 - src_y0 + 1;
    if (w <= 0 || h <= 0 || src_w <= 0 || src_h <= 0) { return; }
    assert(!sr_backbuffer_is_recording(image));
    const sr_record_type_t type = sr_image_is_scaled(image, w, h, src_w, src_h, flags) ? sr_record_type_image_scaled : sr_record_type_image;
    sr_record_image_t* call = (sr_record_image_t*)sr_record_call(backbuffer, type, checked, x, y, (int32_t)x + w - 1, (int32_t)y + h - 1, sizeof(sr_record_image_t));
    if (call == NULL) { return; }
    sr_record_image_set(call, x, y, w, h, image, src_x0, src_y0, src_x1, src_y1, color, flags);
}

// Records drawing the part of image from src_x0, src_y0 to src_x1, src_y1 (inclusive), a rect of
// frame, which fills the rect at x, y. Filed under the rows that the part covers.
static void sr_record_image_frame(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, const sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags, const sr_image_frame_t* frame)
{
    if (w <= 0 || h <= 0) { return; }
    assert(!sr_backbuffer_is_recording(image));
    sr_image_placed_t placed;
    if (!sr_image_place(&placed, x, y, w, h, src_x0, src_y0, src_x1 - src_x0 + 1, src_y1 - src_y0 + 1, flags, frame)) { return; }
    sr_record_image_frame_t* call = (sr_record_image_frame_t*)sr_record_call(backbuffer, sr_record_type_image_frame, checked,
        SR_FIXED_TO_INT32(placed.x[0]), SR_FIXED_TO_INT32(placed.y[0]), SR_FIXED_TO_INT32(placed.x[1]) - 1, SR_FIXED_TO_INT32(placed.y[1]) - 1,
        sizeof(sr_record_image_frame_t));
    if (call == NULL) { return; }
    sr_record_image_set(&call->image, x, y, w, h, image, src_x0, src_y0, src_x1, src_y1, color, flags);
    memcpy(&call->frame, frame, sizeof(*frame));
}

// The box a vertex's (subpixel) x, y can draw pixels in, added to x0, y0, x1, y1.
static inline void sr_record_vertex_box(const sr_fixed_t* v, int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1)
{
    const int32_t left = (int32_t)(v[0] >> SR_FIXED_SHIFT);
    const int32_t top = (int32_t)(v[1] >> SR_FIXED_SHIFT);
    const int32_t right = (int32_t)((v[0] >> SR_FIXED_SHIFT) + 1);
    const int32_t bottom = (int32_t)((v[1] >> SR_FIXED_SHIFT) + 1);
    if (left < *x0) { *x0 = left; }
    if (top < *y0) { *y0 = top; }
    if (right > *x1) { *x1 = right; }
    if (bottom > *y1) { *y1 = bottom; }
}

// Records an interpolated triangle (three vertices of n values), set-up triangle (three
// vertices' worth of values: see sr_set_up_triangle) or polygon (count vertices).
static void sr_record_interpolate(sr_backbuffer_t* backbuffer, sr_record_type_t type, uint16_t checked, uint16_t n, uint16_t count, const sr_fixed_t* const* vertices, const sr_fixed_t* set_up, sr_interpolate_scanline_t scanline, sr_handle_t data)
{
    assert(n >= 2);
    int32_t x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    if (set_up != NULL)
    {
        // The top vertex, then the middle and bottom vertices' x and y.
        sr_record_vertex_box(set_up, &x0, &y0, &x1, &y1);
        sr_record_vertex_box(set_up + n, &x0, &y0, &x1, &y1);
        sr_record_vertex_box(set_up + n + 2, &x0, &y0, &x1, &y1);
    }
    else
    {
        for (uint32_t i = 0; i < count; ++i) { sr_record_vertex_box(vertices[i], &x0, &y0, &x1, &y1); }
    }
    const uint32_t values = (uint32_t)count * n;
    uint8_t* p = (uint8_t*)sr_record_call(backbuffer, type, checked, x0, y0, x1, y1, SR_RECORD_ALIGN(sizeof(sr_record_interpolate_t)) + sizeof(sr_fixed_t) * values);
    if (p == NULL) { return; }
    sr_record_interpolate_t* call = (sr_record_interpolate_t*)p;
    call->scanline = scanline;
    call->data = data;
    call->n = n;
    call->count = count;
    sr_fixed_t* v = (sr_fixed_t*)(p + SR_RECORD_ALIGN(sizeof(sr_record_interpolate_t)));
    if (set_up != NULL)
    {
        memcpy(v, set_up, sizeof(sr_fixed_t) * values);
    }
    else
    {
        for (uint32_t i = 0; i < count; ++i) { memcpy(v + (size_t)i * n, vertices[i], sizeof(sr_fixed_t) * n); }
    }
}

// The glyph a character is drawn with: characters the font doesn't have are drawn as spaces.
static inline const sr_glyph_t* sr_font_glyph(const sr_font_t* font, uint8_t* c)
{
    if (*c < font->first || *c > font->last) { *c = ' '; }
    return &font->glyphs[*c - font->first];
}

// Records text, laid out as sr_draw_text lays it out: as the glyphs it draws, or for more of
// them than SR_RECORD_TEXT_GLYPHS, as the text and its lines.
static void sr_record_text(sr_backbuffer_t* backbuffer, uint16_t checked, uint32_t length, const char* text, int16_t x, int16_t y, int16_t w, int16_t h, const sr_font_t* font, sr_pixel_t color)
{
    assert(font != NULL);
    if (length == 0) { return; }
    assert(text != NULL);

    // Laid out once, with sr_draw_text's arithmetic, for its size (as sr_font_text_size gives
    // it), where its glyphs draw, how many glyphs and lines it has, and the first
    // SR_RECORD_TEXT_GLYPHS glyphs. The font's fields are read once, as stores to the glyphs
    // could otherwise change them.
    const sr_glyph_t* const font_glyphs = font->glyphs;
    const uint32_t first = font->first;
    const uint32_t last = font->last;
    const int32_t y_advance = font->y_advance;
    sr_record_glyph_t placed[SR_RECORD_TEXT_GLYPHS];
    uint32_t glyph_count = 0;
    uint32_t line_count = 0;
    int32_t width = 0;
    int32_t box_x0 = INT32_MAX, box_y0 = INT32_MAX, box_x1 = INT32_MIN, box_y1 = INT32_MIN;
    int32_t cursor_x = x;
    int32_t cursor_y = y;
    int32_t line_y0 = INT32_MAX, line_y1 = INT32_MIN;
    for (uint32_t i = 0; i <= length; ++i)
    {
        uint32_t c = i < length ? (uint8_t)text[i] : '\n';
        if (c == '\n')
        {
            if (cursor_x - x > width) { width = cursor_x - x; }
            if (line_y0 <= line_y1) { ++line_count; }
            cursor_y += y_advance;
            cursor_x = x;
            line_y0 = INT32_MAX;
            line_y1 = INT32_MIN;
            continue;
        }
        if (c == '\r') { continue; }
        if (c < first || c > last) { c = ' '; }
        const sr_glyph_t* glyph = &font_glyphs[c - first];
        if (c != ' ' && glyph->width != 0 && glyph->height != 0)
        {
            const int32_t gx0 = cursor_x + glyph->x_offset;
            const int32_t gy0 = cursor_y + glyph->y_offset;
            const int32_t gx1 = (int32_t)(glyph->width - 1) + gx0;
            const int32_t gy1 = (int32_t)(glyph->height - 1) + gy0;
            if (gx0 < box_x0) { box_x0 = gx0; }
            if (gy0 < box_y0) { box_y0 = gy0; }
            if (gx1 > box_x1) { box_x1 = gx1; }
            if (gy1 > box_y1) { box_y1 = gy1; }
            if (gy0 < line_y0) { line_y0 = gy0; }
            if (gy1 > line_y1) { line_y1 = gy1; }
            if (glyph_count < SR_RECORD_TEXT_GLYPHS)
            {
                sr_record_glyph_t* g = &placed[glyph_count];
                g->glyph = (uint16_t)(glyph - font_glyphs);
                g->x = cursor_x;
                g->y = cursor_y;
            }
            ++glyph_count;
        }
        cursor_x += glyph->x_advance;
    }
    // Every line, the last included, moved the cursor down a line.
    const int16_t w_actual = (int16_t)width;
    const int16_t h_actual = (int16_t)(cursor_y - y);
    if (w == 0) { w = w_actual; }
    if (h == 0) { h = h_actual; }

    int32_t scissor_x0 = backbuffer->scissor_x0;
    int32_t scissor_y0 = backbuffer->scissor_y0;
    int32_t scissor_x1 = backbuffer->scissor_x1;
    int32_t scissor_y1 = backbuffer->scissor_y1;
    if (w < w_actual || h < h_actual)
    {
        // The text's rect cuts it short: record it with the scissor shrunk to the rect, as
        // sr_draw_text draws it.
        const int32_t x0 = x;
        const int32_t y0 = y - font->baseline;
        const int32_t x1 = x0 + w - 1;
        const int32_t y1 = y0 + h - 1;
        if (x0 > scissor_x1 || x1 < scissor_x0 || y0 > scissor_y1 || y1 < scissor_y0) { return; }
        if (x0 > scissor_x0) { scissor_x0 = x0; }
        if (y0 > scissor_y0) { scissor_y0 = y0; }
        if (x1 < scissor_x1) { scissor_x1 = x1; }
        if (y1 < scissor_y1) { scissor_y1 = y1; }
        checked = SR_CLIP_CHECKED_NONE;
    }
    if (glyph_count == 0) { return; }

    if (glyph_count <= SR_RECORD_TEXT_GLYPHS)
    {
        uint8_t* p = (uint8_t*)sr_record_call_scissor(backbuffer, sr_record_type_text_glyphs, checked, box_x0, box_y0, box_x1, box_y1,
            SR_RECORD_ALIGN(sizeof(sr_record_text_glyphs_t)) + sizeof(sr_record_glyph_t) * glyph_count,
            scissor_x0, scissor_y0, scissor_x1, scissor_y1);
        if (p == NULL) { return; }
        sr_record_text_glyphs_t* call = (sr_record_text_glyphs_t*)p;
        call->font = font;
        call->font_serial = font->serial;
        call->count = (uint16_t)glyph_count;
        call->color = color;
        memcpy(p + SR_RECORD_ALIGN(sizeof(sr_record_text_glyphs_t)), placed, sizeof(sr_record_glyph_t) * glyph_count);
        return;
    }

    const uint32_t lines_offset = SR_RECORD_ALIGN(sizeof(sr_record_text_lines_t));
    const uint32_t text_offset = lines_offset + SR_RECORD_ALIGN(sizeof(sr_record_text_line_t) * line_count);
    uint8_t* p = (uint8_t*)sr_record_call_scissor(backbuffer, sr_record_type_text_lines, checked, box_x0, box_y0, box_x1, box_y1,
        text_offset + length, scissor_x0, scissor_y0, scissor_x1, scissor_y1);
    if (p == NULL) { return; }
    sr_record_text_lines_t* call = (sr_record_text_lines_t*)p;
    call->font = font;
    call->font_serial = font->serial;
    call->length = length;
    call->line_count = (uint16_t)line_count;
    call->x = x;
    call->color = color;
    sr_record_text_line_t* lines = (sr_record_text_line_t*)(p + lines_offset);
    memcpy(p + text_offset, text, length);

    // Laid out again for the lines with glyphs, and the rows each one's glyphs draw in.
    uint32_t line = 0;
    uint32_t line_start = 0;
    cursor_y = y;
    line_y0 = INT32_MAX;
    line_y1 = INT32_MIN;
    for (uint32_t i = 0; i <= length; ++i)
    {
        uint32_t c = i < length ? (uint8_t)text[i] : '\n';
        if (c == '\n')
        {
            if (line_y0 <= line_y1)
            {
                sr_record_text_line_t* l = &lines[line++];
                l->start = line_start;
                l->length = i - line_start;
                l->y = cursor_y;
                l->y0 = sr_record_clamp16(line_y0);
                l->y1 = sr_record_clamp16(line_y1);
            }
            cursor_y += y_advance;
            line_start = i + 1;
            line_y0 = INT32_MAX;
            line_y1 = INT32_MIN;
            continue;
        }
        if (c == '\r') { continue; }
        if (c < first || c > last) { c = ' '; }
        const sr_glyph_t* glyph = &font_glyphs[c - first];
        if (c != ' ' && glyph->width != 0 && glyph->height != 0)
        {
            const int32_t gy0 = cursor_y + glyph->y_offset;
            const int32_t gy1 = (int32_t)(glyph->height - 1) + gy0;
            if (gy0 < line_y0) { line_y0 = gy0; }
            if (gy1 > line_y1) { line_y1 = gy1; }
        }
    }
    assert(line == line_count);
}

void sr_run_serial(sr_job_t job, void* data, uint32_t count)
{
    for (uint32_t index = 0; index < count; ++index) { job(data, index); }
}

// The probes that have run, each listed by the first thread to claim it. A slot is written after
// sr_probe_count claims it, so sr_probe() is read between runs.
static sr_probe_t* sr_probe_list[SR_PROBES_MAX];
static uint32_t sr_probe_count;

// Gives a probe its index, once. A thread that finds another giving it waits, a few instructions,
// so that no hook sees a probe without one.
static SR_NOINLINE void sr_probe_claim(sr_probe_t* probe)
{
    if (SR_ATOMIC_ADD32(&probe->claimed, 1u) == 1)
    {
        const uint32_t index = SR_ATOMIC_INCREMENT32(&sr_probe_count) - 1;
        if (index < SR_PROBES_MAX) { sr_probe_list[index] = probe; }
        // From UINT32_MAX, which wraps to the index.
        SR_ATOMIC_ADD32(&probe->index, index + 1);
    }
    else
    {
        while (SR_ATOMIC_ADD32(&probe->index, 0u) == UINT32_MAX) {}
    }
}

void sr_probe_begin(sr_probe_scope_t* scope, sr_probe_t* probe)
{
    if (SR_NEVER_TAKEN(probe->index == UINT32_MAX)) { sr_probe_claim(probe); }
    scope->probe = probe;
    scope->start = 0;
    scope->hook[0] = 0;
    scope->hook[1] = 0;
#if SR_PROBE_HOOKS
    sr_probe_hook_begin(scope);
#endif
#if SR_PROBES
    scope->start = SR_PROBE_TICKS();
#endif
}

void sr_probe_end(sr_probe_scope_t* scope)
{
#if SR_PROBES
    const uint32_t ticks = SR_PROBE_TICKS() - scope->start;
    sr_probe_t* probe = scope->probe;
    assert(probe != NULL);
    // Two halves with a carry, as the ESP32 has no 64-bit atomics: the addition that wraps the
    // low half is the one whose result is less than what it added.
    if (SR_ATOMIC_ADD32(&probe->ticks_low, ticks) < ticks) { SR_ATOMIC_ADD32(&probe->ticks_high, 1u); }
    SR_ATOMIC_ADD32(&probe->calls, 1u);
#endif
#if SR_PROBE_HOOKS
    sr_probe_hook_end(scope);
#endif
    scope->probe = NULL;
}

const sr_probe_t* sr_probe(uint32_t index)
{
    if (index >= sr_probe_count || index >= SR_PROBES_MAX) { return NULL; }
    sr_probe_t* probe = sr_probe_list[index];
    probe->ticks = ((uint64_t)probe->ticks_high << 32) | probe->ticks_low;
    return probe;
}

void sr_probes_reset(void)
{
    for (uint32_t i = 0; i < sr_probe_count && i < SR_PROBES_MAX; ++i)
    {
        sr_probe_t* probe = sr_probe_list[i];
        probe->ticks = 0;
        probe->ticks_low = 0;
        probe->ticks_high = 0;
        probe->calls = 0;
    }
}

bool sr_draw_callback(sr_backbuffer_t* backbuffer, int16_t y0, int16_t y1, sr_draw_callback_t draw, const void* data, uint32_t size)
{
    assert(backbuffer != NULL);
    assert(draw != NULL);
    assert(data != NULL || size == 0);

    sr_backbuffer_drawing(backbuffer);
    if (!sr_backbuffer_is_recording(backbuffer))
    {
        draw(backbuffer, data);
        return true;
    }

    uint8_t* p = (uint8_t*)sr_record_call(backbuffer, sr_record_type_callback, SR_CLIP_CHECKED_NONE, 0, y0, backbuffer->width - 1, y1, SR_RECORD_ALIGN(sizeof(sr_record_callback_t)) + size);
    if (p == NULL) { return false; }
    sr_record_callback_t* call = (sr_record_callback_t*)p;
    call->draw = draw;
    call->size = size;
    if (size > 0) { memcpy(p + SR_RECORD_ALIGN(sizeof(sr_record_callback_t)), data, size); }
    return true;
}

static void sr_recorder_destroy(sr_recorder_t* recorder)
{
    sr_allocator_t allocator = recorder->allocator;
    if (recorder->data != NULL) { allocator.free(allocator.data, recorder->data); }
    if (recorder->bands != NULL)
    {
        for (uint32_t band = 0; band < recorder->band_capacity; ++band)
        {
            if (recorder->bands[band].calls != NULL) { allocator.free(allocator.data, recorder->bands[band].calls); }
        }
        allocator.free(allocator.data, recorder->bands);
    }
    allocator.free(allocator.data, recorder);
}

// A banded display's recording, filing calls drawn into its backbuffer under bands of band_rows
// rows of h.
static sr_recorder_t* sr_recorder_create(uint16_t h, uint16_t band_rows, sr_allocator_t allocator)
{
    assert(h > 0 && band_rows > 0 && band_rows <= h);
    assert(allocator.allocate != NULL && allocator.free != NULL);
    sr_recorder_t* recorder = (sr_recorder_t*)allocator.allocate(allocator.data, sizeof(sr_recorder_t));
    const uint32_t band_count = (uint32_t)((h + band_rows - 1) / band_rows);
    sr_recorder_band_t* bands = (sr_recorder_band_t*)allocator.allocate(allocator.data, sizeof(sr_recorder_band_t) * band_count);
    if (recorder == NULL || bands == NULL)
    {
        if (recorder != NULL) { allocator.free(allocator.data, recorder); }
        if (bands != NULL) { allocator.free(allocator.data, bands); }
        return NULL;
    }

    for (uint32_t band = 0; band < band_count; ++band)
    {
        bands[band].calls = NULL;
        bands[band].count = 0;
        bands[band].capacity = 0;
        bands[band].hash = 0;
        bands[band].shown_hash = 0;
        bands[band].changed = false;
    }
    recorder->data = NULL;
    recorder->size = 0;
    recorder->capacity = 0;
    recorder->bands = bands;
    recorder->band_count = band_count;
    recorder->band_capacity = band_count;
    sr_recorder_set_band_rows(recorder, band_rows);
    recorder->overflowed = false;
    recorder->allocator = allocator;
    return recorder;
}

// Discards what a recorder holds, keeping its memory.
static void sr_recorder_reset(sr_recorder_t* recorder)
{
    assert(recorder != NULL);
    recorder->size = 0;
    for (uint32_t band = 0; band < recorder->band_count; ++band) { recorder->bands[band].count = 0; }
    recorder->overflowed = false;
}

uint16_t sr_backbuffer_band_rows(const sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);
    if (sr_backbuffer_is_recording(backbuffer)) { return backbuffer->display->recorder->band_rows; }
    return backbuffer->band_row_count != 0 ? backbuffer->band_row_count : backbuffer->height;
}

void sr_backbuffer_destroy(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);
    // Its display destroys it, after running what was deferred into it.
    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_discard); }

    sr_backbuffer_created_t* created = (sr_backbuffer_created_t*)backbuffer;
    if ((backbuffer->type & sr_backbuffer_type_external) == 0)
    {
        assert(backbuffer->buffer != NULL);
        assert(created->pixel_allocator.free != NULL);
        created->pixel_allocator.free(created->pixel_allocator.data, backbuffer->buffer);
    }

    const sr_allocator_t allocator = created->allocator;
    assert(allocator.free != NULL);
    allocator.free(allocator.data, created);
}

void sr_scissor_reset(sr_backbuffer_t* backbuffer)
{
    assert(backbuffer != NULL);

    backbuffer->scissor_x0 = 0;
    backbuffer->scissor_y0 = backbuffer->band_first_row;
    backbuffer->scissor_x1 = backbuffer->width - 1;
    backbuffer->scissor_y1 = sr_backbuffer_band_last_row(backbuffer);
}

void sr_scissor(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h)
{
    assert(backbuffer != NULL);

    // Work with exclusive right/bottom edges, so a negative size is just the same
    // rect given from its other corner and a zero size is empty.
    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x0 + w;
    int32_t y1 = y0 + h;

    if (x0 > x1) { int32_t tmp = x1; x1 = x0; x0 = tmp; }
    if (y0 > y1) { int32_t tmp = y1; y1 = y0; y0 = tmp; }

    if (x0 < 0) { x0 = 0; }
    if (y0 < backbuffer->band_first_row) { y0 = backbuffer->band_first_row; }
    if (x1 > backbuffer->width) { x1 = backbuffer->width; }
    if (y1 > sr_backbuffer_band_last_row(backbuffer) + 1) { y1 = sr_backbuffer_band_last_row(backbuffer) + 1; }

    if (x0 >= x1 || y0 >= y1)
    {
        // Empty: one canonical form, inverted on both axes (see sr_scissor_is_empty).
        backbuffer->scissor_x0 = 0;
        backbuffer->scissor_y0 = 0;
        backbuffer->scissor_x1 = -1;
        backbuffer->scissor_y1 = -1;
        return;
    }

    backbuffer->scissor_x0 = (int16_t)x0;
    backbuffer->scissor_y0 = (int16_t)y0;
    backbuffer->scissor_x1 = (int16_t)(x1 - 1);
    backbuffer->scissor_y1 = (int16_t)(y1 - 1);
}

static inline void sr_draw_pixel_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x, int32_t y, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;
    *(sr_pixel_t*)buffer = color;
}

// sr_draw_pixel, clipped and drawn (it doesn't record). The shapes draw their pixels and rows
// with this and the other _clip functions, or the _noclip ones, all with 32-bit coordinates.
static void sr_draw_pixel_clip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x, int32_t y, sr_pixel_t color)
{
    SR_UNUSED(checked);
    assert(backbuffer != NULL);

    if (x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1 && y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1)
    {
        sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x, y, color);
    }
}

void sr_draw_pixel(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const int16_t v[2] = { x, y };
        sr_record_shape(backbuffer, sr_record_type_pixel, flags, x, y, x, y, color, 2, v);
        return;
    }

    sr_draw_pixel_clip(backbuffer, flags, x, y, color);
}

static inline void sr_draw_line_horizontal_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 <= x1);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0);
    buffer += sizeof(sr_pixel_t) * x0;

    sr_fill_span((sr_pixel_t*)buffer, (uint32_t)(x1 - x0) + 1, color);
}

void sr_clear(sr_backbuffer_t* backbuffer, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_shape(backbuffer, sr_record_type_clear, SR_CLIP_CHECKED_ALL, backbuffer->scissor_x0, backbuffer->scissor_y0, backbuffer->scissor_x1, backbuffer->scissor_y1, color, 0, NULL);
        return;
    }

    if (sr_scissor_is_empty(backbuffer)) { return; }

    int32_t x0 = backbuffer->scissor_x0;
    int32_t y0 = backbuffer->scissor_y0;
    int32_t x1 = backbuffer->scissor_x1;
    int32_t y1 = backbuffer->scissor_y1;

    // Find the first row once, then step a pitch per row.
    const int32_t pitch = backbuffer->pitch;
    const uint32_t width = (uint32_t)(x1 - x0) + 1;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0) + sizeof(sr_pixel_t) * x0;
    for (; y0 <= y1; ++y0, buffer += pitch)
    {
        sr_fill_span((sr_pixel_t*)buffer, width, color);
    }
}

// Whether a pixel is inside the backbuffer's scissor rect (never, for an empty one).
static inline bool sr_scissor_contains(const sr_backbuffer_t* backbuffer, int32_t x, int32_t y)
{
    return x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1 && y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1;
}

static inline uint16_t sr_scissor_test_rect(sr_backbuffer_t* backbuffer, uint16_t* checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    assert(backbuffer != NULL);
    assert(checked != NULL);

    assert(x0 <= x1);
    assert(y0 <= y1);

    uint32_t clip = SR_CLIP_CHECKED_NONE;

    if ((*checked & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL)
    {
        if (sr_scissor_is_empty(backbuffer)) { return SR_CLIP_REJECTED; }

        if ((*checked & SR_CLIP_CHECKED_LEFT) == 0)
        {
            if (x1 < backbuffer->scissor_x0) { return SR_CLIP_REJECTED; }
            if (x0 >= backbuffer->scissor_x0) { *checked |= SR_CLIP_CHECKED_LEFT; } else { clip |= SR_CLIP_CHECKED_LEFT; }
        }
        if ((*checked & SR_CLIP_CHECKED_TOP) == 0)
        {
            if (y1 < backbuffer->scissor_y0) { return SR_CLIP_REJECTED; }
            if (y0 >= backbuffer->scissor_y0) { *checked |= SR_CLIP_CHECKED_TOP; } else { clip |= SR_CLIP_CHECKED_TOP; }
        }
        if ((*checked & SR_CLIP_CHECKED_RIGHT) == 0)
        {
            if (x0 > backbuffer->scissor_x1) { return SR_CLIP_REJECTED; }
            if (x1 <= backbuffer->scissor_x1) { *checked |= SR_CLIP_CHECKED_RIGHT; } else { clip |= SR_CLIP_CHECKED_RIGHT; }
        }
        if ((*checked & SR_CLIP_CHECKED_BOTTOM) == 0)
        {
            if (y0 > backbuffer->scissor_y1) { return SR_CLIP_REJECTED; }
            if (y1 <= backbuffer->scissor_y1) { *checked |= SR_CLIP_CHECKED_BOTTOM; } else { clip |= SR_CLIP_CHECKED_BOTTOM; }
        }
    }

    return clip;
}

uint16_t sr_scissor_check_rect(sr_backbuffer_t* backbuffer, int16_t x, int16_t y, int16_t w, int16_t h)
{
    assert(backbuffer != NULL);

    uint16_t checked = SR_CLIP_CHECKED_NONE;
    sr_scissor_test_rect(backbuffer, &checked, x, y, x + w - 1, y + h - 1);
    return checked;
}

static inline void sr_scissor_clip_rect(sr_backbuffer_t* backbuffer, uint16_t clip, int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1)
{
    assert(backbuffer != NULL);

    if ((clip & SR_CLIP_CHECKED_LEFT  ) != 0) { *x0 = backbuffer->scissor_x0; }
    if ((clip & SR_CLIP_CHECKED_TOP   ) != 0) { *y0 = backbuffer->scissor_y0; }
    if ((clip & SR_CLIP_CHECKED_RIGHT ) != 0) { *x1 = backbuffer->scissor_x1; }
    if ((clip & SR_CLIP_CHECKED_BOTTOM) != 0) { *y1 = backbuffer->scissor_y1; }
}

static inline void sr_scissor_clip_rect_rect(
    sr_backbuffer_t* backbuffer, uint16_t clip,
    int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1,
    int32_t* src_x0, int32_t* src_y0, int32_t* src_x1, int32_t* src_y1)
{
    assert(backbuffer != NULL);

    int32_t b;
    if ((clip & SR_CLIP_CHECKED_LEFT  ) != 0) { b = backbuffer->scissor_x0; *src_x0 += b - *x0; *x0 = b; }
    if ((clip & SR_CLIP_CHECKED_TOP   ) != 0) { b = backbuffer->scissor_y0; *src_y0 += b - *y0; *y0 = b; }
    if ((clip & SR_CLIP_CHECKED_RIGHT ) != 0) { b = backbuffer->scissor_x1; *src_x1 -= *x1 - b; *x1 = b; }
    if ((clip & SR_CLIP_CHECKED_BOTTOM) != 0) { b = backbuffer->scissor_y1; *src_y1 -= *y1 - b; *y1 = b; }
}

// sr_draw_line_horizontal, clipped and drawn (see sr_draw_pixel_clip).
static void sr_draw_line_horizontal_clip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (x0 > x1) { int32_t tmp = x1; x1 = x0; x0 = tmp; }

    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y0);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x1, &y0); }

    sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
}

void sr_draw_line_horizontal(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const int16_t v[3] = { x0, y0, x1 };
        sr_record_shape(backbuffer, sr_record_type_line_horizontal, flags, x0, y0, x1, y0, color, 3, v);
        return;
    }

    sr_draw_line_horizontal_clip(backbuffer, flags, x0, y0, x1, color);
}

static inline void sr_draw_line_vertical_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(y0 <= y1);
    assert(x0 >= backbuffer->scissor_x0 && x0 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0);
    buffer += sizeof(sr_pixel_t) * x0;

    int32_t dy = y1 - y0 + 1;
    for (int32_t i = 0; i < dy; ++i, buffer += pitch)
    {
        *(sr_pixel_t*)buffer = color;
    }
}

// sr_draw_line_vertical, clipped and drawn (see sr_draw_pixel_clip).
static void sr_draw_line_vertical_clip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (y0 > y1) { int32_t tmp = y1; y1 = y0; y0 = tmp; }

    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x0, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x0, &y1); }

    sr_draw_line_vertical_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, y1, color);
}

void sr_draw_line_vertical(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const int16_t v[3] = { x0, y0, y1 };
        sr_record_shape(backbuffer, sr_record_type_line_vertical, flags, x0, y0, x0, y1, color, 3, v);
        return;
    }

    sr_draw_line_vertical_clip(backbuffer, flags, x0, y0, y1, color);
}

#if SR_ANTIALIAS
static bool sr_scissor_clip_line(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1)
{
    assert(backbuffer != NULL);

    int32_t x_min = backbuffer->scissor_x0;
    int32_t y_min = backbuffer->scissor_y0;
    int32_t x_max = backbuffer->scissor_x1;
    int32_t y_max = backbuffer->scissor_y1;

    // Cohen-Sutherland line clipping
    int32_t clipcode0 = SR_CLIP_CHECKED_NONE;
    int32_t clipcode1 = SR_CLIP_CHECKED_NONE;

    if ((checked & SR_CLIP_CHECKED_LEFT) == 0)
    {
        if (*x0 < x_min) { clipcode0 |= SR_CLIP_CHECKED_LEFT; }
        if (*x1 < x_min) { clipcode1 |= SR_CLIP_CHECKED_LEFT; }
    }

    if ((checked & SR_CLIP_CHECKED_TOP) == 0)
    {
        if (*y0 < y_min) { clipcode0 |= SR_CLIP_CHECKED_TOP; }
        if (*y1 < y_min) { clipcode1 |= SR_CLIP_CHECKED_TOP; }
    }

    if ((checked & SR_CLIP_CHECKED_RIGHT) == 0)
    {
        if (*x0 > x_max) { clipcode0 |= SR_CLIP_CHECKED_RIGHT; }
        if (*x1 > x_max) { clipcode1 |= SR_CLIP_CHECKED_RIGHT; }
    }

    if ((checked & SR_CLIP_CHECKED_BOTTOM) == 0)
    {
        if (*y0 > y_max) { clipcode0 |= SR_CLIP_CHECKED_BOTTOM; }
        if (*y1 > y_max) { clipcode1 |= SR_CLIP_CHECKED_BOTTOM; }
    }

    for (;;)
    {
        if (clipcode0 == SR_CLIP_CHECKED_NONE && clipcode1 == SR_CLIP_CHECKED_NONE)
        {
            // Trivial accept
            return false;
        }

        if ((clipcode0 & clipcode1) != SR_CLIP_CHECKED_NONE)
        {
            // Trivial reject
            return true;
        }

        int32_t clipcode = clipcode0 != 0 ? clipcode0 : clipcode1;
        int32_t new_clipcode = SR_CLIP_CHECKED_NONE;
        int32_t x, y;

        if (clipcode & SR_CLIP_CHECKED_LEFT)
        {
            y = *y0 + (*y1 - *y0) * (x_min - *x0) / (*x1 - *x0);
            if (y < y_min) { new_clipcode |= SR_CLIP_CHECKED_TOP; } else if (y > y_max) { new_clipcode |= SR_CLIP_CHECKED_BOTTOM; }
            x = x_min;
        }
        else if (clipcode & SR_CLIP_CHECKED_TOP)
        {
            x = *x0 + (*x1 - *x0) * (y_min - *y0) / (*y1 - *y0);
            if (x < x_min) { new_clipcode |= SR_CLIP_CHECKED_LEFT; } else if (x > x_max) { new_clipcode |= SR_CLIP_CHECKED_RIGHT; }
            y = y_min;
        }
        else if (clipcode & SR_CLIP_CHECKED_RIGHT)
        {
            y = *y0 + (*y1 - *y0) * (x_max - *x0) / (*x1 - *x0);
            if (y < y_min) { new_clipcode |= SR_CLIP_CHECKED_TOP; } else if (y > y_max) { new_clipcode |= SR_CLIP_CHECKED_BOTTOM; }
            x = x_max;
        }
        else
        {
            // The only bit left (clipcode isn't 0).
            assert(clipcode == SR_CLIP_CHECKED_BOTTOM);
            x = *x0 + (*x1 - *x0) * (y_max - *y0) / (*y1 - *y0);
            if (x < x_min) { new_clipcode |= SR_CLIP_CHECKED_LEFT; } else if (x > x_max) { new_clipcode |= SR_CLIP_CHECKED_RIGHT; }
            y = y_max;
        }

        if (clipcode == clipcode0)
        {
            *x0 = x;
            *y0 = y;
            clipcode0 = new_clipcode;
        }
        else
        {
            *x1 = x;
            *y1 = y;
            clipcode1 = new_clipcode;
        }
    }

    return false;
}
#endif

// A line is drawn as steps k = 0..d_major along its major axis. By step k it has moved
// n(k) = floor((k * num + off) / den) pixels along its minor axis, where num, off and
// den describe the stepping rule in use (Bresenham or antialiased).
//
// Clipping narrows the range of steps to those whose pixels are inside the scissor
// (given per axis as [lo, hi]) instead of moving the end points, so the pixels that
// remain are exactly the ones the unclipped line would have drawn.
//
// The major axis needs no division. The minor axis needs one at each side of its range
// that cuts the line (n_end is n(d_major), where the line ends): a band cutting across a
// line whose major axis is y needs none.
// Returns false if no step is visible.
static bool sr_line_clip_steps(
    int32_t major0, int32_t s_major, int32_t major_lo, int32_t major_hi,
    int32_t minor0, int32_t s_minor, int32_t minor_lo, int32_t minor_hi,
    int32_t d_major, int32_t n_end, int32_t num, int32_t off, int32_t den,
    int32_t* k0, int32_t* k1)
{
    assert(num > 0 && den > off && off >= 0 && n_end >= 0);
    assert(k0 != NULL);
    assert(k1 != NULL);

    int64_t lo = 0;
    int64_t hi = d_major;

    // Major axis: the pixel at step k is major0 + s_major * k.
    int64_t first = s_major > 0 ? (int64_t)major_lo - major0 : (int64_t)major0 - major_hi;
    int64_t last = s_major > 0 ? (int64_t)major_hi - major0 : (int64_t)major0 - major_lo;
    if (first > lo) { lo = first; }
    if (last < hi) { hi = last; }

    // Minor axis: the pixel at step k is minor0 + s_minor * n(k), and n(k) never decreases
    // from n(0) = 0 to n_end.
    int64_t n_lo = s_minor > 0 ? (int64_t)minor_lo - minor0 : (int64_t)minor0 - minor_hi;
    int64_t n_hi = s_minor > 0 ? (int64_t)minor_hi - minor0 : (int64_t)minor0 - minor_lo;
    if (n_hi < 0 || n_lo > n_end) { return false; }

    // The first k with n(k) >= n, for n in [1, n_end + 1], is a rounded-up division. A line
    // that fits the screen divides in 32 bits, which the ESP32 does in hardware, where 64
    // bits is a library call.
    bool narrow = (int64_t)(n_end + 1) * den + num <= INT32_MAX;
    if (n_lo > 0)
    {
        first = narrow
            ? ((int32_t)n_lo * den - off + num - 1) / num
            : (n_lo * den - off + num - 1) / num;
        if (first > lo) { lo = first; }
    }
    if (n_hi < n_end)
    {
        // The last k with n(k) <= n_hi: one before the first k with n(k) >= n_hi + 1.
        last = (narrow
            ? ((int32_t)(n_hi + 1) * den - off + num - 1) / num
            : ((n_hi + 1) * den - off + num - 1) / num) - 1;
        if (last < hi) { hi = last; }
    }

    if (lo > hi) { return false; }

    *k0 = (int32_t)lo;
    *k1 = (int32_t)hi;
    return true;
}

// Draw a line that is neither horizontal nor vertical; with clip set, only the part of
// it that is inside the scissor.
static void sr_draw_line_steps(sr_backbuffer_t* backbuffer, bool clip, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    int32_t dx = (int32_t)x1 - x0;
    int32_t dy = (int32_t)y1 - y0;
    assert(dx != 0 && dy != 0);

    int32_t sx; if (dx < 0) { dx = -dx; sx = -1; } else { sx = 1; }
    int32_t sy; if (dy < 0) { dy = -dy; sy = -1; } else { sy = 1; }

    // Bresenham along the major axis (x for a diagonal): by step k the line has moved
    // floor((2 * k * d_minor + d_major) / (2 * d_major)) pixels along the minor axis.
    bool x_major = dx >= dy;
    int32_t d_major = x_major ? dx : dy;
    int32_t d_minor = x_major ? dy : dx;
    int32_t d_major2 = d_major * 2;
    int32_t d_minor2 = d_minor * 2;

    int32_t k0 = 0;
    int32_t k1 = d_major;
    if (clip)
    {
        bool visible = x_major
            ? sr_line_clip_steps(x0, sx, backbuffer->scissor_x0, backbuffer->scissor_x1, y0, sy, backbuffer->scissor_y0, backbuffer->scissor_y1, d_major, d_minor, d_minor2, d_major, d_major2, &k0, &k1)
            : sr_line_clip_steps(y0, sy, backbuffer->scissor_y0, backbuffer->scissor_y1, x0, sx, backbuffer->scissor_x0, backbuffer->scissor_x1, d_major, d_minor, d_minor2, d_major, d_major2, &k0, &k1);
        if (!visible) { return; }
    }

    // Start at step k0, with the error term the stepping below would have reached there.
    int32_t n0 = 0;
    int32_t fraction = d_minor2 - d_major;
    if (k0 != 0)
    {
        if (d_major < (1 << 15))
        {
            // Shorter than 32768 pixels: (k0 + 1) * d_minor2 + d_major fits 32 bits, and the
            // ESP32 divides those in hardware (see sr_line_clip_steps).
            n0 = (k0 * d_minor2 + d_major) / d_major2;
            fraction = (k0 + 1) * d_minor2 - d_major - n0 * d_major2;
        }
        else
        {
            n0 = (int32_t)(((int64_t)k0 * d_minor2 + d_major) / d_major2);
            fraction = (int32_t)((int64_t)(k0 + 1) * d_minor2 - d_major - (int64_t)n0 * d_major2);
        }
    }

    int32_t x = x0 + sx * (x_major ? k0 : n0);
    int32_t y = y0 + sy * (x_major ? n0 : k0);
    assert(x >= backbuffer->scissor_x0 && x <= backbuffer->scissor_x1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    int32_t pixel = (int32_t)sizeof(sr_pixel_t) * sx;
    int32_t pitch = (int32_t)backbuffer->pitch * sy;
    int32_t major_step = x_major ? pixel : pitch;
    int32_t minor_step = x_major ? pitch : pixel;

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    *(sr_pixel_t*)buffer = color;

    if (d_minor == d_major)
    {
        // A diagonal steps along both axes every time.
        int32_t step = major_step + minor_step;
        for (int32_t count = k1 - k0; count > 0; --count)
        {
            buffer += step;
            *(sr_pixel_t*)buffer = color;
        }
        return;
    }

    for (int32_t count = k1 - k0; count > 0; --count)
    {
        if (fraction >= 0)
        {
            buffer += minor_step;
            fraction -= d_major2;
        }
        buffer += major_step;
        fraction += d_minor2;

        *(sr_pixel_t*)buffer = color;
    }
}

static void sr_draw_line_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    if (y0 == y1)
    {
        if (x1 < x0) { int32_t tmp = x1; x1 = x0; x0 = tmp; }
        sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, color);
        return;
    }

    if (x0 == x1)
    {
        if (y1 < y0) { int32_t tmp = y1; y1 = y0; y0 = tmp; }
        sr_draw_line_vertical_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, y1, color);
        return;
    }

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 >= backbuffer->scissor_x0 && x0 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);
    assert(x1 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y1 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    sr_draw_line_steps(backbuffer, false, x0, y0, x1, y1, color);
}

// A colour from sr_coverage_spread blended over a pixel by coverage, from 0, which keeps the
// pixel, to SR_COVERAGE_FULL, which replaces it. Each channel becomes
// (color * coverage + pixel * (SR_COVERAGE_FULL - coverage)) >> SR_COVERAGE_BITS, worked out as
// pixel + (color - pixel) * coverage >> SR_COVERAGE_BITS on the channels side by side: a negative
// difference borrows from the spare bits above its channel, and the mask clears them again
// (checked against the per-channel sum for every pair of channel values and coverage).
static SR_ALWAYS_INLINE sr_pixel_t sr_blend_coverage(uint32_t color, sr_pixel_t pixel, uint32_t coverage)
{
    assert(coverage <= SR_COVERAGE_FULL);
#if defined(SR_PIXEL_XRGB8888)
    const uint32_t p_rb = (uint32_t)pixel & SR_COVERAGE_MASK_RB;
    const uint32_t p_g = (uint32_t)pixel & SR_COVERAGE_MASK_G;
    const uint32_t rb = ((((color & SR_COVERAGE_MASK_RB) - p_rb) * coverage >> SR_COVERAGE_BITS) + p_rb) & SR_COVERAGE_MASK_RB;
    const uint32_t g = ((((color & SR_COVERAGE_MASK_G) - p_g) * coverage >> SR_COVERAGE_BITS) + p_g) & SR_COVERAGE_MASK_G;
    return (sr_pixel_t)(rb | g);
#else
    const uint32_t bg = sr_coverage_spread(pixel);
    return (sr_pixel_t)sr_spread_fold((((color - bg) * coverage >> SR_COVERAGE_BITS) + bg) & SR_COVERAGE_MASK);
#endif
}

#if SR_ANTIALIAS
// Draw an antialiased line that is not horizontal, vertical or diagonal; with clip set,
// only the part of it that is inside the scissor.
static void sr_draw_aa_line_steps(sr_backbuffer_t* backbuffer, bool clip, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    int32_t dx = (int32_t)x1 - x0;
    int32_t dy = (int32_t)y1 - y0;

    int32_t sx; if (dx < 0) { dx = -dx; sx = -1; } else { sx = 1; }
    int32_t sy; if (dy < 0) { dy = -dy; sy = -1; } else { sy = 1; }
    assert(dx != 0 && dy != 0 && dx != dy);

    bool x_major = dx > dy;
    int32_t d_major = x_major ? dx : dy;
    int32_t d_minor = x_major ? dy : dx;
    int32_t s_major = x_major ? sx : sy;
    int32_t s_minor = x_major ? sy : sx;
    int32_t major0 = x_major ? x0 : y0;
    int32_t minor0 = x_major ? y0 : x0;
    int32_t major_lo = x_major ? backbuffer->scissor_x0 : backbuffer->scissor_y0;
    int32_t major_hi = x_major ? backbuffer->scissor_x1 : backbuffer->scissor_y1;
    int32_t minor_lo = x_major ? backbuffer->scissor_y0 : backbuffer->scissor_x0;
    int32_t minor_hi = x_major ? backbuffer->scissor_y1 : backbuffer->scissor_x1;

    // How far the minor axis advances per step, so by step k the line has moved
    // floor(k * adjust) pixels along it and the fraction left over is the error.
    // The step is rounded up so the minor axis advances exactly d_minor times by the
    // end of the line; truncating left it one step short of the end point whenever the
    // ratio wasn't exact. The total overshoot stays below one step as long as the major
    // axis is shorter than 1 << SR_FIXED_SHIFT pixels.
    sr_fixed_t adjust = (SR_INT32_TO_FIXED(d_minor) + d_major - 1) / d_major;

    int32_t k0 = 0;
    int32_t k1 = d_major;
    // Whether the scissor cuts the line on its minor axis, so each pixel needs checking.
    bool clip_minor = false;
    if (clip)
    {
        // The stepping stays on the line only while it is this short (see adjust above), so
        // it ends d_minor pixels along the minor axis; longer lines have their end points
        // clipped instead (see sr_draw_aa_line_clip).
        assert(d_major < SR_FIXED_1);

        // Each step also blends a neighbour pixel one minor-axis step further on, so a
        // step is needed when either pixel is inside the scissor: widen the minor range
        // by one pixel on the side the neighbours come from.
        int32_t lo = s_minor > 0 ? minor_lo - 1 : minor_lo;
        int32_t hi = s_minor > 0 ? minor_hi : minor_hi + 1;
        if (!sr_line_clip_steps(major0, s_major, major_lo, major_hi, minor0, s_minor, lo, hi, d_major, d_minor, adjust, 0, SR_FIXED_1, &k0, &k1)) { return; }

        int32_t minor1 = minor0 + s_minor * d_minor;
        clip_minor = minor0 < minor_lo || minor0 > minor_hi || minor1 < minor_lo || minor1 > minor_hi;
    }

    int32_t pixel = (int32_t)sizeof(sr_pixel_t) * sx;
    int32_t pitch = (int32_t)backbuffer->pitch * sy;
    int32_t major_step = x_major ? pixel : pitch;
    int32_t minor_step = x_major ? pitch : pixel;

    // Rows are counted from the first one the buffer holds (see sr_backbuffer_row).
    uint8_t* base = backbuffer->buffer;
    int32_t band_first_row = backbuffer->band_first_row;

    const uint32_t spread = sr_coverage_spread(color);

    int32_t k = k0;
    if (k == 0)
    {
        // The start point is drawn solid.
        if (minor0 >= minor_lo && minor0 <= minor_hi)
        {
            *(sr_pixel_t*)(base + (int32_t)backbuffer->pitch * (y0 - band_first_row) + (int32_t)sizeof(sr_pixel_t) * x0) = color;
        }
        if (++k > k1) { return; }
    }

    // The state at step k, as the stepping below would have reached it.
    int64_t total = (int64_t)k * adjust;
    sr_fixed_t error = (sr_fixed_t)(total & SR_FIXED_FRAC_MASK);
    int32_t major = major0 + s_major * k;
    int32_t minor = minor0 + s_minor * (int32_t)(total >> SR_FIXED_SHIFT);

    // The pixel is tracked as an offset rather than a pointer: when clipping, a pixel
    // can be one step outside the scissor (only its neighbour is drawn), which can be
    // outside the buffer too.
    int32_t offset = (int32_t)backbuffer->pitch * ((x_major ? minor : major) - band_first_row) + (int32_t)sizeof(sr_pixel_t) * (x_major ? major : minor);

    if (!clip_minor && d_major < SR_FIXED_1)
    {
        // Not cut on the minor axis and short enough for the stepping to stay between the
        // end points (see adjust above): every pixel from step k on is inside the scissor,
        // and only a neighbour past the scissor's far edge on the minor axis can be outside it.
        int32_t minor_out = s_minor > 0 ? minor_hi + 1 : minor_lo - 1;
        uint8_t* buffer = base + offset;
        for (int32_t count = k1 - k; ; --count)
        {
            assert(error >= 0 && error < SR_FIXED_1);
            uint32_t e1 = (uint32_t)error >> (SR_FIXED_SHIFT - SR_COVERAGE_BITS);
            uint32_t e0 = SR_COVERAGE_FULL - e1;
            *(sr_pixel_t*)buffer = sr_blend_coverage(spread, *(sr_pixel_t*)buffer, e0);
            if (e1 != 0 && minor + s_minor != minor_out)
            {
                sr_pixel_t* p = (sr_pixel_t*)(buffer + minor_step);
                *p = sr_blend_coverage(spread, *p, e1);
            }

            if (count == 0) { break; }

            error += adjust;
            if (error >= SR_FIXED_1)
            {
                buffer += minor_step;
                minor += s_minor;
                error -= SR_FIXED_1;
            }
            buffer += major_step;
        }
        return;
    }

    for (;;)
    {
        // The pixel and its neighbour share the color by how far the line is between
        // them. Either is skipped when it is outside the scissor (or, for the neighbour,
        // at no coverage).
        assert(error >= 0 && error < SR_FIXED_1);
        uint32_t e1 = (uint32_t)error >> (SR_FIXED_SHIFT - SR_COVERAGE_BITS);
        uint32_t e0 = SR_COVERAGE_FULL - e1;
        if (minor >= minor_lo && minor <= minor_hi)
        {
            sr_pixel_t* p = (sr_pixel_t*)(base + offset);
            *p = sr_blend_coverage(spread, *p, e0);
        }
        int32_t neighbour = minor + s_minor;
        if (e1 != 0 && neighbour >= minor_lo && neighbour <= minor_hi)
        {
            sr_pixel_t* p = (sr_pixel_t*)(base + offset + minor_step);
            *p = sr_blend_coverage(spread, *p, e1);
        }

        if (k == k1) { break; }
        ++k;

        error += adjust;
        if (error >= SR_FIXED_1)
        {
            offset += minor_step;
            minor += s_minor;
            error -= SR_FIXED_1;
        }
        offset += major_step;
    }
}

static void sr_draw_aa_line_clip(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color);
#endif

// sr_draw_line, clipped and drawn (see sr_draw_pixel_clip): antialiased with SR_DRAW_ANTIALIAS.
static void sr_draw_line_clip(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        sr_draw_aa_line_clip(backbuffer, flags, x0, y0, x1, y1, color);
        return;
    }
#endif

    if ((flags & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL)
    {
        sr_draw_line_noclip(backbuffer, flags, x0, y0, x1, y1, color);
    }
    else if (sr_scissor_contains(backbuffer, x0, y0) && sr_scissor_contains(backbuffer, x1, y1))
    {
        // Both end points inside, so the whole line is: draw it without clipping, which
        // steps exactly as the clipped line would.
        sr_draw_line_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, color);
    }
    else if (y0 == y1)
    {
        sr_draw_line_horizontal_clip(backbuffer, flags, x0, y0, x1, color);
    }
    else if (x0 == x1)
    {
        sr_draw_line_vertical_clip(backbuffer, flags, x0, y0, y1, color);
    }
    else if (!sr_scissor_is_empty(backbuffer))
    {
        sr_draw_line_steps(backbuffer, true, x0, y0, x1, y1, color);
    }
}

void sr_draw_line(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        // Antialiased lines can blend a pixel either side of the line.
        const int32_t pad = (SR_ANTIALIAS && (flags & SR_DRAW_ANTIALIAS) != 0) ? 1 : 0;
        const int16_t v[4] = { x0, y0, x1, y1 };
        sr_record_shape(backbuffer, sr_record_type_line, flags, (x0 < x1 ? x0 : x1) - pad, (y0 < y1 ? y0 : y1) - pad,
                        (x0 < x1 ? x1 : x0) + pad, (y0 < y1 ? y1 : y0) + pad, color, 4, v);
        return;
    }

    sr_draw_line_clip(backbuffer, flags, x0, y0, x1, y1, color);
}

#if SR_ANTIALIAS
// sr_draw_line with SR_DRAW_ANTIALIAS, clipped and drawn (see sr_draw_pixel_clip).
static void sr_draw_aa_line_clip(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    int32_t dx = (int32_t)x1 - x0; if (dx < 0) { dx = -dx; }
    int32_t dy = (int32_t)y1 - y0; if (dy < 0) { dy = -dy; }

    if (dx == 0 || dy == 0 || dx == dy)
    {
        // Horizontal, vertical and diagonal lines have no partially covered pixels.
        sr_draw_line_clip(backbuffer, (uint16_t)(flags & ~SR_DRAW_ANTIALIAS), x0, y0, x1, y1, color);
        return;
    }

    // Both end points inside means the whole line is, and it steps exactly as the clipped
    // line would, so it needs no clipping.
    bool clip = (flags & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL
        && !(sr_scissor_contains(backbuffer, x0, y0) && sr_scissor_contains(backbuffer, x1, y1));
    if (clip)
    {
        if (sr_scissor_is_empty(backbuffer)) { return; }

        if (dx >= SR_FIXED_1 || dy >= SR_FIXED_1)
        {
            // Too long for the rounded-up step to stay on the line all the way to the
            // scissor (see sr_draw_aa_line_steps), so clip the end points instead. That
            // can shift the visible pixels slightly, but keeps the line where it belongs.
            int32_t clipped[4] = { x0, y0, x1, y1 };
            if (sr_scissor_clip_line(backbuffer, flags, &clipped[0], &clipped[1], &clipped[2], &clipped[3])) { return; }
            sr_draw_aa_line_clip(backbuffer, SR_CLIP_CHECKED_ALL, clipped[0], clipped[1], clipped[2], clipped[3], color);
            return;
        }
    }
    else
    {
        assert(x0 >= backbuffer->scissor_x0 && x0 <= backbuffer->scissor_x1);
        assert(y0 >= backbuffer->scissor_y0 && y0 <= backbuffer->scissor_y1);
        assert(x1 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
        assert(y1 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);
    }

    sr_draw_aa_line_steps(backbuffer, clip, x0, y0, x1, y1, color);
}
#endif

void sr_draw_rect_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_draw_outline_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    const sr_pixel_t color = args.color;

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_rect(backbuffer, sr_record_type_rect, flags, x, y, w, h, 0, args.thickness, color);
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    const int32_t thickness = args.thickness;
    if (thickness > 1)
    {
        if (2 * thickness >= w || 2 * thickness >= h)
        {
            sr_fill_rect(backbuffer, flags, x, y, w, h, color);
            return;
        }
        // The top and bottom rows across the rect, and the sides between them. Each is inside the
        // rect, so the clip mask holds for it.
        const int16_t t = (int16_t)thickness;
        const int16_t side_h = (int16_t)(h - 2 * thickness);
        sr_fill_rect(backbuffer, flags, x, y, w, t, color);
        sr_fill_rect(backbuffer, flags, x, (int16_t)(y + h - thickness), w, t, color);
        sr_fill_rect(backbuffer, flags, x, (int16_t)(y + thickness), t, side_h, color);
        sr_fill_rect(backbuffer, flags, (int16_t)(x + w - thickness), (int16_t)(y + thickness), t, side_h, color);
        return;
    }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    void (*draw_line_vertical)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal_clip;
        draw_line_vertical = &sr_draw_line_vertical_clip;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
        draw_line_vertical = &sr_draw_line_vertical_noclip;
    }

    draw_line_horizontal(backbuffer, flags, x0, y0, x1, color);
    draw_line_horizontal(backbuffer, flags, x0, y1, x1, color);

    ++y0;
    --y1;

    if (y0 <= y1)
    {
        draw_line_vertical(backbuffer, flags, x0, y0, y1, color);
        draw_line_vertical(backbuffer, flags, x1, y0, y1, color);
    }
}

void sr_fill_rect(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_rect(backbuffer, sr_record_type_fill_rect, flags, x, y, w, h, 0, 0, color);
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE) { sr_scissor_clip_rect(backbuffer, clip, &x0, &y0, &x1, &y1); }

    // Find the first row once, then step a pitch per row.
    const int32_t pitch = backbuffer->pitch;
    const uint32_t width = (uint32_t)(x1 - x0) + 1;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0) + sizeof(sr_pixel_t) * x0;
    for (; y0 <= y1; ++y0, buffer += pitch)
    {
        sr_fill_span((sr_pixel_t*)buffer, width, color);
    }
}

#if SR_ANTIALIAS
// Antialiased ellipses, rounded rects and sectors (SR_DRAW_ANTIALIAS).
//
// The shape fills a rect's area: columns x to x + w - 1 span x to x + w on a continuous axis,
// whose pixel centres are half a pixel in. Its corners are quarters of an ellipse, centred
// rx / 2 and ry / 2 in from the rect's corner, where rx and ry are the radii doubled (so that a
// pixel's centre is a whole number of half pixels from a corner's centre): a circle or ellipse
// is the rect with rx = w and ry = h, a rounded rect has rx = ry = 2 * radius. A pixel k columns
// in from the rect's left or right side is X = rx - 1 - 2k half pixels from its corner's centre,
// and one j rows in from the top or bottom Y = ry - 1 - 2j. A pixel with X < 0 or Y < 0 is
// beside the corners, where the sides are straight, and covered.
//
// In a corner F = X^2 ry^2 + Y^2 rx^2 - rx^2 ry^2 is negative inside, and the distance from the
// edge is about -F / |grad F|; the coverage is that distance plus half a pixel, clamped to a
// pixel. Along a row F = ry^2 (X^2 - E), where E is the square of the X at which the edge crosses
// the row; |grad F| barely changes across the pixels a row blends, so it is taken where the edge
// crosses the row. Then the coverage, in steps of SR_COVERAGE_FULL, is
// SR_COVERAGE_FULL / 2 + (E - X^2) * N, with N = SR_COVERAGE_FULL / 4 / sqrt(G) and
// G = E + Y^2 rx^4 / ry^4. On a circle G = rx^2 at every row, and E = rx^2 - Y^2.
//
// That takes the edge to be straight across a pixel, which fails at the tips of a flat or narrow
// ellipse, where it curves away within a fraction of a pixel: a tip's pixel, half a pixel in
// from the edge, would be covered. On an ellipse's centre row (Y = 0, odd heights) and centre
// column (X = 0, odd widths) the coverage is bounded by the shape's extent across the pixel
// through its centre (sr_aa_tip), which binds only where that extent is under a pixel.

// The fraction bits of N.
#define SR_AA_SCALE_BITS 24

// A corner's row: what its coverages come from.
typedef struct
{
    int32_t e;      // E
    int32_t n;      // N, at most SR_COVERAGE_FULL / 4 with SR_AA_SCALE_BITS fraction bits
    int32_t limit;  // E - X^2 beyond which a pixel is empty or covered whatever the side
} sr_aa_edge_t;

// A corner: its radii, doubled.
typedef struct
{
    int32_t rx;
    int32_t ry;
    sr_aa_edge_t circle;    // N and limit, the same on every row of a circle
} sr_aa_corner_t;

// The square root of n, rounded down.
static uint32_t sr_aa_sqrt64(uint64_t n)
{
    uint64_t root = 0;
    uint64_t bit = (uint64_t)1 << 62;
    while (bit > n) { bit >>= 2; }
    while (bit != 0)
    {
        if (n >= root + bit) { n -= root + bit; root = (root >> 1) + bit; }
        else { root >>= 1; }
        bit >>= 2;
    }
    return (uint32_t)root;
}

// N for a row whose G is g (at least 1): SR_COVERAGE_FULL / 4 / sqrt(g), with
// SR_AA_SCALE_BITS fraction bits.
static uint32_t sr_aa_scale(uint64_t g)
{
    assert(g >= 1);
    // sqrt(g) with 8 fraction bits, from g scaled down by a power of 4 to keep g << 16 in
    // range; the bits dropped are far below the precision a coverage needs.
    int32_t shift = 0;
    while (g >= ((uint64_t)1 << 46)) { g >>= 2; ++shift; }
    const uint32_t root = sr_aa_sqrt64(g << 16);
    assert(root >= 256);
    return (uint32_t)((((uint64_t)SR_COVERAGE_FULL / 4) << (SR_AA_SCALE_BITS + 8)) / root) >> shift;
}

// Sets N and the limit from n, at least 1. Beyond the limit (E - X^2) * N is more than
// SR_COVERAGE_FULL / 2 + 1 coverage steps either way, so clamping E - X^2 to it changes no
// coverage, and the product, at most that plus N, fits in 32 bits.
static void sr_aa_edge_scale(sr_aa_edge_t* edge, uint32_t n)
{
    assert(n >= 1 && n <= ((uint32_t)SR_COVERAGE_FULL / 4 << SR_AA_SCALE_BITS));
    edge->n = (int32_t)n;
    edge->limit = (int32_t)((((uint32_t)SR_COVERAGE_FULL / 2 + 1) << SR_AA_SCALE_BITS) / n) + 1;
}

static void sr_aa_corner_init(sr_aa_corner_t* corner, int32_t rx, int32_t ry)
{
    assert(rx >= 1 && ry >= 1);
    corner->rx = rx;
    corner->ry = ry;
    corner->circle.e = 0;
    if (rx == ry) { sr_aa_edge_scale(&corner->circle, (uint32_t)(((uint64_t)SR_COVERAGE_FULL / 4 << SR_AA_SCALE_BITS) / (uint32_t)rx)); }
    else { corner->circle.n = corner->circle.limit = 0; }
}

// The edge on the corner's row Y, 0 <= Y < ry.
static void sr_aa_corner_row(const sr_aa_corner_t* corner, int32_t y, sr_aa_edge_t* edge)
{
    const int32_t rx = corner->rx;
    const int32_t ry = corner->ry;
    assert(y >= 0 && y < ry);
    if (rx == ry)
    {
        *edge = corner->circle;
        edge->e = rx * rx - y * y;
        return;
    }
    // Rounded to the nearest: E within half a unit moves a coverage by less than one step.
    const uint64_t ry2 = (uint64_t)ry * (uint32_t)ry;
    const uint64_t rx2 = (uint64_t)rx * (uint32_t)rx;
    edge->e = (int32_t)((rx2 * (ry2 - (uint64_t)y * (uint32_t)y) + ry2 / 2) / ry2);
    const uint64_t t = ((uint64_t)y * rx2 + ry2 / 2) / ry2;
    const uint64_t g = (uint64_t)edge->e + t * t;
    sr_aa_edge_scale(edge, sr_aa_scale(g < 1 ? 1 : g));
}

// The coverage of a pixel X from its corner's centre, on a row's edge.
static SR_ALWAYS_INLINE int32_t sr_aa_coverage(sr_aa_edge_t edge, int32_t x)
{
    int32_t d = edge.e - x * x;
    d = d < -edge.limit ? -edge.limit : d > edge.limit ? edge.limit : d;
    const int32_t bias = (SR_COVERAGE_FULL / 2 << SR_AA_SCALE_BITS) + (1 << (SR_AA_SCALE_BITS - 1));
    const int32_t c = (d * edge.n + bias) >> SR_AA_SCALE_BITS;
    return c < 0 ? 0 : c > SR_COVERAGE_FULL ? SR_COVERAGE_FULL : c;
}

// The coverage c of a pixel on an ellipse's axis, bounded by the ellipse's extent across the
// pixel: a sqrt(1 - t^2 / b^2) half pixels either side of the axis, of the pixel's 1, where a is
// the radius across the axis, b the one along it and t the pixel's place along it, all doubled.
// On the corner's centre row (Y = 0) a = ry, b = rx and t = X; on its centre column, the other way.
static int32_t sr_aa_tip(int32_t a, int32_t b, int32_t t, int32_t c)
{
    assert(t >= 0 && t < b);
    // The extent's square is a^2 (b^2 - t^2) / b^2; a whole pixel's or more binds nothing.
    const uint64_t b2 = (uint64_t)b * (uint32_t)b;
    const uint64_t num = (uint64_t)a * (uint32_t)a * (b2 - (uint64_t)t * (uint32_t)t);
    if (num >= b2) { return c; }
    const int32_t bound = (int32_t)sr_aa_sqrt64((num << (2 * SR_COVERAGE_BITS)) / b2);
    return bound < c ? bound : c;
}

// A sector's angles, as the two half-planes bounded by its sides: a pixel's distance into one is
// d = a x + b y + c from the centre, in pixels with SR_FIXED_SHIFT fraction bits, positive inside.
typedef struct
{
    sr_fixed_t a[2];
    sr_fixed_t b[2];
    int32_t cx;
    int32_t cy;
    bool either;    // the sector is wider than half a turn: inside either half-plane
} sr_aa_wedge_t;

// The coverage of a half-plane at a distance d.
static SR_ALWAYS_INLINE int32_t sr_aa_wedge_side(sr_fixed_t d)
{
    if (d <= -SR_FIXED_HALF) { return 0; }
    if (d >= SR_FIXED_HALF) { return SR_COVERAGE_FULL; }
    // Between, never 0 or full: sr_aa_span takes those to mean a run of them.
    const int32_t c = (d + SR_FIXED_HALF) >> (SR_FIXED_SHIFT - SR_COVERAGE_BITS);
    return c < 1 ? 1 : c > SR_COVERAGE_FULL - 1 ? SR_COVERAGE_FULL - 1 : c;
}

static int32_t sr_aa_wedge_coverage(const sr_aa_wedge_t* wedge, int32_t x, int32_t y)
{
    const int32_t dx = x - wedge->cx;
    const int32_t dy = y - wedge->cy;
    const int32_t c0 = sr_aa_wedge_side(wedge->a[0] * dx + wedge->b[0] * dy);
    const int32_t c1 = sr_aa_wedge_side(wedge->a[1] * dx + wedge->b[1] * dy);
    return wedge->either ? (c0 > c1 ? c0 : c1) : (c0 < c1 ? c0 : c1);
}

// What draws a shape's pixels and spans: the scissor clips them when clip is set, and the
// wedge, if any, masks them.
typedef struct
{
    sr_backbuffer_t* backbuffer;
    const sr_aa_wedge_t* wedge;
    bool clip;
    sr_pixel_t color;
    uint32_t spread;    // the colour, from sr_coverage_spread
} sr_aa_target_t;

// A pixel blended by a coverage that already includes the wedge's.
static SR_ALWAYS_INLINE void sr_aa_blend(const sr_aa_target_t* target, int32_t x, int32_t y, int32_t coverage)
{
    if (coverage <= 0) { return; }
    sr_backbuffer_t* backbuffer = target->backbuffer;
    if (target->clip && !sr_scissor_contains(backbuffer, x, y)) { return; }
    sr_pixel_t* p = (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * x);
    *p = coverage >= SR_COVERAGE_FULL ? target->color : sr_blend_coverage(target->spread, *p, (uint32_t)coverage);
}

// The row's first pixel for sr_aa_pixel, or NULL when the scissor leaves the row out.
static SR_ALWAYS_INLINE uint8_t* sr_aa_row(const sr_aa_target_t* target, int32_t y)
{
    const sr_backbuffer_t* backbuffer = target->backbuffer;
    if (target->clip && (y < backbuffer->scissor_y0 || y > backbuffer->scissor_y1)) { return NULL; }
    return sr_backbuffer_row(backbuffer, y);
}

// A pixel of a row from sr_aa_row, blended by a coverage that the wedge, if any, then masks:
// the scissor clips it when clip_x is set (it has already clipped the row).
static SR_ALWAYS_INLINE void sr_aa_pixel(const sr_aa_target_t* target, uint8_t* row, int32_t x, int32_t y, int32_t coverage, bool clip_x, const sr_aa_wedge_t* wedge)
{
    if (row == NULL) { return; }
    const sr_backbuffer_t* backbuffer = target->backbuffer;
    if (clip_x && (x < backbuffer->scissor_x0 || x > backbuffer->scissor_x1)) { return; }
    if (wedge != NULL)
    {
        const int32_t c = sr_aa_wedge_coverage(wedge, x, y);
        if (c < coverage) { coverage = c; }
        if (coverage <= 0) { return; }
    }
    sr_pixel_t* p = (sr_pixel_t*)(row + sizeof(sr_pixel_t) * x);
    *p = coverage >= SR_COVERAGE_FULL ? target->color : sr_blend_coverage(target->spread, *p, (uint32_t)coverage);
}

// How many pixels from here on a half-plane keeps a coverage of 0 or full: d is its distance
// here and a how much that changes a pixel; at most limit.
static int32_t sr_aa_wedge_run(sr_fixed_t d, sr_fixed_t a, int32_t limit)
{
    int32_t run;
    if (d >= SR_FIXED_HALF)
    {
        if (a >= 0) { return limit; }
        run = (d - SR_FIXED_HALF) / -a + 1;
    }
    else
    {
        assert(d <= -SR_FIXED_HALF);
        if (a <= 0) { return limit; }
        run = (-SR_FIXED_HALF - d) / a + 1;
    }
    return run < limit ? run : limit;
}

// A covered span of row y, from column x0 to x1, masked by the wedge if any.
static void sr_aa_span(const sr_aa_target_t* target, int32_t y, int32_t x0, int32_t x1)
{
    if (x0 > x1) { return; }
    sr_backbuffer_t* backbuffer = target->backbuffer;
    const sr_aa_wedge_t* wedge = target->wedge;
    if (wedge == NULL)
    {
        if (target->clip) { sr_draw_line_horizontal_clip(backbuffer, SR_CLIP_CHECKED_NONE, x0, y, x1, target->color); }
        else { sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y, x1, target->color); }
        return;
    }

    // Each half-plane's distance at x, stepped along the row. Runs where the wedge covers
    // all or nothing are drawn or skipped whole; only pixels on its sides are blended.
    const int32_t dy = y - wedge->cy;
    sr_fixed_t d[2];
    for (uint32_t i = 0; i < 2; ++i) { d[i] = wedge->a[i] * (x0 - wedge->cx) + wedge->b[i] * dy; }
    int32_t x = x0;
    while (x <= x1)
    {
        const int32_t c0 = sr_aa_wedge_side(d[0]);
        const int32_t c1 = sr_aa_wedge_side(d[1]);
        const int32_t c = wedge->either ? (c0 > c1 ? c0 : c1) : (c0 < c1 ? c0 : c1);
        int32_t run = 1;
        if (c == 0 || c == SR_COVERAGE_FULL)
        {
            // The run lasts while the half-planes that decide it keep their coverage: for
            // all-or-nothing, the shortest of theirs when each one decides it, the longest
            // when any one does.
            const int32_t limit = x1 - x + 1;
            const bool all = (c == SR_COVERAGE_FULL) != wedge->either;
            run = all ? limit : 0;
            for (uint32_t i = 0; i < 2; ++i)
            {
                const int32_t ci = i == 0 ? c0 : c1;
                if (ci != c) { continue; }
                const int32_t r = sr_aa_wedge_run(d[i], wedge->a[i], limit);
                if (all ? r < run : r > run) { run = r; }
            }
            assert(run >= 1);
            if (c != 0)
            {
                if (target->clip) { sr_draw_line_horizontal_clip(backbuffer, SR_CLIP_CHECKED_NONE, x, y, x + run - 1, target->color); }
                else { sr_draw_line_horizontal_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x, y, x + run - 1, target->color); }
            }
        }
        else
        {
            sr_aa_blend(target, x, y, c);
        }
        x += run;
        d[0] += wedge->a[0] * run;
        d[1] += wedge->a[1] * run;
    }
}

// Corner rows j_first to j_end - 1 of sr_aa_rounded_rect, mirrored to the bottom and the right,
// for sr_aa_rounded_corners, whose arguments these are: k_first is the first column with any
// coverage on the row before (corner_columns before the first row), and the result is the same
// for the row after. With tips set, the coverage is bounded at an ellipse's tips (sr_aa_tip).
static SR_ALWAYS_INLINE int32_t sr_aa_corner_rows(const sr_aa_target_t* target, int32_t x, int32_t y, int32_t w, int32_t h, const sr_aa_corner_t* outer, const sr_aa_corner_t* inner, int32_t inset, bool inner_round, bool clip_x, const sr_aa_wedge_t* wedge, int32_t j_first, int32_t j_end, int32_t k_first, bool tips)
{
    const int32_t rx = outer->rx;
    const int32_t ry = outer->ry;
    const int32_t right = x + w - 1;
    const int32_t bottom = y + h - 1;
    const int32_t corner_columns = (rx + 1) >> 1;
    // The centre column's pixels are bounded when the corners make the whole width, rather than
    // meeting a straight side there; a circle's never are.
    const bool tip_columns = tips && rx == w && (rx & 1) != 0 && rx != ry;

    for (int32_t j = j_first; j < j_end; ++j)
    {
        const int32_t y_corner = ry - 1 - 2 * j;
        sr_aa_edge_t edge;
        sr_aa_edge_t inner_edge = { 0, 0, 0 };
        sr_aa_corner_row(outer, y_corner, &edge);
        if (inner_round && j >= inset) { sr_aa_corner_row(inner, y_corner, &inner_edge); }

        // The first column with any coverage: never further in than the row above's.
        while (k_first > 0 && sr_aa_coverage(edge, rx + 1 - 2 * k_first) > 0) { --k_first; }

        const int32_t top = y + j;
        const int32_t row_bottom = bottom - j;
        // Rows the scissor leaves out are skipped: k_first only moves outwards, so the next row
        // drawn carries on from where it is.
        uint8_t* top_row = sr_aa_row(target, top);
        uint8_t* bottom_row = row_bottom != top ? sr_aa_row(target, row_bottom) : NULL;
        if (top_row == NULL && bottom_row == NULL) { continue; }

        // The centre row's pixels are bounded when the corners make the whole height; the
        // centre column's by the bounds of its outer and inner edges, the same along the row.
        const bool tip_row = tips && y_corner == 0 && ry == h;
        int32_t tip_column = SR_COVERAGE_FULL;
        int32_t inner_tip_column = SR_COVERAGE_FULL;
        if (tip_columns)
        {
            tip_column = sr_aa_tip(rx, ry, y_corner, SR_COVERAGE_FULL);
            if (inner_round && j >= inset) { inner_tip_column = sr_aa_tip(inner->rx, inner->ry, y_corner, SR_COVERAGE_FULL); }
        }

        int32_t k = k_first;
        bool inside_covered = false;
        for (; k < corner_columns; ++k)
        {
            const int32_t x_corner = rx - 1 - 2 * k;
            int32_t c = sr_aa_coverage(edge, x_corner);
            if (tips)
            {
                if (tip_row) { c = sr_aa_tip(ry, rx, x_corner, c); }
                if (x_corner == 0 && tip_column < c) { c = tip_column; }
            }
            if (inset == 0)
            {
                // Covered from here to the other side.
                if (c == SR_COVERAGE_FULL) { break; }
            }
            else if (j >= inset && k >= inset)
            {
                // Inside the ring's inside from here on.
                int32_t c_inner = inner_round ? sr_aa_coverage(inner_edge, x_corner) : SR_COVERAGE_FULL;
                if (tips && inner_round)
                {
                    if (tip_row) { c_inner = sr_aa_tip(inner->ry, inner->rx, x_corner, c_inner); }
                    if (x_corner == 0 && inner_tip_column < c_inner) { c_inner = inner_tip_column; }
                }
                if (c_inner == SR_COVERAGE_FULL) { inside_covered = true; break; }
                c -= c_inner;
            }
            if (c > 0)
            {
                const int32_t left = x + k;
                const int32_t mirror = right - k;
                sr_aa_pixel(target, top_row, left, top, c, clip_x, wedge);
                sr_aa_pixel(target, bottom_row, left, row_bottom, c, clip_x, wedge);
                if (mirror != left)
                {
                    sr_aa_pixel(target, top_row, mirror, top, c, clip_x, wedge);
                    sr_aa_pixel(target, bottom_row, mirror, row_bottom, c, clip_x, wedge);
                }
            }
        }

        // Between the corners: covered, but for a ring only on its top and bottom inset rows.
        if (inset == 0 || (!inside_covered && j < inset))
        {
            if (top_row != NULL) { sr_aa_span(target, top, x + k, right - k); }
            if (bottom_row != NULL) { sr_aa_span(target, row_bottom, x + k, right - k); }
        }
        else if (!inside_covered && k < inset)
        {
            // A ring thicker than its corners' radius: its straight sides reach past them.
            const int32_t last = inset - 1;
            if (top_row != NULL) { sr_aa_span(target, top, x + k, x + last); sr_aa_span(target, top, right - last, right - k); }
            if (bottom_row != NULL) { sr_aa_span(target, row_bottom, x + k, x + last); sr_aa_span(target, row_bottom, right - last, right - k); }
        }
    }
    return k_first;
}

// sr_aa_corner_rows bounded at the tips, out of line: the rows that reach a tip are few.
static SR_NOINLINE int32_t sr_aa_corner_tip_rows(const sr_aa_target_t* target, int32_t x, int32_t y, int32_t w, int32_t h, const sr_aa_corner_t* outer, const sr_aa_corner_t* inner, int32_t inset, bool inner_round, bool clip_x, const sr_aa_wedge_t* wedge, int32_t j_first, int32_t j_end, int32_t k_first)
{
    return sr_aa_corner_rows(target, x, y, w, h, outer, inner, inset, inner_round, clip_x, wedge, j_first, j_end, k_first, true);
}

// How many corner rows from the first an ellipse of doubled radii rx and ry, rx odd, has whose
// centre column's pixel is bounded (sr_aa_tip), of the outer edge or, with inner_round, the
// inner one of a ring inset pixels thick.
static SR_NOINLINE int32_t sr_aa_tip_rows(int32_t rx, int32_t ry, int32_t inset, bool inner_round)
{
    int32_t rows = 0;
    for (int32_t j = 0; j < (ry + 1) >> 1; ++j)
    {
        const int32_t y_corner = ry - 1 - 2 * j;
        bool bound = sr_aa_tip(rx, ry, y_corner, SR_COVERAGE_FULL) < SR_COVERAGE_FULL;
        if (inner_round && j >= inset) { bound = bound || sr_aa_tip(rx - 2 * inset, ry - 2 * inset, y_corner, SR_COVERAGE_FULL) < SR_COVERAGE_FULL; }
        if (bound) { rows = j + 1; }
    }
    return rows;
}

// sr_aa_rounded_rect's corners, for a target that the scissor clips the columns of when clip_x
// is set, masked by wedge if not NULL: each caller passes constants where it can, for a loop
// without the tests it doesn't need.
static SR_ALWAYS_INLINE void sr_aa_rounded_corners(const sr_aa_target_t* target, int32_t x, int32_t y, int32_t w, int32_t h, int32_t rx, int32_t ry, int32_t inset, bool clip_x, const sr_aa_wedge_t* wedge)
{
    // The corners' columns and rows, those with X or Y at least 0. On an odd-sized circle the
    // last of them is the centre column or row, which both halves share.
    const int32_t corner_columns = (rx + 1) >> 1;
    const int32_t corner_rows = (ry + 1) >> 1;

    sr_aa_corner_t outer;
    sr_aa_corner_t inner = { 0, 0, { 0, 0, 0 } };
    sr_aa_corner_init(&outer, rx, ry);
    // The ring's inside has the same corner centres with radii inset pixels smaller; with none
    // left, its corners are square.
    const bool inner_round = inset > 0 && rx > 2 * inset && ry > 2 * inset;
    if (inner_round) { sr_aa_corner_init(&inner, rx - 2 * inset, ry - 2 * inset); }

    // An ellipse's tips are its centre row and column, when the corners make the whole height or
    // width. The rows that reach one, the first few and the centre row, the last, take a loop of
    // their own, so that the others' pays nothing for them.
    const int32_t centre_row = ry == h && (ry & 1) != 0 ? corner_rows - 1 : corner_rows;
    int32_t j = 0;
    int32_t k_first = corner_columns;
    if (SR_NEVER_TAKEN(rx == w && (rx & 1) != 0 && rx != ry))
    {
        j = sr_aa_tip_rows(rx, ry, inset, inner_round);
        if (j > centre_row) { j = centre_row; }
        k_first = sr_aa_corner_tip_rows(target, x, y, w, h, &outer, &inner, inset, inner_round, clip_x, wedge, 0, j, k_first);
    }
    k_first = sr_aa_corner_rows(target, x, y, w, h, &outer, &inner, inset, inner_round, clip_x, wedge, j, centre_row, k_first, false);
    if (SR_NEVER_TAKEN(centre_row < corner_rows))
    {
        sr_aa_corner_tip_rows(target, x, y, w, h, &outer, &inner, inset, inner_round, clip_x, wedge, centre_row, corner_rows, k_first);
    }
}

// Fills the rect x, y, w, h (w and h at least 1) with corners of doubled radii rx and ry, from
// 1 to w and h: a circle or ellipse when they are w and h. With inset over 0, draws only its
// outline: the shape less the one inside it inset pixels in from every side, whose corners have
// the same centres.
static SR_NOINLINE void sr_aa_rounded_rect(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x, int32_t y, int32_t w, int32_t h, int32_t rx, int32_t ry, int32_t inset, const sr_aa_wedge_t* wedge, sr_pixel_t color)
{
    assert(w >= 1 && h >= 1 && rx >= 1 && rx <= w && ry >= 1 && ry <= h);
    // rx * rx fits in 32 bits.
    assert(rx <= INT16_MAX && ry <= INT16_MAX);

    const int32_t right = x + w - 1;
    const int32_t bottom = y + h - 1;
    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x, y, right, bottom);
    if (clip == SR_CLIP_REJECTED) { return; }

    const sr_aa_target_t target = { backbuffer, wedge, clip != SR_CLIP_CHECKED_NONE, color, sr_coverage_spread(color) };

    // Too thin to have an inside: the outline is the whole shape.
    if (2 * inset >= w || 2 * inset >= h) { inset = 0; }

    // A band clips only rows, which sr_aa_row skips whole: most shapes need no test a pixel.
    const bool clip_x = target.clip && (x < backbuffer->scissor_x0 || right > backbuffer->scissor_x1);
    if (wedge != NULL) { sr_aa_rounded_corners(&target, x, y, w, h, rx, ry, inset, clip_x, wedge); }
    else if (clip_x) { sr_aa_rounded_corners(&target, x, y, w, h, rx, ry, inset, true, NULL); }
    else { sr_aa_rounded_corners(&target, x, y, w, h, rx, ry, inset, false, NULL); }

    // The rows between the corners, straight at both sides, those inside the scissor.
    const int32_t corner_rows = (ry + 1) >> 1;
    int32_t first = y + corner_rows;
    int32_t last = bottom - corner_rows;
    if (target.clip)
    {
        if (first < backbuffer->scissor_y0) { first = backbuffer->scissor_y0; }
        if (last > backbuffer->scissor_y1) { last = backbuffer->scissor_y1; }
    }
    for (int32_t row = first; row <= last; ++row)
    {
        if (inset == 1)
        {
            uint8_t* p = sr_backbuffer_row(backbuffer, row);
            sr_aa_pixel(&target, p, x, row, SR_COVERAGE_FULL, target.clip, wedge);
            sr_aa_pixel(&target, p, right, row, SR_COVERAGE_FULL, target.clip, wedge);
        }
        else if (inset == 0 || row - y < inset || bottom - row < inset) { sr_aa_span(&target, row, x, right); }
        else
        {
            // A side inset pixels wide, clipped by sr_aa_span.
            sr_aa_span(&target, row, x, x + inset - 1);
            sr_aa_span(&target, row, right - inset + 1, right);
        }
    }
}

// Fills, or with inset over 0 draws as a ring that thick, the sector of sr_draw_arc's angles with
// an antialiased edge: the circle's edge is half a pixel beyond radius, and its sides run through
// the centres of the centre pixel and of the pixels at the arc's ends.
static SR_NOINLINE void sr_aa_arc(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, int32_t inset, bool sides, sr_pixel_t color)
{
    assert(radius > 0);

    a_min %= SR_FIXED_360; if (a_min < 0) { a_min += SR_FIXED_360; }
    a_max %= SR_FIXED_360; if (a_max < 0) { a_max += SR_FIXED_360; }
    sr_fixed_t sweep = a_max - a_min;
    if (sweep < 0) { sweep += SR_FIXED_360; }

    sr_fixed_t sin_min, cos_min, sin_max, cos_max;
    sr_maths_trig(a_min, &sin_min, &cos_min);
    sr_maths_trig(a_max, &sin_max, &cos_max);

    // Inside the sector is clockwise from its start and anticlockwise from its end, as y points
    // down. Equal angles make the whole circle.
    sr_aa_wedge_t wedge = {
        { -sin_min, sin_max },
        { cos_min, -cos_max },
        cx, cy,
        sweep > SR_FIXED_360 / 2,
    };
    const int32_t size = 2 * radius + 1;
    sr_aa_rounded_rect(backbuffer, flags, cx - radius, cy - radius, size, size, size, size, inset, sweep == 0 ? NULL : &wedge, color);

    if (sides)
    {
        const int32_t x_min = cx + SR_FIXED_TO_INT32(radius * cos_min + SR_FIXED_HALF);
        const int32_t y_min = cy + SR_FIXED_TO_INT32(radius * sin_min + SR_FIXED_HALF);
        const int32_t x_max = cx + SR_FIXED_TO_INT32(radius * cos_max + SR_FIXED_HALF);
        const int32_t y_max = cy + SR_FIXED_TO_INT32(radius * sin_max + SR_FIXED_HALF);
        sr_draw_line_clip(backbuffer, flags, cx, cy, x_min, y_min, color);
        if (sweep != 0) { sr_draw_line_clip(backbuffer, flags, cx, cy, x_max, y_max, color); }
    }
}
#endif

// The sides of an aliased sector: each a half-plane through the centre pixel's centre, as
// sr_aa_wedge_t's. On a row dy from the centre, side i's edge is at slope[i] * dy (16 fraction
// bits) from the centre column: inside are the columns at or right of it where right[i] is set,
// left of it otherwise. A horizontal side has slope 0 and puts the rows at or below the centre
// inside when below[i] is set, above it otherwise. Sectors sharing a side compute the same
// slope with right flipped, so each pixel on the line goes to exactly one of them. Rows outside
// first_row to last_row, the sector's box within the scissor, are skipped.
typedef struct
{
    int32_t slope[2];
    bool horizontal[2];
    bool right[2];
    bool below[2];
    bool either;    // the sector is wider than half a turn: inside either half-plane
    int32_t cx;
    int32_t first_row;
    int32_t last_row;
} sr_arc_sides_t;

// A column beyond any row's span, for a side that takes or leaves a whole row.
#define SR_ARC_SIDE_FAR (1 << 20)
// The fraction bits of sr_arc_sides_t's slopes.
#define SR_ARC_SLOPE_SHIFT 16

// The first column inside side i on the row dy from the centre, or for a side that keeps the
// left, the first column past it.
static SR_ALWAYS_INLINE int32_t sr_arc_side_edge(const sr_arc_sides_t* sides, uint32_t i, int32_t dy)
{
    if (sides->horizontal[i])
    {
        // A whole row in, or out, as a right-keeping edge far left or far right.
        const bool in = sides->below[i] ? dy >= 0 : dy < 0;
        return in == sides->right[i] ? -SR_ARC_SIDE_FAR : SR_ARC_SIDE_FAR;
    }
    const int64_t t = (int64_t)sides->slope[i] * dy;
    // Rounded up: a right-keeping side takes the column on its line, a left-keeping one leaves it.
    return sides->cx + (int32_t)((t + (1 << SR_ARC_SLOPE_SHIFT) - 1) >> SR_ARC_SLOPE_SHIFT);
}

// The four pixels where columns x0 and x1 cross rows y0 and y1, mirrored in a shape's outline: a
// call for the four rather than each, which on a shape taller than a band mostly draws nothing.
typedef void (*sr_draw_pixels_mirrored_t)(sr_backbuffer_t* backbuffer, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color);

static void sr_draw_pixels_mirrored_noclip(sr_backbuffer_t* backbuffer, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, color);
    sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x1, y0, color);
    sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y1, color);
    sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x1, y1, color);
}

static void sr_draw_pixels_mirrored_clip(sr_backbuffer_t* backbuffer, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    const int32_t first_row = backbuffer->scissor_y0;
    const int32_t last_row = backbuffer->scissor_y1;
    const bool draw0 = y0 >= first_row && y0 <= last_row;
    const bool draw1 = y1 >= first_row && y1 <= last_row;
    if (!draw0 && !draw1) { return; }

    const int32_t first_column = backbuffer->scissor_x0;
    const int32_t last_column = backbuffer->scissor_x1;
    if (x0 >= first_column && x0 <= last_column)
    {
        if (draw0) { sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, color); }
        if (draw1) { sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y1, color); }
    }
    if (x1 >= first_column && x1 <= last_column)
    {
        if (draw0) { sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x1, y0, color); }
        if (draw1) { sr_draw_pixel_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x1, y1, color); }
    }
}

// The largest a2 * b and b2 * a (sr_ellipse_walk_squares) for which the midpoint walk's terms fit
// in int32_t: they stay below 8 times the larger, measured for half-axes up to 1600.
#define SR_ELLIPSE_WALK_32 (1 << 28)

// The squares the midpoint walk of an ellipse a and b takes: a^2 and b^2, or 1 and 1 for a
// circle, as every term of the walk is a multiple of one of them and so a circle's stay below
// 8 * radius. Returns whether the walk needs its terms in int64_t.
static SR_ALWAYS_INLINE bool sr_ellipse_walk_squares(int32_t a, int32_t b, int32_t* a2, int32_t* b2)
{
    if (a == b)
    {
        *a2 = 1;
        *b2 = 1;
        return false;
    }
    *a2 = a * a;
    *b2 = b * b;
    return (int64_t)*a2 * b > SR_ELLIPSE_WALK_32 || (int64_t)*b2 * a > SR_ELLIPSE_WALK_32;
}

// The outline of an ellipse a and b from its centres (cx0 and cx1 its left and right halves'
// columns, cy0 and cy1 its top and bottom halves' rows) by the midpoint walk, with
// sr_ellipse_walk_squares' a2, b2 and wide. For a circle (a and b equal, cx0 and cx1, cy0 and
// cy1 too) these are sr_draw_arc_octant's octants: keep the two in step.
static SR_ALWAYS_INLINE void sr_draw_ellipse_points(sr_backbuffer_t* backbuffer, sr_draw_pixels_mirrored_t draw_pixels, int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, int32_t a, int32_t b, int32_t a2, int32_t b2, bool wide, sr_pixel_t color)
{
    int32_t four_a2 = 4 * a2;
    int32_t four_b2 = 4 * b2;

    // First region: step x from the top/bottom of the ellipse, round to where its slope is -1.
    // The error term is s, or s_wide with wide.
    int32_t s = 0;
    int64_t s_wide = 0;
    if (wide) { s_wide = 2 * (int64_t)b2 + (int64_t)a2 * (1 - 2 * b); } else { s = 2 * b2 + a2 * (1 - 2 * b); }
    int32_t x_r1 = 0;
    int32_t y_r1 = b;
    int32_t y_tip = b; // the row closest to the centre that this region reached
    for (; wide ? (int64_t)b2 * x_r1 <= (int64_t)a2 * y_r1 : b2 * x_r1 <= a2 * y_r1; ++x_r1)
    {
        y_tip = y_r1;
        draw_pixels(backbuffer, cx0 - x_r1, cy0 - y_r1, cx1 + x_r1, cy1 + y_r1, color);
        if (wide ? s_wide >= 0 : s >= 0)
        {
            if (wide) { s_wide += (int64_t)four_a2 * (1 - y_r1); } else { s += four_a2 * (1 - y_r1); }
            --y_r1;
        }
        if (wide) { s_wide += (int64_t)b2 * (4 * x_r1 + 6); } else { s += b2 * (4 * x_r1 + 6); }
    }

    // Second region: step y from the left/right of the ellipse, round to the same point.
    if (wide) { s_wide = 2 * (int64_t)a2 + (int64_t)b2 * (1 - 2 * a); } else { s = 2 * a2 + b2 * (1 - 2 * a); }
    int32_t x_r2 = a;
    int32_t y_r2 = 0;
    int32_t x_tip = a; // the column closest to the centre that this region reached
    for (; wide ? (int64_t)a2 * y_r2 <= (int64_t)b2 * x_r2 : a2 * y_r2 <= b2 * x_r2; ++y_r2)
    {
        x_tip = x_r2;
        draw_pixels(backbuffer, cx0 - x_r2, cy0 - y_r2, cx1 + x_r2, cy1 + y_r2, color);
        if (wide ? s_wide >= 0 : s >= 0)
        {
            if (wide) { s_wide += (int64_t)four_b2 * (1 - x_r2); } else { s += four_b2 * (1 - x_r2); }
            --x_r2;
        }
        if (wide) { s_wide += (int64_t)a2 * (4 * y_r2 + 6); } else { s += a2 * (4 * y_r2 + 6); }
    }

    // On a very narrow or very flat ellipse a region runs out (it reaches the centre
    // column or row) before it gets to where the other one stopped, which would leave
    // rows or columns of the outline missing. Carry each on in a straight line until
    // they meet. Keep this in step with sr_fill_circle.
    if (x_r2 < 0) { x_r2 = 0; }
    for (; y_r2 < y_tip; ++y_r2)
    {
        draw_pixels(backbuffer, cx0 - x_r2, cy0 - y_r2, cx1 + x_r2, cy1 + y_r2, color);
    }
    if (y_r1 < 0) { y_r1 = 0; }
    for (; x_r1 < x_tip; ++x_r1)
    {
        draw_pixels(backbuffer, cx0 - x_r1, cy0 - y_r1, cx1 + x_r1, cy1 + y_r1, color);
    }
}

// sr_draw_ellipse_points with its terms in int64_t, out of line so that the int32_t walk keeps
// its registers.
static SR_NOINLINE void sr_draw_ellipse_points_wide(sr_backbuffer_t* backbuffer, sr_draw_pixels_mirrored_t draw_pixels, int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, int32_t a, int32_t b, int32_t a2, int32_t b2, sr_pixel_t color)
{
    sr_draw_ellipse_points(backbuffer, draw_pixels, cx0, cy0, cx1, cy1, a, b, a2, b2, true, color);
}

static SR_NOINLINE void sr_draw_band_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x, int32_t y, int32_t w, int32_t h, int32_t rx, int32_t ry, int32_t inset, const sr_arc_sides_t* sides, uint32_t clip, sr_pixel_t color);

void sr_draw_circle_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_draw_outline_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    const sr_pixel_t color = args.color;
    const int32_t thickness = args.thickness > 1 ? args.thickness : 1;

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_rect(backbuffer, sr_record_type_circle, flags, x, y, w, h, 0, args.thickness, color);
        return;
    }

#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        if (w > 0 && h > 0) { sr_aa_rounded_rect(backbuffer, flags, x, y, w, h, w, h, thickness, NULL, color); }
        return;
    }
#endif

    if (thickness > 1)
    {
        if (w <= 0 || h <= 0) { return; }
        const uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x, y, x + w - 1, y + h - 1);
        if (clip != SR_CLIP_REJECTED) { sr_draw_band_aliased(backbuffer, flags, x, y, w, h, w, h, thickness, NULL, clip, color); }
        return;
    }

    if (w <= 2 || h <= 2)
    {
        sr_fill_rect(backbuffer, flags, x, y, w, h, color);
        return;
    }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    const sr_draw_pixels_mirrored_t draw_pixels = clip != SR_CLIP_CHECKED_NONE ? &sr_draw_pixels_mirrored_clip : &sr_draw_pixels_mirrored_noclip;

    int32_t a = w / 2;
    assert(a >= 1);
    int32_t b = h / 2;
    assert(b >= 1);

    int32_t cx0 = x0 + a;
    int32_t cx1 = x1 - a;
    int32_t cy0 = y0 + b;
    int32_t cy1 = y1 - b;

    int32_t a2, b2;
    if (sr_ellipse_walk_squares(a, b, &a2, &b2)) { sr_draw_ellipse_points_wide(backbuffer, draw_pixels, cx0, cy0, cx1, cy1, a, b, a2, b2, color); }
    else { sr_draw_ellipse_points(backbuffer, draw_pixels, cx0, cy0, cx1, cy1, a, b, a2, b2, false, color); }
}

// The rows of a shape that is symmetric about a vertical and a horizontal line, such
// as an ellipse or a rounded rect, drawn a pair at a time: a row of its top half and
// its mirror in the bottom half. What stays the same from row to row.
typedef struct
{
    sr_backbuffer_t* backbuffer;
    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    uint16_t checked;
    int16_t x0, y0, x1, y1; // the centres: the left and right halves' columns, the top and bottom halves' rows
    int16_t skip_top;       // the offset of the top half's row that the bottom half draws, or -1
    int16_t skip_bottom;    // the offset of the bottom half's row that the top half draws, or -1
    int16_t first_row;      // the scissor's rows: a shape taller than a band has most of its own outside them
    int16_t last_row;
    sr_pixel_t color;
} sr_mirrored_rows_t;

// The halves meet when their centres are the same row (y0 == y1) or the bottom half's
// is the row above the top half's (y0 == y1 + 1, as with an even height). Each row they
// share is drawn from one half only. In the second case each half's row 1 is the other
// half's centre row, which must be at least as wide.
static inline void sr_mirrored_rows_init(
    sr_mirrored_rows_t* rows, sr_backbuffer_t* backbuffer,
    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t),
    uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_pixel_t color)
{
    assert(y0 <= y1 + 1);

    rows->backbuffer = backbuffer;
    rows->draw_line_horizontal = draw_line_horizontal;
    rows->checked = checked;
    rows->x0 = x0;
    rows->y0 = y0;
    rows->x1 = x1;
    rows->y1 = y1;
    rows->first_row = backbuffer->scissor_y0;
    rows->last_row = backbuffer->scissor_y1;
    rows->skip_top = -1;
    rows->skip_bottom = -1;
    if (y0 == y1) { rows->skip_bottom = 0; }
    else if (y0 == y1 + 1) { rows->skip_top = 1; rows->skip_bottom = 1; }
    rows->color = color;
}

// The rows dy above the top half's centre and below the bottom half's, each a span
// reaching dx beyond the left and right halves' centres.
static inline void sr_fill_mirrored_rows(const sr_mirrored_rows_t* rows, int32_t dx, int32_t dy)
{
    int32_t x0 = rows->x0 - dx;
    int32_t x1 = rows->x1 + dx;
    // With an even width the right half's centre is the column left of the left half's,
    // so a row that reaches no further than them runs backwards.
    if (x0 > x1) { int32_t tmp = x1; x1 = x0; x0 = tmp; }

    const int32_t top = rows->y0 - dy;
    const int32_t bottom = rows->y1 + dy;
    if (top >= rows->first_row && top <= rows->last_row && dy != rows->skip_top) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, x0, top, x1, rows->color); }
    if (bottom >= rows->first_row && bottom <= rows->last_row && dy != rows->skip_bottom) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, x0, bottom, x1, rows->color); }
}

// One row of a sector: the circle's span x0 to x1 on row y, dy from the centre, clipped by the
// sides.
static void sr_fill_arc_row(const sr_mirrored_rows_t* rows, const sr_arc_sides_t* sides, int32_t x0, int32_t x1, int32_t y, int32_t dy)
{
    const int32_t e0 = sr_arc_side_edge(sides, 0, dy);
    const int32_t e1 = sr_arc_side_edge(sides, 1, dy);
    // lo and hi bound what the sides keep in, or with either, what they both leave out.
    int32_t lo = -SR_ARC_SIDE_FAR;
    int32_t hi = SR_ARC_SIDE_FAR;
    if (sides->right[0] != sides->either) { lo = e0; } else { hi = e0 - 1; }
    if (sides->right[1] != sides->either)
    {
        if (e1 > lo) { lo = e1; }
    }
    else if (e1 - 1 < hi) { hi = e1 - 1; }

    if (!sides->either)
    {
        if (lo < x0) { lo = x0; }
        if (hi > x1) { hi = x1; }
        if (lo <= hi) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, lo, y, hi, rows->color); }
        return;
    }
    if (lo > hi)
    {
        rows->draw_line_horizontal(rows->backbuffer, rows->checked, x0, y, x1, rows->color);
        return;
    }
    if (lo > x0) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, x0, y, lo - 1 < x1 ? lo - 1 : x1, rows->color); }
    if (hi < x1) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, hi + 1 > x0 ? hi + 1 : x0, y, x1, rows->color); }
}

// sr_fill_mirrored_rows, clipped by a sector's sides when there are any.
static SR_ALWAYS_INLINE void sr_fill_mirrored_rows_arc(const sr_mirrored_rows_t* rows, const sr_arc_sides_t* sides, int32_t dx, int32_t dy)
{
    if (sides == NULL)
    {
        sr_fill_mirrored_rows(rows, dx, dy);
        return;
    }
    int32_t x0 = rows->x0 - dx;
    int32_t x1 = rows->x1 + dx;
    if (x0 > x1) { int32_t tmp = x1; x1 = x0; x0 = tmp; }
    const int32_t top = rows->y0 - dy;
    const int32_t bottom = rows->y1 + dy;
    if (dy != rows->skip_top && top >= sides->first_row && top <= sides->last_row) { sr_fill_arc_row(rows, sides, x0, x1, top, -dy); }
    if (dy != rows->skip_bottom && bottom >= sides->first_row && bottom <= sides->last_row) { sr_fill_arc_row(rows, sides, x0, x1, bottom, dy); }
}

// The rows of an ellipse a and b from its centres to its edge, by the midpoint walk with
// sr_ellipse_walk_squares' a2, b2 and wide, each clipped by a sector's sides when there are any.
static SR_ALWAYS_INLINE void sr_fill_ellipse_rows(const sr_mirrored_rows_t* rows, int32_t a, int32_t b, int32_t a2, int32_t b2, bool wide, const sr_arc_sides_t* sides)
{
    int32_t four_a2 = 4 * a2;
    int32_t four_b2 = 4 * b2;

    // First region: step x from the top/bottom of the ellipse, round to where its slope is -1.
    // The error term is s, or s_wide with wide.
    int32_t s = 0;
    int64_t s_wide = 0;
    if (wide) { s_wide = 2 * (int64_t)b2 + (int64_t)a2 * (1 - 2 * b); } else { s = 2 * b2 + a2 * (1 - 2 * b); }
    int32_t y_last = b;
    int32_t x_1;
    {
        int32_t x, y;
        for (x = 0, x_1 = x - 1, y = b; wide ? (int64_t)b2 * x <= (int64_t)a2 * y : b2 * x <= a2 * y; ++x, ++x_1)
        {
            if (y < y_last)
            {
                // In this part of the circle (both upper & lower octants) it is
                // very likely to have multiple steps in x before advancing y.
                // Only draw the segment when y changes. Note x increments in
                // every iteration so it is sufficient to just use x-1.
                sr_fill_mirrored_rows_arc(rows, sides, x_1, y_last);
                y_last = y;
            }
            if (wide ? s_wide >= 0 : s >= 0)
            {
                if (wide) { s_wide += (int64_t)four_a2 * (1 - y); } else { s += four_a2 * (1 - y); }
                --y;
            }
            if (wide) { s_wide += (int64_t)b2 * (4 * x + 6); } else { s += b2 * (4 * x + 6); }
        }
    }

    // Second region: step y from the left/right of the ellipse, round to the same point.
    if (wide) { s_wide = 2 * (int64_t)a2 + (int64_t)b2 * (1 - 2 * a); } else { s = 2 * a2 + b2 * (1 - 2 * a); }
    int32_t x_r2 = a;
    int32_t y_r2 = 0;
    for (; wide ? (int64_t)a2 * y_r2 <= (int64_t)b2 * x_r2 : a2 * y_r2 <= b2 * x_r2; ++y_r2)
    {
        sr_fill_mirrored_rows_arc(rows, sides, x_r2, y_r2);
        if (wide ? s_wide >= 0 : s >= 0)
        {
            if (wide) { s_wide += (int64_t)four_b2 * (1 - x_r2); } else { s += four_b2 * (1 - x_r2); }
            --x_r2;
        }
        if (wide) { s_wide += (int64_t)a2 * (4 * y_r2 + 6); } else { s += a2 * (4 * y_r2 + 6); }
    }

    // The row the first region finished on, whether or not y advanced on the way out,
    // unless the second region reached it (which it does with a span at least as wide).
    if (y_last >= y_r2) { sr_fill_mirrored_rows_arc(rows, sides, x_1, y_last); }

    // On a very narrow ellipse the second region runs out (it reaches the centre column)
    // before it gets to the rows the first one drew, which would leave rows unfilled.
    // Carry it on straight up/down until they meet. Keep this in step with sr_draw_circle.
    if (x_r2 < 0) { x_r2 = 0; }
    for (; y_r2 < y_last; ++y_r2)
    {
        sr_fill_mirrored_rows_arc(rows, sides, x_r2, y_r2);
    }
}

// sr_fill_ellipse_rows with its terms in int64_t and no sides, out of line so that the int32_t
// walk keeps its registers.
static SR_NOINLINE void sr_fill_ellipse_rows_wide(const sr_mirrored_rows_t* rows, int32_t a, int32_t b, int32_t a2, int32_t b2)
{
    sr_fill_ellipse_rows(rows, a, b, a2, b2, true, NULL);
}

// sr_fill_circle without SR_DRAW_ANTIALIAS, or recording, out of line so that the check for it
// costs its loops no registers (codegen.py).
static SR_NOINLINE void sr_fill_circle_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_draw); }
    if (sr_backbuffer_is_recording(backbuffer))
    {
        ++backbuffer->version;
        sr_record_rect(backbuffer, sr_record_type_fill_circle, flags, x, y, w, h, 0, 0, color);
        return;
    }

    if (w <= 2 || h <= 2)
    {
        sr_fill_rect(backbuffer, flags, x, y, w, h, color);
        return;
    }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal_clip;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
    }

    int32_t a = w / 2;
    assert(a >= 1);
    int32_t b = h / 2;
    assert(b >= 1);

    // The centres. With an even width or height they are two columns or rows, and the
    // right or bottom half's is the one left of or above the other's.
    sr_mirrored_rows_t rows;
    sr_mirrored_rows_init(&rows, backbuffer, draw_line_horizontal, flags, x0 + a, y0 + b, x1 - a, y1 - b, color);
    int32_t a2, b2;
    if (sr_ellipse_walk_squares(a, b, &a2, &b2)) { sr_fill_ellipse_rows_wide(&rows, a, b, a2, b2); }
    else { sr_fill_ellipse_rows(&rows, a, b, a2, b2, false, NULL); }

    // Here rather than first, where it cost the loops above registers (codegen.py). Smaller
    // circles add it in sr_fill_rect, and rejected ones draw nothing.
    sr_backbuffer_drawing(backbuffer);
}

void sr_fill_circle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_t color)
{
#if SR_ANTIALIAS
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    if ((flags & SR_DRAW_ANTIALIAS) != 0 && !sr_backbuffer_is_recording(backbuffer))
    {
        sr_backbuffer_drawing(backbuffer);
        if (w > 0 && h > 0) { sr_aa_rounded_rect(backbuffer, flags, x, y, w, h, w, h, 0, NULL, color); }
        return;
    }
#endif

    sr_fill_circle_aliased(backbuffer, flags, x, y, w, h, color);
}

// Sets an aliased sector's sides but not its centre or rows, for the sines and cosines of its
// angles a sweep apart, sweep not 0, on a circle radius.
static void sr_arc_sides_set(sr_arc_sides_t* sides, int32_t radius, sr_fixed_t sin_min, sr_fixed_t cos_min, sr_fixed_t sin_max, sr_fixed_t cos_max, sr_fixed_t sweep)
{
    // The half-planes of sr_aa_arc's wedge: a x + b y >= 0 from the centre, inside clockwise from
    // the start and anticlockwise from the end, as y points down.
    const sr_fixed_t a[2] = { -sin_min, sin_max };
    const sr_fixed_t b[2] = { cos_min, -cos_max };
    // A slope steeper than this puts the edge past the circle on every row but the centre's.
    const int32_t slope_limit = (radius + 1) * (1 << SR_ARC_SLOPE_SHIFT);
    for (uint32_t i = 0; i < 2; ++i)
    {
        sides->horizontal[i] = a[i] == 0;
        sides->right[i] = a[i] >= 0;
        sides->below[i] = b[i] > 0;
        int32_t slope = 0;
        if (a[i] != 0)
        {
            // |b| is at most 1, so the scaled numerator fits; (-n) / (-d) is n / d, so a sector
            // sharing this side gets the same slope.
            slope = -b[i] * (1 << SR_ARC_SLOPE_SHIFT) / a[i];
            if (slope > slope_limit) { slope = slope_limit; }
            if (slope < -slope_limit) { slope = -slope_limit; }
        }
        sides->slope[i] = slope;
    }
    sides->either = sweep > SR_FIXED_360 / 2;
}

// Sets up an aliased sector's sides and rows, for angles taken modulo 360 a sweep apart, sweep
// not 0, and tests its box against the scissor as sr_scissor_test_rect does.
static uint32_t sr_arc_sides_init(sr_arc_sides_t* sides, sr_backbuffer_t* backbuffer, uint16_t* flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_fixed_t sweep)
{
    assert(sweep > 0 && sweep < SR_FIXED_360);

    sr_fixed_t sin_min, cos_min, sin_max, cos_max;
    sr_maths_trig(a_min, &sin_min, &cos_min);
    sr_maths_trig(a_max, &sin_max, &cos_max);

    // The sector's box, from the centre: its ends, a pixel either side for the rounding of the
    // circle and the sides, and the circle's edge where the sweep passes an axis.
    const int32_t end_x[2] = { SR_FIXED_TO_INT32(radius * cos_min), SR_FIXED_TO_INT32(radius * cos_max) };
    const int32_t end_y[2] = { SR_FIXED_TO_INT32(radius * sin_min), SR_FIXED_TO_INT32(radius * sin_max) };
    int32_t left = 0, top = 0, right = 0, bottom = 0;
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (end_x[i] - 1 < left) { left = end_x[i] - 1; }
        if (end_x[i] + 2 > right) { right = end_x[i] + 2; }
        if (end_y[i] - 1 < top) { top = end_y[i] - 1; }
        if (end_y[i] + 2 > bottom) { bottom = end_y[i] + 2; }
    }
    // An axis at angle a is in the sweep when a is less than sweep past a_min.
    sr_fixed_t to_axis = -a_min;
    if (to_axis < 0) { to_axis += SR_FIXED_360; }
    if (to_axis < sweep) { right = radius; }
    to_axis = SR_FIXED_360 / 4 - a_min;
    if (to_axis < 0) { to_axis += SR_FIXED_360; }
    if (to_axis < sweep) { bottom = radius; }
    to_axis = SR_FIXED_360 / 2 - a_min;
    if (to_axis < 0) { to_axis += SR_FIXED_360; }
    if (to_axis < sweep) { left = -radius; }
    to_axis = SR_FIXED_360 * 3 / 4 - a_min;
    if (to_axis < 0) { to_axis += SR_FIXED_360; }
    if (to_axis < sweep) { top = -radius; }
    if (left < -radius) { left = -radius; }
    if (top < -radius) { top = -radius; }
    if (right > radius) { right = radius; }
    if (bottom > radius) { bottom = radius; }

    uint32_t clip = sr_scissor_test_rect(backbuffer, flags, cx + left, cy + top, cx + right, cy + bottom);
    if (clip == SR_CLIP_REJECTED) { return clip; }

    sr_arc_sides_set(sides, radius, sin_min, cos_min, sin_max, cos_max, sweep);
    sides->cx = cx;
    sides->first_row = cy + top > backbuffer->scissor_y0 ? cy + top : backbuffer->scissor_y0;
    sides->last_row = cy + bottom < backbuffer->scissor_y1 ? cy + bottom : backbuffer->scissor_y1;
    return clip;
}

// The angles taken modulo 360, and the sweep between them: 0 for a whole turn.
static sr_fixed_t sr_arc_angles(sr_fixed_t* a_min, sr_fixed_t* a_max)
{
    *a_min %= SR_FIXED_360; if (*a_min < 0) { *a_min += SR_FIXED_360; }
    *a_max %= SR_FIXED_360; if (*a_max < 0) { *a_max += SR_FIXED_360; }
    sr_fixed_t sweep = *a_max - *a_min;
    if (sweep < 0) { sweep += SR_FIXED_360; }
    return sweep;
}

// sr_fill_arc without SR_DRAW_ANTIALIAS: the rows of sr_fill_circle's circle 2 * radius + 1
// across, clipped by the sector's sides, so that a whole turn is that circle.
static SR_NOINLINE void sr_fill_arc_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    // The whole circle, 2 * radius + 1 across, must fit in int16_t.
    assert(radius > 0 && radius <= INT16_MAX / 2);

    const sr_fixed_t sweep = sr_arc_angles(&a_min, &a_max);
    if (sweep == 0)
    {
        const int32_t size = 2 * radius + 1;
        sr_fill_circle_aliased(backbuffer, flags, (int16_t)(cx - radius), (int16_t)(cy - radius), (int16_t)size, (int16_t)size, color);
        return;
    }

    sr_arc_sides_t sides;
    const uint32_t clip = sr_arc_sides_init(&sides, backbuffer, &flags, cx, cy, radius, a_min, a_max, sweep);
    if (clip == SR_CLIP_REJECTED) { return; }

    sr_mirrored_rows_t rows;
    sr_mirrored_rows_init(&rows, backbuffer, clip != SR_CLIP_CHECKED_NONE ? &sr_draw_line_horizontal_clip : &sr_draw_line_horizontal_noclip, flags, cx, cy, cx, cy, color);
    // A circle's squares, as sr_ellipse_walk_squares gives them.
    sr_fill_ellipse_rows(&rows, radius, radius, 1, 1, false, &sides);
}

// A span of sr_draw_band_aliased's row y, dy from the centre row, clipped by the sides if any.
static SR_ALWAYS_INLINE void sr_draw_band_span(const sr_mirrored_rows_t* rows, const sr_arc_sides_t* sides, int32_t x0, int32_t x1, int32_t y, int32_t dy)
{
    if (x0 > x1) { return; }
    if (sides == NULL)
    {
        if (y >= rows->first_row && y <= rows->last_row) { rows->draw_line_horizontal(rows->backbuffer, rows->checked, x0, y, x1, rows->color); }
    }
    else if (y >= sides->first_row && y <= sides->last_row) { sr_fill_arc_row(rows, sides, x0, x1, y, dy); }
}

// Draws, aliased, the outline inset pixels thick (0 for the whole shape) of sr_aa_rounded_rect's
// shape with the same x, y, w, h, rx and ry: the pixels whose centres are inside that shape and
// outside the one inset pixels in from every side, whose corners have the same centres. With
// sides, each row is clipped by them as sr_fill_arc's are, about the rect's centre pixel. clip and
// flags are sr_scissor_test_rect's for the rect, or for sides, sr_arc_sides_init's.
static SR_NOINLINE void sr_draw_band_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t x, int32_t y, int32_t w, int32_t h, int32_t rx, int32_t ry, int32_t inset, const sr_arc_sides_t* sides, uint32_t clip, sr_pixel_t color)
{
    assert(w >= 1 && h >= 1 && rx >= 1 && rx <= w && ry >= 1 && ry <= h && inset >= 0);
    assert(rx <= INT16_MAX && ry <= INT16_MAX);
    if (2 * inset >= w || 2 * inset >= h) { inset = 0; }

    sr_mirrored_rows_t rows;
    sr_mirrored_rows_init(&rows, backbuffer, clip != SR_CLIP_CHECKED_NONE ? &sr_draw_line_horizontal_clip : &sr_draw_line_horizontal_noclip, flags, x, y, x, y, color);
    const int32_t right = x + w - 1;
    const int32_t bottom = y + h - 1;
    const int32_t centre_row = y + (h >> 1);

    // As in sr_aa_rounded_rect, a pixel k columns in from the left or right side and j rows in
    // from the top or bottom is X = rx - 1 - 2k and Y = ry - 1 - 2j half pixels from its corner's
    // centre. It is inside the corner when X^2 ry^2 + Y^2 rx^2 <= rx^2 ry^2, and inside the shape
    // where X or Y is negative, beside the corners. The squares fit in 30 bits, their products
    // in 60.
    const int32_t corner_columns = (rx + 1) >> 1;
    // Columns between the corners, inside on every row.
    const bool middle = rx < w;
    const int64_t rx2 = (int64_t)rx * rx;
    const int64_t ry2 = (int64_t)ry * ry;
    const int32_t inner_rx = rx - 2 * inset;
    const int32_t inner_ry = ry - 2 * inset;
    // With no radius left, the inside's corners are square.
    const bool inner_round = inset > 0 && inner_rx > 0 && inner_ry > 0;
    const int64_t inner_rx2 = (int64_t)inner_rx * inner_rx;
    const int64_t inner_ry2 = (int64_t)inner_ry * inner_ry;

    // The first column inside each shape: towards the centre row they only move outwards.
    int32_t k_outer = corner_columns;
    int32_t k_inner = corner_columns;
    for (int32_t j = 0; y + j <= bottom - j; ++j)
    {
        const int32_t y_corner = ry - 1 - 2 * j;
        if (y_corner >= 0)
        {
            const int64_t limit = rx2 * (ry2 - (int64_t)y_corner * y_corner);
            for (; k_outer > 0; --k_outer)
            {
                const int64_t x_corner = rx + 1 - 2 * k_outer;
                if (x_corner * x_corner * ry2 > limit) { break; }
            }
        }
        else { k_outer = 0; }

        // The first column inside the inside, or -1 when the row has none.
        int32_t k_in = -1;
        if (inset > 0 && j >= inset)
        {
            if (!inner_round || y_corner < 0) { k_in = inset; }
            else
            {
                const int64_t limit = inner_rx2 * (inner_ry2 - (int64_t)y_corner * y_corner);
                for (; k_inner > inset; --k_inner)
                {
                    const int64_t x_corner = rx + 1 - 2 * k_inner;
                    if (x_corner * x_corner * inner_ry2 > limit) { break; }
                }
                if (k_inner < corner_columns || middle) { k_in = k_inner; }
            }
        }

        const int32_t top = y + j;
        const int32_t row_bottom = bottom - j;
        for (int32_t half = 0; half < 2; ++half)
        {
            const int32_t row = half == 0 ? top : row_bottom;
            if (half == 1 && row_bottom == top) { break; }
            if (k_in < 0) { sr_draw_band_span(&rows, sides, x + k_outer, right - k_outer, row, row - centre_row); }
            else
            {
                sr_draw_band_span(&rows, sides, x + k_outer, x + k_in - 1, row, row - centre_row);
                sr_draw_band_span(&rows, sides, right - k_in + 1, right - k_outer, row, row - centre_row);
            }
        }
    }
}

// sr_draw_arc thicker than a pixel and without SR_DRAW_ANTIALIAS: sr_draw_band_aliased for the
// circle 2 * radius + 1 across, clipped by the sector's sides.
static void sr_draw_arc_band_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, int32_t thickness, sr_pixel_t color)
{
    assert(radius > 0 && radius <= INT16_MAX / 2);
    const sr_fixed_t sweep = sr_arc_angles(&a_min, &a_max);
    const int32_t size = 2 * radius + 1;
    sr_arc_sides_t sides;
    uint32_t clip;
    if (sweep == 0) { clip = sr_scissor_test_rect(backbuffer, &flags, cx - radius, cy - radius, cx + radius, cy + radius); }
    else { clip = sr_arc_sides_init(&sides, backbuffer, &flags, cx, cy, radius, a_min, a_max, sweep); }
    if (clip == SR_CLIP_REJECTED) { return; }
    sr_draw_band_aliased(backbuffer, flags, cx - radius, cy - radius, size, size, size, size, thickness, sweep == 0 ? NULL : &sides, clip, color);
}

// A side of an aliased sector as a half-plane through the centre: a pixel dx and dy from the
// centre is inside when a * dx + b * dy >= 0, or > 0 when strict. These are the pixels
// sr_arc_side_edge puts inside, as a whole x is at least ceil(q) exactly when it is at least q.
typedef struct
{
    int32_t a;
    int32_t b;
    bool strict;
} sr_arc_plane_t;

// A plane's changes along an octant's steps: u along its axis, v back towards the centre, for
// the octant whose axis is x (y with swap) and whose pixels lie towards sx and sy. Each pixel of
// the octant is a sum of its axis's direction (-v) and its diagonal's (u - v), neither weight
// negative, so all_in is set when the plane holds for every pixel and all_out when it holds for
// none. The changes fit in int32_t: |a| + |b| is at most (radius + 2) << 16.
static SR_ALWAYS_INLINE void sr_arc_plane_steps(const sr_arc_plane_t* plane, int32_t sx, int32_t sy, bool swap, int32_t* u, int32_t* v, bool* all_in, bool* all_out)
{
    const int32_t along_x = sx > 0 ? plane->a : -plane->a;
    const int32_t along_y = sy > 0 ? plane->b : -plane->b;
    *u = swap ? along_y : along_x;
    *v = swap ? -along_x : -along_y;
    const int32_t strict = plane->strict ? 1 : 0;
    const bool axis_in = -*v - strict >= 0;
    const bool diagonal_in = *u - *v - strict >= 0;
    *all_in = axis_in && diagonal_in;
    *all_out = !axis_in && !diagonal_in;
}

// The largest radius whose planes' values fit in int32_t: they reach (1 << SR_ARC_SLOPE_SHIFT) *
// radius * (radius + 2), with sr_arc_sides_init's slopes at most radius + 1 across a pixel.
#define SR_ARC_PLANE_RADIUS_32 179

// One octant of the outline of sr_draw_circle's circle radius, by the midpoint walk: steps u and
// v from the centre, 0 <= u <= v, turned into the octant. Each step of u moves the pixel, its
// byte offset from first_row's start and the planes' values by u_*, each step of v down by v_*.
// The planes' values are less 1 for a strict plane, so a pixel is inside one where its value
// is not negative; for a sector wider than half a turn they are complemented, so a pixel is
// outside one where its value is not negative.
typedef struct
{
    int32_t x;
    int32_t y;
    int32_t offset;
    int32_t u_x;
    int32_t u_y;
    int32_t u_offset;
    int32_t v_x;
    int32_t v_y;
    int32_t v_offset;
    int64_t plane[2];       // at the first pixel
    int32_t u_plane[2];
    int32_t v_plane[2];
} sr_arc_octant_t;

// What every octant of one outline shares: the scissor's rows first_row to first_row + row_span
// (base is first_row's start) and its columns x0 to x0 + column_span; either is -1 for a sector
// wider than half a turn, 0 otherwise.
typedef struct
{
    uint8_t* base;
    int32_t radius;
    int32_t either;
    int32_t first_row;
    uint32_t row_span;
    int32_t x0;
    uint32_t column_span;
    sr_pixel_t color;
} sr_arc_walk_t;

// Draws an octant's pixels, with rows only those within walk's rows, with columns only those
// within its columns, with test only those inside the planes, their values in int64_t with
// wide. The eight octants are sr_draw_ellipse_points' pixels for that circle, as its two regions
// mirror each other and its carrying on never runs for a circle.
static SR_ALWAYS_INLINE void sr_draw_arc_octant(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant, bool test, bool wide, bool rows, bool columns)
{
    const int32_t radius = walk->radius;
    const int32_t either = walk->either;
    const int32_t first_row = walk->first_row;
    const uint32_t row_span = walk->row_span;
    const int32_t x0 = walk->x0;
    const uint32_t column_span = walk->column_span;
    const sr_pixel_t color = walk->color;
    const int32_t u_offset = octant->u_offset;
    const int32_t v_offset = octant->v_offset;
    int32_t x = octant->x;
    int32_t y = octant->y;
    uint8_t* pixel = walk->base + octant->offset;
    // A whole octant's planes are not set.
    int64_t wide0 = test && wide ? octant->plane[0] : 0;
    int64_t wide1 = test && wide ? octant->plane[1] : 0;
    int32_t plane0 = test && !wide ? (int32_t)octant->plane[0] : 0;
    int32_t plane1 = test && !wide ? (int32_t)octant->plane[1] : 0;
    // sr_draw_ellipse_points' first region for a and b both radius, its terms divided by radius^2.
    int32_t s = 3 - 2 * radius;
    int32_t v = radius;
    for (int32_t u = 0; u <= v; ++u)
    {
        bool draw = true;
        if (rows) { draw = (uint32_t)(y - first_row) <= row_span; }
        if (columns) { draw = draw && (uint32_t)(x - x0) <= column_span; }
        // Inside both planes, or with either not outside both.
        if (test && wide) { draw = draw && ((wide0 | wide1) ^ either) >= 0; }
        if (test && !wide) { draw = draw && ((plane0 | plane1) ^ either) >= 0; }
        if (draw) { *(sr_pixel_t*)pixel = color; }
        if (s >= 0)
        {
            s += 4 * (1 - v);
            --v;
            if (columns) { x += octant->v_x; }
            if (rows) { y += octant->v_y; }
            pixel += v_offset;
            if (test && wide) { wide0 += octant->v_plane[0]; wide1 += octant->v_plane[1]; }
            if (test && !wide) { plane0 += octant->v_plane[0]; plane1 += octant->v_plane[1]; }
        }
        s += 4 * u + 6;
        if (columns) { x += octant->u_x; }
        if (rows) { y += octant->u_y; }
        pixel += u_offset;
        if (test && wide) { wide0 += octant->u_plane[0]; wide1 += octant->u_plane[1]; }
        if (test && !wide) { plane0 += octant->u_plane[0]; plane1 += octant->u_plane[1]; }
    }
}

// sr_draw_arc_octant's cases, each a function of its own so that the octants' setup keeps its
// registers: whole or tested, within the scissor, crossing its rows or crossing its columns too,
// and tested in int64_t.
static SR_NOINLINE void sr_draw_arc_octant_whole(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, false, false, false, false); }
static SR_NOINLINE void sr_draw_arc_octant_whole_rows(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, false, false, true, false); }
static SR_NOINLINE void sr_draw_arc_octant_whole_clip(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, false, false, true, true); }
static SR_NOINLINE void sr_draw_arc_octant_test(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, true, false, false, false); }
static SR_NOINLINE void sr_draw_arc_octant_test_rows(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, true, false, true, false); }
static SR_NOINLINE void sr_draw_arc_octant_test_clip(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, true, false, true, true); }
static SR_NOINLINE void sr_draw_arc_octant_test_wide(const sr_arc_walk_t* walk, const sr_arc_octant_t* octant) { sr_draw_arc_octant(walk, octant, true, true, true, true); }

// The octants of an aliased sector's outline, for sr_arc_angles' a_min, a_max and sweep, on rows
// first_row to last_row: each drawn whole, drawn pixel by pixel within the planes, or skipped.
static void sr_draw_arc_octants(sr_backbuffer_t* backbuffer, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_fixed_t sweep, const sr_arc_plane_t planes[2], bool either, int32_t first_row, int32_t last_row, sr_pixel_t color)
{
    const sr_arc_walk_t walk = {
        sr_backbuffer_row(backbuffer, first_row),
        radius,
        either ? -1 : 0,
        first_row,
        (uint32_t)(last_row - first_row),
        backbuffer->scissor_x0,
        (uint32_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0),
        color,
    };
    const int32_t pitch = backbuffer->pitch;
    const bool wide = radius > SR_ARC_PLANE_RADIUS_32;
    // Bounds on an octant's pixels: u at most radius / sqrt(2), v at least radius / sqrt(2) - 1.
    const int32_t u_max = (3 * radius) / 4 + 1;
    const int32_t v_min = radius / 2 - 1;

    // The octants the angles fall in, by angle: 0 from 0 to 45 degrees, clockwise as y points
    // down; the planes decide which of their pixels are drawn. A side's direction is out by less
    // than 0.05 degrees (sr_maths_trig's precision and the slope's), so it can put pixels across
    // an octant's edge only when its angle is within margin of it: then one octant more.
    const sr_fixed_t eighth = SR_FIXED_360 / 8;
    const sr_fixed_t margin = SR_FIXED_360 / 256;
    uint32_t first_octant = (uint32_t)(a_min / eighth);
    const uint32_t last_octant = (uint32_t)(a_max / eighth);
    uint32_t count = ((last_octant - first_octant) & 7) + 1;
    if (a_min - (sr_fixed_t)first_octant * eighth < margin) { first_octant += 7; ++count; }
    if ((sr_fixed_t)(last_octant + 1) * eighth - a_max < margin) { ++count; }
    if (sweep >= SR_FIXED_360 * 3 / 4 || count > 8) { count = 8; }
    for (uint32_t n = 0; n < count; ++n)
    {
        const uint32_t k = (first_octant + n) & 7;
        const int32_t sx = ((k + 2) & 4) != 0 ? -1 : 1;
        const int32_t sy = (k & 4) != 0 ? -1 : 1;
        const bool swap = ((k + 1) & 2) == 0;

        // The octant's box from the centre, as the distances along each axis's sign.
        const int32_t near_x = swap ? v_min : 0;
        const int32_t far_x = swap ? radius : u_max;
        const int32_t near_y = swap ? 0 : v_min;
        const int32_t far_y = swap ? u_max : radius;
        const int32_t left = sx > 0 ? cx + near_x : cx - far_x;
        const int32_t right = sx > 0 ? cx + far_x : cx - near_x;
        const int32_t top = sy > 0 ? cy + near_y : cy - far_y;
        const int32_t bottom = sy > 0 ? cy + far_y : cy - near_y;
        if (bottom < first_row || top > last_row || right < backbuffer->scissor_x0 || left > backbuffer->scissor_x1) { continue; }

        // u steps along the octant's axis from (0, radius), turned; v steps back towards the
        // centre: each step is one axis's or none.
        int32_t u_plane[2];
        int32_t v_plane[2];
        bool all_in[2];
        bool all_out[2];
        sr_arc_plane_steps(&planes[0], sx, sy, swap, &u_plane[0], &v_plane[0], &all_in[0], &all_out[0]);
        sr_arc_plane_steps(&planes[1], sx, sy, swap, &u_plane[1], &v_plane[1], &all_in[1], &all_out[1]);
        const bool whole = either ? all_in[0] || all_in[1] : all_in[0] && all_in[1];
        const bool none = either ? all_out[0] && all_out[1] : all_out[0] || all_out[1];
        if (none) { continue; }

        const int32_t step_x = sx > 0 ? (int32_t)sizeof(sr_pixel_t) : -(int32_t)sizeof(sr_pixel_t);
        const int32_t step_y = sy > 0 ? pitch : -pitch;
        sr_arc_octant_t octant;
        octant.u_x = swap ? 0 : sx;
        octant.u_y = swap ? sy : 0;
        octant.v_x = swap ? -sx : 0;
        octant.v_y = swap ? 0 : -sy;
        octant.x = swap ? (sx > 0 ? cx + radius : cx - radius) : cx;
        octant.y = swap ? cy : (sy > 0 ? cy + radius : cy - radius);
        octant.offset = pitch * (octant.y - first_row) + (int32_t)sizeof(sr_pixel_t) * octant.x;
        octant.u_offset = swap ? step_y : step_x;
        octant.v_offset = swap ? -step_x : -step_y;
        if (!whole)
        {
            for (uint32_t i = 0; i < 2; ++i)
            {
                const int32_t strict = planes[i].strict ? 1 : 0;
                const int64_t plane = wide ? -(int64_t)radius * v_plane[i] - strict : (int64_t)(-radius * v_plane[i] - strict);
                octant.u_plane[i] = either ? -u_plane[i] : u_plane[i];
                octant.v_plane[i] = either ? -v_plane[i] : v_plane[i];
                octant.plane[i] = either ? ~plane : plane;
            }
        }

        // An octant within the scissor needs no test of each pixel's row or column: one that
        // crosses a band's edge, the usual case, tests rows alone.
        const bool columns = left < backbuffer->scissor_x0 || right > backbuffer->scissor_x1;
        const bool rows = columns || top < first_row || bottom > last_row;
        if (whole)
        {
            if (columns) { sr_draw_arc_octant_whole_clip(&walk, &octant); }
            else if (rows) { sr_draw_arc_octant_whole_rows(&walk, &octant); }
            else { sr_draw_arc_octant_whole(&walk, &octant); }
        }
        else
        {
            if (wide) { sr_draw_arc_octant_test_wide(&walk, &octant); }
            else if (columns) { sr_draw_arc_octant_test_clip(&walk, &octant); }
            else if (rows) { sr_draw_arc_octant_test_rows(&walk, &octant); }
            else { sr_draw_arc_octant_test(&walk, &octant); }
        }
    }
}

// sr_draw_arc and, with closed set, sr_draw_arc_closed without SR_DRAW_ANTIALIAS: the pixels of
// sr_draw_circle's outline, for the circle 2 * radius + 1 across, that sr_fill_arc fills, and
// for closed, lines from the centre to the arc's ends.
static SR_NOINLINE void sr_draw_arc_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, bool closed, sr_pixel_t color)
{
    // The whole circle, 2 * radius + 1 across, must fit in int16_t.
    assert(radius > 0 && radius <= INT16_MAX / 2);

    const sr_fixed_t sweep = sr_arc_angles(&a_min, &a_max);
    if (sweep == 0)
    {
        // The circle, and for closed one radius, to the start, as sr_aa_arc draws.
        const uint16_t checked = (uint16_t)(flags & ~SR_DRAW_ANTIALIAS);
        const int32_t size = 2 * radius + 1;
        sr_draw_circle(backbuffer, checked, (int16_t)(cx - radius), (int16_t)(cy - radius), (int16_t)size, (int16_t)size, color);
        if (closed)
        {
            sr_fixed_t sin_min, cos_min;
            sr_maths_trig(a_min, &sin_min, &cos_min);
            sr_draw_line_clip(backbuffer, checked, cx, cy, cx + SR_FIXED_TO_INT32(radius * cos_min + SR_FIXED_HALF), cy + SR_FIXED_TO_INT32(radius * sin_min + SR_FIXED_HALF), color);
        }
        return;
    }

    // sr_fill_arc's sides. Its box is not needed: each octant tests its own against the scissor.
    sr_fixed_t sin_min, cos_min, sin_max, cos_max;
    sr_maths_trig(a_min, &sin_min, &cos_min);
    sr_maths_trig(a_max, &sin_max, &cos_max);
    sr_arc_sides_t sides;
    sr_arc_sides_set(&sides, radius, sin_min, cos_min, sin_max, cos_max, sweep);

    // sr_arc_side_edge's sides as planes.
    sr_arc_plane_t planes[2];
    for (uint32_t i = 0; i < 2; ++i)
    {
        if (sides.horizontal[i])
        {
            // The rows at or below the centre, or those above it.
            planes[i].a = 0;
            planes[i].b = sides.below[i] ? 1 : -1;
            planes[i].strict = !sides.below[i];
        }
        else
        {
            // Right-keeping: dx >= slope * dy; left-keeping: dx < slope * dy.
            const int32_t sign = sides.right[i] ? 1 : -1;
            planes[i].a = sign * (1 << SR_ARC_SLOPE_SHIFT);
            planes[i].b = -sign * sides.slope[i];
            planes[i].strict = !sides.right[i];
        }
    }
    if (sr_scissor_is_empty(backbuffer)) { return; }
    sr_draw_arc_octants(backbuffer, cx, cy, radius, a_min, a_max, sweep, planes, sides.either, backbuffer->scissor_y0, backbuffer->scissor_y1, color);
    if (closed)
    {
        // The lines lie in the circle's box.
        const uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, cx - radius, cy - radius, cx + radius, cy + radius);
        if (clip == SR_CLIP_REJECTED) { return; }
        void (*draw_line)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, int32_t, sr_pixel_t) = clip != SR_CLIP_CHECKED_NONE ? &sr_draw_line_clip : &sr_draw_line_noclip;
        const uint16_t checked = (uint16_t)(flags & ~SR_DRAW_ANTIALIAS);
        draw_line(backbuffer, checked, cx, cy, cx + SR_FIXED_TO_INT32(radius * cos_min + SR_FIXED_HALF), cy + SR_FIXED_TO_INT32(radius * sin_min + SR_FIXED_HALF), color);
        draw_line(backbuffer, checked, cx, cy, cx + SR_FIXED_TO_INT32(radius * cos_max + SR_FIXED_HALF), cy + SR_FIXED_TO_INT32(radius * sin_max + SR_FIXED_HALF), color);
    }
}

void sr_draw_rect_rounded_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, sr_draw_outline_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    const sr_pixel_t color = args.color;
    const int32_t thickness = args.thickness > 1 ? args.thickness : 1;

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_rect(backbuffer, sr_record_type_rect_rounded, flags, x, y, w, h, radius, args.thickness, color);
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    int32_t size = w < h ? w : h;

    if (radius * 2 > size) { radius = size / 2; }

    if (radius <= 0)
    {
        sr_draw_rect_with_args(backbuffer, flags, x, y, w, h, args);
        return;
    }

#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        sr_aa_rounded_rect(backbuffer, flags, x, y, w, h, 2 * radius, 2 * radius, thickness, NULL, color);
        return;
    }
#endif

    if (thickness > 1)
    {
        const uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x, y, x + w - 1, y + h - 1);
        if (clip != SR_CLIP_REJECTED) { sr_draw_band_aliased(backbuffer, flags, x, y, w, h, 2 * radius, 2 * radius, thickness, NULL, clip, color); }
        return;
    }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    void (*draw_line_vertical)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    sr_draw_pixels_mirrored_t draw_pixels;
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal_clip;
        draw_line_vertical = &sr_draw_line_vertical_clip;
        draw_pixels = &sr_draw_pixels_mirrored_clip;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
        draw_line_vertical = &sr_draw_line_vertical_noclip;
        draw_pixels = &sr_draw_pixels_mirrored_noclip;
    }

    int32_t radius1 = radius + 1;
    int32_t x0_ = x0 + radius1;
    int32_t y0_ = y0 + radius1;
    int32_t x1_ = x1 - radius1;
    int32_t y1_ = y1 - radius1;

    if (x0_ <= x1_)
    {
        draw_line_horizontal(backbuffer, flags, x0_, y0, x1_, color);
        draw_line_horizontal(backbuffer, flags, x0_, y1, x1_, color);
    }
    if (y0_ <= y1_)
    {
        draw_line_vertical(backbuffer, flags, x0, y0_, y1_, color);
        draw_line_vertical(backbuffer, flags, x1, y0_, y1_, color);
    }

    --x0_;
    --y0_;
    ++x1_;
    ++y1_;

    int32_t error_term = 3 - 2 * radius;
    for (x = 0, y = radius; x <= y; ++x)
    {
        draw_pixels(backbuffer, x0_ - x, y0_ - y, x1_ + x, y1_ + y, color);
        draw_pixels(backbuffer, x0_ - y, y0_ - x, x1_ + y, y1_ + x, color);

        if (error_term >= 0) { error_term += 4 - 4 * (y--); }
        error_term += 4 * x + 6;
    }
}

void sr_fill_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, int16_t radius, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_rect(backbuffer, sr_record_type_fill_rect_rounded, flags, x, y, w, h, radius, 0, color);
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    int32_t s = w < h ? w : h;

    if (radius * 2 > s) { radius = s / 2; }

    if (radius <= 0)
    {
        sr_fill_rect(backbuffer, flags, x, y, w, h, color);
        return;
    }

#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        sr_aa_rounded_rect(backbuffer, flags, x, y, w, h, 2 * radius, 2 * radius, 0, NULL, color);
        return;
    }
#endif

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    void (*draw_line_horizontal)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        draw_line_horizontal = &sr_draw_line_horizontal_clip;
    }
    else
    {
        draw_line_horizontal = &sr_draw_line_horizontal_noclip;
    }

    // Each row of the corners is one span, from the left corner's edge to the right
    // one's, which covers the top and bottom edges between the corners as well. On a
    // rect at most 2r + 1 high the top and bottom corners meet.
    sr_mirrored_rows_t rows;
    sr_mirrored_rows_init(&rows, backbuffer, draw_line_horizontal, flags, x0 + radius, y0 + radius, x1 - radius, y1 - radius, color);

    // The rows between the corners, at full width.
    sr_fill_rect(backbuffer, flags, x0, rows.y0 + 1, w, rows.y1 - rows.y0 - 1, color);

    int32_t y_last = radius;

    int32_t error_term = 3 - 2 * radius;
    int32_t x_minus_1;
    for (x = 0, x_minus_1 = x - 1, y = radius; x <= y; ++x, ++x_minus_1)
    {
        if (y < y_last)
        {
            // In this part of the circle (both upper & lower octants) it is
            // very likely to have multiple steps in x before advancing y.
            // Only draw the segment when y changes. Note x increments in
            // every iteration so it is sufficient to just use x-1.
            sr_fill_mirrored_rows(&rows, x_minus_1, y_last);
            y_last = y;
        }

        sr_fill_mirrored_rows(&rows, y, x);

        if (error_term >= 0) { error_term += 4 - 4 * (y--); }
        error_term += 4 * x + 6;
    }

    if (y < y_last && y_last >= x)
    {
        // Draw the last segment if the loop exited and y advanced, unless the loop
        // has drawn its row already (it draws rows 0 to x - 1 from the centres).
        sr_fill_mirrored_rows(&rows, x_minus_1, y_last);
    }
}

// The most points of an arc's polygon, closed: an arc takes a step every 3 pixels, up to
// SR_ARC_MAX_POINTS - 4 steps.
#define SR_ARC_MAX_POINTS 64

static uint16_t sr_compute_arc_polygon(int16_t coords[SR_ARC_MAX_POINTS << 1], int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, bool close)
{
    assert(radius > 0);
    // sr_maths_trig() returns at most 1, so every point lies in the circle's box.
    assert(cx - radius >= INT16_MIN && cx + radius <= INT16_MAX);
    assert(cy - radius >= INT16_MIN && cy + radius <= INT16_MAX);

    a_min = a_min % SR_FIXED_360; if (a_min < 0) { a_min += SR_FIXED_360; }
    a_max = a_max % SR_FIXED_360; if (a_max < 0) { a_max += SR_FIXED_360; }
    if (a_max == a_min) { a_max -= 1; }
    if (a_max < a_min) { a_max += SR_FIXED_360; }

    sr_fixed_t arc = a_max - a_min;
    sr_fixed_t arc_rad = SR_FIXED_MUL(arc, SR_FIXED_TO_RAD);
    sr_fixed_t arc_length_pixels = arc_rad * radius;

    const int32_t min_arc_length_pixels = 3;
    int32_t pixels_per_step = SR_FIXED_TO_INT32(arc_length_pixels / (SR_ARC_MAX_POINTS - 2));
    if (pixels_per_step < min_arc_length_pixels) { pixels_per_step = min_arc_length_pixels; }
    int32_t steps = SR_FIXED_TO_INT32(arc_length_pixels / pixels_per_step);
    // An arc shorter than one step is still drawn, as the line between its end points.
    if (steps < 1) { steps = 1; }
    if (steps > SR_ARC_MAX_POINTS - 4) { steps = SR_ARC_MAX_POINTS - 4; }

    uint32_t count = 0;
    int16_t* c = coords;

    sr_fixed_t a = a_min;
    sr_fixed_t a_step =  arc / steps;

    sr_fixed_t sina;
    sr_fixed_t cosa;

    sr_maths_trig(a, &sina, &cosa);
    *c++ = (int16_t)(cx + SR_FIXED_TO_INT32(radius * cosa));
    *c++ = (int16_t)(cy + SR_FIXED_TO_INT32(radius * sina));
    a += a_step;
    ++count;

    for (; a < a_max; a += a_step, ++count)
    {
        sr_maths_trig((a >= SR_FIXED_360) ? a - SR_FIXED_360 : a, &sina, &cosa);
        *c++ = (int16_t)(cx + SR_FIXED_TO_INT32(radius * cosa));
        *c++ = (int16_t)(cy + SR_FIXED_TO_INT32(radius * sina));
    }

    sr_maths_trig((a_max >= SR_FIXED_360) ? a_max - SR_FIXED_360 : a_max, &sina, &cosa);
    *c++ = (int16_t)(cx + SR_FIXED_TO_INT32(radius * cosa));
    *c++ = (int16_t)(cy + SR_FIXED_TO_INT32(radius * sina));
    ++count;

    if (close)
    {
        *c++ = cx;
        *c++ = cy;
        ++count;
        *c++ = coords[0];
        *c++ = coords[1];
        ++count;
    }

    return count;
}

static void sr_draw_path(sr_backbuffer_t* backbuffer, uint16_t checked, const int16_t* coords, uint16_t count, sr_pixel_t color, bool close)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    assert(coords != NULL);
    if (count < 4) { return; }

    // Calculate bounding rect
    const int16_t *c = coords;
    int32_t left = *c++;
    int32_t top = *c++;
    int32_t right = left;
    int32_t bottom = top;
    for (uint32_t index = 2; index < count; index += 2)
    {
        int32_t x = *c++;
        int32_t y = *c++;
        if (x < left) { left = x; }
        if (y < top) { top = y; }
        if (x > right) { right = x; }
        if (y > bottom) { bottom = y; }
    }

    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, left, top, right, bottom);
    if (clip == SR_CLIP_REJECTED) { return; }

    // sr_draw_line_clip antialiases with SR_DRAW_ANTIALIAS, which sr_draw_line_noclip ignores.
    // Each segment draws its start pixel solid and its end nearly so, so a joint is solid.
    void (*draw_line)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, int32_t, sr_pixel_t);
    if (clip != SR_CLIP_CHECKED_NONE || (SR_ANTIALIAS && (checked & SR_DRAW_ANTIALIAS) != 0))
    {
        draw_line = &sr_draw_line_clip;
    }
    else
    {
        draw_line = &sr_draw_line_noclip;
    }

    int32_t first_x0 = *coords++;
    int32_t first_y0 = *coords++;

    int32_t x0 = first_x0;
    int32_t y0 = first_y0;
    for (uint32_t index = 2; index < count; index += 2)
    {
        int32_t x1 = *coords++;
        int32_t y1 = *coords++;
        draw_line(backbuffer, checked, x0, y0, x1, y1, color);
        x0 = x1;
        y0 = y1;
    }

    if (close)
    {
        draw_line(backbuffer, checked, x0, y0, first_x0, first_y0, color);
    }
}

static void sr_draw_arc_band_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, int32_t thickness, sr_pixel_t color);

void sr_draw_arc_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_draw_outline_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    const sr_pixel_t color = args.color;
    const int32_t thickness = args.thickness > 1 ? args.thickness : 1;

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_arc(backbuffer, sr_record_type_arc, flags, cx, cy, radius, a_min, a_max, args.thickness, color);
        return;
    }

    if (radius <= 0) { return; }

#if SR_ANTIALIAS
    // The circle's box doubled must fit in int16_t; larger ones are drawn aliased.
    if ((flags & SR_DRAW_ANTIALIAS) != 0 && radius <= INT16_MAX / 2)
    {
        sr_aa_arc(backbuffer, flags, cx, cy, radius, a_min, a_max, thickness, false, color);
        return;
    }
#endif

    if (radius <= INT16_MAX / 2)
    {
        if (thickness > 1) { sr_draw_arc_band_aliased(backbuffer, flags, cx, cy, radius, a_min, a_max, thickness, color); }
        else { sr_draw_arc_aliased(backbuffer, flags, cx, cy, radius, a_min, a_max, false, color); }
        return;
    }

    int16_t coords[SR_ARC_MAX_POINTS << 1];
    uint32_t count = sr_compute_arc_polygon(coords, cx, cy, radius, a_min, a_max, false);

    sr_draw_path(backbuffer, (uint16_t)(flags & ~SR_DRAW_ANTIALIAS), coords, count << 1, color, false);
}

// Fills an arc's sector, or outlines it closed, as a polygon: for a radius too large for the
// aliased walks. Kept out of the callers so that recording an arc, or drawing an ordinary one,
// doesn't reserve the polygon's stack.
static SR_NOINLINE void sr_arc_as_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, int32_t cx, int32_t cy, int32_t radius, sr_fixed_t a_min, sr_fixed_t a_max, bool fill, sr_pixel_t color)
{
    int16_t coords[SR_ARC_MAX_POINTS << 1];
    uint32_t count = sr_compute_arc_polygon(coords, cx, cy, radius, a_min, a_max, fill) << 1;
    if (fill)
    {
        sr_fill_polygon(backbuffer, flags, coords, (uint16_t)count, color);
        return;
    }
    coords[count++] = (int16_t)cx;
    coords[count++] = (int16_t)cy;
    sr_draw_path(backbuffer, (uint16_t)(flags & ~SR_DRAW_ANTIALIAS), coords, (uint16_t)count, color, true);
}

void sr_draw_arc_closed(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_arc(backbuffer, sr_record_type_arc_closed, flags, cx, cy, radius, a_min, a_max, 0, color);
        return;
    }

    if (radius <= 0) { return; }

#if SR_ANTIALIAS
    // The circle's box doubled must fit in int16_t; larger ones are drawn aliased.
    if ((flags & SR_DRAW_ANTIALIAS) != 0 && radius <= INT16_MAX / 2)
    {
        sr_aa_arc(backbuffer, flags, cx, cy, radius, a_min, a_max, 1, true, color);
        return;
    }
#endif

    if (radius <= INT16_MAX / 2)
    {
        sr_draw_arc_aliased(backbuffer, flags, cx, cy, radius, a_min, a_max, true, color);
        return;
    }

    sr_arc_as_polygon(backbuffer, flags, cx, cy, radius, a_min, a_max, false, color);
}

void sr_draw_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        // Antialiased outlines can blend a pixel either side of a segment.
        const int32_t pad = (SR_ANTIALIAS && (flags & SR_DRAW_ANTIALIAS) != 0) ? 1 : 0;
        const int16_t v[6] = { x0, y0, x1, y1, x2, y2 };
        sr_record_shape(backbuffer, sr_record_type_triangle, flags, sr_record_min3(x0, x1, x2) - pad, sr_record_min3(y0, y1, y2) - pad, sr_record_max3(x0, x1, x2) + pad, sr_record_max3(y0, y1, y2) + pad, color, 6, v);
        return;
    }

    int16_t coords[] = {
        x0, y0,
        x1, y1,
        x2, y2
    };
    sr_draw_path(backbuffer, flags, coords, sizeof(coords) / sizeof(coords[0]), color, true);
}

static inline void sr_fixed_midpoint(sr_fixed_t ax, sr_fixed_t ay, sr_fixed_t bx, sr_fixed_t by, sr_fixed_t* mx, sr_fixed_t* my)
{
    *mx = (ax + bx) >> 1;
    *my = (ay + by) >> 1;
}

static void sr_compute_bezier_step(sr_fixed_t* p, uint16_t i0, uint16_t i1, uint16_t i2, uint16_t i3)
{
    // Stop recursion when the indices are adjacent
    if (i0 + 2 == i1) { return; }

    uint32_t i01 = (i0 + i1) >> 1;
    sr_fixed_midpoint(p[i0 + 0], p[i0 + 1], p[i1 + 0], p[i1 + 1], &p[i01 + 0], &p[i01 + 1]);
    uint32_t i23 = (i2 + i3) >> 1;
    sr_fixed_midpoint(p[i2 + 0], p[i2 + 1], p[i3 + 0], p[i3 + 1], &p[i23 + 0], &p[i23 + 1]);

    sr_fixed_t x12;
    sr_fixed_t y12;
    sr_fixed_midpoint(p[i1 + 0], p[i1 + 1], p[i2 + 0], p[i2 + 1], &x12, &y12);

    sr_fixed_midpoint(p[i01 + 0], p[i01 + 1], x12, y12, &p[i1 + 0], &p[i1 + 1]);
    sr_fixed_midpoint(x12, y12, p[i23 + 0], p[i23 + 1], &p[i2 + 0], &p[i2 + 1]);

    uint32_t i12 = (i1 + i2) >> 1;
    sr_fixed_midpoint(p[i1 + 0], p[i1 + 1], p[i2 + 0], p[i2 + 1], &p[i12 + 0], &p[i12 + 1]);

    sr_compute_bezier_step(p, i0, i01, i1, i12);
    sr_compute_bezier_step(p, i12, i2, i23, i3);
}

void sr_draw_curve(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        // A curve stays inside the box of its control points (allowing a pixel for rounding, and
        // one more antialiased, which can blend a pixel either side of a segment).
        const int32_t pad = (SR_ANTIALIAS && (flags & SR_DRAW_ANTIALIAS) != 0) ? 2 : 1;
        const int16_t v[8] = { x0, y0, x1, y1, x2, y2, x3, y3 };
        const int32_t left = sr_record_min3(x0, x1, x2 < x3 ? x2 : x3) - pad;
        const int32_t top = sr_record_min3(y0, y1, y2 < y3 ? y2 : y3) - pad;
        const int32_t right = sr_record_max3(x0, x1, x2 > x3 ? x2 : x3) + pad;
        const int32_t bottom = sr_record_max3(y0, y1, y2 > y3 ? y2 : y3) + pad;
        sr_record_shape(backbuffer, sr_record_type_curve, flags, left, top, right, bottom, color, 8, v);
        return;
    }

    // The curve is drawn as 24 line segments.
    enum { count = 25 };
    sr_fixed_t points[count * 2];
    sr_fixed_t* p = points;

    const uint32_t i0 = 0 * 2;
    points[i0 + 0] = SR_INT32_TO_FIXED(x0);
    points[i0 + 1] = SR_INT32_TO_FIXED(y0);

    const uint32_t i1 = 8 * 2;
    points[i1 + 0] = SR_INT32_TO_FIXED(x1);
    points[i1 + 1] = SR_INT32_TO_FIXED(y1);

    const uint32_t i2 = 16 * 2;
    points[i2 + 0] = SR_INT32_TO_FIXED(x2);
    points[i2 + 1] = SR_INT32_TO_FIXED(y2);

    const uint32_t i3 = 24 * 2;
    points[i3 + 0] = SR_INT32_TO_FIXED(x3);
    points[i3 + 1] = SR_INT32_TO_FIXED(y3);

    sr_compute_bezier_step(points, i0, i1, i2, i3);

    // Every point is a midpoint of two inside the control points' box, so it fits in int16_t
    // like them.
    int16_t coords[count * 2];
    int16_t* c = coords;

    for (uint32_t i = 0; i < count; ++i)
    {
        *c++ = (int16_t)SR_FIXED_TO_INT32(*p++);
        *c++ = (int16_t)SR_FIXED_TO_INT32(*p++);
    }

    sr_draw_path(backbuffer, flags, coords, count * 2, color, false);
}

void sr_draw_polyline(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_poly(backbuffer, sr_record_type_polyline, flags, coords, count, color);
        return;
    }

    sr_draw_path(backbuffer, flags, coords, count, color, false);
}

void sr_draw_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_poly(backbuffer, sr_record_type_polygon, flags, coords, count, color);
        return;
    }

    sr_draw_path(backbuffer, flags, coords, count, color, true);
}

void sr_fill_arc(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t cx, int16_t cy, int16_t radius, sr_fixed_t a_min, sr_fixed_t a_max, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_arc(backbuffer, sr_record_type_fill_arc, flags, cx, cy, radius, a_min, a_max, 0, color);
        return;
    }

    if (radius <= 0) { return; }

#if SR_ANTIALIAS
    // The circle's box doubled must fit in int16_t; larger ones are drawn aliased.
    if ((flags & SR_DRAW_ANTIALIAS) != 0 && radius <= INT16_MAX / 2)
    {
        sr_aa_arc(backbuffer, flags, cx, cy, radius, a_min, a_max, 0, false, color);
        return;
    }
#endif

    if (radius <= INT16_MAX / 2)
    {
        sr_fill_arc_aliased(backbuffer, flags, cx, cy, radius, a_min, a_max, color);
        return;
    }

    sr_arc_as_polygon(backbuffer, flags, cx, cy, radius, a_min, a_max, true, color);
}

#if SR_ANTIALIAS
static SR_NOINLINE void sr_aa_polygon(sr_backbuffer_t* backbuffer, const int16_t* coords, uint32_t corners, sr_pixel_t color);
#endif

void sr_fill_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const int16_t v[6] = { x0, y0, x1, y1, x2, y2 };
        sr_record_shape(backbuffer, sr_record_type_fill_triangle, flags, sr_record_min3(x0, x1, x2), sr_record_min3(y0, y1, y2), sr_record_max3(x0, x1, x2), sr_record_max3(y0, y1, y2), color, 6, v);
        return;
    }

#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        const int16_t coords[6] = { x0, y0, x1, y1, x2, y2 };
        sr_aa_polygon(backbuffer, coords, 3, color);
        return;
    }
#endif

    sr_fixed_t v0[2] = { SR_INT32_TO_FIXED(x0), SR_INT32_TO_FIXED(y0) };
    sr_fixed_t v1[2] = { SR_INT32_TO_FIXED(x1), SR_INT32_TO_FIXED(y1) };
    sr_fixed_t v2[2] = { SR_INT32_TO_FIXED(x2), SR_INT32_TO_FIXED(y2) };
    sr_interpolate_triangle(backbuffer, flags, 2, v0, v1, v2, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)color });
}

// Sets row[i] to attribute i's value at pixel (0, y) on the plane through vertex v with
// the given gradients. The plane is anchored at v snapped to the subpixel grid (as
// sr_gradients_initialize and sr_dda_initialize snap it): its value at pixel (x, y) is
// a + (y - y_v) * da_dy + (x - x_v) * da_dx. Splitting x_v and y_v into whole pixels and
// a fraction leaves one rounded product each, for the fractions; the rest is exact,
// modulo 2^32. A span starting at x then starts at row[i] + x * da_dx[i], and the next
// scanline's row adds da_dy[i].
static SR_HOT void sr_attribute_plane_row(sr_fixed_t* row, uint16_t attributes, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, const sr_fixed_t* v, int32_t y)
{
    assert(row != NULL);
    assert(attributes > 0 && attributes <= SR_ATTRIBUTES_MAX_SIZE);
    assert(da_dx != NULL && da_dy != NULL);
    assert(v != NULL);

    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    sr_fixed_t x_v = v[0] & snap;
    sr_fixed_t y_v = v[1] & snap;
    int32_t x_vi = x_v >> SR_FIXED_SHIFT;
    int32_t y_vi = y_v >> SR_FIXED_SHIFT;
    sr_fixed_t x_vf = x_v - SR_INT32_TO_FIXED(x_vi);
    sr_fixed_t y_vf = y_v - SR_INT32_TO_FIXED(y_vi);
    uint32_t dy = (uint32_t)(y - y_vi);
    uint32_t dx = (uint32_t)-x_vi;
    v += 2;
    // A pass for each axis: in one, the two gradient pointers, v, row and both axes' values
    // need more registers than the Xtensa has, and spill.
    for (uint32_t i = 0; i < attributes; ++i)
    {
        row[i] = (sr_fixed_t)((uint32_t)v[i] + (uint32_t)SR_FIXED_MUL(-y_vf, da_dy[i]) + dy * (uint32_t)da_dy[i]);
    }
    for (uint32_t i = 0; i < attributes; ++i)
    {
        row[i] = (sr_fixed_t)((uint32_t)row[i] + (uint32_t)SR_FIXED_MUL(-x_vf, da_dx[i]) + dx * (uint32_t)da_dx[i]);
    }
}

// Rasterizes the scanlines [y, y + height) between two DDAs, with the attributes on a
// plane (see sr_attribute_plane_row; row is at y and is left at y + height). row holds
// 2 * SR_ATTRIBUTES_MAX_SIZE values: the plane's row, then room for a span's start values.
// Kept in one buffer, both are reached from one register (the gradients take two). With
// clip, spans are cut down to the scissor's columns (the caller keeps to its rows). Without
// sort, left is never right of right; with it, either can be (edges that cross).
static SR_ALWAYS_INLINE_LARGE void sr_interpolate_dda_pair_as(sr_backbuffer_t* backbuffer, bool clip, bool sort, int32_t y, int32_t height, sr_dda_t* left, sr_dda_t* right, uint16_t attributes, sr_fixed_t* row, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(height > 0);
    assert(attributes == 0 || (da_dx != NULL && da_dy != NULL));
    assert(left != NULL);
    assert(right != NULL);

    int32_t x_min = backbuffer->scissor_x0;
    int32_t x_max = backbuffer->scissor_x1 + 1;

    // The edges are stepped in locals and written back at the end: through the pointers
    // they would be stored and reloaded around every scanline call, which could alias them
    // as far as the compiler knows. Field by field, as a struct copy can be a memcpy call
    // (ESP-IDF builds with -fno-builtin-memcpy).
    int32_t lx = left->x;
    int32_t lerr = left->error_term;
    const int32_t lx_step = left->x_step;
    const int32_t lnum = left->numerator;
    const int32_t lden = left->denominator;
    int32_t rx = right->x;
    int32_t rerr = right->error_term;
    const int32_t rx_step = right->x_step;
    const int32_t rnum = right->numerator;
    const int32_t rden = right->denominator;
    #define SR_DDA_PAIR_STEP() \
        lx += lx_step; lerr += lnum; if (lerr >= lden) { ++lx; lerr -= lden; } \
        rx += rx_step; rerr += rnum; if (rerr >= rden) { ++rx; rerr -= rden; }

    if (attributes > 0)
    {
        sr_fixed_t* a = row + SR_ATTRIBUTES_MAX_SIZE;
        for (; height--; ++y)
        {
            int32_t x0 = lx;
            int32_t x1 = rx;
            if (sort && x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; }
            if (clip)
            {
                if (x0 < x_min) { x0 = x_min; }
                if (x1 > x_max) { x1 = x_max; }
            }
            // One pass over the attributes: the span's start values, and the plane's values
            // on the next row (computing the start of an empty span costs less than a
            // second pass would).
            for (uint32_t i = 0; i < attributes; ++i)
            {
                const sr_fixed_t value = row[i];
                a[i] = (sr_fixed_t)((uint32_t)value + (uint32_t)x0 * (uint32_t)da_dx[i]);
                row[i] = SR_FIXED_ADD_WRAP(value, da_dy[i]);
            }
            if (x0 < x1)
            {
                assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
                assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
                interpolate_scanline(backbuffer, x0, y, x1 - x0, attributes, a, da_dx, data);
            }
            SR_DDA_PAIR_STEP();
        }
    }
    else
    {
        for (; height--; ++y)
        {
            int32_t x0 = lx;
            int32_t x1 = rx;
            if (sort && x0 > x1) { int32_t t = x0; x0 = x1; x1 = t; }
            if (clip)
            {
                if (x0 < x_min) { x0 = x_min; }
                if (x1 > x_max) { x1 = x_max; }
            }
            if (x0 < x1)
            {
                assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
                assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
                interpolate_scanline(backbuffer, x0, y, x1 - x0, 0, NULL, NULL, data);
            }
            SR_DDA_PAIR_STEP();
        }
    }
    #undef SR_DDA_PAIR_STEP

    left->x = lx;
    left->error_term = lerr;
    right->x = rx;
    right->error_term = rerr;
}

// sr_interpolate_dda_pair_as for each kind of pair: the tests in every row, and the values they need
// kept in registers, cost most triangles, which need neither.
static SR_HOT SR_NOINLINE void sr_interpolate_dda_pair_within(sr_backbuffer_t* backbuffer, int32_t y, int32_t height, sr_dda_t* left, sr_dda_t* right, uint16_t attributes, sr_fixed_t* row, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    sr_interpolate_dda_pair_as(backbuffer, false, false, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data);
}

static SR_HOT SR_NOINLINE void sr_interpolate_dda_pair_clipped(sr_backbuffer_t* backbuffer, int32_t y, int32_t height, sr_dda_t* left, sr_dda_t* right, uint16_t attributes, sr_fixed_t* row, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    sr_interpolate_dda_pair_as(backbuffer, true, false, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data);
}

static SR_NOINLINE void sr_interpolate_dda_pair_sorted(sr_backbuffer_t* backbuffer, int32_t y, int32_t height, sr_dda_t* left, sr_dda_t* right, uint16_t attributes, sr_fixed_t* row, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    sr_interpolate_dda_pair_as(backbuffer, true, true, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data);
}

static SR_ALWAYS_INLINE void sr_interpolate_dda_pair(sr_backbuffer_t* backbuffer, bool clip, bool sort, int32_t y, int32_t height, sr_dda_t* left, sr_dda_t* right, uint16_t attributes, sr_fixed_t* row, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    if (SR_UNLIKELY(sort)) { sr_interpolate_dda_pair_sorted(backbuffer, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data); }
    else if (clip) { sr_interpolate_dda_pair_clipped(backbuffer, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data); }
    else { sr_interpolate_dda_pair_within(backbuffer, y, height, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data); }
}

void sr_fill_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_pixel_argb_t tl, sr_pixel_argb_t tr, sr_pixel_argb_t bl, sr_pixel_argb_t br)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_multi_color(backbuffer, flags, x, y, w, h, tl, tr, bl, br);
        return;
    }

    if (w <= 0 || h <= 0) { return; }

    int32_t x0 = x;
    int32_t y0 = y;
    int32_t x1 = x + w - 1;
    int32_t y1 = y + h - 1;

    uint32_t clip = sr_scissor_test_rect(backbuffer, &flags, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }

    ++x1;
    ++y1;
    sr_fixed_t l0[6] = { SR_INT32_TO_FIXED(x0), SR_INT32_TO_FIXED(y0), 0, 0, 0, 0 };
    sr_fixed_t l1[6] = { SR_INT32_TO_FIXED(x0), SR_INT32_TO_FIXED(y1), 0, 0, 0, 0 };
    sr_fixed_t r0[6] = { SR_INT32_TO_FIXED(x1), SR_INT32_TO_FIXED(y0), 0, 0, 0, 0 };
    sr_fixed_t r1[6] = { SR_INT32_TO_FIXED(x1), SR_INT32_TO_FIXED(y1), 0, 0, 0, 0 };

    sr_unpack_pixel_argb_fixed(tl, &l0[2], &l0[3], &l0[4], &l0[5]);
    sr_unpack_pixel_argb_fixed(bl, &l1[2], &l1[3], &l1[4], &l1[5]);
    sr_unpack_pixel_argb_fixed(tr, &r0[2], &r0[3], &r0[4], &r0[5]);
    sr_unpack_pixel_argb_fixed(br, &r1[2], &r1[3], &r1[4], &r1[5]);

    sr_interpolate_scanline_t interpolate_scanline;
    uint32_t n;
    // One opaque colour all over: a plain fill, with nothing to dither (a solid colour isn't).
    if (tl == tr && tl == bl && tl == br && (tl & 0xff000000) == 0xff000000)
    {
        sr_fill_rect(backbuffer, flags, x, y, w, h, sr_pixel(tl));
        return;
    }

    if ((tl & tr & bl & br & 0xff000000) != 0xff000000)
    {
        // Premultiplied alpha.
        // Rather than interpolating R, G, B, A
        // interpolate R * A, G * A, B * A, 1 - A
        // Means when we come to blend we do 3 less multiplies
        // and one less addition per pixel.
        // Alpha is rescaled from [0, 255] to [0, 256] first, as the blend divides by
        // 256: this way alpha 0 leaves the backbuffer untouched and alpha 255 is opaque.
        #define PREPARE_FIXED_PREMULT_ALPHA(r, g, b, a) do { uint32_t a_ = SR_FIXED_TO_INT32(a); a_ += a_ >> 7; r = ((r) * a_) >> 8; g = ((g) * a_) >> 8; b = ((b) * a_) >> 8; a = SR_INT32_TO_FIXED(256 - a_); } while (false)
        PREPARE_FIXED_PREMULT_ALPHA(l0[2], l0[3], l0[4], l0[5]);
        PREPARE_FIXED_PREMULT_ALPHA(l1[2], l1[3], l1[4], l1[5]);
        PREPARE_FIXED_PREMULT_ALPHA(r0[2], r0[3], r0[4], r0[5]);
        PREPARE_FIXED_PREMULT_ALPHA(r1[2], r1[3], r1[4], r1[5]);
        #undef PREPARE_FIXED_PREMULT_ALPHA

        interpolate_scanline = &sr_interpolate_scanline_RGBA_premult;
        n = 6;
    }
    else
    {
        interpolate_scanline = &sr_interpolate_scanline_RGB;
        n = 5;
    }

    // The colours are planar when the change across the top matches the change across
    // the bottom (a horizontal or vertical gradient, or a solid colour). Then the rect is
    // one polygon, and draws exactly as the two triangles would. Otherwise each triangle
    // gets its own plane.
    bool planar = true;
    for (uint32_t i = 2; i < n; ++i)
    {
        planar = planar && (r0[i] - l0[i] == r1[i] - l1[i]);
    }
    if (planar)
    {
        const sr_fixed_t* quad[4] = { l0, r0, r1, l1 };
        sr_interpolate_polygon(backbuffer, flags, n, 4, quad, interpolate_scanline, (sr_handle_t){ .ptr = NULL });
        return;
    }

    sr_interpolate_triangle(backbuffer, flags, n, l0, r0, l1, interpolate_scanline, (sr_handle_t){ .ptr = NULL });
    sr_interpolate_triangle(backbuffer, flags, n, r0, r1, l1, interpolate_scanline, (sr_handle_t){ .ptr = NULL });
}

// The pixel-centre row or column at or after a coordinate snapped to the subpixel grid the edges
// are walked on (sr_dda_initialize).
static SR_ALWAYS_INLINE int32_t sr_centre_at_or_after(sr_fixed_t v)
{
    return ((v >> (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) + (1 << SR_SUBPIXEL_BITS) - 1) >> SR_SUBPIXEL_BITS;
}

// Returns false for a triangle (its vertices sorted by y) entirely to one side of the
// scissor (a trivial reject), and otherwise sets *clip_out unless it is entirely inside.
static SR_HOT bool sr_triangle_clip(const sr_backbuffer_t* backbuffer, uint16_t checked, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, bool* clip_out)
{
    // Clipping is done while rasterizing: only the scanlines, and the part of each span,
    // inside the scissor are drawn. The triangle is never cut up into new triangles, whose
    // rounded vertices would move its edges: then neighbouring triangles, clipped
    // differently or not at all, would no longer share their edges exactly, and pixels
    // along them would be drawn twice or not at all.
    bool clip = (checked & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL;
    if (clip)
    {
        if (sr_scissor_is_empty(backbuffer)) { return false; }

        // Trivial reject: the triangle is entirely to one side of the scissor. Pixels are
        // drawn from the ceiling of the top/left edge up to, but not including, the
        // ceiling of the bottom/right edge.
        if (v2[1] <= SR_INT32_TO_FIXED(backbuffer->scissor_y0)) { return false; }
        if (v0[1] >= SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 1)) { return false; }
        sr_fixed_t x_left = SR_INT32_TO_FIXED(backbuffer->scissor_x0);
        if (v0[0] <= x_left && v1[0] <= x_left && v2[0] <= x_left) { return false; }
        sr_fixed_t x_right = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 1);
        if (v0[0] >= x_right && v1[0] >= x_right && v2[0] >= x_right) { return false; }

        // Trivial accept: a triangle entirely inside the scissor (as most of a mesh that
        // only crosses it in places are) draws nothing outside it, so it takes the faster
        // path. Its pixels and attributes are the same either way.
        clip = v0[1] < SR_INT32_TO_FIXED(backbuffer->scissor_y0)
            || v2[1] >= SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 1)
            || v0[0] < x_left || v1[0] < x_left || v2[0] < x_left
            || v0[0] >= x_right || v1[0] >= x_right || v2[0] >= x_right;
    }

    *clip_out = clip;
    return true;
}

// Rasterizes a triangle (its vertices sorted by y; only the top one's attributes are used)
// on its attribute plane. The gradients are read where they are, which for a set-up
// triangle is the caller's buffer (see sr_interpolate_set_up_triangle).
static SR_HOT void sr_interpolate_triangle_plane(sr_backbuffer_t* backbuffer, bool clip, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, int16_t handedness, const sr_fixed_t* da_dx, const sr_fixed_t* da_dy, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    sr_dda_t top_to_bottom;
    sr_dda_t top_to_middle;
    sr_dda_t middle_to_bottom;

    int32_t full_height = sr_dda_initialize(&top_to_bottom, v0, v2);
    if (full_height == 0)
    {
        return;
    }

    sr_dda_t* long_left = handedness > 0 ? &top_to_middle : &top_to_bottom;
    sr_dda_t* long_right = handedness > 0 ? &top_to_bottom : &top_to_middle;

    // The scanlines of the upper half are [y_top, y_middle), of the lower [y_middle, y_bottom),
    // and the ones to draw [y_min, y_max).
    // Each half's own edge is set up only if some of the half is drawn: of a triangle in several bands,
    // most draw a part of one.
    int32_t y_top = top_to_bottom.y;
    int32_t y_middle = sr_dda_row(v1[1]);
    int32_t y_bottom = top_to_bottom.y_end;
    int32_t y_min = y_top;
    int32_t y_max = y_bottom;
    if (clip)
    {
        if (y_min < backbuffer->scissor_y0) { y_min = backbuffer->scissor_y0; }
        if (y_max > backbuffer->scissor_y1 + 1) { y_max = backbuffer->scissor_y1 + 1; }
    }

    uint32_t attributes = n - 2;
    sr_fixed_t row[2 * SR_ATTRIBUTES_MAX_SIZE];
    if (attributes > 0)
    {
        sr_attribute_plane_row(row, attributes, da_dx, da_dy, v0, y_min);
    }

    if (y_min > y_top)
    {
        sr_dda_skip(&top_to_bottom, y_min - y_top);
    }

    int32_t y_end = y_middle < y_max ? y_middle : y_max;
    if (y_min < y_end)
    {
        sr_dda_initialize(&top_to_middle, v0, v1);
        if (y_min > y_top) { sr_dda_skip(&top_to_middle, y_min - y_top); }
        sr_interpolate_dda_pair(backbuffer, clip, false, y_min, y_end - y_min, long_left, long_right, attributes, row, da_dx, da_dy, interpolate_scanline, data);
    }

    int32_t y_start = y_middle > y_min ? y_middle : y_min;
    if (y_start < y_max)
    {
        sr_dda_initialize(&middle_to_bottom, v1, v2);
        if (y_start > y_middle) { sr_dda_skip(&middle_to_bottom, y_start - y_middle); }
        sr_dda_t* left = handedness > 0 ? &middle_to_bottom : &top_to_bottom;
        sr_dda_t* right = handedness > 0 ? &top_to_bottom : &middle_to_bottom;
        sr_interpolate_dda_pair(backbuffer, clip, false, y_start, y_max - y_start, left, right, attributes, row, da_dx, da_dy, interpolate_scanline, data);
    }
}

// How far a vertex is from the backbuffer's origin, in sr_fixed_t: its x and y, added. At most 2^30
// each (SR_3D_PROJECTED_MAX, for one), so the sum fits in 32 bits.
static SR_ALWAYS_INLINE uint32_t sr_vertex_distance(const sr_fixed_t* v)
{
    return (v[0] < 0 ? 0u - (uint32_t)v[0] : (uint32_t)v[0]) + (v[1] < 0 ? 0u - (uint32_t)v[1] : (uint32_t)v[1]);
}

// How far off a triangle's top vertex may be (sr_vertex_distance) for its attributes to be stepped
// from it as they are: past any small panel's frame, so that few triangles are anchored again.
#define SR_ANCHOR_DISTANCE_MAX ((uint32_t)SR_INT32_TO_FIXED(1024))

// Writes to anchored the attributes of a triangle's top vertex, v0, that put its plane through the
// vertex nearest the backbuffer instead. A plane is stepped from the top vertex by gradients rounded
// to whole units, so it is off by up to a unit for each pixel from there: from a vertex clipped
// 14,000 pixels away, more than 1% of a perspective triangle's u/z, v/z and 1/z where it was seen,
// which threw its texture about as the camera moved. Stepping back from the nearest vertex by the same
// gradients cancels what the pixels between add, modulo 2^32 as the plane is.
static SR_NOINLINE void sr_anchor_attributes(sr_fixed_t* anchored, uint32_t attributes, const sr_gradients_t* gradients, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2)
{
    const sr_fixed_t* nearest = v0;
    if (sr_vertex_distance(v1) < sr_vertex_distance(nearest)) { nearest = v1; }
    if (sr_vertex_distance(v2) < sr_vertex_distance(nearest)) { nearest = v2; }
    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    const int64_t dx = (int64_t)(v0[0] & snap) - (nearest[0] & snap);
    const int64_t dy = (int64_t)(v0[1] & snap) - (nearest[1] & snap);
    for (uint32_t i = 0; i < attributes; ++i)
    {
        const int64_t change = (dx * gradients->da_dx[i] + dy * gradients->da_dy[i]) >> SR_FIXED_SHIFT;
        anchored[i] = (sr_fixed_t)((uint32_t)nearest[2 + i] + (uint32_t)change);
    }
}

SR_HOT void sr_interpolate_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(n >= 2);
    assert(v0 != NULL);
    assert(v1 != NULL);
    assert(v2 != NULL);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const sr_fixed_t* const vertices[3] = { v0, v1, v2 };
        sr_record_interpolate(backbuffer, sr_record_type_interpolate_triangle, flags, n, 3, vertices, NULL, interpolate_scanline, data);
        return;
    }

    // Sort vertices by Y coordinate (v0 = top, v1 = middle, v2 = bottom)
    if (v1[1] < v0[1]) { const sr_fixed_t* t = v0; v0 = v1; v1 = t; }
    if (v2[1] < v0[1]) { const sr_fixed_t* t = v0; v0 = v2; v2 = t; }
    if (v2[1] < v1[1]) { const sr_fixed_t* t = v1; v1 = v2; v2 = t; }

    bool clip;
    if (!sr_triangle_clip(backbuffer, flags, v0, v1, v2, &clip)) { return; }

    sr_gradients_t gradients;
    int32_t handedness = sr_gradients_initialize(&gradients, n, v0, v1, v2);
    if (handedness == 0)
    {
        return;
    }

    sr_fixed_t anchored[2 + SR_ATTRIBUTES_MAX_SIZE];
    if (SR_UNLIKELY(sr_vertex_distance(v0) > SR_ANCHOR_DISTANCE_MAX))
    {
        anchored[0] = v0[0];
        anchored[1] = v0[1];
        sr_anchor_attributes(anchored + 2, n - 2u, &gradients, v0, v1, v2);
        v0 = anchored;
    }
    sr_interpolate_triangle_plane(backbuffer, clip, n, v0, v1, v2, handedness, gradients.da_dx, gradients.da_dy, interpolate_scanline, data);
}

bool sr_set_up_triangle(sr_fixed_t* triangle, uint16_t n, const sr_fixed_t* v0, const sr_fixed_t* v1, const sr_fixed_t* v2)
{
    assert(triangle != NULL);
    assert(n >= 2);
    assert(v0 != NULL);
    assert(v1 != NULL);
    assert(v2 != NULL);

    // Sorted as sr_interpolate_triangle sorts them (v0 = top, v1 = middle, v2 = bottom).
    if (v1[1] < v0[1]) { const sr_fixed_t* t = v0; v0 = v1; v1 = t; }
    if (v2[1] < v0[1]) { const sr_fixed_t* t = v0; v0 = v2; v2 = t; }
    if (v2[1] < v1[1]) { const sr_fixed_t* t = v1; v1 = v2; v2 = t; }

    // A sliver whose bounding box holds no pixel centre, its x range no whole column or its y range
    // no whole row, has only empty spans. It is dropped before its gradients are worked out, as
    // one with no area is, so that it isn't recorded, filed under bands and walked in each. Rounding
    // up is monotonic, so a range holds none exactly when its ends round up to the same one, and
    // in x, with the vertices unsorted, when all three do. Drawn directly (sr_interpolate_triangle)
    // a sliver costs too little to repay the test on every other triangle.
    const int32_t column = sr_centre_at_or_after(v0[0]);
    if ((column == sr_centre_at_or_after(v1[0]) && column == sr_centre_at_or_after(v2[0])) ||
        sr_centre_at_or_after(v0[1]) == sr_centre_at_or_after(v2[1]))
    {
        return false;
    }
    sr_gradients_t gradients;
    if (sr_gradients_initialize(&gradients, n, v0, v1, v2) == 0)
    {
        return false;
    }
    for (uint32_t i = 0; i < n; ++i) { triangle[i] = v0[i]; }
    if (SR_UNLIKELY(sr_vertex_distance(v0) > SR_ANCHOR_DISTANCE_MAX)) { sr_anchor_attributes(triangle + 2, n - 2u, &gradients, v0, v1, v2); }
    triangle[n] = v1[0];
    triangle[n + 1] = v1[1];
    triangle[n + 2] = v2[0];
    triangle[n + 3] = v2[1];
    const uint32_t attributes = n - 2;
    sr_fixed_t* da_dx = triangle + n + 4;
    sr_fixed_t* da_dy = da_dx + attributes;
    for (uint32_t i = 0; i < attributes; ++i) { da_dx[i] = gradients.da_dx[i]; da_dy[i] = gradients.da_dy[i]; }
    return true;
}

SR_HOT void sr_interpolate_set_up_triangle(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, const sr_fixed_t* triangle, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(n >= 2);
    assert(triangle != NULL);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_interpolate(backbuffer, sr_record_type_interpolate_set_up_triangle, flags, n, 3, NULL, triangle, interpolate_scanline, data);
        return;
    }

    const sr_fixed_t* v0 = triangle;
    const sr_fixed_t* v1 = triangle + n;
    const sr_fixed_t* v2 = triangle + n + 2;
    bool clip;
    if (!sr_triangle_clip(backbuffer, flags, v0, v1, v2, &clip)) { return; }

    // The handedness is the sign of the area sr_gradients_initialize found not to be 0.
    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    const sr_fixed_t x0_x2 = (v0[0] & snap) - (v2[0] & snap);
    const sr_fixed_t y0_y2 = (v0[1] & snap) - (v2[1] & snap);
    const sr_fixed_t x1_x2 = (v1[0] & snap) - (v2[0] & snap);
    const sr_fixed_t y1_y2 = (v1[1] & snap) - (v2[1] & snap);
    const int32_t handedness = (int64_t)x1_x2 * y0_y2 > (int64_t)x0_x2 * y1_y2 ? 1 : -1;

    const sr_fixed_t* da_dx = triangle + n + 4;
    const sr_fixed_t* da_dy = da_dx + (n - 2);
    sr_interpolate_triangle_plane(backbuffer, clip, n, v0, v1, v2, handedness, da_dx, da_dy, interpolate_scanline, data);
}

// A polygon's corners, in whichever form the caller has them: pointers to vertices, vertices
// one after another, or integer x, y pairs (x and y only).
typedef struct
{
    const sr_fixed_t* const* vertices;  ///< The vertices, or NULL.
    const sr_fixed_t* packed;           ///< Or the vertices one after another, stride values apart, or NULL.
    const int16_t* coords;              ///< Or x, y pairs.
    uint32_t stride;                    ///< The values in each of packed's vertices.
} sr_polygon_corners_t;

// A corner: a pointer into the caller's vertices, or into scratch for integer coordinates.
static inline const sr_fixed_t* sr_polygon_corner(const sr_polygon_corners_t* corners, uint32_t i, sr_fixed_t scratch[2])
{
    if (corners->vertices != NULL) { return corners->vertices[i]; }
    if (corners->packed != NULL) { return corners->packed + (size_t)i * corners->stride; }
    scratch[0] = SR_INT32_TO_FIXED(corners->coords[i << 1]);
    scratch[1] = SR_INT32_TO_FIXED(corners->coords[(i << 1) + 1]);
    return scratch;
}

// For asserting sr_interpolate_polygon's precondition: true if every vertex's attributes
// lie on the plane the polygon is interpolated on (through the first vertex, with the
// given gradients), allowing for rounding. The gradients are truncated (up to a unit per
// pixel travelled) and come from vertices snapped to the subpixel grid, which tilts the
// plane a little; non-planar attributes (a bilinear quad, say) are off by far more.
static inline bool sr_attributes_planar(uint16_t attributes, uint32_t count, const sr_polygon_corners_t* corners, const sr_gradients_t* gradients)
{
    const sr_fixed_t snap = ~((((sr_fixed_t)1) << (SR_FIXED_SHIFT - SR_SUBPIXEL_BITS)) - 1);
    sr_fixed_t scratch0[2];
    sr_fixed_t scratch[2];
    const sr_fixed_t* v0 = sr_polygon_corner(corners, 0, scratch0);
    int64_t x0 = v0[0] & snap;
    int64_t y0 = v0[1] & snap;
    for (uint32_t k = 1; k < count; ++k)
    {
        const sr_fixed_t* v = sr_polygon_corner(corners, k, scratch);
        int64_t dx = (int64_t)(v[0] & snap) - x0;
        int64_t dy = (int64_t)(v[1] & snap) - y0;
        int64_t pixels = ((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy)) >> SR_FIXED_SHIFT;
        for (uint32_t i = 0; i < attributes; ++i)
        {
            int64_t gx = gradients->da_dx[i];
            int64_t gy = gradients->da_dy[i];
            int64_t expected = (int64_t)v0[2 + i] + ((dx * gx + dy * gy) >> SR_FIXED_SHIFT);
            int64_t error = (int64_t)v[2 + i] - expected;
            int64_t tolerance = 2 * pixels + 4 + (((gx < 0 ? -gx : gx) + (gy < 0 ? -gy : gy)) >> (SR_SUBPIXEL_BITS - 2));
            if (error < -tolerance || error > tolerance)
            {
                return false;
            }
        }
    }
    return true;
}

// The polygon is rasterized the way an active edge table does it: its edges, sorted by
// their first scanline, join the active list as the scanlines reach them and leave it
// when they end, the active list is kept in x order, and each scanline fills between
// pairs of active edges. No edge is split or moved: the edges are walked exactly as a
// triangle's are (sr_dda_t), so a polygon covers the same pixels as any triangulation
// of it, and clipping, as for triangles, only skips scanlines and cuts spans short.
//
// Edges carry no attributes. The attributes are planar, so a span's start values are
// the plane's value at its first pixel: a per-scanline base (the plane at x = 0, stepped
// by da/dy) plus x * da/dx. That is a multiply-add per attribute per span, instead of
// stepping every attribute on every edge on every scanline, and a clipped span costs
// nothing extra to set up.
//
// The edge table is the bulk of the stack the rasterizer needs (about 30 bytes an edge),
// so it is sized to the polygon: the arrays belong to whichever (not inlined) function
// sets the table up, a small one for triangles and quads, a full size one otherwise.
//
// A polygon with more corners than the full size table holds is streamed: the table
// holds only the active edges, in slots taken from a free list, and an edge is set up
// from its corners when the scanlines reach it, found by a pass over all the corners
// each time a scanline starts an edge. The passes cost O(corners) a scanline that starts
// an edge, rather than a sort up front, and only such polygons pay for them; the edges
// are the same, so the pixels are too. The limit becomes the number of edges that cross
// any one scanline: 2 for a convex polygon.

// Indices into an edge table; a polygon has no more edges than corners.
#if SR_MAX_POLY_EDGES_PER_ROW <= 256
typedef uint8_t sr_edge_index_t;
#else
typedef uint16_t sr_edge_index_t;
#endif

// The most corners a polygon can have to use the small edge table.
#define SR_POLYGON_SMALL_CORNERS 8

typedef struct
{
    sr_dda_t* edges;                    ///< The edges that span at least one scanline (streamed: the active ones).
    sr_edge_index_t* order;             ///< The edges in order of their first scanline (streamed: the free slots in edges).
    sr_edge_index_t* active;            ///< Room for the active list.
    uint16_t count;                     ///< The number of edges (streamed: free slots).
    int32_t y_first;                    ///< Streamed: the first scanline of any edge.
    int32_t y_end;                      ///< One past the last scanline of any edge.
    const sr_polygon_corners_t* corners;///< Streamed: the polygon's corners. NULL for a table of all its edges.
    uint32_t corner_count;              ///< Streamed: the number of corners.
    int32_t y_started;                  ///< Streamed: the edges starting on this scanline or above it are set up.
} sr_edge_table_t;

static inline void sr_edge_table_initialize(sr_edge_table_t* table, sr_dda_t* edges, sr_edge_index_t* order, sr_edge_index_t* active)
{
    table->edges = edges;
    table->order = order;
    table->active = active;
    table->count = 0;
    table->y_first = INT32_MAX;
    table->y_end = INT32_MIN;
    table->corners = NULL;
    table->corner_count = 0;
    table->y_started = INT32_MIN;
}

// Adds the edge between two vertices (in either order), unless it spans no scanline.
static void sr_edge_table_add(sr_edge_table_t* table, const sr_fixed_t* a, const sr_fixed_t* b)
{
    if (b[1] < a[1]) { const sr_fixed_t* t = a; a = b; b = t; }

    sr_dda_t* edges = table->edges;
    sr_edge_index_t* order = table->order;
    uint32_t count = table->count;
    sr_dda_t* e = &edges[count];
    if (sr_dda_initialize(e, a, b) == 0) { return; }
    if (e->y_end > table->y_end) { table->y_end = e->y_end; }

    uint32_t k = count;
    while (k > 0 && edges[order[k - 1]].y > e->y) { order[k] = order[k - 1]; --k; }
    order[k] = (sr_edge_index_t)count;
    table->count = count + 1;
}

// Sets up a table that streams the polygon's edges, with room for capacity of them at a
// time, and returns the number of edges that span at least one scanline.
static uint32_t sr_edge_table_stream(sr_edge_table_t* table, const sr_polygon_corners_t* corners, uint32_t corner_count, uint32_t capacity)
{
    table->corners = corners;
    table->corner_count = corner_count;
    for (uint32_t k = 0; k < capacity; ++k)
    {
        table->order[k] = (sr_edge_index_t)(capacity - 1 - k);
    }
    table->count = (uint16_t)capacity;

    uint32_t edge_count = 0;
    sr_fixed_t scratch[2];
    int32_t row_a = sr_dda_row(sr_polygon_corner(corners, corner_count - 1, scratch)[1]);
    for (uint32_t i = 0; i < corner_count; ++i)
    {
        int32_t row_b = sr_dda_row(sr_polygon_corner(corners, i, scratch)[1]);
        int32_t y = row_a < row_b ? row_a : row_b;
        int32_t y_end = row_a < row_b ? row_b : row_a;
        if (y < y_end)
        {
            ++edge_count;
            if (y < table->y_first) { table->y_first = y; }
            if (y_end > table->y_end) { table->y_end = y_end; }
        }
        row_a = row_b;
    }
    return edge_count;
}

// Puts an edge that has been set up into the active list at scanline y, keeping the list in
// x order.
static inline void sr_edge_activate(sr_dda_t* edges, sr_edge_index_t* active, uint32_t* active_count, sr_edge_index_t index, int32_t y)
{
    sr_dda_t* e = &edges[index];
    if (e->y < y) { sr_dda_skip(e, y - e->y); }

    uint32_t k = (*active_count)++;
    while (k > 0 && edges[active[k - 1]].x > e->x) { active[k] = active[k - 1]; --k; }
    active[k] = index;
}

// Streamed: sets up and activates the edges that start on scanline y, or above it but after
// the last call, and are still drawn on it. Returns the first scanline below y that starts an
// edge, or INT32_MAX.
static SR_NOINLINE int32_t sr_edge_table_stream_activate(sr_edge_table_t* table, int32_t y, uint32_t* active_count)
{
    const sr_polygon_corners_t* corners = table->corners;
    const uint32_t corner_count = table->corner_count;
    const int32_t y_started = table->y_started;
    int32_t y_next = INT32_MAX;

    // Two scratch corners, as an edge's ends come from consecutive calls.
    sr_fixed_t scratch[2][2];
    const sr_fixed_t* a = sr_polygon_corner(corners, corner_count - 1, scratch[1]);
    for (uint32_t i = 0; i < corner_count; ++i)
    {
        const sr_fixed_t* b = sr_polygon_corner(corners, i, scratch[i & 1]);
        // Top and bottom as sr_edge_table_add orders them, so the DDA is the same.
        const sr_fixed_t* top = b[1] < a[1] ? b : a;
        const sr_fixed_t* bottom = b[1] < a[1] ? a : b;
        a = b;

        int32_t edge_y = sr_dda_row(top[1]);
        if (edge_y <= y_started) { continue; }
        if (edge_y > y)
        {
            if (edge_y < y_next) { y_next = edge_y; }
            continue;
        }
        if (sr_dda_row(bottom[1]) <= y) { continue; }

        // More edges cross this scanline than the table has room for: the rest are left out.
        assert(table->count > 0);
        if (table->count == 0) { continue; }
        sr_edge_index_t index = table->order[--table->count];
        sr_dda_initialize(&table->edges[index], top, bottom);
        sr_edge_activate(table->edges, table->active, active_count, index, y);
    }
    table->y_started = y;
    return y_next;
}

// Streamed: drops the active edges that end above scanline y, freeing their slots, and
// returns the number left (still in x order).
static SR_NOINLINE uint32_t sr_edge_table_stream_drop(sr_edge_table_t* table, uint32_t active_count, int32_t y)
{
    const sr_dda_t* edges = table->edges;
    sr_edge_index_t* active = table->active;
    uint32_t kept = 0;
    for (uint32_t k = 0; k < active_count; ++k)
    {
        if (edges[active[k]].y_end > y) { active[kept++] = active[k]; }
        else { table->order[table->count++] = active[k]; }
    }
    return kept;
}

// The trivial reject and accept of a polygon with the given bounds, as for triangles.
// Returns false if it is rejected; otherwise sets *clip to whether it needs clipping.
static bool sr_polygon_scissor_test(const sr_backbuffer_t* backbuffer, sr_fixed_t x_lo, sr_fixed_t y_lo, sr_fixed_t x_hi, sr_fixed_t y_hi, bool* clip)
{
    if (sr_scissor_is_empty(backbuffer)) { return false; }

    sr_fixed_t x_left = SR_INT32_TO_FIXED(backbuffer->scissor_x0);
    sr_fixed_t x_right = SR_INT32_TO_FIXED(backbuffer->scissor_x1 + 1);
    sr_fixed_t y_top = SR_INT32_TO_FIXED(backbuffer->scissor_y0);
    sr_fixed_t y_bottom = SR_INT32_TO_FIXED(backbuffer->scissor_y1 + 1);
    if (y_hi <= y_top || y_lo >= y_bottom || x_hi <= x_left || x_lo >= x_right) { return false; }
    *clip = y_lo < y_top || y_hi >= y_bottom || x_lo < x_left || x_hi >= x_right;
    return true;
}

// Rasterizes the polygon whose edges are in the table (edge_count of them). With
// attributes, they are on the plane through anchor with the given gradients (see
// sr_attribute_plane_row).
static SR_NOINLINE void sr_edge_table_scan(sr_backbuffer_t* backbuffer, bool clip, sr_edge_table_t* table, uint32_t edge_count, uint16_t attributes, const sr_gradients_t* gradients, const sr_fixed_t* anchor, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    sr_dda_t* edges = table->edges;
    const sr_edge_index_t* order = table->order;
    sr_edge_index_t* active = table->active;
    const bool streamed = table->corners != NULL;
    if (edge_count < 2) { return; }

    // The scanlines to draw are [y, y_end).
    int32_t y = streamed ? table->y_first : edges[order[0]].y;
    int32_t y_end = table->y_end;
    if (clip)
    {
        if (y < backbuffer->scissor_y0) { y = backbuffer->scissor_y0; }
        if (y_end > backbuffer->scissor_y1 + 1) { y_end = backbuffer->scissor_y1 + 1; }
    }
    if (y >= y_end) { return; }

    const sr_fixed_t* da_dx = attributes > 0 ? gradients->da_dx : NULL;
    const sr_fixed_t* da_dy = attributes > 0 ? gradients->da_dy : NULL;
    sr_fixed_t row[2 * SR_ATTRIBUTES_MAX_SIZE];
    sr_fixed_t a[SR_ATTRIBUTES_MAX_SIZE];
    if (attributes > 0)
    {
        sr_attribute_plane_row(row, attributes, da_dx, da_dy, anchor, y);
    }

    int32_t x_min = backbuffer->scissor_x0;
    int32_t x_max = backbuffer->scissor_x1 + 1;

    // Between events (an edge starting or ending) the active list only changes order, and
    // only where edges cross. Most of the time (always, for a convex polygon) it holds
    // two edges, and those scanlines run through the same loop as a triangle's.
    uint32_t active_count = 0;
    uint32_t next = 0;
    int32_t y_next_start = y;
    for (;;)
    {
        // Activate the edges that start on this scanline (or above it, when clipped),
        // keeping the active list in x order.
        if (streamed)
        {
            if (y >= y_next_start) { y_next_start = sr_edge_table_stream_activate(table, y, &active_count); }
        }
        else
        {
            while (next < edge_count && edges[order[next]].y <= y)
            {
                sr_edge_index_t index = order[next++];
                if (edges[index].y_end <= y) { continue; }
                sr_edge_activate(edges, active, &active_count, index, y);
            }
        }

        // The next event.
        int32_t y_event = y_end;
        if (streamed)
        {
            if (y_next_start < y_event) { y_event = y_next_start; }
        }
        else if (next < edge_count && edges[order[next]].y < y_event)
        {
            y_event = edges[order[next]].y;
        }
        for (uint32_t k = 0; k < active_count; ++k)
        {
            if (edges[active[k]].y_end < y_event) { y_event = edges[active[k]].y_end; }
        }
        // The table holds one closed polygon, whose edges cover every row from its top to
        // its bottom without a gap (an edge's rows end where the next one's start), so some
        // are active on every row.
        assert(active_count > 0 && y_event > y);

        if (active_count == 2)
        {
            sr_interpolate_dda_pair(backbuffer, clip, true, y, y_event - y, &edges[active[0]], &edges[active[1]], attributes, row, da_dx, da_dy, interpolate_scanline, data);
            y = y_event;

            // The pair loop takes whichever edge is left on each scanline, but the list
            // has to be in x order for the edges the next event adds: two edges from the
            // same vertex can tie when they're activated, and edges can cross.
            if (edges[active[0]].x > edges[active[1]].x)
            {
                sr_edge_index_t t = active[0];
                active[0] = active[1];
                active[1] = t;
            }
        }
        else
        {
            for (; y < y_event; ++y)
            {
                // Fill between pairs of edges (the even-odd rule).
                for (uint32_t k = 0; k + 1 < active_count; k += 2)
                {
                    int32_t x0 = edges[active[k]].x;
                    int32_t x1 = edges[active[k + 1]].x;
                    if (clip)
                    {
                        if (x0 < x_min) { x0 = x_min; }
                        if (x1 > x_max) { x1 = x_max; }
                    }
                    if (x0 >= x1) { continue; }

                    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1 + 1);
                    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
                    if (attributes > 0)
                    {
                        for (uint32_t i = 0; i < attributes; ++i)
                        {
                            a[i] = (sr_fixed_t)((uint32_t)row[i] + (uint32_t)x0 * (uint32_t)da_dx[i]);
                        }
                        interpolate_scanline(backbuffer, x0, y, x1 - x0, attributes, a, da_dx, data);
                    }
                    else
                    {
                        interpolate_scanline(backbuffer, x0, y, x1 - x0, 0, NULL, NULL, data);
                    }
                }

                for (uint32_t i = 0; i < attributes; ++i)
                {
                    row[i] = SR_FIXED_ADD_WRAP(row[i], da_dy[i]);
                }

                // Step the edges, keeping them in x order: the edges of a
                // self-intersecting polygon cross (an insertion sort, close to free when
                // nothing has).
                for (uint32_t k = 0; k < active_count; ++k)
                {
                    sr_edge_index_t index = active[k];
                    sr_dda_t* e = &edges[index];
                    sr_dda_step(e);

                    uint32_t m = k;
                    while (m > 0 && edges[active[m - 1]].x > e->x) { active[m] = active[m - 1]; --m; }
                    active[m] = index;
                }
            }
        }

        if (y >= y_end) { break; }

        // Drop the edges that have ended (the rest stay in x order).
        if (streamed)
        {
            active_count = sr_edge_table_stream_drop(table, active_count, y);
        }
        else
        {
            uint32_t kept = 0;
            for (uint32_t k = 0; k < active_count; ++k)
            {
                if (edges[active[k]].y_end > y) { active[kept++] = active[k]; }
            }
            active_count = kept;
        }
    }
}

// Sets up an edge table for the polygon, with room for count edges, and rasterizes it.
static inline void sr_interpolate_polygon_edges(sr_backbuffer_t* backbuffer, bool clip, uint16_t count, const sr_fixed_t* const* vertices, uint16_t attributes, const sr_gradients_t* gradients, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data, sr_dda_t* edges, sr_edge_index_t* order, sr_edge_index_t* active)
{
    sr_edge_table_t table;
    sr_edge_table_initialize(&table, edges, order, active);
    for (uint32_t i = 0, j = count - 1; i < count; j = i++)
    {
        sr_edge_table_add(&table, vertices[j], vertices[i]);
    }
    sr_edge_table_scan(backbuffer, clip, &table, table.count, attributes, gradients, vertices[0], interpolate_scanline, data);
}

static SR_NOINLINE void sr_interpolate_polygon_small(sr_backbuffer_t* backbuffer, bool clip, uint16_t count, const sr_fixed_t* const* vertices, uint16_t attributes, const sr_gradients_t* gradients, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(count <= SR_POLYGON_SMALL_CORNERS);
    sr_dda_t edges[SR_POLYGON_SMALL_CORNERS];
    sr_edge_index_t order[SR_POLYGON_SMALL_CORNERS];
    sr_edge_index_t active[SR_POLYGON_SMALL_CORNERS];
    sr_interpolate_polygon_edges(backbuffer, clip, count, vertices, attributes, gradients, interpolate_scanline, data, edges, order, active);
}

static SR_NOINLINE void sr_interpolate_polygon_large(sr_backbuffer_t* backbuffer, bool clip, uint16_t count, const sr_fixed_t* const* vertices, uint16_t attributes, const sr_gradients_t* gradients, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(count <= SR_MAX_POLY_EDGES_PER_ROW);
    sr_dda_t edges[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t order[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t active[SR_MAX_POLY_EDGES_PER_ROW];
    sr_interpolate_polygon_edges(backbuffer, clip, count, vertices, attributes, gradients, interpolate_scanline, data, edges, order, active);
}

// The attribute plane, from the largest triangle the first vertex makes with two others
// step apart (any triangle will do for planar attributes; the largest keeps rounding
// down). A small polygon tries the fan of neighbouring vertices; with more corners,
// neighbours lie close together and make thin triangles whose gradients are too far off,
// so the other two are a third of the way round apart. Returns false for a sliver.
static bool sr_polygon_gradients(sr_gradients_t* gradients, uint16_t n, uint32_t count, const sr_polygon_corners_t* corners)
{
    sr_fixed_t scratch0[2];
    sr_fixed_t scratch1[2];
    sr_fixed_t scratch2[2];
    const sr_fixed_t* v0 = sr_polygon_corner(corners, 0, scratch0);
    const uint32_t step = count <= SR_POLYGON_SMALL_CORNERS ? 1 : count / 3;
    uint32_t best = 1;
    if (count > 3)
    {
        int64_t best_area = 0;
        for (uint32_t i = 1; i + step < count; ++i)
        {
            const sr_fixed_t* v1 = sr_polygon_corner(corners, i, scratch1);
            const sr_fixed_t* v2 = sr_polygon_corner(corners, i + step, scratch2);
            int64_t area = (int64_t)(v1[0] - v0[0]) * (v2[1] - v0[1]) - (int64_t)(v1[1] - v0[1]) * (v2[0] - v0[0]);
            if (area < 0) { area = -area; }
            if (area > best_area) { best_area = area; best = i; }
        }
    }
    const sr_fixed_t* v1 = sr_polygon_corner(corners, best, scratch1);
    const sr_fixed_t* v2 = sr_polygon_corner(corners, best + step, scratch2);
    if (sr_gradients_initialize(gradients, n, v0, v1, v2) == 0)
    {
        return false;
    }
    assert(count == 3 || sr_attributes_planar((uint16_t)(n - 2), count, corners, gradients));
    return true;
}

// Draws a polygon with more corners than SR_MAX_POLY_EDGES_PER_ROW, streaming its edges, as
// sr_interpolate_polygon and sr_fill_polygon do once they have recorded it if recording.
static SR_NOINLINE void sr_interpolate_polygon_streamed(sr_backbuffer_t* backbuffer, uint16_t checked, uint16_t n, uint32_t count, const sr_polygon_corners_t* corners, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(count > 3);
    sr_fixed_t scratch[2];
    bool clip = (checked & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL;
    if (clip)
    {
        const sr_fixed_t* v = sr_polygon_corner(corners, 0, scratch);
        sr_fixed_t x_lo = v[0];
        sr_fixed_t x_hi = x_lo;
        sr_fixed_t y_lo = v[1];
        sr_fixed_t y_hi = y_lo;
        for (uint32_t i = 1; i < count; ++i)
        {
            v = sr_polygon_corner(corners, i, scratch);
            if (v[0] < x_lo) { x_lo = v[0]; } else if (v[0] > x_hi) { x_hi = v[0]; }
            if (v[1] < y_lo) { y_lo = v[1]; } else if (v[1] > y_hi) { y_hi = v[1]; }
        }
        if (!sr_polygon_scissor_test(backbuffer, x_lo, y_lo, x_hi, y_hi, &clip)) { return; }
    }

    uint32_t attributes = n - 2;
    sr_gradients_t gradients;
    if (attributes > 0 && !sr_polygon_gradients(&gradients, n, count, corners)) { return; }

    sr_fixed_t scratch0[2];
    const sr_fixed_t* anchor = sr_polygon_corner(corners, 0, scratch0);
    sr_dda_t edges[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t order[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t active[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_table_t table;
    sr_edge_table_initialize(&table, edges, order, active);
    uint32_t edge_count = sr_edge_table_stream(&table, corners, count, SR_MAX_POLY_EDGES_PER_ROW);
    sr_edge_table_scan(backbuffer, clip, &table, edge_count, (uint16_t)attributes, &gradients, anchor, interpolate_scanline, data);
}

void sr_interpolate_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, uint16_t n, uint16_t count, const sr_fixed_t* const* vertices, sr_interpolate_scanline_t interpolate_scanline, sr_handle_t data)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(n >= 2);
    assert(vertices != NULL);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_interpolate(backbuffer, sr_record_type_interpolate_polygon, flags, n, count, vertices, NULL, interpolate_scanline, data);
        return;
    }

    if (count < 3) { return; }

    const sr_polygon_corners_t corners = { vertices, NULL, NULL, 0 };
    if (count > SR_MAX_POLY_EDGES_PER_ROW)
    {
        sr_interpolate_polygon_streamed(backbuffer, flags, n, count, &corners, interpolate_scanline, data);
        return;
    }

    bool clip = (flags & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL;
    if (clip)
    {
        sr_fixed_t x_lo = vertices[0][0];
        sr_fixed_t x_hi = x_lo;
        sr_fixed_t y_lo = vertices[0][1];
        sr_fixed_t y_hi = y_lo;
        for (uint32_t i = 1; i < count; ++i)
        {
            sr_fixed_t x = vertices[i][0];
            sr_fixed_t y = vertices[i][1];
            if (x < x_lo) { x_lo = x; } else if (x > x_hi) { x_hi = x; }
            if (y < y_lo) { y_lo = y; } else if (y > y_hi) { y_hi = y; }
        }
        if (!sr_polygon_scissor_test(backbuffer, x_lo, y_lo, x_hi, y_hi, &clip)) { return; }
    }

    // A triangle is checked for being a sliver even without attributes, as
    // sr_interpolate_triangle does, so the two draw the same pixels.
    uint32_t attributes = n - 2;
    sr_gradients_t gradients;
    if ((count == 3 || attributes > 0) && !sr_polygon_gradients(&gradients, n, count, &corners)) { return; }

    if (count <= SR_POLYGON_SMALL_CORNERS)
    {
        sr_interpolate_polygon_small(backbuffer, clip, count, vertices, (uint16_t)attributes, &gradients, interpolate_scanline, data);
    }
    else
    {
        sr_interpolate_polygon_large(backbuffer, clip, count, vertices, (uint16_t)attributes, &gradients, interpolate_scanline, data);
    }
}

#if SR_ANTIALIAS
// Antialiased triangles and polygons (SR_DRAW_ANTIALIAS).
//
// A corner (x, y) is the top-left corner of pixel (x, y), as an antialiased ellipse's rect is:
// pixel (x, y) is the square from x to x + 1 and y to y + 1. With whole-pixel corners every edge
// crosses each row it is on from top to bottom, as a straight segment from xa to xb, left to
// right, w = xb - xa wide. The part of pixel column c left of the edge is
//
//     f(c) = (G(xb - c) - G(xa - c)) / w,  G(u) = 0 for u <= 0, u^2 / 2 up to 1, u - 1/2 beyond,
//
// the mean over the row of how much of the pixel is left of the edge. f is 1 for the columns
// left of those the segment reaches and 0 right of them. In between:
//
//     one column (c = lo = hi)     (xa + xb) / 2 - c
//     the first of several (lo)    1 - (lo + 1 - xa)^2 / 2w
//     the last of several (hi)     (xb - hi)^2 / 2w
//     those between                (xb - c - 1/2) / w
//
// By the even-odd rule a pixel's coverage is the sum over the row's edges, in order of x, of -f
// for the first, third and so on and +f for the second, fourth and so on: exactly the area of
// the pixel inside the polygon, while edges don't cross within the row, however thin the shape.
// Where no edge reaches, the sum is a whole 0 or 1, drawn as spans. Where no two edges reach the
// same column, as on every row of a convex polygon, a column takes one edge's f: 1 - f for an
// edge with the polygon on its right, f for one with it on its left.
//
// Each edge keeps 2^32 / w, so a row's coverages take no division: the ends' squares times it,
// and the columns between stepping down by it once a pixel.

// The fraction bits of f.
#define SR_AA_AREA_BITS (SR_FIXED_SHIFT + 4)
// The shift that takes d^2 * 2^32 / w, d and w with SR_FIXED_SHIFT fraction bits, to d^2 / 2w
// with SR_AA_AREA_BITS.
#define SR_AA_AREA_SQUARE_SHIFT (32 + SR_FIXED_SHIFT + 1 - SR_AA_AREA_BITS)

typedef struct
{
    int32_t x;              // x at the top of the next row, with SR_FIXED_SHIFT fraction bits, rounded down
    int32_t x_step;         // what x adds each row, rounded down,
    int32_t numerator;      // and the rest, in 1 / denominator
    int32_t denominator;    // the edge's height in rows
    int32_t error;          // x's rest, in 1 / denominator
    int32_t y_end;          // one past the edge's last row
    uint32_t inverse;       // 2^32 over the edge's width across a row with SR_FIXED_SHIFT fraction bits, at most 2^32 - 1
    int32_t xa;             // on this row: the segment's left end
    int32_t xb;             // and its right end
} sr_aa_polygon_edge_t;

// The first and last columns that an edge's segment reaches on its row (the last before the
// first when the edge is a vertical line on a column's boundary).
static SR_ALWAYS_INLINE int32_t sr_aa_polygon_lo(const sr_aa_polygon_edge_t* e) { return e->xa >> SR_FIXED_SHIFT; }
static SR_ALWAYS_INLINE int32_t sr_aa_polygon_hi(const sr_aa_polygon_edge_t* e) { return ((e->xb + SR_FIXED_1 - 1) >> SR_FIXED_SHIFT) - 1; }

// (xa + xb) / 2 - c, f on the one column an edge reaches.
static SR_ALWAYS_INLINE int32_t sr_aa_polygon_one(const sr_aa_polygon_edge_t* e, int32_t c)
{
    return (e->xa + e->xb - 2 * c * SR_FIXED_1) * (1 << (SR_AA_AREA_BITS - SR_FIXED_SHIFT - 1));
}

// d^2 / 2w, for d at most a pixel: the inverse is taken over the edge rather than the row, which
// moves it by less than half of 1 / SR_FIXED_1.
static SR_ALWAYS_INLINE int32_t sr_aa_polygon_square(const sr_aa_polygon_edge_t* e, int32_t d)
{
    assert(d >= 0 && d <= SR_FIXED_1);
    return (int32_t)(((uint64_t)((uint32_t)d * (uint32_t)d) * e->inverse) >> SR_AA_AREA_SQUARE_SHIFT);
}

// (xb - c - 1/2) * 2^32 / w, from which f on a column between an edge's first and last is the
// top SR_AA_AREA_BITS bits. The next column's is SR_FIXED_1 * inverse less. Columns between exist
// only for an edge more than a pixel wide, whose inverse is under 2^(32 - SR_FIXED_SHIFT), and
// xb - c - 1/2 < w - 1/2 keeps the product under 2^32.
static SR_ALWAYS_INLINE uint32_t sr_aa_polygon_ramp(const sr_aa_polygon_edge_t* e, int32_t c)
{
    return (uint32_t)(e->xb - c * SR_FIXED_1 - SR_FIXED_HALF) * e->inverse;
}

// f(c), for a column c the segment reaches.
static int32_t sr_aa_polygon_left(const sr_aa_polygon_edge_t* e, int32_t c)
{
    const int32_t lo = sr_aa_polygon_lo(e);
    const int32_t hi = sr_aa_polygon_hi(e);
    assert(c >= lo && c <= hi);
    if (lo == hi) { return sr_aa_polygon_one(e, c); }
    if (c == lo) { return (1 << SR_AA_AREA_BITS) - sr_aa_polygon_square(e, (c + 1) * SR_FIXED_1 - e->xa); }
    if (c == hi) { return sr_aa_polygon_square(e, e->xb - c * SR_FIXED_1); }
    return (int32_t)(sr_aa_polygon_ramp(e, c) >> (32 - SR_AA_AREA_BITS));
}

// A pixel blended by a coverage with SR_AA_AREA_BITS fraction bits.
static SR_ALWAYS_INLINE void sr_aa_polygon_put(sr_pixel_t* p, int32_t area, uint32_t spread, sr_pixel_t color)
{
    if (area <= 0) { return; }
    const int32_t coverage = (area + (1 << (SR_AA_AREA_BITS - SR_COVERAGE_BITS - 1))) >> (SR_AA_AREA_BITS - SR_COVERAGE_BITS);
    if (coverage >= SR_COVERAGE_FULL) { *p = color; }
    else if (coverage > 0) { *p = sr_blend_coverage(spread, *p, (uint32_t)coverage); }
}

// Draws the columns from x_first to x_last that an edge reaches on its row and no other edge
// does: covered by 1 - f with left set (the polygon is on its right), by f otherwise.
static void sr_aa_polygon_run(sr_pixel_t* row, const sr_aa_polygon_edge_t* e, bool left, int32_t x_first, int32_t x_last, uint32_t spread, sr_pixel_t color)
{
    const int32_t lo = sr_aa_polygon_lo(e);
    const int32_t hi = sr_aa_polygon_hi(e);
    if (lo > hi || hi < x_first || lo > x_last) { return; }
    const int32_t one = left ? 1 << SR_AA_AREA_BITS : 0;
    const int32_t sign = left ? -1 : 1;
    if (lo == hi)
    {
        sr_aa_polygon_put(row + lo, one + sign * sr_aa_polygon_one(e, lo), spread, color);
        return;
    }
    if (lo >= x_first) { sr_aa_polygon_put(row + lo, one + sign * ((1 << SR_AA_AREA_BITS) - sr_aa_polygon_square(e, (lo + 1) * SR_FIXED_1 - e->xa)), spread, color); }
    const int32_t from = lo + 1 > x_first ? lo + 1 : x_first;
    const int32_t to = hi - 1 < x_last ? hi - 1 : x_last;
    if (from <= to)
    {
        uint32_t ramp = sr_aa_polygon_ramp(e, from);
        const uint32_t step = e->inverse << SR_FIXED_SHIFT;
        for (int32_t c = from; c <= to; ++c)
        {
            sr_aa_polygon_put(row + c, one + sign * (int32_t)(ramp >> (32 - SR_AA_AREA_BITS)), spread, color);
            ramp -= step;
        }
    }
    if (hi <= x_last) { sr_aa_polygon_put(row + hi, one + sign * sr_aa_polygon_square(e, e->xb - hi * SR_FIXED_1), spread, color); }
}

// Sets up and adds the edges on row y that start on it, or above it but below row started, and
// returns the first row below y that starts an edge, or INT32_MAX.
static int32_t sr_aa_polygon_activate(sr_aa_polygon_edge_t* edges, uint32_t* count, const int16_t* coords, uint32_t corners, int32_t y, int32_t started)
{
    int32_t next = INT32_MAX;
    int32_t ax = coords[2 * (corners - 1)];
    int32_t ay = coords[2 * (corners - 1) + 1];
    for (uint32_t i = 0; i < corners; ++i)
    {
        const int32_t bx = coords[2 * i];
        const int32_t by = coords[2 * i + 1];
        const bool down = ay < by;
        const int32_t x_top = down ? ax : bx;
        const int32_t y_top = down ? ay : by;
        const int32_t x_bottom = down ? bx : ax;
        const int32_t y_bottom = down ? by : ay;
        ax = bx;
        ay = by;

        if (y_top == y_bottom) { continue; }
        if (y_top > y)
        {
            if (y_top < next) { next = y_top; }
            continue;
        }
        if (y_top <= started || y_bottom <= y) { continue; }

        // More edges cross this row than there is room for: the rest are left out.
        assert(*count < SR_MAX_POLY_EDGES_PER_ROW);
        if (*count >= SR_MAX_POLY_EDGES_PER_ROW) { continue; }
        sr_aa_polygon_edge_t* e = &edges[(*count)++];
        const int32_t dx = x_bottom - x_top;
        const int32_t dy = y_bottom - y_top;
        sr_floor_div_mod(dx * SR_FIXED_1, dy, &e->x_step, &e->numerator);
        int32_t rows_x = 0;
        e->error = 0;
        if (y > y_top)
        {
            const int64_t n = (int64_t)(y - y_top) * (dx * SR_FIXED_1);
            if (n == (int32_t)n) { sr_floor_div_mod((int32_t)n, dy, &rows_x, &e->error); }
            else { sr_floor_div_mod64(n, dy, &rows_x, &e->error); }
        }
        e->x = x_top * SR_FIXED_1 + rows_x;
        e->denominator = dy;
        e->y_end = y_bottom;

        // 2^32 dy / (|dx| SR_FIXED_1): a vertical edge needs none, as it never reaches two columns.
        const uint32_t adx = (uint32_t)(dx < 0 ? -dx : dx);
        if (adx == 0) { e->inverse = 0; }
        else if (dy < (1 << SR_FIXED_SHIFT)) { e->inverse = ((uint32_t)dy << (32 - SR_FIXED_SHIFT)) / adx; }
        else
        {
            const uint64_t inverse = ((uint64_t)(uint32_t)dy << (32 - SR_FIXED_SHIFT)) / adx;
            e->inverse = inverse > UINT32_MAX ? UINT32_MAX : (uint32_t)inverse;
        }
    }
    return next;
}

// Draws row y of the polygon from its edges there, order giving them in order of x.
static void sr_aa_polygon_row(sr_backbuffer_t* backbuffer, const sr_aa_polygon_edge_t* edges, const sr_edge_index_t* order, uint32_t count, int32_t y, uint32_t spread, sr_pixel_t color)
{
    assert(count >= 2 && (count & 1) == 0);
    const int32_t x_first = backbuffer->scissor_x0;
    const int32_t x_last = backbuffer->scissor_x1;
    sr_pixel_t* row = (sr_pixel_t*)sr_backbuffer_row(backbuffer, y);

    bool apart = true;
    for (uint32_t k = 0; k + 1 < count; ++k)
    {
        if (sr_aa_polygon_hi(&edges[order[k]]) >= sr_aa_polygon_lo(&edges[order[k + 1]])) { apart = false; break; }
    }
    if (apart)
    {
        for (uint32_t k = 0; k < count; k += 2)
        {
            const sr_aa_polygon_edge_t* l = &edges[order[k]];
            const sr_aa_polygon_edge_t* r = &edges[order[k + 1]];
            sr_aa_polygon_run(row, l, true, x_first, x_last, spread, color);
            const int32_t l_hi = sr_aa_polygon_hi(l);
            const int32_t r_lo = sr_aa_polygon_lo(r);
            const int32_t from = l_hi + 1 > x_first ? l_hi + 1 : x_first;
            const int32_t to = r_lo - 1 < x_last ? r_lo - 1 : x_last;
            if (from <= to) { sr_fill_span(row + from, (uint32_t)(to - from + 1), color); }
            sr_aa_polygon_run(row, r, false, x_first, x_last, spread, color);
        }
        return;
    }

    // Edges share columns: walk the row, summing the f of the edges that reach each column.
    // by_lo holds the edges' places in order of x, sorted by their first columns.
    sr_edge_index_t by_lo[SR_MAX_POLY_EDGES_PER_ROW];
    for (uint32_t i = 0; i < count; ++i)
    {
        const int32_t lo = sr_aa_polygon_lo(&edges[order[i]]);
        uint32_t k = i;
        while (k > 0 && sr_aa_polygon_lo(&edges[order[by_lo[k - 1]]]) > lo) { by_lo[k] = by_lo[k - 1]; --k; }
        by_lo[k] = (sr_edge_index_t)i;
    }

    // The places of the edges whose segments reach column c, and the whole coverage of the
    // others: each one right of c adds its sign, as its f is 1 there.
    sr_edge_index_t open[SR_MAX_POLY_EDGES_PER_ROW];
    uint32_t open_count = 0;
    uint32_t joined = 0;
    int32_t base = 0;
    int32_t c = sr_aa_polygon_lo(&edges[order[by_lo[0]]]);
    while (c <= x_last)
    {
        while (joined < count && sr_aa_polygon_lo(&edges[order[by_lo[joined]]]) <= c)
        {
            const uint32_t k = by_lo[joined++];
            base -= (k & 1) != 0 ? 1 : -1;
            if (sr_aa_polygon_hi(&edges[order[k]]) >= c) { open[open_count++] = (sr_edge_index_t)k; }
        }

        // The columns from c to end - 1 have the same edges to sum.
        int32_t end = joined < count ? sr_aa_polygon_lo(&edges[order[by_lo[joined]]]) : INT32_MAX;
        uint32_t kept = 0;
        for (uint32_t j = 0; j < open_count; ++j)
        {
            const int32_t hi = sr_aa_polygon_hi(&edges[order[open[j]]]);
            if (hi < c) { continue; }
            open[kept++] = open[j];
            if (hi + 1 < end) { end = hi + 1; }
        }
        open_count = kept;
        if (open_count == 0 && joined == count) { break; }

        const int32_t from = c < x_first ? x_first : c;
        const int32_t to = end - 1 > x_last ? x_last : end - 1;
        if (open_count == 0)
        {
            if (base > 0 && from <= to) { sr_fill_span(row + from, (uint32_t)(to - from + 1), color); }
        }
        else
        {
            for (int32_t x = from; x <= to; ++x)
            {
                int32_t sum = base * (1 << SR_AA_AREA_BITS);
                for (uint32_t j = 0; j < open_count; ++j)
                {
                    const uint32_t k = open[j];
                    const int32_t f = sr_aa_polygon_left(&edges[order[k]], x);
                    sum += (k & 1) != 0 ? f : -f;
                }
                sr_aa_polygon_put(row + x, sum, spread, color);
            }
        }
        c = end;
    }
}

// sr_fill_polygon and sr_fill_triangle with SR_DRAW_ANTIALIAS, once recorded if recording.
static SR_NOINLINE void sr_aa_polygon(sr_backbuffer_t* backbuffer, const int16_t* coords, uint32_t corners, sr_pixel_t color)
{
    assert(corners >= 3);
    if (sr_scissor_is_empty(backbuffer)) { return; }

    // The polygon covers columns x_lo to x_hi - 1 and rows y_lo to y_hi - 1.
    int32_t x_lo = coords[0];
    int32_t x_hi = x_lo;
    int32_t y_lo = coords[1];
    int32_t y_hi = y_lo;
    for (uint32_t i = 1; i < corners; ++i)
    {
        const int32_t x = coords[2 * i];
        const int32_t y = coords[2 * i + 1];
        if (x < x_lo) { x_lo = x; } else if (x > x_hi) { x_hi = x; }
        if (y < y_lo) { y_lo = y; } else if (y > y_hi) { y_hi = y; }
    }
    if (x_hi <= backbuffer->scissor_x0 || x_lo > backbuffer->scissor_x1) { return; }
    const int32_t y_last = y_hi - 1 < backbuffer->scissor_y1 ? y_hi - 1 : backbuffer->scissor_y1;
    int32_t y = y_lo > backbuffer->scissor_y0 ? y_lo : backbuffer->scissor_y0;

    const uint32_t spread = sr_coverage_spread(color);
    sr_aa_polygon_edge_t edges[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t order[SR_MAX_POLY_EDGES_PER_ROW];
    uint32_t count = 0;
    int32_t started = INT32_MIN;
    int32_t next = y;           // the next row that starts an edge
    int32_t drop = INT32_MAX;   // the first row past an edge's end
    for (; y <= y_last; ++y)
    {
        if (y >= next || y >= drop)
        {
            uint32_t kept = 0;
            for (uint32_t i = 0; i < count; ++i)
            {
                if (edges[i].y_end > y) { edges[kept++] = edges[i]; }
            }
            count = kept;
            if (y >= next)
            {
                next = sr_aa_polygon_activate(edges, &count, coords, corners, y, started);
                started = y;
            }
            drop = INT32_MAX;
            for (uint32_t i = 0; i < count; ++i)
            {
                if (edges[i].y_end < drop) { drop = edges[i].y_end; }
                order[i] = (sr_edge_index_t)i;
            }
        }

        // Where each edge crosses this row, stepping it on to the next; then the edges in order
        // of where they cross (then of their left ends), mostly the order they were in.
        for (uint32_t i = 0; i < count; ++i)
        {
            sr_aa_polygon_edge_t* e = &edges[i];
            const bool carry = e->error + e->numerator >= e->denominator;
            const int32_t x_next = e->x + e->x_step + (carry ? 1 : 0);
            e->xa = e->x < x_next ? e->x : x_next;
            e->xb = e->x < x_next ? x_next : e->x;
            e->x = x_next;
            e->error += e->numerator - (carry ? e->denominator : 0);
        }
        for (uint32_t i = 1; i < count; ++i)
        {
            const sr_edge_index_t index = order[i];
            const int32_t key = edges[index].xa + edges[index].xb;
            const int32_t xa = edges[index].xa;
            uint32_t k = i;
            while (k > 0)
            {
                const sr_aa_polygon_edge_t* p = &edges[order[k - 1]];
                const int32_t p_key = p->xa + p->xb;
                if (p_key < key || (p_key == key && p->xa <= xa)) { break; }
                order[k] = order[k - 1];
                --k;
            }
            order[k] = index;
        }

        if (count >= 2) { sr_aa_polygon_row(backbuffer, edges, order, count, y, spread, color); }
    }
}
#endif

// Fills a polygon of 3 or more corners without antialiasing. Kept out of sr_fill_polygon so
// that recording a call doesn't reserve the edge table's 2 KB of stack.
static SR_NOINLINE void sr_fill_polygon_aliased(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint32_t corners, sr_pixel_t color)
{
    assert(corners >= 3);
    uint32_t count = corners << 1;
    if (corners > SR_MAX_POLY_EDGES_PER_ROW)
    {
        const sr_polygon_corners_t source = { NULL, NULL, coords, 0 };
        sr_interpolate_polygon_streamed(backbuffer, flags, 2, corners, &source, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)color });
        return;
    }

    // As sr_interpolate_polygon without attributes, with its edges set up straight from
    // the integer coordinates rather than from a fixed-point copy of them.
    bool clip = (flags & SR_CLIP_CHECKED_ALL) != SR_CLIP_CHECKED_ALL;
    if (clip)
    {
        int32_t x_lo = coords[0];
        int32_t x_hi = x_lo;
        int32_t y_lo = coords[1];
        int32_t y_hi = y_lo;
        for (uint32_t i = 2; i < count; i += 2)
        {
            int32_t x = coords[i];
            int32_t y = coords[i + 1];
            if (x < x_lo) { x_lo = x; } else if (x > x_hi) { x_hi = x; }
            if (y < y_lo) { y_lo = y; } else if (y > y_hi) { y_hi = y; }
        }
        if (!sr_polygon_scissor_test(backbuffer, SR_INT32_TO_FIXED(x_lo), SR_INT32_TO_FIXED(y_lo), SR_INT32_TO_FIXED(x_hi), SR_INT32_TO_FIXED(y_hi), &clip)) { return; }
    }

    if (corners == 3)
    {
        // A sliver triangle is dropped, as sr_fill_triangle drops it.
        sr_fixed_t v0[2] = { SR_INT32_TO_FIXED(coords[0]), SR_INT32_TO_FIXED(coords[1]) };
        sr_fixed_t v1[2] = { SR_INT32_TO_FIXED(coords[2]), SR_INT32_TO_FIXED(coords[3]) };
        sr_fixed_t v2[2] = { SR_INT32_TO_FIXED(coords[4]), SR_INT32_TO_FIXED(coords[5]) };
        sr_gradients_t gradients;
        if (sr_gradients_initialize(&gradients, 2, v0, v1, v2) == 0) { return; }
    }

    sr_dda_t edges[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t order[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_index_t active[SR_MAX_POLY_EDGES_PER_ROW];
    sr_edge_table_t table;
    sr_edge_table_initialize(&table, edges, order, active);
    for (uint32_t i = 0, j = corners - 1; i < corners; j = i++)
    {
        sr_fixed_t a[2] = { SR_INT32_TO_FIXED(coords[j << 1]), SR_INT32_TO_FIXED(coords[(j << 1) + 1]) };
        sr_fixed_t b[2] = { SR_INT32_TO_FIXED(coords[i << 1]), SR_INT32_TO_FIXED(coords[(i << 1) + 1]) };
        sr_edge_table_add(&table, a, b);
    }
    sr_edge_table_scan(backbuffer, clip, &table, table.count, 0, NULL, NULL, &sr_interpolate_scanline_color, (sr_handle_t){ .id = (size_t)color });
}

void sr_fill_polygon(sr_backbuffer_t* backbuffer, uint16_t flags, const int16_t* coords, uint16_t count, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(coords != NULL);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_poly(backbuffer, sr_record_type_fill_polygon, flags, coords, count, color);
        return;
    }

    if (count < 6) { return; }
    uint32_t corners = count >> 1;
#if SR_ANTIALIAS
    if ((flags & SR_DRAW_ANTIALIAS) != 0)
    {
        sr_aa_polygon(backbuffer, coords, corners, color);
        return;
    }
#endif
    sr_fill_polygon_aliased(backbuffer, flags, coords, corners, color);
}

// Keep the samples of a stretch-blit scanline inside the part of the image drawn, whatever
// rounding has done to U and V on the way here: the scanline functions below index the
// image with them unchecked. Samples that are in range already (the normal case) are
// left exactly as they are; otherwise U is re-interpolated between its clamped ends.
// Returns the image row to sample, and the U to start from and step by.
static inline int32_t sr_image_scanline_clamp(const sr_image_interpolation_info_t* info, int32_t dx, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_fixed_t* u, sr_fixed_t* u_step)
{
    assert(info != NULL);
    assert(dx > 0);

    int32_t v = SR_FIXED_TO_INT32(a[1]);
    if (v < info->src_y0) { v = info->src_y0; } else if (v > info->src_y1) { v = info->src_y1; }

    int64_t u_min = SR_INT32_TO_FIXED(info->src_x0);
    int64_t u_max = SR_INT32_TO_FIXED(info->src_x1 + 1) - 1;
    int64_t first = a[0];
    int64_t last = first + (int64_t)(dx - 1) * a_step[0];

    *u = a[0];
    *u_step = a_step[0];
    if (first < u_min || first > u_max || last < u_min || last > u_max)
    {
        if (first < u_min) { first = u_min; } else if (first > u_max) { first = u_max; }
        if (last < u_min) { last = u_min; } else if (last > u_max) { last = u_max; }
        *u = (sr_fixed_t)first;
        *u_step = dx > 1 ? (sr_fixed_t)((last - first) / (dx - 1)) : 0;
    }

    return v;
}

static void sr_interpolate_scanline_UV_bitmap_lsb(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data.ptr;
    sr_backbuffer_t* bitmap = (sr_backbuffer_t*)info->image;
    sr_pixel_t color = info->color;
    int32_t src_pitch = bitmap->pitch;
    uint8_t* src = bitmap->buffer;
    assert(width > 0);

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line.
    // Dont step all attributes; we are just after U in pixmap coords so only step U.
    sr_fixed_t sx;
    sr_fixed_t sx_step;
    src += src_pitch * sr_image_scanline_clamp(info, width, a, a_step, &sx, &sx_step);

    int32_t src_x;
    uint32_t src_block_mask;

    sr_pixel_t* dst = (sr_pixel_t*)buffer;
    // A Duff's device: unrolled by four instead, this kept more on the stack and drew slower.
    int32_t count = (width + 7) >> 3;

    switch (width & 7)
    {
        case 0: do { src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 7:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 6:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 5:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 4:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 3:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 2:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 1:      src_x = SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (src_x & 0x7); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step; } while (--count > 0);
    }
}

static void sr_interpolate_scanline_UV_bitmap_msb(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data.ptr;
    sr_backbuffer_t* bitmap = (sr_backbuffer_t*)info->image;
    sr_pixel_t color = info->color;
    int32_t src_pitch = bitmap->pitch;
    uint8_t* src = bitmap->buffer;

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line.
    // MSB bitmaps are packed (no row padding), so pitch is in bits and
    // pixels are addressed by bit offset from the start of the buffer.
    // Dont step all attributes; we are just after U in pixmap coords so only step U.
    assert(width > 0);

    sr_fixed_t sx;
    sr_fixed_t sx_step;
    uint32_t src_row = (uint32_t)src_pitch * (uint32_t)sr_image_scanline_clamp(info, width, a, a_step, &sx, &sx_step);

    uint32_t src_x;
    uint32_t src_block_mask;

    sr_pixel_t* dst = (sr_pixel_t*)buffer;
    // A Duff's device: unrolled by four instead, this kept more on the stack and drew slower.
    int32_t count = (width + 7) >> 3;

    switch (width & 7)
    {
        case 0: do { src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 7:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 6:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 5:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 4:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 3:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 2:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step;
        case 1:      src_x = src_row + (uint32_t)SR_FIXED_TO_INT32(sx); src_block_mask = 1u << (7 - (src_x & 0x7)); if (src[src_x >> 3] & src_block_mask) { *dst = color; } ++dst; sx += sx_step; } while (--count > 0);
    }
}

// A pixmap's scanline scaled to the nearest texel. keyed, a constant, says whether texels equal to
// the key are left out, or the pixmap is opaque.
static SR_ALWAYS_INLINE void sr_interpolate_scanline_UV_pixmap_body(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, const bool keyed)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);

    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);

    uint8_t* buffer = sr_backbuffer_row(backbuffer, y);
    buffer += sizeof(sr_pixel_t) * x;

    sr_image_interpolation_info_t* info = (sr_image_interpolation_info_t*)data.ptr;
    sr_backbuffer_t* pixmap = (sr_backbuffer_t*)info->image;
    // A copy: as far as the compiler knows, a pixel written could change info->color.
    sr_pixel_t color = keyed ? info->color : 0;
    int32_t src_pitch = pixmap->pitch;
    uint8_t* src = pixmap->buffer;
    assert(width > 0);

    // This is not general UV interpolation; V will not change along
    // the line so safe to only do this once for the entire line.
    // Dont step all attributes; we are just after U in pixmap coords so only step U.
    sr_fixed_t sx;
    sr_fixed_t sx_step;
    src += src_pitch * sr_image_scanline_clamp(info, width, a, a_step, &sx, &sx_step);

    sr_pixel_t* p = (sr_pixel_t*)src;

    sr_pixel_t* dst = (sr_pixel_t*)buffer;
    sr_pixel_t src_pixel;

    // Four pixels a pass, then the rest. Unrolled this way GCC can still make it a zero-overhead
    // loop, which a Duff's device never gets.
    for (int32_t i = 0; i < width >> 2; ++i)
    {
        src_pixel = p[SR_FIXED_TO_INT32(sx)]; if (!keyed || color != src_pixel) { *dst = src_pixel; } ++dst; sx += sx_step;
        src_pixel = p[SR_FIXED_TO_INT32(sx)]; if (!keyed || color != src_pixel) { *dst = src_pixel; } ++dst; sx += sx_step;
        src_pixel = p[SR_FIXED_TO_INT32(sx)]; if (!keyed || color != src_pixel) { *dst = src_pixel; } ++dst; sx += sx_step;
        src_pixel = p[SR_FIXED_TO_INT32(sx)]; if (!keyed || color != src_pixel) { *dst = src_pixel; } ++dst; sx += sx_step;
    }
    for (int32_t i = 0; i < (width & 3); ++i)
    {
        src_pixel = p[SR_FIXED_TO_INT32(sx)]; if (!keyed || color != src_pixel) { *dst = src_pixel; } ++dst; sx += sx_step;
    }
}

static void sr_interpolate_scanline_UV_pixmap_keyed(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    sr_interpolate_scanline_UV_pixmap_body(backbuffer, x, y, width, n, a, a_step, data, true);
}

static void sr_interpolate_scanline_UV_pixmap(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    sr_interpolate_scanline_UV_pixmap_body(backbuffer, x, y, width, n, a, a_step, data, false);
}

// The bits of fraction sr_interpolate_scanline_UV_pixmap_bilinear weighs texels with: 8 on
// XRGB8888, each channel apart; on 565, SR_COVERAGE_BITS, all three channels side by side in
// sr_coverage_spread's layout, where 5 spare bits above each leave room for nothing more.
#if defined(SR_PIXEL_XRGB8888)
#define SR_BILINEAR_BITS 8
#else
#define SR_BILINEAR_BITS SR_COVERAGE_BITS
#endif

// A scanline of sr_interpolate_scanline_UV_pixmap_bilinear or of
// sr_interpolate_scanline_UV_pixmap_alpha_bilinear: the two rows of texels it blends between,
// V's fraction, U and its range, and the dither offsets.
typedef struct
{
    const void* p0;         // The top row: pixels, or an alpha pixmap's texels.
    const void* p1;         // The bottom row, the top one again at the scissor's last row.
    uint32_t fy;            // V's fraction, SR_BILINEAR_BITS.
    sr_pixel_t key;         // The chroma key.
    sr_fixed_t u;           // U less half a texel, unclamped: its texel is a pair's left column.
    sr_fixed_t u_step;      // U's step a pixel.
    int32_t column_first;   // The scissor's first column.
    int32_t column_last;    // The scissor's last column.
    // Added to each channel, with SR_BILINEAR_BITS of fraction, before the fraction is dropped:
    // the dither offsets as fractions of a step, by column mod 4, or a half to round without
    // dithering, for each address in pixels mod 4, which frees the loops of a column count. On
    // 565 each is spread, a copy at each channel's lowest bit (SR_COVERAGE_MASK). On XRGB8888 the
    // four go a byte each into a word, the next pixel's at bit SR_FIXED_SHIFT, the scale it is
    // added at, and each after it 8 bits further round, which a pixel rotates on.
    uint32_t dither[4];
} sr_bilinear_scanline_t;

#if defined(SR_PIXEL_XRGB8888)
// A pixel of sr_interpolate_scanline_UV_pixmap_bilinear_keyed whose texels are some, not all, the
// chroma key. top is the top left texel and bottom the one below it; the right ones are
// column_step, 0 or 1, further on. weights holds fx and fy in its low two bytes and the dither
// offset above them, each with 8 bits of fraction. A keyed texel's weight goes to the pixel
// already at dst, so the image's edge blends onto what is behind it. Out of line: inline, it
// took registers the pixel loop needs.
static SR_NOINLINE void sr_bilinear_keyed_pixel(sr_pixel_t* dst, const sr_pixel_t* top, const sr_pixel_t* bottom, int32_t column_step, sr_pixel_t key, uint32_t weights)
{
    const uint32_t fx = weights & 0xffu;
    const uint32_t fy = (weights >> 8) & 0xffu;
    const uint32_t offset = weights >> 16;
    // Texel k is the top left, bottom left, top right then bottom right, then the pixel behind.
    // Each weight is at least 0: the top left's is the floor of 256 - fx - fy + fx * fy / 256,
    // which is (256 - fx) * (256 - fy) / 256. They sum to 256, so a channel's sum is at most
    // 255 * 256 and red's never carries into blue's half.
    const uint32_t w11 = (fx * fy) >> 8;
    uint32_t w[5] = { 256u - fx - fy + w11, fy - w11, fx - w11, w11, 0 };
    const sr_pixel_t texels[5] = { top[0], bottom[0], top[column_step], bottom[column_step], *dst };
    for (uint32_t k = 0; k < 4; ++k)
    {
        if (texels[k] == key)
        {
            w[4] += w[k];
            w[k] = 0;
        }
    }
    uint32_t rb_sum = 0;
    uint32_t g_sum = 0;
    for (uint32_t k = 0; k < 5; ++k)
    {
        const uint32_t c = (uint32_t)texels[k];
        rb_sum += ((((c & sr_pixel_mask_r) >> sr_pixel_shift_r) << 16) | ((c & sr_pixel_mask_b) >> sr_pixel_shift_b)) * w[k];
        g_sum += ((c & sr_pixel_mask_g) >> sr_pixel_shift_g) * w[k];
    }
    const uint32_t R = ((rb_sum >> 16) + offset) >> 8;
    const uint32_t G = (g_sum + offset) >> 8;
    const uint32_t B = ((rb_sum & 0xffffu) + offset) >> 8;
    *dst = (sr_pixel_t)((R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b));
}

// A column of the two texels sr_interpolate_scanline_UV_pixmap_bilinear blends between, its
// texels blended down by fy: red and blue in one word, red in the top half, and green alone,
// each with 8 bits of fraction. keys says which texels are the chroma key, bit 0 the top one and
// bit 1 the bottom: none unless keyed, a constant.
static SR_ALWAYS_INLINE void sr_bilinear_column(uint32_t* blend_rb, uint32_t* blend_g, uint32_t* keys, sr_pixel_t top, sr_pixel_t bottom, sr_pixel_t key, uint32_t fy, const bool keyed)
{
    const uint32_t c0 = (uint32_t)top;
    const uint32_t c1 = (uint32_t)bottom;
    const uint32_t rb0 = (((c0 & sr_pixel_mask_r) >> sr_pixel_shift_r) << 16) | ((c0 & sr_pixel_mask_b) >> sr_pixel_shift_b);
    const uint32_t rb1 = (((c1 & sr_pixel_mask_r) >> sr_pixel_shift_r) << 16) | ((c1 & sr_pixel_mask_b) >> sr_pixel_shift_b);
    const uint32_t g0 = (c0 & sr_pixel_mask_g) >> sr_pixel_shift_g;
    const uint32_t g1 = (c1 & sr_pixel_mask_g) >> sr_pixel_shift_g;
    *keys = keyed ? (top == key ? 1u : 0u) | (bottom == key ? 2u : 0u) : 0u;
    *blend_rb = rb0 * (256u - fy) + rb1 * fy;
    *blend_g = g0 * (256u - fy) + g1 * fy;
}
#else
// A pixel of sr_interpolate_scanline_UV_pixmap_bilinear on 565, from its pair of columns. top_left
// and top_right are the top texels, spread (sr_coverage_spread); down_left and down_right the
// bottom ones less the top ones, spread. The four texels' weights, w00 = 32 - fx - fy + w11,
// w01 = fy - w11, w10 = fx - w11 and w11 = fx * fy >> 5, sum to 32 and each is at least 0 (w00
// is the floor of (32 - fx) * (32 - fy) / 32), so a channel's weighted sum is at most its top
// value times 32, and an offset under 32 takes it at most to 1023 in red and blue and 2047 in
// green: the spread layout's room. A keyed texel counts as 0 and the pixel behind takes its
// weight, in the offset, which keeps the sum in that room. Gathered by texel, the sum is top_left * 32 + down_left * fy + fx * across +
// w11 * twist, where across is top_right - top_left and twist is down_right - down_left: those
// differences borrow, but the arithmetic is exact modulo 2^32 and each channel's total fits its
// own bits, so the borrows cancel. A pixel's part, from fx on, is written out where it is used:
// base is the pair's part, top_left * 32 + down_left * fy.
#define SR_BILINEAR_PIXEL_565(base, across, twist, fx, fy, offset) \
    sr_bilinear_fold_565((base) + (fx) * (across) + (((fx) * (fy)) >> SR_BILINEAR_BITS) * (twist) + (offset))

// A blend of SR_BILINEAR_PIXEL_565, its fraction dropped, folded back into a 565 pixel in
// memory's byte order.
static SR_ALWAYS_INLINE sr_pixel_t sr_bilinear_fold_565(uint32_t sum)
{
    return (sr_pixel_t)sr_spread_fold((sum >> SR_BILINEAR_BITS) & SR_COVERAGE_MASK);
}

// Whether either of two texels is the chroma key, in one test: each texel's xor with the key is
// under 2^16, so their product never wraps and is 0 only when one of them is.
static SR_ALWAYS_INLINE bool sr_bilinear_either_key(sr_pixel_t top, sr_pixel_t bottom, uint32_t key)
{
    return (((uint32_t)top ^ key) * ((uint32_t)bottom ^ key)) == 0;
}

// Draws the pixels of a 565 scanline from dst while U's pair of columns is inside the scissor
// and its texels are none or all of them the chroma key, up to dst_end; returns where it
// stopped, with s->u U there. A pair of the key alone is skipped here, so only the image's
// outline leaves the run: the key-only pairs around a keyed image were most of its pairs. Out of
// line and calling nothing, so it has all the registers to itself: each new pair only spreads its
// right column, the left one being the last pair's right one when U moves on a column. keyed, a
// constant, says whether there is a key to test. alpha, a constant, says the rows are an alpha
// pixmap's texels instead, whose pairs run while their four alphas are all 255 or all 0: blended
// as sr_interpolate_scanline_UV_pixmap_alpha_bilinear blends them, the first draw their colour's
// blend with alpha 255, which replaces the pixel, and the second draw nothing.
static SR_ALWAYS_INLINE sr_pixel_t* sr_bilinear_run_565_body(sr_bilinear_scanline_t* s, sr_pixel_t* dst, sr_pixel_t* const dst_end, const bool keyed, const bool alpha)
{
    assert(!(keyed && alpha));
    // Columns count from the scissor's first, so one unsigned compare tests U's pair against both
    // ends and the first column's offset takes no register. U, a texel's offset a step at most
    // past the image, never comes near enough to the range's ends to wrap. The rows are typed
    // as both kinds of texel, the kind not drawn unused.
    const int32_t column_first = s->column_first;
    const sr_pixel_t* const p0 = (const sr_pixel_t*)s->p0 + column_first;
    const sr_pixel_t* const p1 = (const sr_pixel_t*)s->p1 + column_first;
    const sr_alpha_texel_t* const t0 = (const sr_alpha_texel_t*)s->p0 + column_first;
    const sr_alpha_texel_t* const t1 = (const sr_alpha_texel_t*)s->p1 + column_first;
    const uint32_t fy = s->fy;
    const uint32_t key = s->key;
    const sr_fixed_t u_step = s->u_step;
    // Pairs from the first column up to the one before the last, which pairs with itself.
    const uint32_t pair_count = (uint32_t)(s->column_last - column_first);
    const uint32_t* const dither = s->dither;
    sr_fixed_t u = s->u - SR_INT32_TO_FIXED(column_first);

    // The right column of the last pair, which the next pair's left column is if it is next.
    int32_t right_column = INT32_MIN;
    uint32_t right_top = 0;
    uint32_t right_down = 0;
    while (dst != dst_end)
    {
        const int32_t column = SR_FIXED_TO_INT32(u);
        if ((uint32_t)column >= pair_count) { break; }
        uint32_t top_left;
        uint32_t down_left;
        if (column == right_column)
        {
            top_left = right_top;
            down_left = right_down;
        }
        else if (alpha)
        {
            const sr_alpha_texel_t top = t0[column];
            const sr_alpha_texel_t bottom = t1[column];
            // Even odds, rather than GCC's own estimate, make GCC lay the exit block between
            // this test and the right column's, where both reach it with a branch. Its own
            // estimate lays it past the pixel loop, out of a branch's reach on the ESP32, and
            // each pair's tests take a jump around a jump.
            if (SR_EVEN_ODDS(((top & bottom) >> SR_ALPHA_TEXEL_SHIFT) != 0xffu))
            {
                // A pair of alpha 0 alone draws nothing, and so do the pairs after it while U
                // moves on a column and the new right column has alpha 0, the left being the
                // last pair's right. Its right column is not kept: a pair is only drawn from an
                // opaque left column.
                if (((top | bottom | t0[column + 1] | t1[column + 1]) >> SR_ALPHA_TEXEL_SHIFT) != 0) { break; }
                // One loop testing U's column first, so that a pixel takes one branch whether
                // U moves on a column or not.
                right_column = INT32_MIN;
                int32_t empty_column = column;
                for (;;)
                {
                    ++dst;
                    u += u_step;
                    const int32_t next = SR_FIXED_TO_INT32(u);
                    if (next == empty_column)
                    {
                        if (dst == dst_end) { break; }
                        continue;
                    }
                    if (dst == dst_end || next != empty_column + 1 || (uint32_t)next >= pair_count) { break; }
                    if (((t0[next + 1] | t1[next + 1]) >> SR_ALPHA_TEXEL_SHIFT) != 0) { break; }
                    empty_column = next;
                }
                continue;
            }
            top_left = sr_coverage_spread((sr_pixel_t)top);
            down_left = sr_coverage_spread((sr_pixel_t)bottom) - top_left;
        }
        else
        {
            const sr_pixel_t top = p0[column];
            const sr_pixel_t bottom = p1[column];
            if (keyed && sr_bilinear_either_key(top, bottom, key))
            {
                // A pair of the key alone draws nothing. Its right column is not kept: a pair
                // is only drawn from a left column with no key.
                if (top != key || bottom != key || p0[column + 1] != key || p1[column + 1] != key) { break; }
                right_column = INT32_MIN;
                do
                {
                    ++dst;
                    u += u_step;
                } while (dst != dst_end && SR_FIXED_TO_INT32(u) == column);
                continue;
            }
            top_left = sr_coverage_spread(top);
            down_left = sr_coverage_spread(bottom) - top_left;
        }
        if (alpha)
        {
            const sr_alpha_texel_t top = t0[column + 1];
            const sr_alpha_texel_t bottom = t1[column + 1];
            if (((top & bottom) >> SR_ALPHA_TEXEL_SHIFT) != 0xffu) { break; }
            right_top = sr_coverage_spread((sr_pixel_t)top);
            right_down = sr_coverage_spread((sr_pixel_t)bottom) - right_top;
        }
        else
        {
            const sr_pixel_t top = p0[column + 1];
            const sr_pixel_t bottom = p1[column + 1];
            if (keyed && sr_bilinear_either_key(top, bottom, key)) { break; }
            right_top = sr_coverage_spread(top);
            right_down = sr_coverage_spread(bottom) - right_top;
        }
        right_column = column + 1;

        const uint32_t across = right_top - top_left;
        const uint32_t twist = right_down - down_left;
        const uint32_t base = top_left * SR_COVERAGE_FULL + down_left * fy;
        if (alpha)
        {
            // The same loop with U's column tested first: the row's end, tested last, is the
            // branch back, the one taken each pixel, with the exit past it. The other runs keep
            // their order, which their code was timed in.
            do
            {
                const uint32_t fx = ((uint32_t)u >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & ((1u << SR_BILINEAR_BITS) - 1u);
                *dst = SR_BILINEAR_PIXEL_565(base, across, twist, fx, fy, dither[((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u]);
                ++dst;
                u += u_step;
            } while (SR_FIXED_TO_INT32(u) == column && dst != dst_end);
        }
        else
        {
            do
            {
                const uint32_t fx = ((uint32_t)u >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & ((1u << SR_BILINEAR_BITS) - 1u);
                *dst = SR_BILINEAR_PIXEL_565(base, across, twist, fx, fy, dither[((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u]);
                ++dst;
                u += u_step;
            } while (dst != dst_end && SR_FIXED_TO_INT32(u) == column);
        }
    }
    s->u = u + SR_INT32_TO_FIXED(column_first);
    return dst;
}

static SR_NOINLINE sr_pixel_t* sr_bilinear_run_565_keyed(sr_bilinear_scanline_t* s, sr_pixel_t* dst, sr_pixel_t* const dst_end)
{
    return sr_bilinear_run_565_body(s, dst, dst_end, true, false);
}

static SR_NOINLINE sr_pixel_t* sr_bilinear_run_565(sr_bilinear_scanline_t* s, sr_pixel_t* dst, sr_pixel_t* const dst_end)
{
    return sr_bilinear_run_565_body(s, dst, dst_end, false, false);
}

static SR_NOINLINE sr_pixel_t* sr_bilinear_run_565_alpha(sr_bilinear_scanline_t* s, sr_pixel_t* dst, sr_pixel_t* const dst_end)
{
    return sr_bilinear_run_565_body(s, dst, dst_end, false, true);
}
#endif

// sr_bilinear_scanline_t's dither offsets for each screen row mod 4, as a row whose first pixel's
// address in pixels is a multiple of 4 takes them, or for row 0 alone without dithering.
static void sr_bilinear_dither_build(uint32_t dither[4][4])
{
    const uint32_t row_count = SR_DITHERING ? 4u : 1u;
    for (uint32_t y = 0; y < row_count; ++y)
    {
        for (uint32_t k = 0; k < 4; ++k)
        {
            dither[y][k] = 0;
        }
        for (uint32_t k = 0; k < 4; ++k)
        {
            const uint32_t offset = SR_DITHERING ? (uint32_t)(sr_dither_offsets[y][k] >> (SR_FIXED_SHIFT + 8 - sr_pixel_size_r - SR_BILINEAR_BITS)) : 1u << (SR_BILINEAR_BITS - 1);
            assert(offset <= (1u << SR_BILINEAR_BITS) - 1u);
#if defined(SR_PIXEL_XRGB8888)
            for (uint32_t phase = 0; phase < 4; ++phase)
            {
                const uint32_t shift = (SR_FIXED_SHIFT + 8u * ((k - phase) & 3u)) & 31u;
                dither[y][phase] |= (offset << shift) | (offset >> ((32u - shift) & 31u));
            }
#else
            // At each channel's lowest bit.
            dither[y][k] = offset * (SR_COVERAGE_MASK & ~(SR_COVERAGE_MASK << 1));
#endif
        }
    }
}

// A pixmap's scanline for SR_DRAW_BILINEAR: each pixel blends the four texels around its
// sample point, weighted by how near each is in weights of SR_BILINEAR_BITS that sum to a whole.
// U and V arrive at destination pixel centres in texels, whose own centres are half a texel in,
// so the half comes off before they split into a texel and a fraction. Clamped to the image's
// scissor, the edge texels hold out past it and a sprite sheet's frame never reads its
// neighbours. A channel's blend keeps its fraction, which the dither offset (a fraction of a
// step) is added to before it is dropped: the blend of four 565 texels makes ramps that would
// band when truncated. A blend is at most the top value of its channel times a whole and an
// offset under a whole, so neither needs clamping.
//
// V is the same along a scanline, so each column is blended down once, when U reaches it, and
// a pixel blends a pair of columns across by U's fraction, in a loop that runs while U stays in
// the pair: magnified, many pixels share a pair, and moving on a column takes the right one as
// the next pair's left. A texel equal to the chroma key weighs nothing, and the pixel already
// drawn there takes its weight, so a keyed image's edge blends onto what is behind it. A pair
// of the key alone draws nothing. On XRGB8888 a pair with some of the key is blended a pixel at
// a time (sr_bilinear_keyed_pixel). On 565 the pairs inside the scissor with none or all of
// the key are drawn by sr_bilinear_run_565, and the rest here. keyed, a constant, says whether
// there is a key, or the pixmap is opaque and none of this applies.
static SR_ALWAYS_INLINE void sr_interpolate_scanline_UV_pixmap_bilinear_body(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data, const bool keyed)
{
    assert(backbuffer != NULL);

    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(width > 0);

    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);

    sr_pixel_t* const row = (sr_pixel_t*)sr_backbuffer_row(backbuffer, y);
    sr_pixel_t* dst = row + x;
    sr_pixel_t* const dst_end = dst + width;

    const sr_image_interpolation_info_t* info = (const sr_image_interpolation_info_t*)data.ptr;
    const sr_backbuffer_t* pixmap = info->image;
    const uint32_t fraction_mask = (1u << SR_BILINEAR_BITS) - 1u;

    sr_bilinear_scanline_t s;
    // A copy: as far as the compiler knows, a pixel written could change info->color.
    s.key = keyed ? info->color : 0;

    // The scissor is never negative, so neither is v.
    const sr_fixed_t v_min = SR_INT32_TO_FIXED(info->src_y0);
    const sr_fixed_t v_max = SR_INT32_TO_FIXED(info->src_y1);
    sr_fixed_t v = a[1] - SR_FIXED_HALF;
    if (v < v_min) { v = v_min; } else if (v > v_max) { v = v_max; }
    const int32_t row0 = SR_FIXED_TO_INT32(v);
    const int32_t row1 = row0 < info->src_y1 ? row0 + 1 : row0;
    s.p0 = pixmap->buffer + (int32_t)pixmap->pitch * row0;
    s.p1 = pixmap->buffer + (int32_t)pixmap->pitch * row1;
    s.fy = (uint32_t)(v >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & fraction_mask;
    s.u = a[0] - SR_FIXED_HALF;
    s.u_step = a_step[0];
    s.column_first = info->src_x0;
    s.column_last = info->src_x1;

    // The row's offsets, turned to its first pixel's address. Without dithering all four are the
    // same, so they need no turning.
    const uint32_t* const dither = info->bilinear_dither[SR_DITHERING ? y & 3 : 0];
    const uint32_t row_phase = SR_DITHERING ? (uint32_t)((uintptr_t)row / sizeof(sr_pixel_t)) : 0u;
    for (uint32_t k = 0; k < 4; ++k)
    {
        s.dither[(k + row_phase) & 3u] = dither[k];
    }

    const sr_fixed_t u_min = SR_INT32_TO_FIXED(s.column_first);
    const sr_fixed_t u_max = SR_INT32_TO_FIXED(s.column_last);

#if defined(SR_PIXEL_XRGB8888)
    const sr_pixel_t* const p0 = (const sr_pixel_t*)s.p0;
    const sr_pixel_t* const p1 = (const sr_pixel_t*)s.p1;
    const uint32_t fy = s.fy;
    const sr_pixel_t key = s.key;
    const int32_t column_last = s.column_last;
    sr_fixed_t u = s.u;
    const sr_fixed_t u_step = s.u_step;
    // U clamped to the scissor: the texel it is in is the pair's left column.
    sr_fixed_t uc = u < u_min ? u_min : u;
    uc = uc > u_max ? u_max : uc;

    // The pair U is in, by its left column, and both its columns (sr_bilinear_column).
    int32_t pair = INT32_MIN;
    uint32_t left_rb = 0;
    uint32_t left_g = 0;
    uint32_t left_keys = 0;
    uint32_t right_rb = 0;
    uint32_t right_g = 0;
    uint32_t right_keys = 0;

    while (dst != dst_end)
    {
        const int32_t column0 = SR_FIXED_TO_INT32(uc);
        const int32_t column1 = column0 < column_last ? column0 + 1 : column0;

        if (column0 != pair)
        {
            if (column0 == pair + 1 && column1 != column0)
            {
                left_rb = right_rb;
                left_g = right_g;
                left_keys = right_keys;
            }
            else
            {
                sr_bilinear_column(&left_rb, &left_g, &left_keys, p0[column0], p1[column0], key, fy, keyed);
            }
            sr_bilinear_column(&right_rb, &right_g, &right_keys, p0[column1], p1[column1], key, fy, keyed);
            pair = column0;
        }
        const uint32_t keys = left_keys | (right_keys << 2);

        if (keys != 0)
        {
            if (keys != 0xfu)
            {
                const uint32_t fx = (uint32_t)(uc >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & fraction_mask;
                const uint32_t offset = (s.dither[((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u] >> SR_FIXED_SHIFT) & 0xffu;
                sr_bilinear_keyed_pixel(dst, p0 + column0, p1 + column0, column1 - column0, key, fx | (fy << 8) | (offset << 16));
            }
            ++dst;
            u += u_step;
            uc = u < u_min ? u_min : u;
            uc = uc > u_max ? u_max : uc;
            continue;
        }

        // Each channel is linear in U across the pair: left * SR_FIXED_1 + (right - left) * f,
        // where f is U's fraction, with SR_FIXED_SHIFT + 8 bits of fraction. A channel is at most
        // 255 * 256, and its difference across the pair as much either way, times f under
        // SR_FIXED_1: under 2^28. Written as base + d * U, with the pair's start taken off base,
        // the products wrap in 32 bits but their sum, f's term, does not.
        const uint32_t left_r = left_rb >> 16;
        const uint32_t left_b = left_rb & 0xffffu;
        const uint32_t d_r = (right_rb >> 16) - left_r;
        const uint32_t d_g = right_g - left_g;
        const uint32_t d_b = (right_rb & 0xffffu) - left_b;
        const uint32_t pair_u = (uint32_t)SR_INT32_TO_FIXED(column0);
        const uint32_t base_r = left_r * SR_FIXED_1 - d_r * pair_u;
        const uint32_t base_g = left_g * SR_FIXED_1 - d_g * pair_u;
        const uint32_t base_b = left_b * SR_FIXED_1 - d_b * pair_u;

        // The pair's first pixel takes U clamped; the rest stay in the pair, where U is clamped
        // only past the last column, whose pair has no difference to weigh.
        // The offset goes in before the shift, at the sum's scale: the floor comes out the same.
        uint32_t us = (uint32_t)uc;
        uint32_t offsets = s.dither[((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u];
        for (;;)
        {
            const uint32_t offset = offsets & (0xffu << SR_FIXED_SHIFT);
            offsets = (offsets >> 8) | (offsets << 24);
            const uint32_t R = (base_r + d_r * us + offset) >> (SR_FIXED_SHIFT + 8);
            const uint32_t G = (base_g + d_g * us + offset) >> (SR_FIXED_SHIFT + 8);
            const uint32_t B = (base_b + d_b * us + offset) >> (SR_FIXED_SHIFT + 8);
            *dst++ = (sr_pixel_t)((R << sr_pixel_shift_r) | (G << sr_pixel_shift_g) | (B << sr_pixel_shift_b));
            u += u_step;
            if (dst == dst_end || SR_FIXED_TO_INT32(u) != column0) { break; }
            us = (uint32_t)u;
        }
        uc = u < u_min ? u_min : u;
        uc = uc > u_max ? u_max : uc;
    }
#else
    // What sr_bilinear_run_565 leaves, a pair at a time: pairs with U clamped or with some, not
    // all, of the key, until a pair it can draw.
    sr_fixed_t u = s.u;
    while (dst != dst_end)
    {
        s.u = u;
        dst = keyed ? sr_bilinear_run_565_keyed(&s, dst, dst_end) : sr_bilinear_run_565(&s, dst, dst_end);
        u = s.u;
        bool first = true;
        while (dst != dst_end)
        {
            sr_fixed_t uc = u < u_min ? u_min : u;
            uc = uc > u_max ? u_max : uc;
            const int32_t column0 = SR_FIXED_TO_INT32(uc);
            const int32_t column1 = column0 < s.column_last ? column0 + 1 : column0;
            const sr_pixel_t* const p0 = (const sr_pixel_t*)s.p0;
            const sr_pixel_t* const p1 = (const sr_pixel_t*)s.p1;
            const sr_pixel_t texels[4] = { p0[column0], p1[column0], p0[column1], p1[column1] };
            uint32_t keys = 0;
            for (uint32_t k = 0; k < 4; ++k)
            {
                keys |= keyed && texels[k] == s.key ? 1u << k : 0u;
            }
            if (!first && (keys == 0 || keys == 0xfu) && u == uc && column0 != column1) { break; }
            first = false;

            if (keys == 0xfu)
            {
                do
                {
                    ++dst;
                    u += s.u_step;
                    uc = u < u_min ? u_min : u;
                    uc = uc > u_max ? u_max : uc;
                } while (dst != dst_end && SR_FIXED_TO_INT32(uc) == column0);
                continue;
            }
            // A keyed texel counts as 0. The key's weight, 1 for each keyed texel blended the
            // same way, goes to the pixel behind.
            const uint32_t top_left = (keys & 1u) != 0 ? 0 : sr_coverage_spread(texels[0]);
            const uint32_t down_left = ((keys & 2u) != 0 ? 0 : sr_coverage_spread(texels[1])) - top_left;
            const uint32_t top_right = (keys & 4u) != 0 ? 0 : sr_coverage_spread(texels[2]);
            const uint32_t across = top_right - top_left;
            const uint32_t twist = ((keys & 8u) != 0 ? 0 : sr_coverage_spread(texels[3])) - top_right - down_left;
            const uint32_t base = top_left * SR_COVERAGE_FULL + down_left * s.fy;
            const int32_t key_top_left = (int32_t)(keys & 1u);
            const int32_t key_down_left = (int32_t)((keys >> 1) & 1u) - key_top_left;
            const int32_t key_across = (int32_t)((keys >> 2) & 1u) - key_top_left;
            const int32_t key_twist = (int32_t)(keys >> 3) - (int32_t)((keys >> 2) & 1u) - key_down_left;
            const int32_t key_base = key_top_left * SR_COVERAGE_FULL + key_down_left * (int32_t)s.fy;
            do
            {
                const uint32_t fx = (uint32_t)(uc >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & fraction_mask;
                const int32_t w11 = (int32_t)((fx * s.fy) >> SR_BILINEAR_BITS);
                const uint32_t key_weight = (uint32_t)(key_base + (int32_t)fx * key_across + w11 * key_twist);
                assert(key_weight <= SR_COVERAGE_FULL);
                uint32_t offset = s.dither[((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u];
                if (key_weight != 0)
                {
                    offset += sr_coverage_spread(*dst) * key_weight;
                }
                *dst = SR_BILINEAR_PIXEL_565(base, across, twist, fx, s.fy, offset);
                ++dst;
                u += s.u_step;
                uc = u < u_min ? u_min : u;
                uc = uc > u_max ? u_max : uc;
            } while (dst != dst_end && SR_FIXED_TO_INT32(uc) == column0);
        }
    }
#undef SR_BILINEAR_PIXEL_565
#endif
}

static void sr_interpolate_scanline_UV_pixmap_bilinear_keyed(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    sr_interpolate_scanline_UV_pixmap_bilinear_body(backbuffer, x, y, width, n, a, a_step, data, true);
}

static void sr_interpolate_scanline_UV_pixmap_bilinear(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    sr_interpolate_scanline_UV_pixmap_bilinear_body(backbuffer, x, y, width, n, a, a_step, data, false);
}

static inline void sr_blit_line_noclip(sr_pixel_t* dst, int32_t dst_w, sr_pixel_t* src, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);
    assert(dst_w > 0);

    sr_pixel_t src_pixel;
    // Four pixels a pass, then the rest. Unrolled this way GCC can still make it a zero-overhead
    // loop, which a Duff's device never gets.
    for (int32_t i = 0; i < dst_w >> 2; ++i)
    {
        src_pixel = *src++; if (color != src_pixel) { *dst = src_pixel; } ++dst;
        src_pixel = *src++; if (color != src_pixel) { *dst = src_pixel; } ++dst;
        src_pixel = *src++; if (color != src_pixel) { *dst = src_pixel; } ++dst;
        src_pixel = *src++; if (color != src_pixel) { *dst = src_pixel; } ++dst;
    }
    for (int32_t i = 0; i < (dst_w & 3); ++i)
    {
        src_pixel = *src++; if (color != src_pixel) { *dst = src_pixel; } ++dst;
    }
}

static void sr_blit_pixmap_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0);
    buffer += sizeof(sr_pixel_t) * x0;

    int32_t src_pitch = image->pitch;
    uint8_t* src = image->buffer;

    src += src_pitch * src_y0;
    src += sizeof(sr_pixel_t) * src_x0;

    int32_t dx = x1 - x0 + 1;
    for (int32_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        sr_blit_line_noclip((sr_pixel_t*)buffer, dx, (sr_pixel_t*)src, color);
    }
}

static void sr_blit_pixmap_keyed(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &src_x0, &src_y0, &src_x1, &src_y1);
    }

    sr_blit_pixmap_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, color);
}

// As sr_blit_pixmap_keyed, for an opaque pixmap: each row copied whole, as there is no key to
// test, with memcpy, as the image never shares pixels with the backbuffer (sr_draw_image()).
// color is unused; it takes the same arguments so that the text blitter can call either.

static void sr_blit_pixmap(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    SR_UNUSED(color);
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &src_x0, &src_y0, &src_x1, &src_y1);
    }
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    const int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0) + sizeof(sr_pixel_t) * (size_t)x0;
    const int32_t src_pitch = image->pitch;
    const uint8_t* src = image->buffer + (size_t)src_pitch * (size_t)src_y0 + sizeof(sr_pixel_t) * (size_t)src_x0;
    const size_t row_bytes = sizeof(sr_pixel_t) * (size_t)(x1 - x0 + 1);
    for (int32_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        memcpy(buffer, src, row_bytes);
    }
}

// Draws the set bits of up to a byte of a bitmap: pixel i is set if bit i of bits is.
// Only the pixels up to the last set bit are visited.
static inline void sr_bit_blit_bits_lsb(sr_pixel_t* dst, uint32_t bits, sr_pixel_t color)
{
    for (; bits != 0; bits >>= 1, ++dst)
    {
        if (bits & 1) { *dst = color; }
    }
}

// A source byte at a time: the first from src_bit up, the rest whole, the last cut short.
// A plain loop rather than one per pixel that reloads the next byte as it goes: GCC at
// -O2 turned that one (unrolled) into a tangle of jumps with the mask kept on the stack.
static inline void sr_bit_blit_line_lsb_noclip(sr_pixel_t* dst, int32_t dst_w, const uint8_t* src, uint32_t src_bit, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);
    assert(dst_w > 0);
    assert(src_bit < 8);

    uint32_t bits = (uint32_t)*src >> src_bit;
    int32_t count = 8 - (int32_t)src_bit;
    while (count < dst_w)
    {
        sr_bit_blit_bits_lsb(dst, bits, color);
        dst += count;
        dst_w -= count;
        bits = *++src;
        count = 8;
    }
    sr_bit_blit_bits_lsb(dst, bits & ((1u << dst_w) - 1), color);
}

static void sr_blit_bitmap_lsb_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0);
    buffer += sizeof(sr_pixel_t) * x0;

    int32_t src_pitch = image->pitch;
    uint8_t* src = image->buffer;
    src += src_pitch * src_y0;
    src += src_x0 >> 3;

    uint32_t src_bit = src_x0 & 0x7;

    int32_t dx = x1 - x0 + 1;
    for (int32_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        sr_bit_blit_line_lsb_noclip((sr_pixel_t*)buffer, dx, src, src_bit, color);
    }
}

static void sr_blit_bitmap_lsb(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &src_x0, &src_y0, &src_x1, &src_y1);
    }

    sr_blit_bitmap_lsb_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, color);
}

// Draws the set bits of up to a byte of a bitmap: pixel i is set if bit 7 - i of bits is
// (bits < 256). Only the pixels up to the last set bit are visited.
static inline void sr_bit_blit_bits_msb(sr_pixel_t* dst, uint32_t bits, sr_pixel_t color)
{
    for (; bits != 0; bits = (bits << 1) & 0xff, ++dst)
    {
        if (bits & 0x80) { *dst = color; }
    }
}

// As sr_bit_blit_line_lsb_noclip, with the first pixel in each byte's top bit.
static inline void sr_bit_blit_line_msb_noclip(sr_pixel_t* dst, int32_t dst_w, const uint8_t* src, uint32_t src_bit, sr_pixel_t color)
{
    assert(dst != NULL);
    assert(src != NULL);
    assert(dst_w > 0);
    assert(src_bit < 8);

    uint32_t bits = ((uint32_t)*src << src_bit) & 0xff;
    int32_t count = 8 - (int32_t)src_bit;
    while (count < dst_w)
    {
        sr_bit_blit_bits_msb(dst, bits, color);
        dst += count;
        dst_w -= count;
        bits = *++src;
        count = 8;
    }
    sr_bit_blit_bits_msb(dst, bits & ((0xffu << (8 - dst_w)) & 0xff), color);
}

static void sr_blit_bitmap_msb_noclip(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    assert(backbuffer != NULL);

    assert((checked & SR_CLIP_CHECKED_ALL) == SR_CLIP_CHECKED_ALL);
    assert(x0 >= backbuffer->scissor_x0 && x1 <= backbuffer->scissor_x1);
    assert(y0 >= backbuffer->scissor_y0 && y1 <= backbuffer->scissor_y1);

    int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, y0);
    buffer += sizeof(sr_pixel_t) * x0;

    int32_t src_pitch = image->pitch;
    uint8_t* src = image->buffer;
    // MSB bitmaps are packed (no row padding), so pitch and offsets are in bits.
    uint32_t src_offset = (uint32_t)src_pitch * (uint32_t)src_y0;
    src_offset += (uint32_t)src_x0;

    int32_t dx = x1 - x0 + 1;
    for (int32_t dst_y = y0; dst_y <= y1; ++dst_y, buffer += pitch, src_offset += (uint32_t)src_pitch)
    {
        sr_bit_blit_line_msb_noclip((sr_pixel_t*)buffer, dx, src + (src_offset >> 3), src_offset & 0x7, color);
    }
}

static void sr_blit_bitmap_msb(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color)
{
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect_rect(backbuffer, clip, &x0, &y0, &x1, &y1, &src_x0, &src_y0, &src_x1, &src_y1);
    }

    sr_blit_bitmap_msb_noclip(backbuffer, SR_CLIP_CHECKED_ALL, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, color);
}

// Blits a pixmap's rect 1:1 as sr_blit_pixmap_keyed or sr_blit_pixmap does, mirrored as flags
// say: each row read from its right end for SR_SPRITE_FLIP_X, the rows read from the bottom up
// for SR_SPRITE_FLIP_Y. color is a keyed pixmap's key.
static void sr_blit_pixmap_flipped(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, sr_pixel_t color, uint32_t flags)
{
    const bool keyed = (image->type & sr_backbuffer_type_keyed) != 0;
    int32_t clipped_x0 = x0;
    int32_t clipped_y0 = y0;
    int32_t clipped_x1 = x1;
    int32_t clipped_y1 = y1;
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect(backbuffer, (uint16_t)clip, &clipped_x0, &clipped_y0, &clipped_x1, &clipped_y1);
    }

    // The source pixel the clipped rect's top-left corner takes, and which way the source runs.
    const bool flip_x = (flags & SR_SPRITE_FLIP_X) != 0;
    const bool flip_y = (flags & SR_SPRITE_FLIP_Y) != 0;
    const int32_t src_x = flip_x ? src_x0 + (x1 - clipped_x0) : src_x0 + (clipped_x0 - x0);
    const int32_t src_y = flip_y ? src_y0 + (y1 - clipped_y0) : src_y0 + (clipped_y0 - y0);
    const int32_t src_pitch = flip_y ? -(int32_t)image->pitch : image->pitch;

    int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, clipped_y0);
    buffer += sizeof(sr_pixel_t) * clipped_x0;
    uint8_t* src = image->buffer + (int32_t)image->pitch * src_y + (int32_t)sizeof(sr_pixel_t) * src_x;

    const int32_t dx = clipped_x1 - clipped_x0 + 1;
    for (int32_t dst_y = clipped_y0; dst_y <= clipped_y1; ++dst_y, buffer += pitch, src += src_pitch)
    {
        sr_pixel_t* dst = (sr_pixel_t*)buffer;
        const sr_pixel_t* from = (const sr_pixel_t*)src;
        if (flip_x && keyed)
        {
            for (int32_t i = 0; i < dx; ++i)
            {
                const sr_pixel_t src_pixel = from[-i];
                if (color != src_pixel) { dst[i] = src_pixel; }
            }
        }
        else if (flip_x)
        {
            for (int32_t i = 0; i < dx; ++i) { dst[i] = from[-i]; }
        }
        else if (keyed)
        {
            sr_blit_line_noclip(dst, dx, (sr_pixel_t*)src, color);
        }
        else
        {
            memcpy(dst, from, sizeof(sr_pixel_t) * (size_t)dx);
        }
    }
}

// A row of an alpha pixmap's texels drawn over dst (sr_blend_alpha_store), from src to the
// right, or to the left for flip_x, a constant. offsets are the row's (sr_alpha_dither_offsets),
// from dst's first pixel.
static SR_ALWAYS_INLINE void sr_blit_alpha_line(sr_pixel_t* dst, int32_t dst_w, const sr_alpha_texel_t* src, const uint32_t offsets[4], const bool flip_x)
{
    assert(dst != NULL && src != NULL && dst_w > 0);
    const int32_t step = flip_x ? -1 : 1;
    const uint32_t o0 = offsets[0];
    const uint32_t o1 = offsets[1];
    const uint32_t o2 = offsets[2];
    const uint32_t o3 = offsets[3];
    for (int32_t i = 0; i < dst_w >> 2; ++i)
    {
        sr_blend_alpha_store(dst + 0, src[0], o0);
        sr_blend_alpha_store(dst + 1, src[step], o1);
        sr_blend_alpha_store(dst + 2, src[2 * step], o2);
        sr_blend_alpha_store(dst + 3, src[3 * step], o3);
        dst += 4;
        src += 4 * step;
    }
    for (int32_t i = 0; i < (dst_w & 3); ++i)
    {
        sr_blend_alpha_store(dst + i, src[i * step], offsets[i]);
    }
}

// The rows of sr_blit_pixmap_alpha, w by h texels from src drawn at x, y, which is at buffer. A
// function out of line for each direction: beside other loops, the ESP32's registers hold fewer of
// the pixel loop's offsets and masks, which takes up to 3% longer.
static SR_ALWAYS_INLINE void sr_blit_alpha_rows(uint8_t* buffer, int32_t pitch, const uint8_t* src, int32_t src_pitch, int32_t x, int32_t y, int32_t w, int32_t h, const bool flip_x)
{
    for (int32_t row = 0; row < h; ++row, buffer += pitch, src += src_pitch)
    {
        uint32_t offsets[4];
        sr_alpha_dither_offsets(x, y + row, offsets);
        sr_blit_alpha_line((sr_pixel_t*)buffer, w, (const sr_alpha_texel_t*)src, offsets, flip_x);
    }
}

static SR_NOINLINE void sr_blit_alpha_rows_right(uint8_t* buffer, int32_t pitch, const uint8_t* src, int32_t src_pitch, int32_t x, int32_t y, int32_t w, int32_t h)
{
    sr_blit_alpha_rows(buffer, pitch, src, src_pitch, x, y, w, h, false);
}

static SR_NOINLINE void sr_blit_alpha_rows_left(uint8_t* buffer, int32_t pitch, const uint8_t* src, int32_t src_pitch, int32_t x, int32_t y, int32_t w, int32_t h)
{
    sr_blit_alpha_rows(buffer, pitch, src, src_pitch, x, y, w, h, true);
}

// Blits an alpha pixmap's rect 1:1, blended, mirrored as flags say (SR_SPRITE_FLIP_X,
// SR_SPRITE_FLIP_Y), as sr_blit_pixmap_flipped does an opaque or keyed one.
static void sr_blit_pixmap_alpha(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, int32_t x1, int32_t y1, sr_backbuffer_t* image, int32_t src_x0, int32_t src_y0, uint32_t flags)
{
    assert((image->type & sr_backbuffer_type_alpha) != 0);
    int32_t clipped_x0 = x0;
    int32_t clipped_y0 = y0;
    int32_t clipped_x1 = x1;
    int32_t clipped_y1 = y1;
    uint32_t clip = sr_scissor_test_rect(backbuffer, &checked, x0, y0, x1, y1);
    if (clip == SR_CLIP_REJECTED) { return; }
    if (clip != SR_CLIP_CHECKED_NONE)
    {
        sr_scissor_clip_rect(backbuffer, (uint16_t)clip, &clipped_x0, &clipped_y0, &clipped_x1, &clipped_y1);
    }

    // The source texel the clipped rect's top-left corner takes, and which way the source runs.
    const bool flip_x = (flags & SR_SPRITE_FLIP_X) != 0;
    const bool flip_y = (flags & SR_SPRITE_FLIP_Y) != 0;
    const int32_t src_x = flip_x ? src_x0 + (x1 - clipped_x0) : src_x0 + (clipped_x0 - x0);
    const int32_t src_y = flip_y ? src_y0 + (y1 - clipped_y0) : src_y0 + (clipped_y0 - y0);
    const int32_t src_pitch = flip_y ? -(int32_t)image->pitch : image->pitch;

    const int32_t pitch = backbuffer->pitch;
    uint8_t* buffer = sr_backbuffer_row(backbuffer, clipped_y0) + sizeof(sr_pixel_t) * (size_t)clipped_x0;
    const uint8_t* src = image->buffer + (int32_t)image->pitch * src_y + (int32_t)sizeof(sr_alpha_texel_t) * src_x;

    const int32_t dx = clipped_x1 - clipped_x0 + 1;
    (flip_x ? &sr_blit_alpha_rows_left : &sr_blit_alpha_rows_right)(buffer, pitch, src, src_pitch, clipped_x0, clipped_y0, dx, clipped_y1 - clipped_y0 + 1);
}

// An alpha pixmap's scanline scaled to the nearest texel, blended (sr_blend_alpha_store).
static void sr_interpolate_scanline_UV_pixmap_alpha(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);
    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);
    assert(width > 0);
    SR_UNUSED(n);

    sr_pixel_t* dst = (sr_pixel_t*)(sr_backbuffer_row(backbuffer, y) + sizeof(sr_pixel_t) * (size_t)x);
    const sr_image_interpolation_info_t* info = (const sr_image_interpolation_info_t*)data.ptr;
    const sr_backbuffer_t* pixmap = info->image;

    // V doesn't change along the row: only U steps.
    sr_fixed_t sx;
    sr_fixed_t sx_step;
    const int32_t v = sr_image_scanline_clamp(info, width, a, a_step, &sx, &sx_step);
    const sr_alpha_texel_t* p = (const sr_alpha_texel_t*)(pixmap->buffer + (int32_t)pixmap->pitch * v);

    uint32_t offsets[4];
    sr_alpha_dither_offsets(x, y, offsets);
    const uint32_t o0 = offsets[0];
    const uint32_t o1 = offsets[1];
    const uint32_t o2 = offsets[2];
    const uint32_t o3 = offsets[3];
    for (int32_t i = 0; i < width >> 2; ++i)
    {
        sr_blend_alpha_store(dst + 0, p[SR_FIXED_TO_INT32(sx)], o0); sx += sx_step;
        sr_blend_alpha_store(dst + 1, p[SR_FIXED_TO_INT32(sx)], o1); sx += sx_step;
        sr_blend_alpha_store(dst + 2, p[SR_FIXED_TO_INT32(sx)], o2); sx += sx_step;
        sr_blend_alpha_store(dst + 3, p[SR_FIXED_TO_INT32(sx)], o3); sx += sx_step;
        dst += 4;
    }
    for (int32_t i = 0; i < (width & 3); ++i)
    {
        sr_blend_alpha_store(dst + i, p[SR_FIXED_TO_INT32(sx)], offsets[i]); sx += sx_step;
    }
}

// An alpha pixmap's scanline for SR_DRAW_BILINEAR. It samples as
// sr_interpolate_scanline_UV_pixmap_bilinear does, U and V clamped to the image's scissor, and
// weighs the four texels around each sample point by how near each is, in weights of
// SR_BILINEAR_BITS that sum to a whole: their premultiplied colours, as that function weighs an
// opaque pixmap's pixels, and their alphas. The colour's fraction is dropped with its dither
// offset, the alpha is rounded, and the texel they make blends over the pixel as a nearest texel
// does (sr_blend_alpha_store): a blend of alpha 0 draws nothing and one of 255 replaces the
// pixel. A pair of columns whose four texels have alpha 0 draws nothing.
//
// The colour's sum is gathered by texel, as SR_BILINEAR_PIXEL_565's comment explains: the pair's
// part, base, then fx * across + w11 * twist for the pixel. A channel's weighted sum is at most
// its top value times a whole, which fits the spread layout on 565 and 16 bits a channel on
// XRGB8888, red and blue side by side: the differences borrow, but the totals fit and the borrows
// cancel. The alpha, with room to spare, is blended down each column and then across with a
// whole's square for its weights, two terms rather than three, which keeps the pixel loop in
// registers on the ESP32. Its weights differ from the colour's by under a step of a whole, and a
// colour a little over its alpha saturates.
static void sr_interpolate_scanline_UV_pixmap_alpha_bilinear(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    assert(backbuffer != NULL);
    assert(x >= backbuffer->scissor_x0 && x + width <= backbuffer->scissor_x1 + 1);
    assert(y >= backbuffer->scissor_y0 && y <= backbuffer->scissor_y1);
    assert(n >= 2);
    assert(a != NULL);
    assert(a_step != NULL);
    assert(width > 0);
    SR_UNUSED(n);

    sr_pixel_t* const row = (sr_pixel_t*)sr_backbuffer_row(backbuffer, y);
    sr_pixel_t* dst = row + x;
    sr_pixel_t* const dst_end = dst + width;

    const sr_image_interpolation_info_t* info = (const sr_image_interpolation_info_t*)data.ptr;
    const sr_backbuffer_t* pixmap = info->image;
    const uint32_t whole = 1u << SR_BILINEAR_BITS;
    const uint32_t fraction_mask = whole - 1u;

    const sr_fixed_t v_min = SR_INT32_TO_FIXED(info->src_y0);
    const sr_fixed_t v_max = SR_INT32_TO_FIXED(info->src_y1);
    sr_fixed_t v = a[1] - SR_FIXED_HALF;
    if (v < v_min) { v = v_min; } else if (v > v_max) { v = v_max; }
    const int32_t row0 = SR_FIXED_TO_INT32(v);
    const int32_t row1 = row0 < info->src_y1 ? row0 + 1 : row0;
    const sr_alpha_texel_t* const p0 = (const sr_alpha_texel_t*)(pixmap->buffer + (int32_t)pixmap->pitch * row0);
    const sr_alpha_texel_t* const p1 = (const sr_alpha_texel_t*)(pixmap->buffer + (int32_t)pixmap->pitch * row1);
    const uint32_t fy = (uint32_t)(v >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & fraction_mask;
    const int32_t column_last = info->src_x1;
    const sr_fixed_t u_min = SR_INT32_TO_FIXED(info->src_x0);
    const sr_fixed_t u_max = SR_INT32_TO_FIXED(column_last);
    sr_fixed_t u = a[0] - SR_FIXED_HALF;
    const sr_fixed_t u_step = a_step[0];

    // The dither offsets by address in pixels mod 4: the colour's (sr_bilinear_scanline_t's
    // dither) in the first four, the alpha weight's (sr_alpha_dither_offsets, by column) in the
    // last four.
    const uint32_t* const row_dither = info->bilinear_dither[SR_DITHERING ? y & 3 : 0];
    const uint32_t row_phase = SR_DITHERING ? (uint32_t)((uintptr_t)row / sizeof(sr_pixel_t)) : 0u;
    uint32_t alpha_dither[4];
    sr_alpha_dither_offsets(0, y, alpha_dither);
    uint32_t dither[8];
    for (uint32_t k = 0; k < 4; ++k)
    {
#if defined(SR_PIXEL_XRGB8888)
        // Each word holds the four offsets a byte each, its own at bit SR_FIXED_SHIFT.
        const uint32_t offset = (row_dither[k] >> SR_FIXED_SHIFT) & 0xffu;
        dither[(k + row_phase) & 3u] = (offset << 16) | offset;
#else
        dither[(k + row_phase) & 3u] = row_dither[k];
#endif
        dither[4 + ((k + row_phase) & 3u)] = alpha_dither[k];
    }

#if !defined(SR_PIXEL_XRGB8888)
    // On 565, sr_bilinear_run_565_alpha draws the pairs inside the scissor whose four alphas are
    // all 255 or all 0, most of a sprite's, and the rest are drawn here, a pair at a time, until
    // a pair it can draw.
    sr_bilinear_scanline_t s;
    s.p0 = p0;
    s.p1 = p1;
    s.fy = fy;
    s.key = 0;
    s.u_step = u_step;
    s.column_first = info->src_x0;
    s.column_last = column_last;
    for (uint32_t k = 0; k < 4; ++k)
    {
        s.dither[k] = dither[k];
    }
    bool run = true;
#endif
    while (dst != dst_end)
    {
#if !defined(SR_PIXEL_XRGB8888)
        if (run)
        {
            s.u = u;
            dst = sr_bilinear_run_565_alpha(&s, dst, dst_end);
            u = s.u;
            if (dst == dst_end) { break; }
        }
#endif
        sr_fixed_t uc = u < u_min ? u_min : u;
        uc = uc > u_max ? u_max : uc;
        const int32_t column0 = SR_FIXED_TO_INT32(uc);
        const int32_t column1 = column0 < column_last ? column0 + 1 : column0;
        const sr_alpha_texel_t t00 = p0[column0];
        const sr_alpha_texel_t t01 = p1[column0];
        const sr_alpha_texel_t t10 = p0[column1];
        const sr_alpha_texel_t t11 = p1[column1];

#if !defined(SR_PIXEL_XRGB8888)
        // A pair the run can draw goes back to it, unless the run has just stopped at it. One
        // with U clamped goes back too, which the run hands straight back: rare enough not to
        // test for here.
        if (!run && (((t00 & t01 & t10 & t11) >> SR_ALPHA_TEXEL_SHIFT) == 0xffu || ((t00 | t01 | t10 | t11) >> SR_ALPHA_TEXEL_SHIFT) == 0))
        {
            run = true;
            continue;
        }
        run = false;
#endif

        // The pair's pixels run while U stays in its left column. U is clamped for the first:
        // below the first column none of the rest are in it, and past the last the pair is one
        // column, with no difference across for U's fraction to weigh.
        if (((t00 | t01 | t10 | t11) >> SR_ALPHA_TEXEL_SHIFT) == 0)
        {
            do
            {
                ++dst;
                u += u_step;
            } while (dst != dst_end && SR_FIXED_TO_INT32(u) == column0);
            continue;
        }

        // The alpha, blended down each column by fy, then across by fx: two terms, not three.
        const int32_t a_left = (int32_t)(SR_ALPHA_TEXEL_ALPHA(t00) * (whole - fy) + SR_ALPHA_TEXEL_ALPHA(t01) * fy);
        const int32_t a_across = (int32_t)(SR_ALPHA_TEXEL_ALPHA(t10) * (whole - fy) + SR_ALPHA_TEXEL_ALPHA(t11) * fy) - a_left;
        const int32_t a_base = a_left * (int32_t)whole + (int32_t)(whole * whole >> 1);
#if defined(SR_PIXEL_XRGB8888)
        // Red and blue in one word, red in the top half, and green alone.
        const uint32_t rb00 = ((t00 & sr_pixel_mask_r) >> sr_pixel_shift_r << 16) | ((t00 & sr_pixel_mask_b) >> sr_pixel_shift_b);
        const uint32_t rb01 = ((t01 & sr_pixel_mask_r) >> sr_pixel_shift_r << 16) | ((t01 & sr_pixel_mask_b) >> sr_pixel_shift_b);
        const uint32_t rb10 = ((t10 & sr_pixel_mask_r) >> sr_pixel_shift_r << 16) | ((t10 & sr_pixel_mask_b) >> sr_pixel_shift_b);
        const uint32_t rb11 = ((t11 & sr_pixel_mask_r) >> sr_pixel_shift_r << 16) | ((t11 & sr_pixel_mask_b) >> sr_pixel_shift_b);
        const uint32_t g00 = (t00 & sr_pixel_mask_g) >> sr_pixel_shift_g;
        const uint32_t g01 = (t01 & sr_pixel_mask_g) >> sr_pixel_shift_g;
        const uint32_t g10 = (t10 & sr_pixel_mask_g) >> sr_pixel_shift_g;
        const uint32_t g11 = (t11 & sr_pixel_mask_g) >> sr_pixel_shift_g;
        const uint32_t rb_down_left = rb01 - rb00;
        const uint32_t rb_across = rb10 - rb00;
        const uint32_t rb_twist = rb11 - rb10 - rb_down_left;
        const uint32_t rb_base = rb00 * whole + rb_down_left * fy;
        const uint32_t g_down_left = g01 - g00;
        const uint32_t g_across = g10 - g00;
        const uint32_t g_twist = g11 - g10 - g_down_left;
        const uint32_t g_base = g00 * whole + g_down_left * fy;
#else
        const uint32_t top_left = sr_coverage_spread(t00);
        const uint32_t down_left = sr_coverage_spread(t01) - top_left;
        const uint32_t top_right = sr_coverage_spread(t10);
        const uint32_t across = top_right - top_left;
        const uint32_t twist = sr_coverage_spread(t11) - top_right - down_left;
        const uint32_t base = top_left * whole + down_left * fy;
#endif
        uint32_t us = (uint32_t)uc;
        for (;;)
        {
            const uint32_t fx = (us >> (SR_FIXED_SHIFT - SR_BILINEAR_BITS)) & fraction_mask;
            const uint32_t w11 = (fx * fy) >> SR_BILINEAR_BITS;
            const uint32_t alpha = (uint32_t)(a_base + (int32_t)fx * a_across) >> (2 * SR_BILINEAR_BITS);
            assert(alpha <= 0xffu);
            if (alpha != 0)
            {
                const uint32_t phase = (uint32_t)((uintptr_t)dst / sizeof(sr_pixel_t)) & 3u;
#if defined(SR_PIXEL_XRGB8888)
                const uint32_t offset = dither[phase];
                const uint32_t rb = rb_base + fx * rb_across + w11 * rb_twist + offset;
                const uint32_t g = g_base + fx * g_across + w11 * g_twist + (offset & 0xffu);
                const uint32_t color = ((rb >> 24) << sr_pixel_shift_r) | (((g >> 8) & 0xffu) << sr_pixel_shift_g) | (((rb >> 8) & 0xffu) << sr_pixel_shift_b);
#else
                const uint32_t color = sr_bilinear_fold_565(base + fx * across + w11 * twist + dither[phase]);
#endif
                // Stored apart, not through sr_blend_alpha_store's one store: a pixel of alpha 255
                // is rare outside the opaque runs, and the shared store costs the blend an extui.
                if (SR_UNLIKELY(alpha == 0xffu)) { *dst = (sr_pixel_t)color; }
                else { *dst = sr_blend_alpha_texel((sr_alpha_texel_t)color | (sr_alpha_texel_t)alpha << SR_ALPHA_TEXEL_SHIFT, *dst, dither[4 + phase]); }
            }
            ++dst;
            u += u_step;
            if (dst == dst_end || SR_FIXED_TO_INT32(u) != column0) { break; }
            us = (uint32_t)u;
        }
    }
}

// Whether a pixmap's pixels and the backbuffer's (a band's rows, or all) overlap, for asserts.
static inline bool sr_image_shares_pixels(const sr_backbuffer_t* backbuffer, const sr_backbuffer_t* image)
{
    const uint32_t rows = backbuffer->band_row_count != 0 ? (uint32_t)backbuffer->band_row_count : (uint32_t)backbuffer->height;
    return (image->type & sr_backbuffer_type_pixmap) != 0
        && (uintptr_t)(image->buffer + (size_t)image->pitch * image->height) > (uintptr_t)backbuffer->buffer
        && (uintptr_t)(backbuffer->buffer + (size_t)backbuffer->pitch * rows) > (uintptr_t)image->buffer;
}

// Draws the part of the image from src_x0, src_y0 to src_x1, src_y1 (inclusive), which isn't empty,
// scaled, or a bitmap mirrored, as flags say (SR_SPRITE_FLIP_X, SR_SPRITE_FLIP_Y). The part fills the
// rect at x, y, or is a rect of the frame that does, unless frame is NULL.
static void sr_draw_image_scaled(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags, const sr_image_frame_t* frame)
{
    const bool pixmap = (image->type & sr_backbuffer_type_pixmap) != 0;
    const bool alpha = (image->type & sr_backbuffer_type_alpha) != 0;
    assert(!alpha || pixmap);
    assert(!sr_image_shares_pixels(backbuffer, image));

    // Of a frame, the sides that are inside the scissor are for its part too.
    if (sr_scissor_test_rect(backbuffer, &checked, x, y, x + w - 1, y + h - 1) == SR_CLIP_REJECTED) { return; }
    sr_image_placed_t placed;
    if (!sr_image_place(&placed, x, y, w, h, src_x0, src_y0, src_x1 - src_x0 + 1, src_y1 - src_y0 + 1, flags, frame)) { return; }

    const sr_fixed_t l0[] = { placed.x[0], placed.y[0], placed.u[0], placed.v[0] };
    const sr_fixed_t l1[] = { placed.x[0], placed.y[1], placed.u[0], placed.v[1] };
    const sr_fixed_t r0[] = { placed.x[1], placed.y[0], placed.u[1], placed.v[0] };
    const sr_fixed_t r1[] = { placed.x[1], placed.y[1], placed.u[1], placed.v[1] };

    sr_image_interpolation_info_t info = { .image = image, .src_x0 = src_x0, .src_y0 = src_y0, .src_x1 = src_x1, .src_y1 = src_y1 };
    if (pixmap && (checked & SR_DRAW_BILINEAR) != 0)
    {
        sr_bilinear_dither_build(info.bilinear_dither);
    }
    sr_interpolate_scanline_t interpolate_scanline;
    if (alpha)
    {
        interpolate_scanline = (checked & SR_DRAW_BILINEAR) != 0 ? &sr_interpolate_scanline_UV_pixmap_alpha_bilinear : &sr_interpolate_scanline_UV_pixmap_alpha;
    }
    else if (pixmap && (image->type & sr_backbuffer_type_keyed) != 0)
    {
        info.color = image->key;
        interpolate_scanline = (checked & SR_DRAW_BILINEAR) != 0 ? &sr_interpolate_scanline_UV_pixmap_bilinear_keyed : &sr_interpolate_scanline_UV_pixmap_keyed;
    }
    else if (pixmap)
    {
        interpolate_scanline = (checked & SR_DRAW_BILINEAR) != 0 ? &sr_interpolate_scanline_UV_pixmap_bilinear : &sr_interpolate_scanline_UV_pixmap;
    }
    else if ((image->type & sr_backbuffer_type_bitmap_msb) != 0)
    {
        info.color = color;
        assert((image->type & sr_backbuffer_type_bitmap) != 0);
        interpolate_scanline = &sr_interpolate_scanline_UV_bitmap_msb;
    }
    else
    {
        info.color = color;
        assert((image->type & sr_backbuffer_type_bitmap) != 0);
        interpolate_scanline = &sr_interpolate_scanline_UV_bitmap_lsb;
    }

    // U and V are planar (U follows x, V follows y), so the rect is one polygon:
    // one span per scanline instead of one per triangle.
    const sr_fixed_t* quad[4] = { l0, r0, r1, l1 };
    sr_interpolate_polygon(backbuffer, checked, 4, 4, quad, interpolate_scanline, (sr_handle_t){ .ptr = &info });
}

// Draws the part of the image from src_x0, src_y0 to src_x1, src_y1 (inclusive), which isn't empty,
// at its own size with its corner at x0, y0. A pixmap is mirrored as flags say (SR_SPRITE_FLIP_X,
// SR_SPRITE_FLIP_Y), which a bitmap can't be.
static void sr_draw_image_blit(sr_backbuffer_t* backbuffer, uint16_t checked, int32_t x0, int32_t y0, sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags)
{
    const int32_t x1 = x0 + src_x1 - src_x0;
    const int32_t y1 = y0 + src_y1 - src_y0;
    const bool pixmap = (image->type & sr_backbuffer_type_pixmap) != 0;
    assert(pixmap || flags == 0);
    assert(!sr_image_shares_pixels(backbuffer, image));
    if ((image->type & sr_backbuffer_type_alpha) != 0)
    {
        assert(pixmap);
        sr_blit_pixmap_alpha(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, flags);
    }
    else if (flags != 0)
    {
        sr_blit_pixmap_flipped(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, image->key, flags);
    }
    else if (pixmap && (image->type & sr_backbuffer_type_keyed) != 0)
    {
        sr_blit_pixmap_keyed(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, image->key);
    }
    else if (pixmap)
    {
        sr_blit_pixmap(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, 0);
    }
    else if ((image->type & sr_backbuffer_type_bitmap_msb) != 0)
    {
        assert((image->type & sr_backbuffer_type_bitmap) != 0);
        sr_blit_bitmap_msb(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, color);
    }
    else
    {
        assert((image->type & sr_backbuffer_type_bitmap) != 0);
        sr_blit_bitmap_lsb(backbuffer, checked, x0, y0, x1, y1, image, src_x0, src_y0, src_x1, src_y1, color);
    }
}

// Draws the part of the image from src_x0, src_y0 to src_x1, src_y1 (inclusive) into the rect at
// x, y, mirrored as flags say. The image's own scissor is not read. Inlined for the same reason as
// sr_record_image.
static SR_ALWAYS_INLINE void sr_draw_image_part(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, int16_t w, int16_t h, sr_backbuffer_t* image,
    int32_t src_x0, int32_t src_y0, int32_t src_x1, int32_t src_y1, sr_pixel_t color, uint32_t flags)
{
    const int32_t src_w = src_x1 - src_x0 + 1;
    const int32_t src_h = src_y1 - src_y0 + 1;
    if (w <= 0 || h <= 0 || src_w <= 0 || src_h <= 0) { return; }
    if (sr_image_is_scaled(image, w, h, src_w, src_h, flags))
    {
        sr_draw_image_scaled(backbuffer, checked, x, y, w, h, image, src_x0, src_y0, src_x1, src_y1, color, flags, NULL);
    }
    else
    {
        sr_draw_image_blit(backbuffer, checked, x, y, image, src_x0, src_y0, src_x1, src_y1, color, flags);
    }
}

void sr_draw_image(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, int16_t w, int16_t h, sr_backbuffer_t* image, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);

    sr_backbuffer_drawing(backbuffer);
    // An image drawn from is drawn into first, by whatever was deferred into it.
    if (image != NULL && sr_backbuffer_has_deferred(image)) { sr_backbuffer_run_deferred(image, sr_deferred_mode_draw); }
    if (sr_backbuffer_is_recording(backbuffer))
    {
        if (image != NULL)
        {
            sr_record_image(backbuffer, flags, x, y, w, h, image, image->scissor_x0, image->scissor_y0, image->scissor_x1, image->scissor_y1, color, 0);
        }
        return;
    }

    assert(image != NULL);
    if (backbuffer == image)
    {
        assert(backbuffer != image);
        return;
    }

    sr_draw_image_part(backbuffer, flags, x, y, w, h, image, image->scissor_x0, image->scissor_y0, image->scissor_x1, image->scissor_y1, color, 0);
}

// sr_draw_sprite_with_args for a sheet that has a table. Out of line, so that the values it keeps don't
// push those of a sheet without one onto the stack, which takes 3% of a 16 pixel sprite's time on the ESP32.
static SR_NOINLINE void sr_draw_sprite_from_table(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, const sr_sprite_sheet_t* sheet, const sr_draw_sprite_args_t* args)
{
    // The frame's rect: the part of the image drawn.
    const sr_sprite_frame_t* rect = sr_sprite_table_frame(sheet, args->frame);
    if (rect->w <= 0 || rect->h <= 0) { return; }
    sr_backbuffer_t* image = (sr_backbuffer_t*)sheet->image;
    const bool recording = sr_backbuffer_is_recording(backbuffer);
    if (!recording && backbuffer == image)
    {
        assert(backbuffer != image);
        return;
    }

    const int32_t rect_x1 = (int32_t)rect->x + rect->w - 1;
    const int32_t rect_y1 = (int32_t)rect->y + rect->h - 1;
    const uint32_t flip = args->flags & (SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y);
    const int16_t w = args->w != 0 ? args->w : sheet->w;
    const int16_t h = args->h != 0 ? args->h : sheet->h;
    if (w == sheet->w && h == sheet->h)
    {
        // At its own size the rect is an image of its own.
        x = (int16_t)(x + ((flip & SR_SPRITE_FLIP_X) != 0 ? w - rect->offset_x - rect->w : rect->offset_x));
        y = (int16_t)(y + ((flip & SR_SPRITE_FLIP_Y) != 0 ? h - rect->offset_y - rect->h : rect->offset_y));
        if (recording) { sr_record_image(backbuffer, flags, x, y, rect->w, rect->h, image, rect->x, rect->y, rect_x1, rect_y1, args->color, flip); }
        else { sr_draw_image_part(backbuffer, flags, x, y, rect->w, rect->h, image, rect->x, rect->y, rect_x1, rect_y1, args->color, flip); }
        return;
    }

    const sr_image_frame_t frame = { .offset_x = rect->offset_x, .offset_y = rect->offset_y, .w = sheet->w, .h = sheet->h };
    if (recording) { sr_record_image_frame(backbuffer, flags, x, y, w, h, image, rect->x, rect->y, rect_x1, rect_y1, args->color, flip, &frame); }
    else if (w > 0 && h > 0) { sr_draw_image_scaled(backbuffer, flags, x, y, w, h, image, rect->x, rect->y, rect_x1, rect_y1, args->color, flip, &frame); }
}

void sr_draw_sprite_with_args(sr_backbuffer_t* backbuffer, uint16_t flags, int16_t x, int16_t y, const sr_sprite_sheet_t* sheet, sr_draw_sprite_args_t args)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(sheet != NULL && sheet->image != NULL);

    sr_backbuffer_drawing(backbuffer);
    sr_backbuffer_t* image = (sr_backbuffer_t*)sheet->image;
    // An image drawn from is drawn into first, by whatever was deferred into it.
    if (sr_backbuffer_has_deferred(image)) { sr_backbuffer_run_deferred(image, sr_deferred_mode_draw); }

    if (sheet->frames != NULL)
    {
        sr_draw_sprite_from_table(backbuffer, flags, x, y, sheet, &args);
        return;
    }

    // The frame: the part of the image drawn.
    const sr_sprite_frame_t rect = sr_sprite_grid_frame(sheet, args.frame);
    const int32_t rect_x1 = (int32_t)rect.x + rect.w - 1;
    const int32_t rect_y1 = (int32_t)rect.y + rect.h - 1;
    const int16_t w = args.w != 0 ? args.w : rect.w;
    const int16_t h = args.h != 0 ? args.h : rect.h;
    const uint32_t flip = args.flags & (SR_SPRITE_FLIP_X | SR_SPRITE_FLIP_Y);

    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_image(backbuffer, flags, x, y, w, h, image, rect.x, rect.y, rect_x1, rect_y1, args.color, flip);
        return;
    }

    if (backbuffer == image)
    {
        assert(backbuffer != image);
        return;
    }

    sr_draw_image_part(backbuffer, flags, x, y, w, h, image, rect.x, rect.y, rect_x1, rect_y1, args.color, flip);
}

typedef void (*sr_blit_image_t)(sr_backbuffer_t*, uint16_t, int32_t, int32_t, int32_t, int32_t, sr_backbuffer_t*, int32_t, int32_t, int32_t, int32_t, sr_pixel_t);

// What a font's glyphs are drawn with.
typedef struct
{
    sr_blit_image_t blit;
    sr_backbuffer_t image;              // The font's image, its scissor set to each glyph in turn.
    sr_pixel_t color;
    const sr_font_t* font;
} sr_text_blitter_t;

static void sr_text_blitter_init(sr_text_blitter_t* blitter, const sr_font_t* font, sr_pixel_t color)
{
    assert(font != NULL);
    // All fonts must define the space character
    assert(font->first <= ' ' && ' ' <= font->last);

    // Clipping is decided per glyph by the clipped blits (which fall through to
    // their noclip versions when a glyph is fully inside): glyphs may draw outside
    // the layout box from sr_font_text_size (negative x_offset, or wider than
    // x_advance), so the layout box can't be used to skip clipping.
    assert(font->format >= 0 && font->format < 3);
    static const sr_blit_image_t blit_image[3] = {
        &sr_blit_pixmap_keyed,
        &sr_blit_bitmap_lsb,
        &sr_blit_bitmap_msb,
    };
    blitter->blit = blit_image[font->format];
    blitter->font = font;
    blitter->color = color;

    sr_backbuffer_t* image = &blitter->image;
    memset(image, 0, sizeof(*image));
    switch (font->format)
    {
        case sr_font_pixmap:
        {
            sr_backbuffer_t* font_image = (sr_backbuffer_t*)font->data;
            assert(font_image != NULL);
            assert((font_image->type & sr_backbuffer_type_pixmap) != 0 && (font_image->type & sr_backbuffer_type_alpha) == 0);
            image->buffer = font_image->buffer;
            image->width = font_image->width;
            image->height = font_image->height;
            image->pitch = font_image->pitch;
            image->type = font_image->type;
            blitter->color = font_image->key;
            if ((font_image->type & sr_backbuffer_type_keyed) == 0) { blitter->blit = &sr_blit_pixmap; }
            break;
        }
        case sr_font_bitmap:
        {
            sr_backbuffer_t* font_image = (sr_backbuffer_t*)font->data;
            assert(font_image != NULL);
            assert((font_image->type & sr_backbuffer_type_bitmap) != 0);
            image->buffer = font_image->buffer;
            image->width = font_image->width;
            image->height = font_image->height;
            image->pitch = font_image->pitch;
            image->type = font_image->type;
            break;
        }
        case sr_font_concat_bitmaps:
        {
            image->type = (sr_backbuffer_type_t)((uint32_t)sr_backbuffer_type_bitmap | (uint32_t)sr_backbuffer_type_bitmap_msb | (uint32_t)sr_backbuffer_type_external);
            break;
        }
    }
}

// Draws a glyph with the cursor at x, y (y on the baseline).
static inline void sr_text_draw_glyph(sr_backbuffer_t* backbuffer, uint16_t checked, sr_text_blitter_t* blitter, const sr_glyph_t* glyph, int32_t x, int32_t y)
{
    if (glyph->width == 0 || glyph->height == 0) { return; }

    int32_t x1 = glyph->width - 1;
    int32_t y1 = glyph->height - 1;

    sr_backbuffer_t* image = &blitter->image;
    if (blitter->font->format == sr_font_concat_bitmaps)
    {
        uint8_t* font_data = (uint8_t*)blitter->font->data;
        assert(glyph->y == 0);
        font_data += glyph->x;
        image->buffer = font_data;
        image->pitch = glyph->width;
        image->width = glyph->width;
        image->height = glyph->height;
        // Keep x0/y0 as zero
        image->scissor_x1 = x1;
        image->scissor_y1 = y1;
    }
    else
    {
        image->scissor_x0 = glyph->x;
        image->scissor_y0 = glyph->y;
        image->scissor_x1 = image->scissor_x0 + x1;
        image->scissor_y1 = image->scissor_y0 + y1;
    }

    int32_t x0 = x + glyph->x_offset;
    int32_t y0 = y + glyph->y_offset;
    x1 += x0;
    y1 += y0;

    blitter->blit(backbuffer, checked, x0, y0, x1, y1, image, image->scissor_x0, image->scissor_y0, image->scissor_x1, image->scissor_y1, blitter->color);
}

// Draws text from the cursor at x, y (y on the baseline of its first line), each line
// starting at x.
static void sr_text_draw_run(sr_backbuffer_t* backbuffer, uint16_t checked, sr_text_blitter_t* blitter, uint32_t length, const char* text, int32_t x, int32_t y)
{
    const sr_font_t* font = blitter->font;
    int32_t x_start = x;
    for (uint32_t i = 0; i < length; ++i, ++text)
    {
        uint8_t c = (uint8_t)*text;
        if (c == '\n')
        {
            y += font->y_advance;
            x = x_start;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        const sr_glyph_t* glyph = sr_font_glyph(font, &c);
        if (c != ' ')
        {
            sr_text_draw_glyph(backbuffer, checked, blitter, glyph, x, y);
        }
        x += glyph->x_advance;
    }
}

void sr_draw_text(sr_backbuffer_t* backbuffer, uint16_t flags, uint32_t length, const char* text, int16_t x, int16_t y, int16_t w, int16_t h, const sr_font_t* const font, sr_pixel_t color)
{
    assert(backbuffer != NULL && (backbuffer->type & sr_backbuffer_type_bitmap) == 0);
    assert(font != NULL);
    // All fonts must define the space character
    assert(font->first <= ' ' && ' ' <= font->last);

    sr_backbuffer_drawing(backbuffer);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        sr_record_text(backbuffer, flags, length, text, x, y, w, h, font, color);
        return;
    }

    if (length == 0) { return; }

    int16_t w_actual;
    int16_t h_actual;
    sr_font_text_size(font, length, text, &w_actual, &h_actual);
    if (w == 0) { w = w_actual; }
    if (h == 0) { h = h_actual; }

    bool restore_scissor = false;
    int32_t scissor_x0 = 0;
    int32_t scissor_y0 = 0;
    int32_t scissor_x1 = 0;
    int32_t scissor_y1 = 0;

    if (w < w_actual || h < h_actual)
    {
        scissor_x0 = backbuffer->scissor_x0;
        scissor_y0 = backbuffer->scissor_y0;
        scissor_x1 = backbuffer->scissor_x1;
        scissor_y1 = backbuffer->scissor_y1;

        int32_t x0 = x;
        int32_t y0 = y - font->baseline;
        int32_t x1_ = x0 + w - 1;
        int32_t y1_ = y0 + h - 1;

        // Shrink the scissor rect to respect the requested text rect.
        if (x0 > scissor_x1 || x1_ < scissor_x0 || y0 > scissor_y1 || y1_ < scissor_y0)
        {
            // Trivial reject; just return
            return;
        }

        restore_scissor = true;

        backbuffer->scissor_x0 = x0 < scissor_x0 ? scissor_x0 : x0;
        backbuffer->scissor_y0 = y0 < scissor_y0 ? scissor_y0 : y0;
        backbuffer->scissor_x1 = x1_ > scissor_x1 ? scissor_x1 : x1_;
        backbuffer->scissor_y1 = y1_ > scissor_y1 ? scissor_y1 : y1_;

        // The caller's clip mask refers to the original scissor, not the shrunk one.
        flags = SR_CLIP_CHECKED_NONE;
    }

    assert(text != NULL);

    sr_text_blitter_t blitter;
    sr_text_blitter_init(&blitter, font, color);
    sr_text_draw_run(backbuffer, flags, &blitter, length, text, x, y);

    if (restore_scissor)
    {
        backbuffer->scissor_x0 = scissor_x0;
        backbuffer->scissor_y0 = scissor_y0;
        backbuffer->scissor_x1 = scissor_x1;
        backbuffer->scissor_y1 = scissor_y1;
    }
}

// ---------------------------------------------------------------------------------------
// Recording backbuffers: replaying (see the recording, further up).

static void sr_record_play_text_glyphs(sr_backbuffer_t* backbuffer, uint16_t checked, const uint8_t* p)
{
    const sr_record_text_glyphs_t* call = (const sr_record_text_glyphs_t*)p;
    const sr_record_glyph_t* glyphs = (const sr_record_glyph_t*)(p + SR_RECORD_ALIGN(sizeof(sr_record_text_glyphs_t)));
    const sr_font_t* font = call->font;
    sr_text_blitter_t blitter;
    sr_text_blitter_init(&blitter, font, call->color);
    for (uint32_t i = 0; i < call->count; ++i)
    {
        const sr_glyph_t* glyph = &font->glyphs[glyphs[i].glyph];
        // Only the glyphs in the scissor's rows (a band's).
        const int32_t y0 = glyphs[i].y + glyph->y_offset;
        const int32_t y1 = (int32_t)(glyph->height - 1) + y0;
        if (y1 < backbuffer->scissor_y0 || y0 > backbuffer->scissor_y1) { continue; }
        sr_text_draw_glyph(backbuffer, checked, &blitter, glyph, glyphs[i].x, glyphs[i].y);
    }
}

static void sr_record_play_text_lines(sr_backbuffer_t* backbuffer, uint16_t checked, const uint8_t* p)
{
    const sr_record_text_lines_t* call = (const sr_record_text_lines_t*)p;
    const uint32_t lines_offset = SR_RECORD_ALIGN(sizeof(sr_record_text_lines_t));
    const uint32_t text_offset = lines_offset + SR_RECORD_ALIGN(sizeof(sr_record_text_line_t) * call->line_count);
    const sr_record_text_line_t* lines = (const sr_record_text_line_t*)(p + lines_offset);
    const char* text = (const char*)(p + text_offset);
    sr_text_blitter_t blitter;
    sr_text_blitter_init(&blitter, call->font, call->color);
    for (uint32_t i = 0; i < call->line_count; ++i)
    {
        // Only the lines in the scissor's rows (a band's).
        const sr_record_text_line_t* line = &lines[i];
        if (line->y1 < backbuffer->scissor_y0 || line->y0 > backbuffer->scissor_y1) { continue; }
        sr_text_draw_run(backbuffer, checked, &blitter, line->length, text + line->start, call->x, line->y);
    }
}

// Draws a recorded call into the target, with its scissor (clipped to the target's band).
static void sr_record_play(sr_backbuffer_t* target, const sr_recorder_t* recorder, const sr_record_t* call)
{
    const uint8_t* p = (const uint8_t*)call + SR_RECORD_HEADER_SIZE;

    // The call was given a checked mask for its scissor, whose top or bottom the band can cut
    // across: then that side has to be clipped to after all.
    uint32_t checked = call->checked;
    if (call->y0 < target->scissor_y0) { checked &= (uint16_t)~SR_CLIP_CHECKED_TOP; }
    if (call->y1 > target->scissor_y1) { checked &= (uint16_t)~SR_CLIP_CHECKED_BOTTOM; }

    switch ((sr_record_type_t)call->type)
    {
        case sr_record_type_clear:
        {
            const sr_record_shape_t* shape = (const sr_record_shape_t*)p;
            sr_clear(target, shape->color);
            break;
        }
#define SR_RECORD_SHAPE const sr_record_shape_t* shape = (const sr_record_shape_t*)p; const int16_t* v = shape->v
        case sr_record_type_pixel: { SR_RECORD_SHAPE; sr_draw_pixel_clip(target, checked, v[0], v[1], shape->color); break; }
        case sr_record_type_line: { SR_RECORD_SHAPE; sr_draw_line_clip(target, checked, v[0], v[1], v[2], v[3], shape->color); break; }
        case sr_record_type_line_horizontal: { SR_RECORD_SHAPE; sr_draw_line_horizontal_clip(target, checked, v[0], v[1], v[2], shape->color); break; }
        case sr_record_type_line_vertical: { SR_RECORD_SHAPE; sr_draw_line_vertical_clip(target, checked, v[0], v[1], v[2], shape->color); break; }
        case sr_record_type_rect: { SR_RECORD_SHAPE; sr_draw_rect(target, checked, v[0], v[1], v[2], v[3], shape->color, .thickness = v[5]); break; }
        case sr_record_type_fill_rect: { SR_RECORD_SHAPE; sr_fill_rect(target, checked, v[0], v[1], v[2], v[3], shape->color); break; }
        case sr_record_type_circle: { SR_RECORD_SHAPE; sr_draw_circle(target, checked, v[0], v[1], v[2], v[3], shape->color, .thickness = v[5]); break; }
        case sr_record_type_fill_circle: { SR_RECORD_SHAPE; sr_fill_circle(target, checked, v[0], v[1], v[2], v[3], shape->color); break; }
        case sr_record_type_rect_rounded: { SR_RECORD_SHAPE; sr_draw_rect_rounded(target, checked, v[0], v[1], v[2], v[3], v[4], shape->color, .thickness = v[5]); break; }
        case sr_record_type_fill_rect_rounded: { SR_RECORD_SHAPE; sr_fill_rect_rounded(target, checked, v[0], v[1], v[2], v[3], v[4], shape->color); break; }
        case sr_record_type_triangle: { SR_RECORD_SHAPE; sr_draw_triangle(target, checked, v[0], v[1], v[2], v[3], v[4], v[5], shape->color); break; }
        case sr_record_type_fill_triangle: { SR_RECORD_SHAPE; sr_fill_triangle(target, checked, v[0], v[1], v[2], v[3], v[4], v[5], shape->color); break; }
        case sr_record_type_curve: { SR_RECORD_SHAPE; sr_draw_curve(target, checked, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], shape->color); break; }
#undef SR_RECORD_SHAPE
        case sr_record_type_fill_rect_multi_color:
        {
            const sr_record_multi_color_t* rect = (const sr_record_multi_color_t*)p;
            sr_fill_rect_multi_color(target, checked, rect->x, rect->y, rect->w, rect->h, rect->tl, rect->tr, rect->bl, rect->br);
            break;
        }
        case sr_record_type_arc:
        case sr_record_type_arc_closed:
        case sr_record_type_fill_arc:
        {
            const sr_record_arc_t* arc = (const sr_record_arc_t*)p;
            if (call->type == sr_record_type_arc)
            {
                sr_draw_arc(target, checked, arc->cx, arc->cy, arc->radius, arc->a_min, arc->a_max, arc->color, .thickness = arc->thickness);
                break;
            }
            void (*draw)(sr_backbuffer_t*, uint16_t, int16_t, int16_t, int16_t, sr_fixed_t, sr_fixed_t, sr_pixel_t) =
                call->type == sr_record_type_arc_closed ? &sr_draw_arc_closed : &sr_fill_arc;
            draw(target, checked, arc->cx, arc->cy, arc->radius, arc->a_min, arc->a_max, arc->color);
            break;
        }
        case sr_record_type_polyline:
        case sr_record_type_polygon:
        case sr_record_type_fill_polygon:
        {
            const sr_record_poly_t* poly = (const sr_record_poly_t*)p;
            const int16_t* coords = (const int16_t*)(p + SR_RECORD_ALIGN(sizeof(sr_record_poly_t)));
            void (*draw)(sr_backbuffer_t*, uint16_t, const int16_t*, uint16_t, sr_pixel_t) =
                call->type == sr_record_type_polyline ? &sr_draw_polyline : call->type == sr_record_type_polygon ? &sr_draw_polygon : &sr_fill_polygon;
            draw(target, checked, coords, poly->count, poly->color);
            break;
        }
        case sr_record_type_image:
        {
            const sr_record_image_t* image = (const sr_record_image_t*)p;
            sr_draw_image_blit(target, checked, image->x, image->y, (sr_backbuffer_t*)&image->image,
                image->image.scissor_x0, image->image.scissor_y0, image->image.scissor_x1, image->image.scissor_y1, image->color, image->flags);
            break;
        }
        case sr_record_type_image_scaled:
        case sr_record_type_image_frame:
        {
            const sr_record_image_t* image = (const sr_record_image_t*)p;
            const sr_image_frame_t* frame = call->type == sr_record_type_image_frame ? &((const sr_record_image_frame_t*)p)->frame : NULL;
            sr_draw_image_scaled(target, checked, image->x, image->y, image->w, image->h, (sr_backbuffer_t*)&image->image,
                image->image.scissor_x0, image->image.scissor_y0, image->image.scissor_x1, image->image.scissor_y1, image->color, image->flags, frame);
            break;
        }
        case sr_record_type_text_glyphs:
            sr_record_play_text_glyphs(target, checked, p);
            break;
        case sr_record_type_text_lines:
            sr_record_play_text_lines(target, checked, p);
            break;
        case sr_record_type_interpolate_triangle:
        case sr_record_type_interpolate_set_up_triangle:
        case sr_record_type_interpolate_polygon:
        {
            const sr_record_interpolate_t* interpolate = (const sr_record_interpolate_t*)p;
            const sr_fixed_t* v = (const sr_fixed_t*)(p + SR_RECORD_ALIGN(sizeof(sr_record_interpolate_t)));
            const uint32_t n = interpolate->n;
            if (call->type == sr_record_type_interpolate_triangle)
            {
                sr_interpolate_triangle(target, checked, n, v, v + n, v + 2 * n, interpolate->scanline, interpolate->data);
            }
            else if (call->type == sr_record_type_interpolate_set_up_triangle)
            {
                sr_interpolate_set_up_triangle(target, checked, n, v, interpolate->scanline, interpolate->data);
            }
            else
            {
                const uint32_t count = interpolate->count;
                if (count > SR_MAX_POLY_EDGES_PER_ROW)
                {
                    // Streamed straight from the packed vertices, without a pointer to each.
                    const sr_polygon_corners_t corners = { NULL, v, NULL, n };
                    sr_backbuffer_drawing(target);
                    sr_interpolate_polygon_streamed(target, checked, (uint16_t)n, count, &corners, interpolate->scanline, interpolate->data);
                }
                else
                {
                    const sr_fixed_t* vertices[SR_MAX_POLY_EDGES_PER_ROW];
                    for (uint32_t i = 0; i < count; ++i) { vertices[i] = v + (size_t)i * n; }
                    sr_interpolate_polygon(target, checked, (uint16_t)n, (uint16_t)count, vertices, interpolate->scanline, interpolate->data);
                }
            }
            break;
        }
        case sr_record_type_callback:
        {
            const sr_record_callback_t* callback = (const sr_record_callback_t*)p;
            callback->draw(target, p + SR_RECORD_ALIGN(sizeof(sr_record_callback_t)));
            break;
        }
    }
}

// Draws what a recording backbuffer recorded into a pixmap of its size: all of it, in order,
// or into a band pixmap (whose band is one of the recording's, or part of one) the calls
// filed under its band, each clipped to its rows. The pixmap's scissor is reset afterwards.
static void sr_recording_replay(sr_backbuffer_t* recording, sr_backbuffer_t* target)
{
    assert(recording != NULL && sr_backbuffer_is_recording(recording));
    assert(target != NULL && !sr_backbuffer_is_recording(target) && target->buffer != NULL);
    assert((target->type & sr_backbuffer_type_pixmap) != 0);
    assert(target->width == recording->width && target->height == recording->height);

    const sr_recorder_t* recorder = recording->display->recorder;
    const sr_record_t* scissor = NULL;          // The last call whose scissor the target has.

    // Calls in the band (or all of them, in order, for a whole pixmap).
    const uint32_t* calls = NULL;
    uint32_t count = 0;
    uint32_t offset = 0;
    if (target->band_row_count != 0)
    {
        const uint32_t band = (uint32_t)target->band_first_row / recorder->band_rows;
        assert(band < recorder->band_count);
        assert(sr_backbuffer_band_last_row(target) < (int32_t)((band + 1) * recorder->band_rows));
        calls = recorder->bands[band].calls;
        count = recorder->bands[band].count;
    }

    for (uint32_t i = 0; calls != NULL ? i < count : offset < recorder->size; ++i)
    {
        const sr_record_t* call = (const sr_record_t*)(recorder->data + (calls != NULL ? calls[i] : offset));
        offset += call->size;
        if (scissor == NULL || call->scissor_x0 != scissor->scissor_x0 || call->scissor_y0 != scissor->scissor_y0 ||
            call->scissor_x1 != scissor->scissor_x1 || call->scissor_y1 != scissor->scissor_y1)
        {
            sr_scissor(target, call->scissor_x0, call->scissor_y0, (int16_t)(call->scissor_x1 - call->scissor_x0 + 1), (int16_t)(call->scissor_y1 - call->scissor_y0 + 1));
            scissor = call;
        }
        if (!sr_scissor_is_empty(target))
        {
            sr_record_play(target, recorder, call);
            // A function of the caller's can leave the scissor changed.
            if (call->type == sr_record_type_callback) { scissor = NULL; }
        }
    }

    sr_scissor_reset(target);
}

// The last serial sr_font_identify gave. Atomic, as threads may load packs at once.
static uint32_t sr_font_serials = 0;

void sr_font_identify(sr_font_t* font)
{
    assert(font != NULL);
    font->serial = SR_ATOMIC_INCREMENT32(&sr_font_serials);
}

void sr_font_text_size(const sr_font_t* const font, uint32_t length, const char* text, int16_t* w, int16_t* h)
{
    int32_t width = 0;
    int32_t height = 0;
    int32_t line_width = 0;     // Here, as C++ has no jump past an initialisation.

    if (length == 0)
    {
        goto done;
    }

    assert(font != NULL);
    assert(text != NULL);

    height = font->y_advance;

    for (uint32_t i = 0; i < length; ++i, ++text)
    {
        uint32_t c = (uint8_t)*text;
        if (c == '\n')
        {
            if (line_width > width)
            {
                width = line_width;
            }
            line_width = 0;
            height += font->y_advance;
            continue;
        }
        if (c == '\r')
        {
            continue;
        }
        if (c < font->first || c > font->last)
        {
            c = ' ';
        }
        const sr_glyph_t* glyph = &font->glyphs[c - font->first];
        line_width += glyph->x_advance;
    }

    if (line_width > width)
    {
        width = line_width;
    }

done:
    if (w != NULL)
    {
        *w = width;
    }
    if (h != NULL)
    {
        *h = height;
    }
}

// The last display's serial. Atomic, as threads may create displays at once.
static uint32_t sr_display_serials = 0;

// Destroys a display's backbuffer, recording and band pixmaps (those it has), and the display.
static void sr_display_free(sr_display_t* display)
{
    if (display->backbuffer != NULL) { sr_backbuffer_destroy(display->backbuffer); }
    if (display->recorder != NULL) { sr_recorder_destroy(display->recorder); }
    for (int32_t i = 0; i < 2; ++i)
    {
        if (display->bands[i] != NULL) { sr_backbuffer_destroy(display->bands[i]); }
    }
    assert(display->allocator.free != NULL);
    display->allocator.free(display->allocator.data, display);
}

sr_display_t* sr_display_create(uint16_t width, uint16_t height, uint16_t band_rows, sr_allocator_t pixel_allocator, sr_display_destroy_t destroy, sr_display_send_t send, sr_display_wait_t wait, sr_allocator_t allocator)
{
    assert(send != NULL);
    assert(allocator.allocate != NULL);
    if (band_rows >= height) { band_rows = 0; }

    sr_display_t* display = (sr_display_t*)allocator.allocate(allocator.data, sizeof(sr_display_t));
    if (display == NULL) { return NULL; }
    display->data.ptr = NULL;
    display->backbuffer = NULL;
    display->rotation = sr_display_rotation_0;
    display->band_rows = band_rows;
    display->allocator = allocator;
    display->pixel_allocator = pixel_allocator;
    display->destroy = destroy;
    display->send = send;
    display->wait = wait;
    display->run = NULL;
    display->run_threads = 0;
    display->bands[0] = NULL;
    display->bands[1] = NULL;
    display->next_band = 0;
    display->pixel_capacity = (uint32_t)(sizeof(sr_pixel_t) * width * (band_rows == 0 ? height : band_rows));
    display->redraw = true;
    display->recorder = NULL;
    display->deferred = NULL;
    display->presents = 0;
    display->tentative_draw = NULL;
    display->tentative_draws_in_band = NULL;
    display->all_changed_frames = 0;
    display->serial = SR_ATOMIC_INCREMENT32(&sr_display_serials);

    bool created;
    if (band_rows == 0)
    {
        display->backbuffer = sr_pixmap_create(width, height, NULL, allocator, pixel_allocator);
        created = display->backbuffer != NULL;
    }
    else
    {
        // A backbuffer without pixels, drawn into through the recorder.
        sr_backbuffer_t* recording = width > 0 && height > 0 ? sr_backbuffer_allocate(width, height, (sr_backbuffer_type_t)((uint32_t)sr_backbuffer_type_pixmap | (uint32_t)sr_backbuffer_type_external), allocator, allocator) : NULL;
        if (recording != NULL)
        {
            recording->pitch = (uint16_t)(sizeof(sr_pixel_t) * width);
            sr_scissor_reset(recording);
        }
        display->backbuffer = recording;
        display->recorder = recording != NULL ? sr_recorder_create(height, band_rows, allocator) : NULL;
        display->bands[0] = sr_pixmap_create_band(width, height, band_rows, 0, NULL, allocator, pixel_allocator);
        display->bands[1] = sr_pixmap_create_band(width, height, band_rows, 0, NULL, allocator, pixel_allocator);
        created = display->recorder != NULL && display->bands[0] != NULL && display->bands[1] != NULL;
    }
    if (!created)
    {
        sr_display_free(display);
        return NULL;
    }
    display->backbuffer->display = display;
    return display;
}

// Gives one of a display's pixmaps (its backbuffer, or a band pixmap) a new size, its buffer
// holding rows rows, and buffer as its buffer if it isn't NULL.
static void sr_display_resize_pixmap(sr_backbuffer_t* pixmap, uint16_t width, uint16_t height, uint16_t rows, uint8_t* buffer)
{
    if (buffer != NULL)
    {
        const sr_allocator_t pixel_allocator = ((sr_backbuffer_created_t*)pixmap)->pixel_allocator;
        pixel_allocator.free(pixel_allocator.data, pixmap->buffer);
        pixmap->buffer = buffer;
    }
    pixmap->width = width;
    pixmap->height = height;
    pixmap->pitch = (uint16_t)(sizeof(sr_pixel_t) * width);
    pixmap->band_first_row = 0;
    pixmap->band_row_count = rows == height ? 0 : rows;
    ++pixmap->version;
    sr_scissor_reset(pixmap);
}

bool sr_display_resize(sr_display_t* display, uint16_t width, uint16_t height)
{
    assert(display != NULL);
    assert(width > 0 && height > 0);
    // The pitch's limit (see sr_pixmap_create_band).
    if ((uint32_t)sizeof(sr_pixel_t) * width > INT16_MAX) { return false; }
    sr_backbuffer_t* backbuffer = display->backbuffer;
    assert(backbuffer != NULL);

    // What is being sent is read from the buffers: wait for all of it, a banded display's last
    // band included.
    if (display->wait != NULL) { display->wait(display); }

    // First everything that can fail, so that a failure leaves the display as it was.
    const bool banded = display->band_rows != 0;
    const uint16_t rows = !banded || display->band_rows > height ? height : display->band_rows;
    sr_backbuffer_t* pixmaps[2] = { banded ? display->bands[0] : backbuffer, banded ? display->bands[1] : NULL };
    const uint32_t pixmap_count = banded ? 2 : 1;
    const sr_allocator_t pixel_allocator = display->pixel_allocator;
    const uint32_t needed = (uint32_t)(sizeof(sr_pixel_t) * width * rows);
    uint32_t capacity = display->pixel_capacity;
    uint8_t* buffers[2] = { NULL, NULL };
    if (needed > capacity)
    {
        capacity = needed > 2 * capacity ? needed : 2 * capacity;
        for (uint32_t i = 0; i < pixmap_count; ++i)
        {
            buffers[i] = (uint8_t*)pixel_allocator.allocate(pixel_allocator.data, capacity);
            if (buffers[i] == NULL)
            {
                for (uint32_t j = 0; j < i; ++j) { pixel_allocator.free(pixel_allocator.data, buffers[j]); }
                return false;
            }
        }
    }
    sr_recorder_t* recorder = display->recorder;
    const uint32_t band_count = (uint32_t)((height + rows - 1) / rows);
    sr_recorder_band_t* bands = NULL;
    uint32_t band_capacity = 0;
    if (banded && band_count > recorder->band_capacity)
    {
        band_capacity = band_count > 2u * recorder->band_capacity ? band_count : 2u * recorder->band_capacity;
        if (band_capacity > UINT16_MAX) { band_capacity = UINT16_MAX; }
        bands = (sr_recorder_band_t*)recorder->allocator.allocate(recorder->allocator.data, sizeof(sr_recorder_band_t) * band_capacity);
        if (bands == NULL)
        {
            for (uint32_t i = 0; i < pixmap_count; ++i)
            {
                if (buffers[i] != NULL) { pixel_allocator.free(pixel_allocator.data, buffers[i]); }
            }
            return false;
        }
    }

    // What was deferred into the frame goes with it.
    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_discard); }
    for (uint32_t i = 0; i < pixmap_count; ++i)
    {
        sr_display_resize_pixmap(pixmaps[i], width, height, rows, buffers[i]);
    }
    display->pixel_capacity = capacity;
    if (banded)
    {
        if (bands != NULL)
        {
            // The bands it had keep their calls' memory; the new ones start empty.
            for (uint32_t band = 0; band < band_capacity; ++band)
            {
                if (band < recorder->band_capacity)
                {
                    bands[band] = recorder->bands[band];
                }
                else
                {
                    bands[band].calls = NULL;
                    bands[band].count = 0;
                    bands[band].capacity = 0;
                    bands[band].hash = 0;
                    bands[band].shown_hash = 0;
                    bands[band].changed = false;
                }
            }
            recorder->allocator.free(recorder->allocator.data, recorder->bands);
            recorder->bands = bands;
            recorder->band_capacity = (uint16_t)band_capacity;
        }
        recorder->band_count = (uint16_t)band_count;
        sr_recorder_set_band_rows(recorder, rows);
        backbuffer->width = width;
        backbuffer->height = height;
        backbuffer->pitch = (uint16_t)(sizeof(sr_pixel_t) * width);
        ++backbuffer->version;
        sr_recorder_reset(recorder);
        sr_scissor_reset(backbuffer);
        display->next_band = 0;
        display->redraw = true;
    }
    return true;
}

void sr_display_destroy(sr_display_t* display)
{
    assert(display != NULL);
    // Waits for a banded display's last band too, which sr_display_wait doesn't.
    if (display->wait != NULL) { display->wait(display); }
    if (display->destroy != NULL) { display->destroy(display); }
    sr_display_free(display);
}

// Adds words to a hash of two 32-bit lanes. Each step of each lane is a bijection of its state
// for a given word, so that two runs of words that differ in only one always hash differently.
static inline void sr_hash_words(uint32_t* hash, const uint32_t* words, uint32_t count)
{
    uint32_t a = hash[0];
    uint32_t b = hash[1];
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t w = words[i];
        a = (a ^ w) * 0x01000193u;
        a = (a << 5) | (a >> 27);
        b = (b + w) * 0x85ebca6bu;
        b ^= b >> 16;
    }
    hash[0] = a;
    hash[1] = b;
}

// A hash of the calls filed under a band, and how many there are. Two frames whose calls for a
// band hash the same draw the same pixels in it, but for what the calls reach through a pointer
// (see sr_display_create). The recording is only read here: its calls are aligned to SR_RECORD_ALIGNMENT and their sizes are whole words.
static uint64_t sr_recorder_band_hash(const sr_recorder_t* recorder, const sr_recorder_band_t* band)
{
    uint32_t hash[2] = { 0x811c9dc5u, 0x9e3779b9u };
    for (uint32_t i = 0; i < band->count; ++i)
    {
        const sr_record_t* call = (const sr_record_t*)(recorder->data + band->calls[i]);
        sr_hash_words(hash, (const uint32_t*)call, call->size / 4);
    }
    sr_hash_words(hash, &band->count, 1);
    return ((uint64_t)hash[0] << 32) | hash[1];
}

// The callback that a recorded call is, if it may turn out to draw nothing in a band
// (sr_display_t::tentative_draws_in_band), or NULL.
static const sr_record_callback_t* sr_display_tentative_call(const sr_display_t* display, const sr_record_t* call)
{
    if (call->type != sr_record_type_callback) { return NULL; }
    const sr_record_callback_t* callback = (const sr_record_callback_t*)((const uint8_t*)call + SR_RECORD_HEADER_SIZE);
    return callback->draw == display->tentative_draw ? callback : NULL;
}

// Whether any of a band's calls is such a callback. A frame without any has no tentative_draw, so
// its calls aren't looked through.
static bool sr_display_band_has_tentative_call(const sr_display_t* display, const sr_recorder_band_t* band)
{
    if (display->tentative_draw == NULL) { return false; }
    for (uint32_t i = 0; i < band->count; ++i)
    {
        if (sr_display_tentative_call(display, (const sr_record_t*)(display->recorder->data + band->calls[i])) != NULL) { return true; }
    }
    return false;
}

// Takes out of a band's calls the callbacks that draw nothing in it
// (sr_display_t::tentative_draws_in_band), given the band pixmap that it is about to be drawn into.
// Returns whether there were any.
static bool sr_display_drop_empty_calls(const sr_display_t* display, sr_recorder_band_t* band, sr_backbuffer_t* pixmap)
{
    if (display->tentative_draw == NULL) { return false; }
    uint32_t kept = 0;
    for (uint32_t i = 0; i < band->count; ++i)
    {
        const sr_record_t* call = (const sr_record_t*)(display->recorder->data + band->calls[i]);
        const sr_record_callback_t* callback = sr_display_tentative_call(display, call);
        if (callback != NULL)
        {
            // The scissor that it would be drawn with (sr_recording_replay).
            sr_scissor(pixmap, call->scissor_x0, call->scissor_y0, (int16_t)(call->scissor_x1 - call->scissor_x0 + 1), (int16_t)(call->scissor_y1 - call->scissor_y0 + 1));
            const bool draws = !sr_scissor_is_empty(pixmap) && display->tentative_draws_in_band(pixmap, (const uint8_t*)callback + SR_RECORD_ALIGN(sizeof(sr_record_callback_t)));
            sr_scissor_reset(pixmap);
            if (!draws) { continue; }
        }
        band->calls[kept++] = band->calls[i];
    }
    const bool dropped = kept != band->count;
    band->count = kept;
    return dropped;
}

void sr_display_invalidate(sr_display_t* display)
{
    assert(display != NULL);
    display->redraw = true;
}

void sr_display_present(sr_display_t* display)
{
    assert(display != NULL);
    assert(display->send != NULL);
    sr_backbuffer_t* backbuffer = display->backbuffer;
    assert(backbuffer != NULL);
    SR_PROBE_BEGIN(present);
    // Drawn into the frame, or for a banded display recorded, before it goes.
    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_draw); }

    if (display->band_rows == 0)
    {
        sr_display_wait(display);
        SR_PROBE_BEGIN(send);
        display->send(display, (const sr_pixel_t*)backbuffer->buffer, backbuffer->pitch, 0, 0, backbuffer->width, backbuffer->height);
        SR_PROBE_END(send);
        SR_PROBE_END(present);
        return;
    }

    // A band at a time, each drawn into the band pixmap sent two bands ago (sent by the time
    // the band after it was given to send) and sent while the next is drawn. A band whose calls
    // are the last frame's is neither drawn nor sent: the screen still shows it. Those that have
    // changed are found before the first is drawn. One that has only gained or lost callbacks that
    // draw nothing in it is skipped too, which is known once it is about to be drawn, as they get
    // ready then.
    sr_recorder_t* recorder = display->recorder;
    assert(recorder != NULL);
    // Calls were dropped: the allocator ran out of memory.
    assert(!recorder->overflowed);
    sr_recorder_band_t* calls = recorder->bands;
    display->changed_first_row = (int16_t)backbuffer->height;
    ++display->all_changed_frames;
    for (uint32_t i = 0; i < recorder->band_count; ++i)
    {
        const uint64_t hash = sr_recorder_band_hash(recorder, &calls[i]);
        calls[i].changed = (hash != calls[i].hash && hash != calls[i].shown_hash) || display->redraw;
        calls[i].hash = hash;
        if (!calls[i].changed)
        {
            if (display->all_changed_frames != 0 && sr_display_band_has_tentative_call(display, &calls[i])) { display->all_changed_frames = 0; }
            continue;
        }
        const int32_t first_row = (int32_t)i * display->band_rows;
        const int32_t end_row = first_row + display->band_rows;
        if (first_row < display->changed_first_row) { display->changed_first_row = (int16_t)first_row; }
        display->changed_last_row = (int16_t)((end_row < backbuffer->height ? end_row : backbuffer->height) - 1);
    }
    for (int32_t y0 = 0; y0 < backbuffer->height; y0 += display->band_rows, ++calls)
    {
        if (!calls->changed) { continue; }
        sr_backbuffer_t* band = display->bands[display->next_band];
        // Move the band pixmap to the band: its buffer now holds rows y0 on (its pixels are
        // left as they were, for the replay to draw over), and its scissor, which never
        // reaches past them, starts out as all of them.
        assert(band->band_row_count == (display->band_rows < backbuffer->height ? display->band_rows : 0));
        band->band_first_row = (int16_t)y0;
        sr_scissor_reset(band);
        SR_PROBE_BEGIN(band_draw);
        const uint64_t shown_hash = sr_display_drop_empty_calls(display, calls, band) ? sr_recorder_band_hash(recorder, calls) : calls->hash;
        const bool drawn = shown_hash != calls->shown_hash || display->redraw;
        if (drawn) { sr_recording_replay(backbuffer, band); }
        SR_PROBE_END(band_draw);
        if (!drawn) { continue; }
        calls->shown_hash = shown_hash;
        display->next_band ^= 1;
        SR_PROBE_BEGIN(band_send);
        display->send(display, (const sr_pixel_t*)band->buffer, band->pitch, 0, (int16_t)y0, band->width, (uint16_t)(sr_backbuffer_band_last_row(band) - y0 + 1));
        SR_PROBE_END(band_send);
    }
    // A frame missing calls hashed what it had: the next draws every band.
    display->redraw = recorder->overflowed;
    display->tentative_draw = NULL;
    sr_recorder_reset(recorder);
    ++display->presents;
    SR_PROBE_END(present);
}

void sr_display_wait(sr_display_t* display)
{
    assert(display != NULL);
    // What was deferred gets ready while the last frame is still being sent.
    sr_backbuffer_t* backbuffer = display->backbuffer;
    if (sr_backbuffer_has_deferred(backbuffer)) { sr_backbuffer_run_deferred(backbuffer, sr_deferred_mode_prepare); }
    if (display->wait != NULL && display->band_rows == 0)
    {
        SR_PROBE_BEGIN(wait);
        display->wait(display);
        SR_PROBE_END(wait);
    }
}

static const uint16_t sr_sine_table[45 * 64 + 1] PROGMEM = {
    0, 17, 35, 53, 71, 89, 107, 125, 142, 160, 178, 196, 214, 232, 250, 268, 285, 303, 321, 339, 357, 375, 393, 411, 428, 446, 464, 482, 500, 518, 536, 554,
    571, 589, 607, 625, 643, 661, 679, 697, 714, 732, 750, 768, 786, 804, 822, 839, 857, 875, 893, 911, 929, 947, 965, 982, 1000, 1018, 1036, 1054, 1072, 1090, 1108, 1125,
    1143, 1161, 1179, 1197, 1215, 1233, 1250, 1268, 1286, 1304, 1322, 1340, 1358, 1376, 1393, 1411, 1429, 1447, 1465, 1483, 1501, 1518, 1536, 1554, 1572, 1590, 1608, 1626, 1644, 1661, 1679, 1697,
    1715, 1733, 1751, 1769, 1786, 1804, 1822, 1840, 1858, 1876, 1894, 1912, 1929, 1947, 1965, 1983, 2001, 2019, 2037, 2054, 2072, 2090, 2108, 2126, 2144, 2162, 2180, 2197, 2215, 2233, 2251, 2269,
    2287, 2305, 2322, 2340, 2358, 2376, 2394, 2412, 2430, 2447, 2465, 2483, 2501, 2519, 2537, 2555, 2572, 2590, 2608, 2626, 2644, 2662, 2680, 2697, 2715, 2733, 2751, 2769, 2787, 2805, 2822, 2840,
    2858, 2876, 2894, 2912, 2930, 2947, 2965, 2983, 3001, 3019, 3037, 3055, 3072, 3090, 3108, 3126, 3144, 3162, 3179, 3197, 3215, 3233, 3251, 3269, 3287, 3304, 3322, 3340, 3358, 3376, 3394, 3412,
    3429, 3447, 3465, 3483, 3501, 3519, 3536, 3554, 3572, 3590, 3608, 3626, 3644, 3661, 3679, 3697, 3715, 3733, 3751, 3768, 3786, 3804, 3822, 3840, 3858, 3875, 3893, 3911, 3929, 3947, 3965, 3983,
    4000, 4018, 4036, 4054, 4072, 4090, 4107, 4125, 4143, 4161, 4179, 4197, 4214, 4232, 4250, 4268, 4286, 4304, 4321, 4339, 4357, 4375, 4393, 4411, 4428, 4446, 4464, 4482, 4500, 4518, 4535, 4553,
    4571, 4589, 4607, 4625, 4642, 4660, 4678, 4696, 4714, 4732, 4749, 4767, 4785, 4803, 4821, 4838, 4856, 4874, 4892, 4910, 4928, 4945, 4963, 4981, 4999, 5017, 5034, 5052, 5070, 5088, 5106, 5124,
    5141, 5159, 5177, 5195, 5213, 5230, 5248, 5266, 5284, 5302, 5320, 5337, 5355, 5373, 5391, 5409, 5426, 5444, 5462, 5480, 5498, 5515, 5533, 5551, 5569, 5587, 5605, 5622, 5640, 5658, 5676, 5694,
    5711, 5729, 5747, 5765, 5783, 5800, 5818, 5836, 5854, 5872, 5889, 5907, 5925, 5943, 5961, 5978, 5996, 6014, 6032, 6050, 6067, 6085, 6103, 6121, 6139, 6156, 6174, 6192, 6210, 6227, 6245, 6263,
    6281, 6299, 6316, 6334, 6352, 6370, 6388, 6405, 6423, 6441, 6459, 6477, 6494, 6512, 6530, 6548, 6565, 6583, 6601, 6619, 6637, 6654, 6672, 6690, 6708, 6725, 6743, 6761, 6779, 6797, 6814, 6832,
    6850, 6868, 6885, 6903, 6921, 6939, 6957, 6974, 6992, 7010, 7028, 7045, 7063, 7081, 7099, 7116, 7134, 7152, 7170, 7187, 7205, 7223, 7241, 7259, 7276, 7294, 7312, 7330, 7347, 7365, 7383, 7401,
    7418, 7436, 7454, 7472, 7489, 7507, 7525, 7543, 7560, 7578, 7596, 7614, 7631, 7649, 7667, 7685, 7702, 7720, 7738, 7756, 7773, 7791, 7809, 7827, 7844, 7862, 7880, 7898, 7915, 7933, 7951, 7969,
    7986, 8004, 8022, 8040, 8057, 8075, 8093, 8110, 8128, 8146, 8164, 8181, 8199, 8217, 8235, 8252, 8270, 8288, 8306, 8323, 8341, 8359, 8376, 8394, 8412, 8430, 8447, 8465, 8483, 8501, 8518, 8536,
    8554, 8571, 8589, 8607, 8625, 8642, 8660, 8678, 8695, 8713, 8731, 8749, 8766, 8784, 8802, 8819, 8837, 8855, 8873, 8890, 8908, 8926, 8943, 8961, 8979, 8996, 9014, 9032, 9050, 9067, 9085, 9103,
    9120, 9138, 9156, 9173, 9191, 9209, 9227, 9244, 9262, 9280, 9297, 9315, 9333, 9350, 9368, 9386, 9403, 9421, 9439, 9456, 9474, 9492, 9510, 9527, 9545, 9563, 9580, 9598, 9616, 9633, 9651, 9669,
    9686, 9704, 9722, 9739, 9757, 9775, 9792, 9810, 9828, 9845, 9863, 9881, 9898, 9916, 9934, 9951, 9969, 9987, 10004, 10022, 10040, 10057, 10075, 10093, 10110, 10128, 10146, 10163, 10181, 10199, 10216, 10234,
    10252, 10269, 10287, 10305, 10322, 10340, 10357, 10375, 10393, 10410, 10428, 10446, 10463, 10481, 10499, 10516, 10534, 10552, 10569, 10587, 10604, 10622, 10640, 10657, 10675, 10693, 10710, 10728, 10746, 10763, 10781, 10798,
    10816, 10834, 10851, 10869, 10887, 10904, 10922, 10939, 10957, 10975, 10992, 11010, 11028, 11045, 11063, 11080, 11098, 11116, 11133, 11151, 11168, 11186, 11204, 11221, 11239, 11256, 11274, 11292, 11309, 11327, 11345, 11362,
    11380, 11397, 11415, 11433, 11450, 11468, 11485, 11503, 11520, 11538, 11556, 11573, 11591, 11608, 11626, 11644, 11661, 11679, 11696, 11714, 11732, 11749, 11767, 11784, 11802, 11819, 11837, 11855, 11872, 11890, 11907, 11925,
    11942, 11960, 11978, 11995, 12013, 12030, 12048, 12065, 12083, 12101, 12118, 12136, 12153, 12171, 12188, 12206, 12224, 12241, 12259, 12276, 12294, 12311, 12329, 12346, 12364, 12382, 12399, 12417, 12434, 12452, 12469, 12487,
    12504, 12522, 12539, 12557, 12575, 12592, 12610, 12627, 12645, 12662, 12680, 12697, 12715, 12732, 12750, 12767, 12785, 12802, 12820, 12838, 12855, 12873, 12890, 12908, 12925, 12943, 12960, 12978, 12995, 13013, 13030, 13048,
    13065, 13083, 13100, 13118, 13135, 13153, 13170, 13188, 13205, 13223, 13240, 13258, 13275, 13293, 13310, 13328, 13345, 13363, 13380, 13398, 13415, 13433, 13450, 13468, 13485, 13503, 13520, 13538, 13555, 13573, 13590, 13608,
    13625, 13643, 13660, 13678, 13695, 13713, 13730, 13748, 13765, 13782, 13800, 13817, 13835, 13852, 13870, 13887, 13905, 13922, 13940, 13957, 13975, 13992, 14010, 14027, 14044, 14062, 14079, 14097, 14114, 14132, 14149, 14167,
    14184, 14202, 14219, 14236, 14254, 14271, 14289, 14306, 14324, 14341, 14359, 14376, 14393, 14411, 14428, 14446, 14463, 14481, 14498, 14515, 14533, 14550, 14568, 14585, 14603, 14620, 14637, 14655, 14672, 14690, 14707, 14724,
    14742, 14759, 14777, 14794, 14812, 14829, 14846, 14864, 14881, 14899, 14916, 14933, 14951, 14968, 14986, 15003, 15020, 15038, 15055, 15073, 15090, 15107, 15125, 15142, 15160, 15177, 15194, 15212, 15229, 15246, 15264, 15281,
    15299, 15316, 15333, 15351, 15368, 15385, 15403, 15420, 15438, 15455, 15472, 15490, 15507, 15524, 15542, 15559, 15576, 15594, 15611, 15629, 15646, 15663, 15681, 15698, 15715, 15733, 15750, 15767, 15785, 15802, 15819, 15837,
    15854, 15871, 15889, 15906, 15923, 15941, 15958, 15975, 15993, 16010, 16027, 16045, 16062, 16079, 16097, 16114, 16131, 16149, 16166, 16183, 16201, 16218, 16235, 16253, 16270, 16287, 16305, 16322, 16339, 16356, 16374, 16391,
    16408, 16426, 16443, 16460, 16478, 16495, 16512, 16529, 16547, 16564, 16581, 16599, 16616, 16633, 16651, 16668, 16685, 16702, 16720, 16737, 16754, 16771, 16789, 16806, 16823, 16841, 16858, 16875, 16892, 16910, 16927, 16944,
    16961, 16979, 16996, 17013, 17031, 17048, 17065, 17082, 17100, 17117, 17134, 17151, 17169, 17186, 17203, 17220, 17238, 17255, 17272, 17289, 17306, 17324, 17341, 17358, 17375, 17393, 17410, 17427, 17444, 17462, 17479, 17496,
    17513, 17530, 17548, 17565, 17582, 17599, 17617, 17634, 17651, 17668, 17685, 17703, 17720, 17737, 17754, 17771, 17789, 17806, 17823, 17840, 17857, 17875, 17892, 17909, 17926, 17943, 17961, 17978, 17995, 18012, 18029, 18046,
    18064, 18081, 18098, 18115, 18132, 18150, 18167, 18184, 18201, 18218, 18235, 18253, 18270, 18287, 18304, 18321, 18338, 18356, 18373, 18390, 18407, 18424, 18441, 18458, 18476, 18493, 18510, 18527, 18544, 18561, 18578, 18596,
    18613, 18630, 18647, 18664, 18681, 18698, 18716, 18733, 18750, 18767, 18784, 18801, 18818, 18835, 18853, 18870, 18887, 18904, 18921, 18938, 18955, 18972, 18989, 19006, 19024, 19041, 19058, 19075, 19092, 19109, 19126, 19143,
    19160, 19177, 19195, 19212, 19229, 19246, 19263, 19280, 19297, 19314, 19331, 19348, 19365, 19382, 19400, 19417, 19434, 19451, 19468, 19485, 19502, 19519, 19536, 19553, 19570, 19587, 19604, 19621, 19638, 19655, 19672, 19690,
    19707, 19724, 19741, 19758, 19775, 19792, 19809, 19826, 19843, 19860, 19877, 19894, 19911, 19928, 19945, 19962, 19979, 19996, 20013, 20030, 20047, 20064, 20081, 20098, 20115, 20132, 20149, 20166, 20183, 20200, 20217, 20234,
    20251, 20268, 20285, 20302, 20319, 20336, 20353, 20370, 20387, 20404, 20421, 20438, 20455, 20472, 20489, 20506, 20523, 20540, 20557, 20574, 20591, 20608, 20625, 20642, 20659, 20676, 20693, 20710, 20727, 20744, 20760, 20777,
    20794, 20811, 20828, 20845, 20862, 20879, 20896, 20913, 20930, 20947, 20964, 20981, 20998, 21015, 21032, 21048, 21065, 21082, 21099, 21116, 21133, 21150, 21167, 21184, 21201, 21218, 21235, 21251, 21268, 21285, 21302, 21319,
    21336, 21353, 21370, 21387, 21404, 21420, 21437, 21454, 21471, 21488, 21505, 21522, 21539, 21555, 21572, 21589, 21606, 21623, 21640, 21657, 21674, 21690, 21707, 21724, 21741, 21758, 21775, 21792, 21808, 21825, 21842, 21859,
    21876, 21893, 21910, 21926, 21943, 21960, 21977, 21994, 22011, 22027, 22044, 22061, 22078, 22095, 22112, 22128, 22145, 22162, 22179, 22196, 22212, 22229, 22246, 22263, 22280, 22297, 22313, 22330, 22347, 22364, 22381, 22397,
    22414, 22431, 22448, 22465, 22481, 22498, 22515, 22532, 22548, 22565, 22582, 22599, 22616, 22632, 22649, 22666, 22683, 22699, 22716, 22733, 22750, 22766, 22783, 22800, 22817, 22833, 22850, 22867, 22884, 22900, 22917, 22934,
    22951, 22967, 22984, 23001, 23018, 23034, 23051, 23068, 23085, 23101, 23118, 23135, 23151, 23168, 23185, 23202, 23218, 23235, 23252, 23268, 23285, 23302, 23319, 23335, 23352, 23369, 23385, 23402, 23419, 23435, 23452, 23469,
    23486, 23502, 23519, 23536, 23552, 23569, 23586, 23602, 23619, 23636, 23652, 23669, 23686, 23702, 23719, 23736, 23752, 23769, 23786, 23802, 23819, 23836, 23852, 23869, 23885, 23902, 23919, 23935, 23952, 23969, 23985, 24002,
    24019, 24035, 24052, 24068, 24085, 24102, 24118, 24135, 24151, 24168, 24185, 24201, 24218, 24235, 24251, 24268, 24284, 24301, 24318, 24334, 24351, 24367, 24384, 24401, 24417, 24434, 24450, 24467, 24483, 24500, 24517, 24533,
    24550, 24566, 24583, 24599, 24616, 24633, 24649, 24666, 24682, 24699, 24715, 24732, 24748, 24765, 24782, 24798, 24815, 24831, 24848, 24864, 24881, 24897, 24914, 24930, 24947, 24963, 24980, 24996, 25013, 25029, 25046, 25063,
    25079, 25096, 25112, 25129, 25145, 25162, 25178, 25195, 25211, 25228, 25244, 25261, 25277, 25294, 25310, 25327, 25343, 25359, 25376, 25392, 25409, 25425, 25442, 25458, 25475, 25491, 25508, 25524, 25541, 25557, 25574, 25590,
    25606, 25623, 25639, 25656, 25672, 25689, 25705, 25722, 25738, 25754, 25771, 25787, 25804, 25820, 25837, 25853, 25869, 25886, 25902, 25919, 25935, 25952, 25968, 25984, 26001, 26017, 26034, 26050, 26066, 26083, 26099, 26116,
    26132, 26148, 26165, 26181, 26197, 26214, 26230, 26247, 26263, 26279, 26296, 26312, 26328, 26345, 26361, 26378, 26394, 26410, 26427, 26443, 26459, 26476, 26492, 26508, 26525, 26541, 26557, 26574, 26590, 26606, 26623, 26639,
    26655, 26672, 26688, 26704, 26721, 26737, 26753, 26770, 26786, 26802, 26819, 26835, 26851, 26867, 26884, 26900, 26916, 26933, 26949, 26965, 26982, 26998, 27014, 27030, 27047, 27063, 27079, 27095, 27112, 27128, 27144, 27161,
    27177, 27193, 27209, 27226, 27242, 27258, 27274, 27291, 27307, 27323, 27339, 27356, 27372, 27388, 27404, 27421, 27437, 27453, 27469, 27485, 27502, 27518, 27534, 27550, 27567, 27583, 27599, 27615, 27631, 27648, 27664, 27680,
    27696, 27712, 27729, 27745, 27761, 27777, 27793, 27810, 27826, 27842, 27858, 27874, 27890, 27907, 27923, 27939, 27955, 27971, 27987, 28004, 28020, 28036, 28052, 28068, 28084, 28101, 28117, 28133, 28149, 28165, 28181, 28197,
    28213, 28230, 28246, 28262, 28278, 28294, 28310, 28326, 28342, 28359, 28375, 28391, 28407, 28423, 28439, 28455, 28471, 28487, 28503, 28520, 28536, 28552, 28568, 28584, 28600, 28616, 28632, 28648, 28664, 28680, 28696, 28713,
    28729, 28745, 28761, 28777, 28793, 28809, 28825, 28841, 28857, 28873, 28889, 28905, 28921, 28937, 28953, 28969, 28985, 29001, 29017, 29033, 29049, 29065, 29081, 29097, 29113, 29130, 29146, 29162, 29178, 29194, 29210, 29226,
    29242, 29258, 29274, 29289, 29305, 29321, 29337, 29353, 29369, 29385, 29401, 29417, 29433, 29449, 29465, 29481, 29497, 29513, 29529, 29545, 29561, 29577, 29593, 29609, 29625, 29641, 29657, 29673, 29689, 29704, 29720, 29736,
    29752, 29768, 29784, 29800, 29816, 29832, 29848, 29864, 29880, 29895, 29911, 29927, 29943, 29959, 29975, 29991, 30007, 30023, 30038, 30054, 30070, 30086, 30102, 30118, 30134, 30150, 30165, 30181, 30197, 30213, 30229, 30245,
    30261, 30277, 30292, 30308, 30324, 30340, 30356, 30372, 30387, 30403, 30419, 30435, 30451, 30467, 30482, 30498, 30514, 30530, 30546, 30561, 30577, 30593, 30609, 30625, 30640, 30656, 30672, 30688, 30704, 30719, 30735, 30751,
    30767, 30783, 30798, 30814, 30830, 30846, 30861, 30877, 30893, 30909, 30924, 30940, 30956, 30972, 30987, 31003, 31019, 31035, 31050, 31066, 31082, 31098, 31113, 31129, 31145, 31161, 31176, 31192, 31208, 31223, 31239, 31255,
    31271, 31286, 31302, 31318, 31333, 31349, 31365, 31380, 31396, 31412, 31428, 31443, 31459, 31475, 31490, 31506, 31522, 31537, 31553, 31569, 31584, 31600, 31616, 31631, 31647, 31663, 31678, 31694, 31709, 31725, 31741, 31756,
    31772, 31788, 31803, 31819, 31834, 31850, 31866, 31881, 31897, 31913, 31928, 31944, 31959, 31975, 31991, 32006, 32022, 32037, 32053, 32069, 32084, 32100, 32115, 32131, 32146, 32162, 32178, 32193, 32209, 32224, 32240, 32255,
    32271, 32287, 32302, 32318, 32333, 32349, 32364, 32380, 32395, 32411, 32426, 32442, 32457, 32473, 32489, 32504, 32520, 32535, 32551, 32566, 32582, 32597, 32613, 32628, 32644, 32659, 32675, 32690, 32706, 32721, 32737, 32752,
    32767, 32783, 32798, 32814, 32829, 32845, 32860, 32876, 32891, 32907, 32922, 32938, 32953, 32969, 32984, 32999, 33015, 33030, 33046, 33061, 33077, 33092, 33107, 33123, 33138, 33154, 33169, 33185, 33200, 33215, 33231, 33246,
    33262, 33277, 33292, 33308, 33323, 33338, 33354, 33369, 33385, 33400, 33415, 33431, 33446, 33462, 33477, 33492, 33508, 33523, 33538, 33554, 33569, 33584, 33600, 33615, 33630, 33646, 33661, 33676, 33692, 33707, 33722, 33738,
    33753, 33768, 33784, 33799, 33814, 33830, 33845, 33860, 33876, 33891, 33906, 33921, 33937, 33952, 33967, 33983, 33998, 34013, 34028, 34044, 34059, 34074, 34089, 34105, 34120, 34135, 34150, 34166, 34181, 34196, 34211, 34227,
    34242, 34257, 34272, 34288, 34303, 34318, 34333, 34349, 34364, 34379, 34394, 34409, 34425, 34440, 34455, 34470, 34485, 34501, 34516, 34531, 34546, 34561, 34577, 34592, 34607, 34622, 34637, 34652, 34668, 34683, 34698, 34713,
    34728, 34743, 34759, 34774, 34789, 34804, 34819, 34834, 34849, 34865, 34880, 34895, 34910, 34925, 34940, 34955, 34970, 34986, 35001, 35016, 35031, 35046, 35061, 35076, 35091, 35106, 35121, 35137, 35152, 35167, 35182, 35197,
    35212, 35227, 35242, 35257, 35272, 35287, 35302, 35317, 35332, 35348, 35363, 35378, 35393, 35408, 35423, 35438, 35453, 35468, 35483, 35498, 35513, 35528, 35543, 35558, 35573, 35588, 35603, 35618, 35633, 35648, 35663, 35678,
    35693, 35708, 35723, 35738, 35753, 35768, 35783, 35798, 35813, 35828, 35843, 35858, 35873, 35888, 35903, 35917, 35932, 35947, 35962, 35977, 35992, 36007, 36022, 36037, 36052, 36067, 36082, 36097, 36112, 36127, 36141, 36156,
    36171, 36186, 36201, 36216, 36231, 36246, 36261, 36275, 36290, 36305, 36320, 36335, 36350, 36365, 36380, 36394, 36409, 36424, 36439, 36454, 36469, 36484, 36498, 36513, 36528, 36543, 36558, 36573, 36587, 36602, 36617, 36632,
    36647, 36662, 36676, 36691, 36706, 36721, 36736, 36750, 36765, 36780, 36795, 36810, 36824, 36839, 36854, 36869, 36883, 36898, 36913, 36928, 36943, 36957, 36972, 36987, 37002, 37016, 37031, 37046, 37061, 37075, 37090, 37105,
    37119, 37134, 37149, 37164, 37178, 37193, 37208, 37223, 37237, 37252, 37267, 37281, 37296, 37311, 37325, 37340, 37355, 37369, 37384, 37399, 37414, 37428, 37443, 37458, 37472, 37487, 37502, 37516, 37531, 37545, 37560, 37575,
    37589, 37604, 37619, 37633, 37648, 37663, 37677, 37692, 37706, 37721, 37736, 37750, 37765, 37779, 37794, 37809, 37823, 37838, 37852, 37867, 37882, 37896, 37911, 37925, 37940, 37955, 37969, 37984, 37998, 38013, 38027, 38042,
    38056, 38071, 38086, 38100, 38115, 38129, 38144, 38158, 38173, 38187, 38202, 38216, 38231, 38245, 38260, 38274, 38289, 38303, 38318, 38332, 38347, 38361, 38376, 38390, 38405, 38419, 38434, 38448, 38463, 38477, 38492, 38506,
    38521, 38535, 38550, 38564, 38578, 38593, 38607, 38622, 38636, 38651, 38665, 38679, 38694, 38708, 38723, 38737, 38752, 38766, 38780, 38795, 38809, 38824, 38838, 38852, 38867, 38881, 38896, 38910, 38924, 38939, 38953, 38967,
    38982, 38996, 39011, 39025, 39039, 39054, 39068, 39082, 39097, 39111, 39125, 39140, 39154, 39168, 39183, 39197, 39211, 39226, 39240, 39254, 39269, 39283, 39297, 39311, 39326, 39340, 39354, 39369, 39383, 39397, 39411, 39426,
    39440, 39454, 39469, 39483, 39497, 39511, 39526, 39540, 39554, 39568, 39583, 39597, 39611, 39625, 39640, 39654, 39668, 39682, 39696, 39711, 39725, 39739, 39753, 39768, 39782, 39796, 39810, 39824, 39839, 39853, 39867, 39881,
    39895, 39909, 39924, 39938, 39952, 39966, 39980, 39994, 40009, 40023, 40037, 40051, 40065, 40079, 40094, 40108, 40122, 40136, 40150, 40164, 40178, 40192, 40207, 40221, 40235, 40249, 40263, 40277, 40291, 40305, 40319, 40333,
    40347, 40362, 40376, 40390, 40404, 40418, 40432, 40446, 40460, 40474, 40488, 40502, 40516, 40530, 40544, 40558, 40572, 40586, 40601, 40615, 40629, 40643, 40657, 40671, 40685, 40699, 40713, 40727, 40741, 40755, 40769, 40783,
    40797, 40811, 40825, 40839, 40853, 40867, 40880, 40894, 40908, 40922, 40936, 40950, 40964, 40978, 40992, 41006, 41020, 41034, 41048, 41062, 41076, 41090, 41104, 41118, 41131, 41145, 41159, 41173, 41187, 41201, 41215, 41229,
    41243, 41257, 41270, 41284, 41298, 41312, 41326, 41340, 41354, 41368, 41381, 41395, 41409, 41423, 41437, 41451, 41464, 41478, 41492, 41506, 41520, 41534, 41547, 41561, 41575, 41589, 41603, 41617, 41630, 41644, 41658, 41672,
    41686, 41699, 41713, 41727, 41741, 41754, 41768, 41782, 41796, 41810, 41823, 41837, 41851, 41865, 41878, 41892, 41906, 41920, 41933, 41947, 41961, 41974, 41988, 42002, 42016, 42029, 42043, 42057, 42070, 42084, 42098, 42112,
    42125, 42139, 42153, 42166, 42180, 42194, 42207, 42221, 42235, 42248, 42262, 42276, 42289, 42303, 42317, 42330, 42344, 42358, 42371, 42385, 42398, 42412, 42426, 42439, 42453, 42467, 42480, 42494, 42507, 42521, 42535, 42548,
    42562, 42575, 42589, 42602, 42616, 42630, 42643, 42657, 42670, 42684, 42697, 42711, 42725, 42738, 42752, 42765, 42779, 42792, 42806, 42819, 42833, 42846, 42860, 42873, 42887, 42900, 42914, 42928, 42941, 42955, 42968, 42981,
    42995, 43008, 43022, 43035, 43049, 43062, 43076, 43089, 43103, 43116, 43130, 43143, 43157, 43170, 43184, 43197, 43210, 43224, 43237, 43251, 43264, 43278, 43291, 43304, 43318, 43331, 43345, 43358, 43371, 43385, 43398, 43412,
    43425, 43438, 43452, 43465, 43478, 43492, 43505, 43519, 43532, 43545, 43559, 43572, 43585, 43599, 43612, 43625, 43639, 43652, 43665, 43679, 43692, 43705, 43719, 43732, 43745, 43759, 43772, 43785, 43798, 43812, 43825, 43838,
    43852, 43865, 43878, 43891, 43905, 43918, 43931, 43945, 43958, 43971, 43984, 43998, 44011, 44024, 44037, 44051, 44064, 44077, 44090, 44103, 44117, 44130, 44143, 44156, 44169, 44183, 44196, 44209, 44222, 44235, 44249, 44262,
    44275, 44288, 44301, 44314, 44328, 44341, 44354, 44367, 44380, 44393, 44407, 44420, 44433, 44446, 44459, 44472, 44485, 44499, 44512, 44525, 44538, 44551, 44564, 44577, 44590, 44603, 44616, 44630, 44643, 44656, 44669, 44682,
    44695, 44708, 44721, 44734, 44747, 44760, 44773, 44786, 44799, 44812, 44825, 44839, 44852, 44865, 44878, 44891, 44904, 44917, 44930, 44943, 44956, 44969, 44982, 44995, 45008, 45021, 45034, 45047, 45060, 45073, 45086, 45099,
    45112, 45124, 45137, 45150, 45163, 45176, 45189, 45202, 45215, 45228, 45241, 45254, 45267, 45280, 45293, 45306, 45318, 45331, 45344, 45357, 45370, 45383, 45396, 45409, 45422, 45435, 45447, 45460, 45473, 45486, 45499, 45512,
    45525, 45537, 45550, 45563, 45576, 45589, 45602, 45615, 45627, 45640, 45653, 45666, 45679, 45691, 45704, 45717, 45730, 45743, 45755, 45768, 45781, 45794, 45807, 45819, 45832, 45845, 45858, 45871, 45883, 45896, 45909, 45922,
    45934, 45947, 45960, 45973, 45985, 45998, 46011, 46023, 46036, 46049, 46062, 46074, 46087, 46100, 46112, 46125, 46138, 46150, 46163, 46176, 46189, 46201, 46214, 46227, 46239, 46252, 46265, 46277, 46290, 46303, 46315, 46328, 46353
};

static const uint16_t sr_cosine_table[45 * 64 + 1] PROGMEM = {
    65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65535, 65534, 65534, 65534, 65534, 65534, 65534, 65534, 65534, 65533, 65533, 65533,
    65533, 65533, 65533, 65533, 65532, 65532, 65532, 65532, 65532, 65531, 65531, 65531, 65531, 65531, 65530, 65530, 65530, 65530, 65529, 65529, 65529, 65529, 65528, 65528, 65528, 65528, 65527, 65527, 65527, 65526, 65526, 65526,
    65526, 65525, 65525, 65525, 65524, 65524, 65524, 65523, 65523, 65523, 65522, 65522, 65521, 65521, 65521, 65520, 65520, 65520, 65519, 65519, 65518, 65518, 65517, 65517, 65517, 65516, 65516, 65515, 65515, 65514, 65514, 65514,
    65513, 65513, 65512, 65512, 65511, 65511, 65510, 65510, 65509, 65509, 65508, 65508, 65507, 65507, 65506, 65505, 65505, 65504, 65504, 65503, 65503, 65502, 65502, 65501, 65500, 65500, 65499, 65499, 65498, 65497, 65497, 65496,
    65496, 65495, 65494, 65494, 65493, 65492, 65492, 65491, 65490, 65490, 65489, 65488, 65488, 65487, 65486, 65486, 65485, 65484, 65484, 65483, 65482, 65481, 65481, 65480, 65479, 65478, 65478, 65477, 65476, 65475, 65475, 65474,
    65473, 65472, 65472, 65471, 65470, 65469, 65468, 65468, 65467, 65466, 65465, 65464, 65463, 65463, 65462, 65461, 65460, 65459, 65458, 65457, 65457, 65456, 65455, 65454, 65453, 65452, 65451, 65450, 65449, 65448, 65448, 65447,
    65446, 65445, 65444, 65443, 65442, 65441, 65440, 65439, 65438, 65437, 65436, 65435, 65434, 65433, 65432, 65431, 65430, 65429, 65428, 65427, 65426, 65425, 65424, 65423, 65422, 65421, 65420, 65419, 65418, 65417, 65415, 65414,
    65413, 65412, 65411, 65410, 65409, 65408, 65407, 65406, 65404, 65403, 65402, 65401, 65400, 65399, 65398, 65396, 65395, 65394, 65393, 65392, 65390, 65389, 65388, 65387, 65386, 65384, 65383, 65382, 65381, 65380, 65378, 65377,
    65376, 65375, 65373, 65372, 65371, 65370, 65368, 65367, 65366, 65364, 65363, 65362, 65361, 65359, 65358, 65357, 65355, 65354, 65353, 65351, 65350, 65349, 65347, 65346, 65345, 65343, 65342, 65340, 65339, 65338, 65336, 65335,
    65333, 65332, 65331, 65329, 65328, 65326, 65325, 65324, 65322, 65321, 65319, 65318, 65316, 65315, 65313, 65312, 65310, 65309, 65307, 65306, 65304, 65303, 65301, 65300, 65298, 65297, 65295, 65294, 65292, 65291, 65289, 65288,
    65286, 65285, 65283, 65281, 65280, 65278, 65277, 65275, 65273, 65272, 65270, 65269, 65267, 65265, 65264, 65262, 65261, 65259, 65257, 65256, 65254, 65252, 65251, 65249, 65247, 65246, 65244, 65242, 65241, 65239, 65237, 65235,
    65234, 65232, 65230, 65229, 65227, 65225, 65223, 65222, 65220, 65218, 65216, 65215, 65213, 65211, 65209, 65208, 65206, 65204, 65202, 65200, 65199, 65197, 65195, 65193, 65191, 65189, 65188, 65186, 65184, 65182, 65180, 65178,
    65176, 65175, 65173, 65171, 65169, 65167, 65165, 65163, 65161, 65159, 65158, 65156, 65154, 65152, 65150, 65148, 65146, 65144, 65142, 65140, 65138, 65136, 65134, 65132, 65130, 65128, 65126, 65124, 65122, 65120, 65118, 65116,
    65114, 65112, 65110, 65108, 65106, 65104, 65102, 65100, 65098, 65096, 65094, 65092, 65090, 65088, 65085, 65083, 65081, 65079, 65077, 65075, 65073, 65071, 65069, 65066, 65064, 65062, 65060, 65058, 65056, 65054, 65051, 65049,
    65047, 65045, 65043, 65040, 65038, 65036, 65034, 65032, 65029, 65027, 65025, 65023, 65021, 65018, 65016, 65014, 65012, 65009, 65007, 65005, 65002, 65000, 64998, 64996, 64993, 64991, 64989, 64986, 64984, 64982, 64979, 64977,
    64975, 64972, 64970, 64968, 64965, 64963, 64961, 64958, 64956, 64954, 64951, 64949, 64946, 64944, 64942, 64939, 64937, 64934, 64932, 64930, 64927, 64925, 64922, 64920, 64917, 64915, 64913, 64910, 64908, 64905, 64903, 64900,
    64898, 64895, 64893, 64890, 64888, 64885, 64883, 64880, 64878, 64875, 64873, 64870, 64868, 64865, 64862, 64860, 64857, 64855, 64852, 64850, 64847, 64844, 64842, 64839, 64837, 64834, 64831, 64829, 64826, 64824, 64821, 64818,
    64816, 64813, 64810, 64808, 64805, 64802, 64800, 64797, 64794, 64792, 64789, 64786, 64784, 64781, 64778, 64775, 64773, 64770, 64767, 64765, 64762, 64759, 64756, 64754, 64751, 64748, 64745, 64743, 64740, 64737, 64734, 64731,
    64729, 64726, 64723, 64720, 64717, 64715, 64712, 64709, 64706, 64703, 64700, 64698, 64695, 64692, 64689, 64686, 64683, 64680, 64678, 64675, 64672, 64669, 64666, 64663, 64660, 64657, 64654, 64651, 64648, 64646, 64643, 64640,
    64637, 64634, 64631, 64628, 64625, 64622, 64619, 64616, 64613, 64610, 64607, 64604, 64601, 64598, 64595, 64592, 64589, 64586, 64583, 64580, 64577, 64574, 64571, 64568, 64565, 64561, 64558, 64555, 64552, 64549, 64546, 64543,
    64540, 64537, 64534, 64531, 64527, 64524, 64521, 64518, 64515, 64512, 64509, 64505, 64502, 64499, 64496, 64493, 64490, 64486, 64483, 64480, 64477, 64474, 64470, 64467, 64464, 64461, 64458, 64454, 64451, 64448, 64445, 64441,
    64438, 64435, 64432, 64428, 64425, 64422, 64418, 64415, 64412, 64409, 64405, 64402, 64399, 64395, 64392, 64389, 64385, 64382, 64379, 64375, 64372, 64369, 64365, 64362, 64359, 64355, 64352, 64348, 64345, 64342, 64338, 64335,
    64331, 64328, 64325, 64321, 64318, 64314, 64311, 64307, 64304, 64301, 64297, 64294, 64290, 64287, 64283, 64280, 64276, 64273, 64269, 64266, 64262, 64259, 64255, 64252, 64248, 64245, 64241, 64238, 64234, 64231, 64227, 64223,
    64220, 64216, 64213, 64209, 64206, 64202, 64198, 64195, 64191, 64188, 64184, 64180, 64177, 64173, 64169, 64166, 64162, 64159, 64155, 64151, 64148, 64144, 64140, 64137, 64133, 64129, 64126, 64122, 64118, 64115, 64111, 64107,
    64103, 64100, 64096, 64092, 64088, 64085, 64081, 64077, 64074, 64070, 64066, 64062, 64058, 64055, 64051, 64047, 64043, 64040, 64036, 64032, 64028, 64024, 64020, 64017, 64013, 64009, 64005, 64001, 63997, 63994, 63990, 63986,
    63982, 63978, 63974, 63970, 63967, 63963, 63959, 63955, 63951, 63947, 63943, 63939, 63935, 63931, 63927, 63923, 63920, 63916, 63912, 63908, 63904, 63900, 63896, 63892, 63888, 63884, 63880, 63876, 63872, 63868, 63864, 63860,
    63856, 63852, 63848, 63844, 63840, 63836, 63832, 63828, 63824, 63819, 63815, 63811, 63807, 63803, 63799, 63795, 63791, 63787, 63783, 63779, 63774, 63770, 63766, 63762, 63758, 63754, 63750, 63746, 63741, 63737, 63733, 63729,
    63725, 63721, 63716, 63712, 63708, 63704, 63700, 63695, 63691, 63687, 63683, 63679, 63674, 63670, 63666, 63662, 63657, 63653, 63649, 63645, 63640, 63636, 63632, 63628, 63623, 63619, 63615, 63610, 63606, 63602, 63597, 63593,
    63589, 63584, 63580, 63576, 63571, 63567, 63563, 63558, 63554, 63550, 63545, 63541, 63537, 63532, 63528, 63523, 63519, 63515, 63510, 63506, 63501, 63497, 63493, 63488, 63484, 63479, 63475, 63470, 63466, 63461, 63457, 63452,
    63448, 63444, 63439, 63435, 63430, 63426, 63421, 63417, 63412, 63408, 63403, 63399, 63394, 63389, 63385, 63380, 63376, 63371, 63367, 63362, 63358, 63353, 63348, 63344, 63339, 63335, 63330, 63325, 63321, 63316, 63312, 63307,
    63302, 63298, 63293, 63289, 63284, 63279, 63275, 63270, 63265, 63261, 63256, 63251, 63247, 63242, 63237, 63233, 63228, 63223, 63218, 63214, 63209, 63204, 63200, 63195, 63190, 63185, 63181, 63176, 63171, 63166, 63162, 63157,
    63152, 63147, 63142, 63138, 63133, 63128, 63123, 63118, 63114, 63109, 63104, 63099, 63094, 63089, 63085, 63080, 63075, 63070, 63065, 63060, 63056, 63051, 63046, 63041, 63036, 63031, 63026, 63021, 63016, 63012, 63007, 63002,
    62997, 62992, 62987, 62982, 62977, 62972, 62967, 62962, 62957, 62952, 62947, 62942, 62937, 62932, 62927, 62922, 62917, 62912, 62907, 62902, 62897, 62892, 62887, 62882, 62877, 62872, 62867, 62862, 62857, 62852, 62847, 62842,
    62837, 62832, 62827, 62821, 62816, 62811, 62806, 62801, 62796, 62791, 62786, 62781, 62775, 62770, 62765, 62760, 62755, 62750, 62745, 62739, 62734, 62729, 62724, 62719, 62714, 62708, 62703, 62698, 62693, 62688, 62682, 62677,
    62672, 62667, 62661, 62656, 62651, 62646, 62640, 62635, 62630, 62625, 62619, 62614, 62609, 62604, 62598, 62593, 62588, 62582, 62577, 62572, 62566, 62561, 62556, 62550, 62545, 62540, 62534, 62529, 62524, 62518, 62513, 62508,
    62502, 62497, 62492, 62486, 62481, 62475, 62470, 62465, 62459, 62454, 62448, 62443, 62437, 62432, 62427, 62421, 62416, 62410, 62405, 62399, 62394, 62388, 62383, 62377, 62372, 62366, 62361, 62355, 62350, 62344, 62339, 62333,
    62328, 62322, 62317, 62311, 62306, 62300, 62295, 62289, 62284, 62278, 62272, 62267, 62261, 62256, 62250, 62245, 62239, 62233, 62228, 62222, 62217, 62211, 62205, 62200, 62194, 62188, 62183, 62177, 62171, 62166, 62160, 62155,
    62149, 62143, 62137, 62132, 62126, 62120, 62115, 62109, 62103, 62098, 62092, 62086, 62080, 62075, 62069, 62063, 62058, 62052, 62046, 62040, 62034, 62029, 62023, 62017, 62011, 62006, 62000, 61994, 61988, 61982, 61977, 61971,
    61965, 61959, 61953, 61948, 61942, 61936, 61930, 61924, 61918, 61912, 61907, 61901, 61895, 61889, 61883, 61877, 61871, 61865, 61860, 61854, 61848, 61842, 61836, 61830, 61824, 61818, 61812, 61806, 61800, 61794, 61788, 61782,
    61776, 61770, 61765, 61759, 61753, 61747, 61741, 61735, 61729, 61723, 61717, 61711, 61705, 61699, 61692, 61686, 61680, 61674, 61668, 61662, 61656, 61650, 61644, 61638, 61632, 61626, 61620, 61614, 61608, 61602, 61595, 61589,
    61583, 61577, 61571, 61565, 61559, 61553, 61546, 61540, 61534, 61528, 61522, 61516, 61510, 61503, 61497, 61491, 61485, 61479, 61472, 61466, 61460, 61454, 61448, 61441, 61435, 61429, 61423, 61416, 61410, 61404, 61398, 61392,
    61385, 61379, 61373, 61366, 61360, 61354, 61348, 61341, 61335, 61329, 61322, 61316, 61310, 61303, 61297, 61291, 61285, 61278, 61272, 61266, 61259, 61253, 61246, 61240, 61234, 61227, 61221, 61215, 61208, 61202, 61195, 61189,
    61183, 61176, 61170, 61163, 61157, 61151, 61144, 61138, 61131, 61125, 61118, 61112, 61105, 61099, 61093, 61086, 61080, 61073, 61067, 61060, 61054, 61047, 61041, 61034, 61028, 61021, 61015, 61008, 61002, 60995, 60988, 60982,
    60975, 60969, 60962, 60956, 60949, 60943, 60936, 60929, 60923, 60916, 60910, 60903, 60896, 60890, 60883, 60877, 60870, 60863, 60857, 60850, 60843, 60837, 60830, 60823, 60817, 60810, 60804, 60797, 60790, 60783, 60777, 60770,
    60763, 60757, 60750, 60743, 60737, 60730, 60723, 60716, 60710, 60703, 60696, 60690, 60683, 60676, 60669, 60662, 60656, 60649, 60642, 60635, 60629, 60622, 60615, 60608, 60601, 60595, 60588, 60581, 60574, 60567, 60561, 60554,
    60547, 60540, 60533, 60526, 60519, 60513, 60506, 60499, 60492, 60485, 60478, 60471, 60464, 60458, 60451, 60444, 60437, 60430, 60423, 60416, 60409, 60402, 60395, 60388, 60381, 60374, 60368, 60361, 60354, 60347, 60340, 60333,
    60326, 60319, 60312, 60305, 60298, 60291, 60284, 60277, 60270, 60263, 60256, 60249, 60242, 60235, 60228, 60220, 60213, 60206, 60199, 60192, 60185, 60178, 60171, 60164, 60157, 60150, 60143, 60136, 60128, 60121, 60114, 60107,
    60100, 60093, 60086, 60079, 60071, 60064, 60057, 60050, 60043, 60036, 60028, 60021, 60014, 60007, 60000, 59993, 59985, 59978, 59971, 59964, 59957, 59949, 59942, 59935, 59928, 59920, 59913, 59906, 59899, 59891, 59884, 59877,
    59870, 59862, 59855, 59848, 59841, 59833, 59826, 59819, 59811, 59804, 59797, 59789, 59782, 59775, 59767, 59760, 59753, 59745, 59738, 59731, 59723, 59716, 59709, 59701, 59694, 59686, 59679, 59672, 59664, 59657, 59650, 59642,
    59635, 59627, 59620, 59612, 59605, 59598, 59590, 59583, 59575, 59568, 59560, 59553, 59545, 59538, 59531, 59523, 59516, 59508, 59501, 59493, 59486, 59478, 59471, 59463, 59456, 59448, 59441, 59433, 59425, 59418, 59410, 59403,
    59395, 59388, 59380, 59373, 59365, 59357, 59350, 59342, 59335, 59327, 59320, 59312, 59304, 59297, 59289, 59281, 59274, 59266, 59259, 59251, 59243, 59236, 59228, 59220, 59213, 59205, 59197, 59190, 59182, 59174, 59167, 59159,
    59151, 59144, 59136, 59128, 59121, 59113, 59105, 59097, 59090, 59082, 59074, 59066, 59059, 59051, 59043, 59035, 59028, 59020, 59012, 59004, 58997, 58989, 58981, 58973, 58965, 58958, 58950, 58942, 58934, 58926, 58919, 58911,
    58903, 58895, 58887, 58879, 58871, 58864, 58856, 58848, 58840, 58832, 58824, 58816, 58809, 58801, 58793, 58785, 58777, 58769, 58761, 58753, 58745, 58737, 58729, 58722, 58714, 58706, 58698, 58690, 58682, 58674, 58666, 58658,
    58650, 58642, 58634, 58626, 58618, 58610, 58602, 58594, 58586, 58578, 58570, 58562, 58554, 58546, 58538, 58530, 58522, 58514, 58506, 58498, 58490, 58481, 58473, 58465, 58457, 58449, 58441, 58433, 58425, 58417, 58409, 58401,
    58393, 58384, 58376, 58368, 58360, 58352, 58344, 58336, 58327, 58319, 58311, 58303, 58295, 58287, 58278, 58270, 58262, 58254, 58246, 58238, 58229, 58221, 58213, 58205, 58197, 58188, 58180, 58172, 58164, 58155, 58147, 58139,
    58131, 58122, 58114, 58106, 58098, 58089, 58081, 58073, 58064, 58056, 58048, 58040, 58031, 58023, 58015, 58006, 57998, 57990, 57981, 57973, 57965, 57956, 57948, 57940, 57931, 57923, 57915, 57906, 57898, 57890, 57881, 57873,
    57864, 57856, 57848, 57839, 57831, 57822, 57814, 57806, 57797, 57789, 57780, 57772, 57763, 57755, 57746, 57738, 57730, 57721, 57713, 57704, 57696, 57687, 57679, 57670, 57662, 57653, 57645, 57636, 57628, 57619, 57611, 57602,
    57594, 57585, 57577, 57568, 57560, 57551, 57542, 57534, 57525, 57517, 57508, 57500, 57491, 57482, 57474, 57465, 57457, 57448, 57439, 57431, 57422, 57414, 57405, 57396, 57388, 57379, 57370, 57362, 57353, 57345, 57336, 57327,
    57319, 57310, 57301, 57293, 57284, 57275, 57267, 57258, 57249, 57240, 57232, 57223, 57214, 57206, 57197, 57188, 57179, 57171, 57162, 57153, 57144, 57136, 57127, 57118, 57109, 57101, 57092, 57083, 57074, 57066, 57057, 57048,
    57039, 57030, 57022, 57013, 57004, 56995, 56986, 56977, 56969, 56960, 56951, 56942, 56933, 56924, 56916, 56907, 56898, 56889, 56880, 56871, 56862, 56853, 56844, 56836, 56827, 56818, 56809, 56800, 56791, 56782, 56773, 56764,
    56755, 56746, 56737, 56729, 56720, 56711, 56702, 56693, 56684, 56675, 56666, 56657, 56648, 56639, 56630, 56621, 56612, 56603, 56594, 56585, 56576, 56567, 56558, 56549, 56540, 56531, 56522, 56513, 56503, 56494, 56485, 56476,
    56467, 56458, 56449, 56440, 56431, 56422, 56413, 56404, 56395, 56385, 56376, 56367, 56358, 56349, 56340, 56331, 56322, 56312, 56303, 56294, 56285, 56276, 56267, 56257, 56248, 56239, 56230, 56221, 56212, 56202, 56193, 56184,
    56175, 56166, 56156, 56147, 56138, 56129, 56120, 56110, 56101, 56092, 56083, 56073, 56064, 56055, 56046, 56036, 56027, 56018, 56008, 55999, 55990, 55981, 55971, 55962, 55953, 55943, 55934, 55925, 55915, 55906, 55897, 55887,
    55878, 55869, 55859, 55850, 55841, 55831, 55822, 55813, 55803, 55794, 55785, 55775, 55766, 55756, 55747, 55738, 55728, 55719, 55709, 55700, 55691, 55681, 55672, 55662, 55653, 55643, 55634, 55624, 55615, 55606, 55596, 55587,
    55577, 55568, 55558, 55549, 55539, 55530, 55520, 55511, 55501, 55492, 55482, 55473, 55463, 55454, 55444, 55435, 55425, 55416, 55406, 55396, 55387, 55377, 55368, 55358, 55349, 55339, 55330, 55320, 55310, 55301, 55291, 55282,
    55272, 55262, 55253, 55243, 55234, 55224, 55214, 55205, 55195, 55185, 55176, 55166, 55156, 55147, 55137, 55127, 55118, 55108, 55098, 55089, 55079, 55069, 55060, 55050, 55040, 55031, 55021, 55011, 55002, 54992, 54982, 54972,
    54963, 54953, 54943, 54933, 54924, 54914, 54904, 54894, 54885, 54875, 54865, 54855, 54846, 54836, 54826, 54816, 54806, 54797, 54787, 54777, 54767, 54757, 54747, 54738, 54728, 54718, 54708, 54698, 54688, 54679, 54669, 54659,
    54649, 54639, 54629, 54619, 54610, 54600, 54590, 54580, 54570, 54560, 54550, 54540, 54530, 54520, 54511, 54501, 54491, 54481, 54471, 54461, 54451, 54441, 54431, 54421, 54411, 54401, 54391, 54381, 54371, 54361, 54351, 54341,
    54331, 54321, 54311, 54301, 54291, 54281, 54271, 54261, 54251, 54241, 54231, 54221, 54211, 54201, 54191, 54181, 54171, 54161, 54151, 54141, 54131, 54121, 54110, 54100, 54090, 54080, 54070, 54060, 54050, 54040, 54030, 54020,
    54009, 53999, 53989, 53979, 53969, 53959, 53949, 53938, 53928, 53918, 53908, 53898, 53888, 53877, 53867, 53857, 53847, 53837, 53827, 53816, 53806, 53796, 53786, 53776, 53765, 53755, 53745, 53735, 53724, 53714, 53704, 53694,
    53683, 53673, 53663, 53653, 53642, 53632, 53622, 53612, 53601, 53591, 53581, 53570, 53560, 53550, 53540, 53529, 53519, 53509, 53498, 53488, 53478, 53467, 53457, 53447, 53436, 53426, 53416, 53405, 53395, 53384, 53374, 53364,
    53353, 53343, 53333, 53322, 53312, 53301, 53291, 53281, 53270, 53260, 53249, 53239, 53229, 53218, 53208, 53197, 53187, 53176, 53166, 53155, 53145, 53135, 53124, 53114, 53103, 53093, 53082, 53072, 53061, 53051, 53040, 53030,
    53019, 53009, 52998, 52988, 52977, 52967, 52956, 52946, 52935, 52925, 52914, 52903, 52893, 52882, 52872, 52861, 52851, 52840, 52830, 52819, 52808, 52798, 52787, 52777, 52766, 52755, 52745, 52734, 52724, 52713, 52702, 52692,
    52681, 52670, 52660, 52649, 52639, 52628, 52617, 52607, 52596, 52585, 52575, 52564, 52553, 52543, 52532, 52521, 52510, 52500, 52489, 52478, 52468, 52457, 52446, 52436, 52425, 52414, 52403, 52393, 52382, 52371, 52360, 52350,
    52339, 52328, 52317, 52307, 52296, 52285, 52274, 52263, 52253, 52242, 52231, 52220, 52210, 52199, 52188, 52177, 52166, 52155, 52145, 52134, 52123, 52112, 52101, 52090, 52080, 52069, 52058, 52047, 52036, 52025, 52014, 52004,
    51993, 51982, 51971, 51960, 51949, 51938, 51927, 51916, 51906, 51895, 51884, 51873, 51862, 51851, 51840, 51829, 51818, 51807, 51796, 51785, 51774, 51763, 51752, 51741, 51730, 51720, 51709, 51698, 51687, 51676, 51665, 51654,
    51643, 51632, 51621, 51610, 51599, 51588, 51576, 51565, 51554, 51543, 51532, 51521, 51510, 51499, 51488, 51477, 51466, 51455, 51444, 51433, 51422, 51411, 51400, 51388, 51377, 51366, 51355, 51344, 51333, 51322, 51311, 51300,
    51289, 51277, 51266, 51255, 51244, 51233, 51222, 51211, 51199, 51188, 51177, 51166, 51155, 51144, 51132, 51121, 51110, 51099, 51088, 51076, 51065, 51054, 51043, 51032, 51020, 51009, 50998, 50987, 50975, 50964, 50953, 50942,
    50931, 50919, 50908, 50897, 50886, 50874, 50863, 50852, 50840, 50829, 50818, 50807, 50795, 50784, 50773, 50761, 50750, 50739, 50727, 50716, 50705, 50694, 50682, 50671, 50660, 50648, 50637, 50625, 50614, 50603, 50591, 50580,
    50569, 50557, 50546, 50535, 50523, 50512, 50500, 50489, 50478, 50466, 50455, 50443, 50432, 50421, 50409, 50398, 50386, 50375, 50363, 50352, 50341, 50329, 50318, 50306, 50295, 50283, 50272, 50260, 50249, 50237, 50226, 50214,
    50203, 50191, 50180, 50169, 50157, 50146, 50134, 50122, 50111, 50099, 50088, 50076, 50065, 50053, 50042, 50030, 50019, 50007, 49996, 49984, 49972, 49961, 49949, 49938, 49926, 49915, 49903, 49891, 49880, 49868, 49857, 49845,
    49833, 49822, 49810, 49799, 49787, 49775, 49764, 49752, 49740, 49729, 49717, 49706, 49694, 49682, 49671, 49659, 49647, 49636, 49624, 49612, 49601, 49589, 49577, 49566, 49554, 49542, 49530, 49519, 49507, 49495, 49484, 49472,
    49460, 49448, 49437, 49425, 49413, 49401, 49390, 49378, 49366, 49354, 49343, 49331, 49319, 49307, 49296, 49284, 49272, 49260, 49248, 49237, 49225, 49213, 49201, 49189, 49178, 49166, 49154, 49142, 49130, 49119, 49107, 49095,
    49083, 49071, 49059, 49048, 49036, 49024, 49012, 49000, 48988, 48976, 48964, 48953, 48941, 48929, 48917, 48905, 48893, 48881, 48869, 48857, 48845, 48834, 48822, 48810, 48798, 48786, 48774, 48762, 48750, 48738, 48726, 48714,
    48702, 48690, 48678, 48666, 48654, 48642, 48630, 48618, 48606, 48594, 48582, 48570, 48558, 48546, 48534, 48522, 48510, 48498, 48486, 48474, 48462, 48450, 48438, 48426, 48414, 48402, 48390, 48378, 48366, 48354, 48342, 48330,
    48318, 48306, 48294, 48281, 48269, 48257, 48245, 48233, 48221, 48209, 48197, 48185, 48173, 48160, 48148, 48136, 48124, 48112, 48100, 48088, 48076, 48063, 48051, 48039, 48027, 48015, 48003, 47990, 47978, 47966, 47954, 47942,
    47929, 47917, 47905, 47893, 47881, 47869, 47856, 47844, 47832, 47820, 47807, 47795, 47783, 47771, 47759, 47746, 47734, 47722, 47710, 47697, 47685, 47673, 47660, 47648, 47636, 47624, 47611, 47599, 47587, 47575, 47562, 47550,
    47538, 47525, 47513, 47501, 47488, 47476, 47464, 47451, 47439, 47427, 47414, 47402, 47390, 47377, 47365, 47353, 47340, 47328, 47316, 47303, 47291, 47279, 47266, 47254, 47241, 47229, 47217, 47204, 47192, 47179, 47167, 47155,
    47142, 47130, 47117, 47105, 47092, 47080, 47068, 47055, 47043, 47030, 47018, 47005, 46993, 46980, 46968, 46956, 46943, 46931, 46918, 46906, 46893, 46881, 46868, 46856, 46843, 46831, 46818, 46806, 46793, 46781, 46768, 46756,
    46743, 46731, 46718, 46705, 46693, 46680, 46668, 46655, 46643, 46630, 46618, 46605, 46593, 46580, 46567, 46555, 46542, 46530, 46517, 46504, 46492, 46479, 46467, 46454, 46441, 46429, 46416, 46404, 46391, 46378, 46366, 46353, 46328
};

// Convert a signed sine/cosine table value (16 fraction bits) to fixed-point.
// The magnitude is converted, rounding to nearest and the sign put back afterwards, so
// that sin(-a) == -sin(a): shifting a negative value right rounds the other way. The
// tables store 1.0 as 65535, which is turned back into exactly SR_FIXED_1.
static inline sr_fixed_t sr_maths_trig_convert(sr_fixed_t v)
{
    bool negative = v < 0;
    uint32_t m = (uint32_t)(negative ? -v : v);
    if (m == 65535) { m = 65536; }
    #if SR_FIXED_SHIFT < 16
    m = (m + ((uint32_t)1 << (16 - SR_FIXED_SHIFT - 1))) >> (16 - SR_FIXED_SHIFT);
    #elif SR_FIXED_SHIFT > 16
    m *= (uint32_t)1 << (SR_FIXED_SHIFT - 16);
    #endif
    return negative ? -(sr_fixed_t)m : (sr_fixed_t)m;
}

void sr_maths_trig(sr_fixed_t a, sr_fixed_t* sina, sr_fixed_t* cosa)
{
    assert(a >= 0 && a < SR_FIXED_360);
    assert(sina != NULL);
    assert(cosa != NULL);

    // Tables are indexed in 1/64ths of a degree.
    int32_t a_ = a >> (SR_FIXED_SHIFT - 6);

    int32_t t;

    if (a_ >= 315 * 64)
    { /* 2 PI - t */
        t = 360 * 64 - a_;

        *sina = -sr_sine_table[t];
        *cosa = sr_cosine_table[t];
    }
    else if (a_ >= 270 * 64)
    { /* 3 PI / 2 + t */
        t = a_ - 270 * 64;

        *sina = -sr_cosine_table[t];
        *cosa = sr_sine_table[t];
    }
    else if (a_ >= 225 * 64)
    { /* 3 PI / 2 - t */
        t = 270 * 64 - a_;

        *sina = -sr_cosine_table[t];
        *cosa = -sr_sine_table[t];
    }
    else if (a_ >= 180 * 64)
    { /* PI + t */
        t = a_ - 180 * 64;

        *sina = -sr_sine_table[t];
        *cosa = -sr_cosine_table[t];
    }
    else if (a_ >= 135 * 64)
    { /* PI - t */
        t = 180 * 64 - a_;

        *sina = sr_sine_table[t];
        *cosa = -sr_cosine_table[t];
    }
    else if (a_ >= 90 * 64)
    { /* PI / 2 + t */
        t = a_ - 90 * 64;

        *sina = sr_cosine_table[t];
        *cosa = -sr_sine_table[t];
    }
    else if (a_ >= 45 * 64)
    { /* PI / 2 - t */
        t = 90 * 64 - a_;

        *sina = sr_cosine_table[t];
        *cosa = sr_sine_table[t];
    }
    else
    { /* t: a_ is at least 0 (asserted), and every path sets both */
        t = a_;

        *sina = sr_sine_table[t];
        *cosa = sr_cosine_table[t];
    }

    *sina = sr_maths_trig_convert(*sina);
    *cosa = sr_maths_trig_convert(*cosa);
}

uint32_t sr_hash_string(const char* text)
{
    assert(text != NULL);
    uint32_t hash = 0x811c9dc5u;
    for (const uint8_t* p = (const uint8_t*)text; *p != 0; ++p)
    {
        hash = (hash ^ *p) * 0x01000193u;
    }
    return hash;
}

sr_fixed_t sr_maths_reciprocal_sqrt(sr_fixed_t n)
{
    assert(n >= 0);

    if (n <= 0) { return SR_FIXED_MAX; }

    // Quake's fast inverse square root, in fixed point: split n like a float into a power of two
    // and a normalised value, guess 1/sqrt of the normalised value from a straight line (what
    // Quake's magic constant amounts to), refine it with Newton-Raphson steps, and only then
    // scale it back by the power of two. The Newton steps run on the normalised values, so they
    // keep full precision whatever the size of n.
    #if SR_FIXED_SHIFT > 20
    #error "sr_maths_reciprocal_sqrt needs SR_FIXED_SHIFT <= 20"
    #endif

    // m = n << e is M = m / 2^32 in [0.25, 1). e has the same parity as SR_FIXED_SHIFT, so the
    // power of two left over, n / 2^SR_FIXED_SHIFT = M * 2^(32 - e - SR_FIXED_SHIFT), is even
    // and its square root is exact.
    const int32_t z = SR_CLZ32((uint32_t)n);
    const int32_t e = z - ((z ^ SR_FIXED_SHIFT) & 1);
    const uint32_t m = (uint32_t)n << e;

    // Initial guess y = 1/sqrt(M) in Q2.30: about 1.8017 - 0.8284 M for M in [0.5, 1), which is
    // within 2.3%; for M in [0.25, 0.5), the same line at 2M, times sqrt(2).
    const bool high = (m & 0x80000000u) != 0;
    uint32_t y = 1934530000u - (uint32_t)(((uint64_t)3557920000u * (high ? m : m << 1)) >> 34);
    if (!high)
    {
        y = (uint32_t)(((uint64_t)y * 3037000500u) >> 31);
    }

    // Each Newton step y = y (3 - M y^2) / 2 roughly doubles the correct bits. Two are enough
    // for results within one unit with shifts up to 12 (20.12 results go up to 64.0, 19 bits);
    // larger shifts, e.g. 16.16 with results up to 256.0, need a third.
    const int32_t steps = SR_FIXED_SHIFT <= 12 ? 2 : 3;
    for (int32_t i = 0; i < steps; ++i)
    {
        const uint32_t my = (uint32_t)(((uint64_t)m * y) >> 32);        // M y, Q2.30
        const uint32_t myy = (uint32_t)(((uint64_t)my * y) >> 30);      // M y^2, Q2.30, about 1
        y = (uint32_t)(((uint64_t)y * ((3u << 30) - myy)) >> 31);
    }

    // Scale back: the result is y * 2^SR_FIXED_SHIFT / 2^((32 - e - SR_FIXED_SHIFT) / 2), and
    // y has 30 fraction bits, so shift right by k with rounding. k is at least 1, and at most 31
    // for shifts of 10 or more. Smaller shifts can need more for large n, so they shift in
    // 64 bits, which a 32-bit core does with a much longer sequence.
    const int32_t k = 30 - SR_FIXED_SHIFT + (32 - e - SR_FIXED_SHIFT) / 2;
    #if SR_FIXED_SHIFT >= 10
    const uint32_t r = (y + ((uint32_t)1 << (k - 1))) >> k;
    #else
    const uint64_t r = ((uint64_t)y + ((uint64_t)1 << (k - 1))) >> k;
    #endif

    return r > (uint32_t)SR_FIXED_MAX ? SR_FIXED_MAX : (sr_fixed_t)r;
}

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

#endif // SR_BACKBUFFER_IMPLEMENTATION

/*
    zlib License

    Copyright (c) 2023-2026 Michael Steliaros

    This software is provided 'as-is', without any express or implied
    warranty. In no event will the authors be held liable for any damages
    arising from the use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
       claim that you wrote the original software. If you use this software
       in a product, an acknowledgment in the product documentation would be
       appreciated but is not required.
    2. Altered source versions must be plainly marked as such, and must not be
       misrepresented as being the original software.
    3. This notice may not be removed or altered from any source distribution.
*/
