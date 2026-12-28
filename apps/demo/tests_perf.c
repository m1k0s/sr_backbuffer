#include "tests.h"
#include "platform.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "cube.h"
#include "proggy_clean_8pt_7b.h"
#include "noto_sans_mono_regular_8pt_7b.h"
#include "minogram_6x10.h"
#include "nuklear_backbuffer.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
 * Performance suite: times the rasterizer's functions one at a time on fixed workloads,
 * then each scene of the app's frame, a whole frame, and presenting it, and ends with each
 * thread's stack use and the memory, where the platform and the display's allocators can tell
 * (platform_stack, platform_memory, sr_allocator_usage). The results go to
 * platform_log() as one line each, between "perf: begin" and "perf: end", so the same
 * build can be compared before and after a change (on the ESP32, read them off the serial
 * port).
 *
 * Every workload is generated from a fixed seed, so two builds draw exactly the same
 * shapes. Each benchmark draws its shapes over and over for PERF_TARGET_US, PERF_RUNS
 * times, and reports the best run's time per shape (per call, for the scenes).
 *
 * A banded display's backbuffer records what is drawn, and draws it a band at a time as the
 * display presents it. There each benchmark's time is recording it and replaying it into every
 * band, sending nothing, reported apart (perf_replay). Ops that present what they draw send it
 * to the screen, as they do on any display.
 *
 * -DPERF_ONLY=word runs only the benchmarks whose names contain the word (case matters), and
 * skips the others' timing, though not their setup: -DPERF_ONLY=bilinear.
 */

#ifdef PERF_ONLY
#define PERF_STRING_(x) #x
#define PERF_STRING(x)  PERF_STRING_(x)
#endif

#define PERF_SHAPES     64
#define PERF_TARGET_US  100000u
#define PERF_RUNS       3
#define PERF_POLY_MAX   16

typedef void (*perf_op_t)(sr_backbuffer_t* backbuffer, uint16_t index);

static uint32_t perf_seed;
static sr_display_t* perf_display;
static sr_backbuffer_t* perf_image;
static sr_backbuffer_t* perf_bitmap;
static sr_backbuffer_t* perf_pixmap;
static sr_fixed_t perf_sina;
static sr_fixed_t perf_cosa;

// How perf_run times an op on a banded display.
typedef enum
{
    perf_replay_batch,      // What a batch of calls (its shapes) recorded is replayed after it.
    perf_replay_each,       // After every call: for one that draws a triangle list, which a frame can record only once.
    perf_replay_none,       // The op presents what it draws, sent to the screen.
} perf_replay_t;
static perf_replay_t perf_replay = perf_replay_batch;

static void perf_send_nothing(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display); SR_UNUSED(pixels); SR_UNUSED(pitch); SR_UNUSED(x); SR_UNUSED(y); SR_UNUSED(w); SR_UNUSED(h);
}

// On a banded display, draws what has been recorded into every band, changed or not, sending
// nothing, and returns how long that took in microseconds. Elsewhere it draws what is deferred
// into the backbuffer, such as sr_3d_draw_mesh's meshes, sending nothing, and returns 0.
static uint32_t perf_replay_bands(void)
{
    const sr_display_send_t send = perf_display->send;
    perf_display->send = &perf_send_nothing;
    if (!sr_backbuffer_is_recording(perf_display->backbuffer))
    {
        sr_display_present(perf_display);
        perf_display->send = send;
        return 0;
    }
    const uint32_t start = platform_micros();
    sr_display_invalidate(perf_display);
    sr_display_present(perf_display);
    const uint32_t elapsed = platform_micros() - start;
    perf_display->send = send;
    return elapsed;
}

// The workload: one of these is filled in per benchmark.
static int16_t perf_rect[PERF_SHAPES][4];                    // x, y, w, h (or cx, cy, r for arcs)
static int16_t perf_tri[PERF_SHAPES][6];                     // integer vertices
static sr_fixed_t perf_vertex[PERF_SHAPES][3][5];            // { x, y, r, g, b } vertices
static int16_t perf_poly[PERF_SHAPES][PERF_POLY_MAX * 2];    // polygon coordinates
static uint16_t perf_poly_count;                             // points per polygon
static sr_pixel_argb_t perf_argb[PERF_SHAPES][4];            // tl, tr, bl, br
static sr_pixel_t perf_color[PERF_SHAPES];
static sr_fixed_t perf_angle[PERF_SHAPES][2];                // arc start and end

static uint32_t perf_random(void)
{
    perf_seed = perf_seed * 1664525u + 1013904223u;
    return perf_seed >> 8;
}

// A random integer in [lo, hi].
static int32_t perf_range(int32_t lo, int32_t hi)
{
    return lo + (int32_t)(perf_random() % (uint32_t)(hi - lo + 1));
}

// A random point: inside the scissor (minus a margin), or anywhere up to the margin past
// it when clipped.
static void perf_point(const sr_backbuffer_t* backbuffer, int32_t margin, bool clipped, int32_t* x, int32_t* y)
{
    if (clipped)
    {
        *x = perf_range(backbuffer->scissor_x0 - margin, backbuffer->scissor_x1 + margin);
        *y = perf_range(backbuffer->scissor_y0 - margin, backbuffer->scissor_y1 + margin);
    }
    else
    {
        // A shape too big to fit is centred on that axis.
        int32_t x0 = backbuffer->scissor_x0 + margin;
        int32_t x1 = backbuffer->scissor_x1 - margin;
        int32_t y0 = backbuffer->scissor_y0 + margin;
        int32_t y1 = backbuffer->scissor_y1 - margin;
        *x = x0 <= x1 ? perf_range(x0, x1) : (backbuffer->scissor_x0 + backbuffer->scissor_x1) / 2;
        *y = y0 <= y1 ? perf_range(y0, y1) : (backbuffer->scissor_y0 + backbuffer->scissor_y1) / 2;
    }
}

static void perf_log(const char* format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    const int length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    // A line too long for the buffer still ends one, rather than running into the next.
    if (length >= (int)sizeof(buffer)) { buffer[sizeof(buffer) - 2] = '\n'; }
    platform_log(buffer);
}

// Each thread's stack use so far and the memory, where the platform and the display's
// allocators can tell (platform_stack, platform_memory, sr_allocator_usage).
static void perf_log_memory(void)
{
    for (uint32_t thread = 0; thread < platform_thread_count(); ++thread)
    {
        platform_stack_t stack;
        if (platform_stack(thread, &stack))
        {
            perf_log("perf: stack thread %u used %u of %u bytes\n", (unsigned)thread, (unsigned)stack.used, (unsigned)stack.size);
        }
    }
    platform_memory_t memory;
    if (platform_memory(&memory))
    {
        perf_log("perf: memory system %u of %u KiB free, resident %u KiB, used %u KiB\n",
            (unsigned)(memory.system_free / 1024u), (unsigned)(memory.system_total / 1024u),
            (unsigned)(memory.resident / 1024u), (unsigned)(memory.used / 1024u));
    }
    // What the display's allocators hold, where they can tell: its pixels' only if they come from
    // another allocator.
    const sr_allocator_t* allocators[2] = { &perf_display->allocator, &perf_display->pixel_allocator };
    const char* names[2] = { "allocator", "pixel allocator" };
    const bool shared = allocators[1]->usage == allocators[0]->usage && allocators[1]->data.ptr == allocators[0]->data.ptr;
    for (uint32_t i = 0; i < (shared ? 1u : 2u); ++i)
    {
        sr_allocator_usage_t usage;
        if (!sr_allocator_usage(allocators[i], &usage)) { continue; }
        char pool[64] = "";
        if (usage.size != 0)
        {
            snprintf(pool, sizeof(pool), ", of %u KiB, largest free %u KiB", (unsigned)(usage.size / 1024u), (unsigned)(usage.largest / 1024u));
        }
        perf_log("perf: memory %s used %u KiB, peak %u KiB%s\n", names[i], (unsigned)(usage.used / 1024u), (unsigned)(usage.peak / 1024u), pool);
    }
}

// The rasterizer's own costs: one triangle drawn over and over with a scanline function
// that does nothing, so that what is timed is the triangle's setup and the rows it walks.
// Timing it at several heights separates the cost per triangle from the cost per row.
static sr_fixed_t perf_raster_vertex[3][2 + 6];
static uint16_t perf_raster_n;

static void perf_scanline_nothing(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t width, uint32_t n, const sr_fixed_t* a, const sr_fixed_t* a_step, sr_handle_t data)
{
    SR_UNUSED(backbuffer); SR_UNUSED(x); SR_UNUSED(y); SR_UNUSED(width); SR_UNUSED(n); SR_UNUSED(a); SR_UNUSED(a_step); SR_UNUSED(data);
}

static void perf_op_raster(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, perf_raster_n, perf_raster_vertex[0], perf_raster_vertex[1], perf_raster_vertex[2], &perf_scanline_nothing, (sr_handle_t){ .ptr = NULL });
}

// A triangle height rows tall and about 16 pixels wide, off the pixel grid, with n - 2
// attributes on a plane. Clipped, half of its rows are above the scissor and it overhangs
// the scissor's left side.
static void perf_raster_triangle(const sr_backbuffer_t* backbuffer, uint16_t n, int16_t height, bool clipped)
{
    const int32_t cx = clipped ? backbuffer->scissor_x0 : (backbuffer->scissor_x0 + backbuffer->scissor_x1) / 2;
    const int32_t top = clipped ? backbuffer->scissor_y0 - height / 2 : (backbuffer->scissor_y0 + backbuffer->scissor_y1 - height) / 2;
    static const sr_fixed_t dx[3] = { SR_FLOAT_TO_FIXED(-7.7f), SR_FLOAT_TO_FIXED(8.2f), SR_FLOAT_TO_FIXED(0.1f) };
    const sr_fixed_t dy[3] = { SR_FLOAT_TO_FIXED(0.4f), SR_FLOAT_TO_FIXED(0.6f), SR_INT32_TO_FIXED(height) + SR_FLOAT_TO_FIXED(0.3f) };
    perf_raster_n = n;
    for (int32_t k = 0; k < 3; ++k)
    {
        perf_raster_vertex[k][0] = SR_INT32_TO_FIXED(cx) + dx[k];
        perf_raster_vertex[k][1] = SR_INT32_TO_FIXED(top) + dy[k];
        for (int32_t j = 2; j < n; ++j)
        {
            perf_raster_vertex[k][j] = SR_INT32_TO_FIXED(17 * k + 5 * j);
        }
    }
}

// Which run of the suite this is (it repeats), for the progress shown on the screen.
static uint32_t perf_pass;

// Shows progress on the screen, untimed: the frame the last op drew, with the pass and the
// result's name in its top left corner, presented and sent before the next op is timed. A
// banded display keeps no frame, so there the op draws once more on black, unless it presents
// what it draws itself.
static void perf_show(sr_backbuffer_t* backbuffer, const char* name, perf_op_t op)
{
    sr_display_wait(perf_display);
    if (sr_backbuffer_is_recording(backbuffer))
    {
        const int16_t x0 = backbuffer->scissor_x0;
        const int16_t y0 = backbuffer->scissor_y0;
        const int16_t x1 = backbuffer->scissor_x1;
        const int16_t y1 = backbuffer->scissor_y1;
        sr_scissor_reset(backbuffer);
        sr_clear(backbuffer, SR_PIXEL_BLACK);
        sr_scissor(backbuffer, x0, y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1));
        if (perf_replay != perf_replay_none) { op(backbuffer, 0); }
        sr_display_invalidate(perf_display);
    }
    char text[96];
    snprintf(text, sizeof(text), "pass %d: %s", (int)perf_pass, name);
    const sr_font_t* font = &proggy_clean_8pt_7b;
    int16_t w;
    int16_t h;
    sr_font_text_size(font, (uint32_t)strlen(text), text, &w, &h);
    const int32_t x = backbuffer->scissor_x0;
    const int32_t y = backbuffer->scissor_y0;
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, (int16_t)(w + 4), (int16_t)(h + 2), SR_PIXEL_BLACK);
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(text), text, (int16_t)(x + 2), (int16_t)(y + 1 + font->baseline), w, h, font, SR_PIXEL_YELLOW);
    sr_display_present(perf_display);
    sr_display_wait(perf_display);
}

// Logs the best time per call (per shape) of op and returns it, in nanoseconds, then shows
// the name on the screen (perf_show). In SR_PROBES builds it then logs each probe that ran,
// over every run: its calls and mean SR_PROBE_TICKS() (cycles on the ESP32). perf_op times
// each call of op, which a probe within it can be read against. On a banded display, unless the op presents what it draws
// (perf_replay_none), the time is recording and replaying what was recorded (perf_replay_bands),
// and the line gives each part if anything was recorded.
// Returns the best run's time per shape in nanoseconds, or 0 for a benchmark PERF_ONLY skips.
static uint64_t perf_run(sr_backbuffer_t* backbuffer, const char* name, perf_op_t op, uint16_t shapes)
{
#ifdef PERF_ONLY
    if (strstr(name, PERF_STRING(PERF_ONLY)) == NULL)
    {
        return 0;
    }
#endif
    const bool replay = sr_backbuffer_is_recording(backbuffer) && perf_replay != perf_replay_none;
    bool replayed = false;
    sr_probes_reset();
    uint64_t best_ns = UINT64_MAX;
    uint64_t best_replay_ns = 0;
    for (int32_t run = 0; run < PERF_RUNS; ++run)
    {
        uint32_t ops = 0;
        uint32_t replay_us = 0;
        uint32_t start = platform_micros();
        uint32_t elapsed;
        do
        {
            // Calls that record nothing, such as a 3D prepare alone, have nothing to replay.
            uint32_t version = backbuffer->version;
            for (uint32_t i = 0; i < shapes; ++i)
            {
                SR_PROBE_BEGIN(perf_op);
                op(backbuffer, i);
                SR_PROBE_END(perf_op);
                if (replay && backbuffer->version != version && (perf_replay == perf_replay_each || i + 1 == shapes))
                {
                    replay_us += perf_replay_bands();
                    replayed = true;
                    version = backbuffer->version;
                }
            }
            ops += shapes;
            elapsed = platform_micros() - start;
        } while (elapsed < PERF_TARGET_US);

        uint64_t ns = (uint64_t)elapsed * 1000u / ops;
        if (ns < best_ns)
        {
            best_ns = ns;
            best_replay_ns = (uint64_t)replay_us * 1000u / ops;
        }
    }
    if (replayed)
    {
        const uint64_t record_ns = best_ns - best_replay_ns;
        perf_log("perf: %-24s %8d.%02d us (record %d.%02d, replay %d.%02d)\n", name, (int)(best_ns / 1000u), (int)(best_ns % 1000u / 10u),
            (int)(record_ns / 1000u), (int)(record_ns % 1000u / 10u), (int)(best_replay_ns / 1000u), (int)(best_replay_ns % 1000u / 10u));
    }
    else
    {
        perf_log("perf: %-24s %8d.%02d us\n", name, (int)(best_ns / 1000u), (int)(best_ns % 1000u / 10u));
    }
    const sr_probe_t* probe;
    for (uint32_t i = 0; (probe = sr_probe(i)) != NULL; ++i)
    {
        if (probe->calls != 0)
        {
            perf_log("perf: probe %s: %u calls, %u ticks each\n", probe->name, (unsigned)probe->calls, (unsigned)(probe->ticks / probe->calls));
        }
    }
    perf_show(backbuffer, name, op);
    return best_ns;
}

// perf_run for an op that presents what it draws, sent to the screen.
static uint64_t perf_run_presented(sr_backbuffer_t* backbuffer, const char* name, perf_op_t op, uint16_t shapes)
{
    const perf_replay_t replay = perf_replay;
    perf_replay = perf_replay_none;
    const uint64_t ns = perf_run(backbuffer, name, op, shapes);
    perf_replay = replay;
    return ns;
}

// Workloads.

static void perf_rects(const sr_backbuffer_t* backbuffer, int16_t w, int16_t h, bool clipped)
{
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        int32_t x;
        int32_t y;
        perf_point(backbuffer, (w > h ? w : h) / 2 + 1, clipped, &x, &y);
        perf_rect[i][0] = (int16_t)(x - w / 2);
        perf_rect[i][1] = (int16_t)(y - h / 2);
        perf_rect[i][2] = w;
        perf_rect[i][3] = h;
        perf_color[i] = sr_pack_pixel((uint8_t)perf_random(), (uint8_t)perf_random(), (uint8_t)perf_random());
    }
}

// Triangles with vertices within size of a centre; clipped ones overlap the scissor's edges.
static void perf_triangles(const sr_backbuffer_t* backbuffer, int16_t size, bool clipped)
{
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        int32_t cx;
        int32_t cy;
        perf_point(backbuffer, clipped ? size / 2 : size + 1, clipped, &cx, &cy);
        for (int32_t k = 0; k < 3; ++k)
        {
            // Subpixel vertices for the interpolated triangles, whole pixels for the flat ones.
            sr_fixed_t x = SR_INT32_TO_FIXED(cx - size) + (sr_fixed_t)(perf_random() % (uint32_t)SR_INT32_TO_FIXED(2 * size));
            sr_fixed_t y = SR_INT32_TO_FIXED(cy - size) + (sr_fixed_t)(perf_random() % (uint32_t)SR_INT32_TO_FIXED(2 * size));
            perf_vertex[i][k][0] = x;
            perf_vertex[i][k][1] = y;
            perf_vertex[i][k][2] = (sr_fixed_t)(perf_random() % (uint32_t)SR_FIXED_255);
            perf_vertex[i][k][3] = (sr_fixed_t)(perf_random() % (uint32_t)SR_FIXED_255);
            perf_vertex[i][k][4] = (sr_fixed_t)(perf_random() % (uint32_t)SR_FIXED_255);
            perf_tri[i][2 * k] = (int16_t)SR_FIXED_TO_INT32(x);
            perf_tri[i][2 * k + 1] = (int16_t)SR_FIXED_TO_INT32(y);
        }
        perf_color[i] = sr_pack_pixel((uint8_t)perf_random(), (uint8_t)perf_random(), (uint8_t)perf_random());
    }
}

// Regular polygons (step 1) or stars (step 2, self-intersecting) of a given radius.
static void perf_polygons(const sr_backbuffer_t* backbuffer, uint16_t points, uint16_t step, int16_t radius, bool clipped)
{
    perf_poly_count = points;
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        int32_t cx;
        int32_t cy;
        perf_point(backbuffer, clipped ? radius / 2 : radius + 1, clipped, &cx, &cy);
        sr_fixed_t start = SR_INT32_TO_FIXED((int32_t)(perf_random() % 360u));
        for (uint32_t k = 0; k < points; ++k)
        {
            sr_fixed_t a = (start + SR_INT32_TO_FIXED(360) * (int32_t)((k * step) % points) / points) % SR_FIXED_360;
            sr_fixed_t sina;
            sr_fixed_t cosa;
            sr_maths_trig(a, &sina, &cosa);
            perf_poly[i][2 * k] = (int16_t)(cx + SR_FIXED_TO_INT32(cosa * radius));
            perf_poly[i][2 * k + 1] = (int16_t)(cy + SR_FIXED_TO_INT32(sina * radius));
        }
        perf_color[i] = sr_pack_pixel((uint8_t)perf_random(), (uint8_t)perf_random(), (uint8_t)perf_random());
    }
}

static void perf_arcs(const sr_backbuffer_t* backbuffer, int16_t radius, int32_t degrees, bool clipped)
{
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        int32_t cx;
        int32_t cy;
        perf_point(backbuffer, clipped ? radius / 2 : radius + 1, clipped, &cx, &cy);
        perf_rect[i][0] = (int16_t)cx;
        perf_rect[i][1] = (int16_t)cy;
        perf_rect[i][2] = radius;
        perf_angle[i][0] = SR_INT32_TO_FIXED((int32_t)(perf_random() % 360u));
        perf_angle[i][1] = perf_angle[i][0] + SR_INT32_TO_FIXED(degrees);
        perf_color[i] = sr_pack_pixel((uint8_t)perf_random(), (uint8_t)perf_random(), (uint8_t)perf_random());
    }
}

// Corner colours: planar ones change the same way across the top as across the bottom.
static void perf_corner_colors(bool planar, uint8_t alpha)
{
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        uint32_t a = (uint32_t)alpha << 24;
        sr_pixel_argb_t left = a | (perf_random() & 0xffffffu);
        sr_pixel_argb_t right = a | (perf_random() & 0xffffffu);
        perf_argb[i][0] = left;
        perf_argb[i][1] = right;
        perf_argb[i][2] = planar ? left : (a | (perf_random() & 0xffffffu));
        perf_argb[i][3] = planar ? right : (a | (perf_random() & 0xffffffu));
    }
}

// Operations.

static void perf_op_clear(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_clear(backbuffer, SR_PIXEL_BLACK);
}

static void perf_op_fill_rect(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i]);
}

static void perf_op_fill_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], 12, perf_color[i]);
}

static void perf_op_fill_circle(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i]);
}

static void perf_op_fill_rect_rounded_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], 12, perf_color[i]);
}

static void perf_op_fill_circle_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_circle(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i]);
}

static void perf_op_draw_circle(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i]);
}

static void perf_op_draw_circle_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i]);
}

// Outlines 4 pixels thick, as Nuklear's renderer 1 draws its borders.
static void perf_op_draw_circle_thick(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i], .thickness = 4);
}

static void perf_op_draw_circle_thick_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_circle(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_color[i], .thickness = 4);
}

static void perf_op_draw_rect_rounded(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], 12, perf_color[i]);
}

static void perf_op_draw_rect_rounded_thick(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], 12, perf_color[i], .thickness = 4);
}

static void perf_op_draw_rect_rounded_thick_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_rect_rounded(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], 12, perf_color[i], .thickness = 4);
}

static void perf_op_fill_triangle(sr_backbuffer_t* backbuffer, uint16_t i)
{
    const int16_t* t = perf_tri[i];
    sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, t[0], t[1], t[2], t[3], t[4], t[5], perf_color[i]);
}

static void perf_op_fill_triangle_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    const int16_t* t = perf_tri[i];
    sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, t[0], t[1], t[2], t[3], t[4], t[5], perf_color[i]);
}

static void perf_op_interpolate_triangle_rgb(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_interpolate_triangle(backbuffer, SR_CLIP_CHECKED_NONE, 5, perf_vertex[i][0], perf_vertex[i][1], perf_vertex[i][2], &sr_interpolate_scanline_RGB, (sr_handle_t){ .ptr = NULL });
}

static void perf_op_draw_image(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_image, SR_PIXEL_WHITE);
}

static void perf_op_draw_image_bilinear(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_BILINEAR, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_image, SR_PIXEL_WHITE);
}

// Small sprites, a frame each from perf_sprite_frames: what a call costs beyond its pixels.
#define PERF_SPRITE_FRAME_PIXELS 16
static sr_sprite_sheet_t perf_sprite_frames;

static void perf_op_draw_sprite(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], &perf_sprite_frames, (uint16_t)(i % perf_sprite_frames.count));
}

// The same from a table (sr_sprite_sheet_t::frames), whose frames are 24 pixels wide and high with a
// border of 4 that the image leaves out: at their own size the same pixels are drawn.
#define PERF_SPRITE_TABLE_FRAMES 8
#define PERF_SPRITE_TABLE_BORDER 4
static sr_sprite_frame_t perf_sprite_table[PERF_SPRITE_TABLE_FRAMES];

static void perf_op_draw_sprite_scaled(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_sprite(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], &perf_sprite_frames, (uint16_t)(i % perf_sprite_frames.count), .w = perf_rect[i][2], .h = perf_rect[i][3]);
}

static void perf_op_fill_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_rect_multi_color(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_rect[i][3], perf_argb[i][0], perf_argb[i][1], perf_argb[i][2], perf_argb[i][3]);
}

static void perf_op_fill_polygon(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE, perf_poly[i], (uint16_t)(perf_poly_count * 2), perf_color[i]);
}

static void perf_op_fill_polygon_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_polygon(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_poly[i], (uint16_t)(perf_poly_count * 2), perf_color[i]);
}

static void perf_op_draw_polygon(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE, perf_poly[i], (uint16_t)(perf_poly_count * 2), perf_color[i]);
}

static void perf_op_draw_polygon_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_polygon(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_poly[i], (uint16_t)(perf_poly_count * 2), perf_color[i]);
}

static void perf_op_fill_arc(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_arc(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i]);
}

static void perf_op_fill_arc_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fill_arc(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i]);
}

static void perf_op_draw_arc(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_arc(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i]);
}

static void perf_op_draw_arc_thick(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_arc(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i], .thickness = 4);
}

static void perf_op_draw_arc_thick_aa(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_arc(backbuffer, SR_CLIP_CHECKED_NONE | SR_DRAW_ANTIALIAS, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i], .thickness = 4);
}

static void perf_op_draw_arc_closed(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_draw_arc_closed(backbuffer, SR_CLIP_CHECKED_NONE, perf_rect[i][0], perf_rect[i][1], perf_rect[i][2], perf_angle[i][0], perf_angle[i][1], perf_color[i]);
}

// The app's scenes, at a fixed angle and offset.
static void perf_op_shapes(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_shapes(backbuffer, perf_sina, perf_cosa, 0, 0); }
static void perf_op_bitmap(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_bitmap(backbuffer, perf_sina, perf_cosa, 0, 0, perf_bitmap); }
static void perf_op_pixmap(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_pixmap(backbuffer, perf_sina, perf_cosa, 0, 0, perf_pixmap); }
static void perf_op_text(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_text(backbuffer, perf_sina, perf_cosa, 0, 0, &proggy_clean_8pt_7b);
    test_text(backbuffer, -perf_sina, perf_cosa, 0, 0, &noto_sans_mono_regular_8pt_7b);
    test_text(backbuffer, perf_sina, -perf_cosa, 0, 0, &minogram_6x10);
}
static void perf_op_tris(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_tris(backbuffer, perf_sina, perf_cosa, 0, 0); }
static void perf_op_arcs(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_arcs(backbuffer, SR_INT32_TO_FIXED(30), 0, 0); }
static void perf_op_aa_shapes(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_aa_shapes(backbuffer, SR_INT32_TO_FIXED(30), 0, 0); }
static void perf_op_interpolation(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_interpolation(backbuffer, perf_sina, perf_cosa, 0, 0, false); }
static void perf_op_rect_multi_color(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_rect_multi_color(backbuffer, 0, 0); }
static void perf_op_lines(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_lines(backbuffer, perf_sina, perf_cosa, 0, 0); }
static void perf_op_3d(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_3d(backbuffer, perf_sina, perf_cosa, 0, 0); }
static void perf_op_3d_scissored(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    // Pushed against the scissor's corner, so that the scissor cuts most triangles (none
    // reaches a plane the 3D pipeline clips against).
    sr_fixed_t ox = SR_INT32_TO_FIXED((backbuffer->scissor_x1 - backbuffer->scissor_x0) / 3);
    sr_fixed_t oy = SR_INT32_TO_FIXED((backbuffer->scissor_y1 - backbuffer->scissor_y0) / 3);
    test_3d(backbuffer, perf_sina, perf_cosa, ox, oy);
}
static void perf_op_3d_scene(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_3d_scene(backbuffer, perf_sina, perf_cosa, 0, 0); }
// test_3d_scene ray-traced by picking (sr_3d_pick_mesh), a row of 4-pixel dots a call, the
// rows in turn down the backbuffer: a call is short, so a long trace lets other work in between.
#define PERF_TRACE_SPACING 4
static int32_t perf_trace_row = 0;
static uint32_t perf_trace_rays = 0;
static void perf_op_3d_scene_trace(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    const int32_t y = PERF_TRACE_SPACING / 2 + perf_trace_row * PERF_TRACE_SPACING;
    perf_trace_rays = test_3d_scene_trace(backbuffer, y, PERF_TRACE_SPACING, PERF_TRACE_SPACING);
    perf_trace_row = y + PERF_TRACE_SPACING < backbuffer->height ? perf_trace_row + 1 : 0;
}

// Picks a second: test_3d_scene ray-traced, as perf_op_3d_scene_trace traces it.
static void perf_picking(sr_backbuffer_t* backbuffer)
{
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, 1, &sr_run_serial);
    perf_trace_row = 0;
    const uint64_t ns = perf_run(backbuffer, "pick test_3d_scene, a row of rays", &perf_op_3d_scene_trace, 1);
    if (ns == 0)
    {
        return;
    }
    const uint64_t picks = (uint64_t)perf_trace_rays * 1000000000u / ns;
    perf_log("perf: %-24s %8u picks/s (%u rays a row)\n", "pick test_3d_scene", (unsigned)picks, (unsigned)perf_trace_rays);
}

// The part of test_3d_scene that draws nothing, which can overlap the last frame being sent.
static void perf_op_3d_scene_prepare(sr_backbuffer_t* backbuffer, uint16_t i) { SR_UNUSED(i); test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, 1, &sr_run_serial); }

static sr_3d_z_buffer_t* perf_z_buffer;

// Geometry throughput: sr_3d_prepare_mesh alone (transforming, culling, lighting and assembling
// the vertices, and copying each front-facing triangle into a triangle list), with nothing
// drawn. The mesh is a grid of PERF_GRID x PERF_GRID quads, a strip per row, facing a camera
// at the origin from 4 units away and filling about half the screen's height: every triangle
// is front-facing, or none when it is turned round. One normal per position, a uniformly
// scaled model (so lit in model space, as most of test_3d_scene's meshes are).
//
// Clipping: the same grid corrugated, its columns alternately 0.1 in front of and behind its
// plane, scaled by 0.1 and placed on the near plane. Every triangle spans two columns, so has a
// vertex on each side of the near plane and is clipped, and the corrugation is shallow enough
// that every triangle still faces the camera.
#define PERF_GRID 16
#define PERF_GRID_POSITIONS ((PERF_GRID + 1) * (PERF_GRID + 1))
#define PERF_GRID_STRIP_VERTICES (PERF_GRID * (PERF_GRID + 1) * 2)
#define PERF_GRID_TRIANGLES (PERF_GRID * PERF_GRID * 2)
#define PERF_GRID_RANGE_LOG2 1  // positions from -2 to 2
#define PERF_GRID_NEAR SR_FLOAT_TO_FIXED(0.3f)

// The grid's arrays, about 10 KB, are allocated (in PSRAM on the ESP32): as statics they
// would come out of the internal RAM the frame buffer needs, which has only a few KB to spare.
typedef struct
{
    int16_t positions[PERF_GRID_POSITIONS * 3];
    int16_t corrugated_positions[PERF_GRID_POSITIONS * 3];
    int8_t normals[PERF_GRID_POSITIONS * 3];
    uint16_t texcoords[PERF_GRID_POSITIONS * 2];
    uint16_t strips[PERF_GRID_STRIP_VERTICES];
    uint16_t strip_lengths[PERF_GRID];
} perf_grid_t;

static perf_grid_t* perf_grid;
static const uint8_t perf_grid_color[4] = { 200, 180, 160, 255 };
static sr_3d_submesh_t perf_grid_submesh;
static sr_3d_mesh_t perf_grid_mesh;
static sr_3d_mesh_t perf_corrugated_mesh;
static const sr_3d_mesh_t* perf_geometry_mesh; // The mesh perf_op_geometry prepares.
static sr_3d_material_t perf_grid_material;
static sr_backbuffer_t* perf_grid_texture;
static sr_3d_triangle_list_t* perf_grid_triangles;
static sr_3d_camera_t perf_grid_camera;
static sr_3d_transform_t perf_grid_model;
static sr_3d_lighting_t perf_grid_lighting;

// Builds the grid, its texture and triangle list, and the camera (once), or returns false.
static bool perf_grid_initialize(sr_backbuffer_t* backbuffer)
{
    if (perf_grid_triangles != NULL) { return true; }

    perf_grid = (perf_grid_t*)backbuffer->display->allocator.allocate(backbuffer->display->allocator.data, sizeof(perf_grid_t));
    if (perf_grid == NULL) { return false; }
    int16_t* perf_grid_positions = perf_grid->positions;
    int8_t* perf_grid_normals = perf_grid->normals;
    uint16_t* perf_grid_texcoords = perf_grid->texcoords;
    uint16_t* perf_grid_strips = perf_grid->strips;
    uint16_t* perf_grid_strip_lengths = perf_grid->strip_lengths;

    for (int32_t row = 0; row <= PERF_GRID; ++row)
    {
        for (int32_t column = 0; column <= PERF_GRID; ++column)
        {
            const int32_t i = row * (PERF_GRID + 1) + column;
            // x from -1.5 to 1.5, y from 1 down to -1, in the z = 0 plane, facing +z.
            perf_grid_positions[i * 3 + 0] = SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(-1.5f) + column * SR_FLOAT_TO_FIXED(3.0f) / PERF_GRID, PERF_GRID_RANGE_LOG2);
            perf_grid_positions[i * 3 + 1] = SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.0f) - row * SR_FLOAT_TO_FIXED(2.0f) / PERF_GRID, PERF_GRID_RANGE_LOG2);
            perf_grid_positions[i * 3 + 2] = 0;
            perf_grid->corrugated_positions[i * 3 + 0] = perf_grid_positions[i * 3 + 0];
            perf_grid->corrugated_positions[i * 3 + 1] = perf_grid_positions[i * 3 + 1];
            perf_grid->corrugated_positions[i * 3 + 2] = SR_3D_FIXED_TO_POSITION((column & 1) != 0 ? SR_FLOAT_TO_FIXED(-0.1f) : SR_FLOAT_TO_FIXED(0.1f), PERF_GRID_RANGE_LOG2);
            perf_grid_normals[i * 3 + 0] = 0;
            perf_grid_normals[i * 3 + 1] = 0;
            perf_grid_normals[i * 3 + 2] = 127;
            perf_grid_texcoords[i * 2 + 0] = (uint16_t)(column * 65535 / PERF_GRID);
            perf_grid_texcoords[i * 2 + 1] = (uint16_t)(row * 65535 / PERF_GRID);
        }
    }
    // Each row's strip goes top, bottom, top, bottom across the columns: the first triangle
    // (top left, bottom left, top right) winds counter-clockwise seen from +z.
    uint16_t* v = perf_grid_strips;
    for (int32_t row = 0; row < PERF_GRID; ++row)
    {
        for (int32_t column = 0; column <= PERF_GRID; ++column)
        {
            for (int32_t k = 0; k < 2; ++k)
            {
                *v++ = (uint16_t)((row + k) * (PERF_GRID + 1) + column);
            }
        }
        perf_grid_strip_lengths[row] = (PERF_GRID + 1) * 2;
    }
    perf_grid_submesh.strips = perf_grid_strips;
    perf_grid_submesh.strips_count = PERF_GRID_STRIP_VERTICES;
    perf_grid_submesh.strip_lengths = perf_grid_strip_lengths;
    perf_grid_submesh.strip_lengths_count = PERF_GRID;
    perf_grid_submesh.material = &perf_grid_material;
    perf_grid_mesh.positions = perf_grid_positions;
    perf_grid_mesh.vertices_count = PERF_GRID_POSITIONS;
    perf_grid_mesh.positions_range_log2 = PERF_GRID_RANGE_LOG2;
    perf_grid_mesh.normals = perf_grid_normals;
    perf_grid_mesh.texcoords0 = perf_grid_texcoords;
    for (uint32_t c = 0; c < 4; ++c) { perf_grid_mesh.color[c] = perf_grid_color[c]; }
    perf_grid_mesh.submeshes = &perf_grid_submesh;
    perf_grid_mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&perf_grid_mesh);
    perf_corrugated_mesh = perf_grid_mesh;
    perf_corrugated_mesh.positions = perf_grid->corrugated_positions;
    sr_3d_mesh_compute_extents(&perf_corrugated_mesh);

    perf_grid_texture = sr_pixmap_create(16, 16, NULL, backbuffer->display->allocator, backbuffer->display->allocator);
    if (perf_grid_texture == NULL) { return false; }
    sr_clear(perf_grid_texture, sr_pack_pixel(180, 140, 90));

    sr_3d_transform_identity(&perf_grid_camera.transform);
    perf_grid_camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) >> 1;
    perf_grid_camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) >> 1;
    sr_3d_perspective_init(&perf_grid_camera.projection, SR_FLOAT_TO_FIXED(50.0f), SR_FIXED_DIV(perf_grid_camera.half_width, perf_grid_camera.half_height), PERF_GRID_NEAR, SR_FLOAT_TO_FIXED(30.0f));

    // test_3d_scene's sunlight: turned 48.5 degrees to the left of +z, then 53 up.
    perf_grid_lighting.lights[0].color.r = SR_FIXED_1;
    perf_grid_lighting.lights[0].color.g = SR_FIXED_1;
    perf_grid_lighting.lights[0].color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_3d_transform_identity(&perf_grid_lighting.lights[0].transform);
    sr_maths_trig(SR_FLOAT_TO_FIXED(48.5f), &s, &c);
    sr_3d_transform_rotate_y(&perf_grid_lighting.lights[0].transform, -s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(53), &s, &c);
    sr_3d_transform_rotate_x(&perf_grid_lighting.lights[0].transform, -s, c);

    perf_grid_triangles = sr_3d_triangle_list_create(backbuffer->display->allocator, 1);
    return perf_grid_triangles != NULL;
}

static void perf_op_geometry(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_mesh(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, perf_geometry_mesh, NULL, &perf_grid_model);
}

// Times preparing the grid, flat or corrugated, with a material: lit (untextured), lit and
// textured, or unlit (SR_3D_TEXTURE_REPLACE), with a specular term or not, smooth or flat,
// affine or perspective-correct; and facing the camera or turned away from it.
static void perf_geometry(sr_backbuffer_t* backbuffer, const char* name, bool corrugated, bool textured, bool lit, bool specular, bool flat, uint8_t perspective, bool facing)
{
    const sr_fixed_t ambient = SR_FLOAT_TO_FIXED(0.4f);
    const sr_fixed_t shine = specular ? SR_FLOAT_TO_FIXED(0.5f) : 0;
    sr_3d_material_t material = {
        .emissive = { ambient, ambient, ambient },
        .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .specular = { shine, shine, shine },
        .shininess = SR_INT32_TO_FIXED(32),
        .diffuse_map = textured ? perf_grid_texture : NULL,
        .texture_blend = lit ? SR_3D_TEXTURE_MODULATE : SR_3D_TEXTURE_REPLACE,
        .shading = flat ? SR_3D_SHADE_FLAT : SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = perspective,
    };
    perf_grid_material = material;

    const sr_fixed_t scale = corrugated ? SR_FLOAT_TO_FIXED(0.1f) : SR_FIXED_1;
    sr_3d_placement_t place = { { 0, 0, corrugated ? -PERF_GRID_NEAR : SR_FLOAT_TO_FIXED(-4.0f) }, { 0, 0, 0, 0 }, { scale, scale, scale } };
    sr_3d_quaternion_rotation(&place.rotation, facing ? 0 : SR_INT32_TO_FIXED(180), 0, SR_FIXED_1, 0);
    sr_3d_transform_from_placement(&perf_grid_model, &place);
    perf_geometry_mesh = corrugated ? &perf_corrugated_mesh : &perf_grid_mesh;

    const uint64_t ns = perf_run(backbuffer, name, &perf_op_geometry, 1);
    if (ns == 0)
    {
        return;
    }
    if (corrugated)
    {
        perf_log("perf:   %u triangles, each clipped: %u ns a triangle\n", (unsigned)PERF_GRID_TRIANGLES, (unsigned)(ns / PERF_GRID_TRIANGLES));
#if SR_3D_PROFILE_COUNTERS
        sr_3d_profile_counters_reset();
        perf_op_geometry(backbuffer, 0);
        perf_log("perf:   counted: %d triangles, %d facing, %d clipped\n", (int)sr_3d_profile_counters.triangles, (int)sr_3d_profile_counters.facing, (int)sr_3d_profile_counters.clipped);
#endif
        return;
    }
    // Strip vertices are assembled (once per strip they are in) only for triangles that are
    // drawn, so a grid facing away assembles none.
    const uint64_t vertices = facing ? PERF_GRID_STRIP_VERTICES : 0;
    perf_log("perf:   %u positions, %u strip vertices, %u triangles: %u k positions/s, %u k vertices/s, %u k triangles/s\n",
        (unsigned)PERF_GRID_POSITIONS, (unsigned)vertices, (unsigned)PERF_GRID_TRIANGLES,
        (unsigned)(PERF_GRID_POSITIONS * UINT64_C(1000000) / ns), (unsigned)(vertices * UINT64_C(1000000) / ns), (unsigned)(PERF_GRID_TRIANGLES * UINT64_C(1000000) / ns));
}

static void perf_op_z_buffer_clear(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
}

static void perf_op_z_buffer_memset(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    memset(perf_z_buffer->depth, 0, sizeof(sr_3d_depth_t) * perf_z_buffer->width * perf_z_buffer->height);
}

// What a z-buffer clear costs on its own (test_3d and test_3d_scene do one each): the lazy
// one, which only resets the masks, and clearing every depth for comparison (what the
// segments being cleared as they are first written cost at most, together).
static void perf_z_buffer_clear(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL)
    {
        perf_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    }
    if (perf_z_buffer != NULL)
    {
        perf_run(backbuffer, "3d sr_3d_z_buffer_clear", &perf_op_z_buffer_clear, 1);
        perf_run(backbuffer, "3d z_buffer memset", &perf_op_z_buffer_memset, 1);
    }
}

static void perf_geometries(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL || !perf_grid_initialize(backbuffer)) { return; }
    const uint8_t affine = SR_3D_PERSPECTIVE_AFFINE;
    const uint8_t correct = SR_3D_PERSPECTIVE_CORRECT;
    perf_geometry(backbuffer, "3d geometry lit", false, false, true, false, false, affine, true);
    perf_geometry(backbuffer, "3d geometry lit specular", false, false, true, true, false, affine, true);
    perf_geometry(backbuffer, "3d geometry lit textured", false, true, true, false, false, affine, true);
    perf_geometry(backbuffer, "3d geometry flat", false, false, true, false, true, affine, true);
    perf_geometry(backbuffer, "3d geometry flat specular", false, false, true, true, true, affine, true);
    perf_geometry(backbuffer, "3d geometry unlit textured", false, true, false, false, false, affine, true);
    perf_geometry(backbuffer, "3d geometry facing away", false, false, true, false, false, affine, false);
    perf_geometry(backbuffer, "3d clip near lit", true, false, true, false, false, affine, true);
    perf_geometry(backbuffer, "3d clip near lit textured", true, true, true, false, false, affine, true);
    perf_geometry(backbuffer, "3d clip near lit textured perspective", true, true, true, false, false, correct, true);
    perf_geometry(backbuffer, "3d clip near flat specular", true, false, true, true, true, affine, true);
    perf_geometry(backbuffer, "3d clip near unlit textured perspective", true, true, false, false, false, correct, true);
    // Lit at each vertex by the sun and omni lights a unit in front of the grid, fading.
    for (uint32_t lamps = 1; lamps < SR_3D_MAX_LIGHTS; lamps += 2)
    {
        const sr_3d_lighting_t sunlit = perf_grid_lighting;
        for (uint32_t k = 1; k <= lamps; ++k)
        {
            sr_3d_light_t* lamp = &perf_grid_lighting.lights[k];
            sr_3d_transform_identity(&lamp->transform);
            sr_3d_transform_translate(&lamp->transform, (sr_fixed_t)k * SR_FIXED_1 - 2 * SR_FIXED_1, 0, -3 * SR_FIXED_1);
            lamp->color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1 / 2, SR_FIXED_1 / 4 };
            lamp->attenuation[0] = lamp->attenuation[2] = SR_FIXED_1;
            lamp->type = SR_3D_LIGHT_OMNI;
        }
        char name[64];
        snprintf(name, sizeof(name), "3d geometry lit, %u omni", (unsigned)lamps);
        perf_geometry(backbuffer, name, false, false, true, false, false, SR_3D_PERSPECTIVE_AFFINE, true);
        snprintf(name, sizeof(name), "3d geometry lit, %u omni, specular", (unsigned)lamps);
        perf_geometry(backbuffer, name, false, false, true, true, false, SR_3D_PERSPECTIVE_AFFINE, true);
        perf_grid_lighting = sunlit;
    }
}

// Smooth spans, as a floor in four corner colours draws them: a quad facing the camera,
// filling the screen's height and most of its width, prepared and drawn on this thread
// after a z-buffer clear. Its two triangles have long spans, so it times their pixels more
// than their set-up.
static const int16_t perf_quad_positions[12] = {
    SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(-1.5f), 1), SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.0f), 1), 0,
    SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(-1.5f), 1), SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(-1.0f), 1), 0,
    SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.5f), 1), SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.0f), 1), 0,
    SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(1.5f), 1), SR_3D_FIXED_TO_POSITION(SR_FLOAT_TO_FIXED(-1.0f), 1), 0,
};
static const int8_t perf_quad_normals[12] = { 0, 0, 127, 0, 0, 127, 0, 0, 127, 0, 0, 127 };
static const uint8_t perf_quad_colors[16] = { 200, 120, 60, 255, 90, 160, 70, 255, 70, 110, 190, 255, 180, 170, 150, 255 };
static const uint8_t perf_quad_vertex_colors[4] = { 0, 1, 2, 3 };
static const uint16_t perf_quad_texcoords[8] = { 0, 0, 0, 65535, 65535, 0, 65535, 65535 };
// Top left, bottom left, top right, bottom right: counter-clockwise seen from +z.
static const uint16_t perf_quad_strip[4] = { 0, 1, 2, 3 };
static const uint16_t perf_quad_strip_lengths[1] = { 4 };
static sr_3d_submesh_t perf_quad_submesh;
static sr_3d_mesh_t perf_quad_mesh;
static sr_3d_material_t perf_quad_material;
static sr_3d_transform_t perf_quad_model;

static void perf_op_fill(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_mesh(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, &perf_quad_mesh, NULL, &perf_quad_model);
    sr_3d_draw_triangle_list(perf_grid_triangles, backbuffer, .run = &sr_run_serial);
}

// The quad's depth alone, then the quad testing depth without writing it: every pixel tested
// against the depth there, as a material with SR_3D_DEPTH_WRITE_OFF draws over what came before.
static sr_3d_submesh_t perf_quad_depth_submesh;
static sr_3d_mesh_t perf_quad_depth_mesh;
static sr_3d_material_t perf_quad_depth_material;

// The quad's depth alone.
static void perf_op_fill_depth(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_mesh(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, &perf_quad_depth_mesh, NULL, &perf_quad_model);
    sr_3d_draw_triangle_list(perf_grid_triangles, backbuffer, .run = &sr_run_serial);
}

static void perf_op_fill_tested(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_mesh(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, &perf_quad_depth_mesh, NULL, &perf_quad_model);
    sr_3d_prepare_mesh(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, &perf_quad_mesh, NULL, &perf_quad_model);
    sr_3d_draw_triangle_list(perf_grid_triangles, backbuffer, .run = &sr_run_serial);
}

// What perf_fill and perf_fill_textured blend the quad's material by: its transparency, and
// SR_3D_BLEND_ADD or 0 (perf_fill_blended). 0 for opaque. perf_fill_textured's map, or NULL for
// the grid's (perf_fill_alpha).
static sr_fixed_t perf_fill_transparency;
static uint8_t perf_fill_blend;
static const sr_backbuffer_t* perf_fill_map;

// Times the quad's material as perf_op_fill does, or testing without writing (tested), with
// its depth written first (perf_op_fill_tested), blended as perf_fill_transparency and
// perf_fill_blend say.
static void perf_run_fill(sr_backbuffer_t* backbuffer, const char* name, bool tested)
{
    perf_quad_material.transparency = perf_fill_transparency;
    perf_quad_material.compositing |= perf_fill_blend;
    if (tested) { perf_quad_material.compositing |= SR_3D_DEPTH_WRITE_OFF; }
    perf_run(backbuffer, name, tested ? &perf_op_fill_tested : &perf_op_fill, 1);
}

static void perf_fill(sr_backbuffer_t* backbuffer, const char* name, uint8_t depth_mode)
{
    // Ambient alone: each vertex in its own colour, as an unlit floor.
    sr_3d_material_t material = {
        .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
        .compositing = depth_mode,
    };
    perf_quad_material = material;
    perf_run_fill(backbuffer, name, false);
}

// The same quad lit and textured (the grid's texture, modulated), so that nearly all the time
// is the lit-texture pixel loops: affine or perspective-correct, with a specular term or not,
// the texture opaque or keyed (by a key none of its texels match, so every pixel is drawn),
// testing and writing depth or testing alone (perf_run_fill).
static void perf_fill_textured(sr_backbuffer_t* backbuffer, const char* name, bool specular, uint8_t perspective, bool keyed, bool tested)
{
    const sr_fixed_t shine = specular ? SR_FLOAT_TO_FIXED(0.5f) : 0;
    sr_3d_material_t material = {
        .emissive = { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f) },
        .diffuse = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 },
        .specular = { shine, shine, shine },
        .shininess = SR_INT32_TO_FIXED(16),
        .diffuse_map = perf_fill_map != NULL ? perf_fill_map : perf_grid_texture,
        .texture_blend = SR_3D_TEXTURE_MODULATE,
        .texture_wrap = perf_quad_mesh.texcoords0_scale != 0 ? SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V : 0,
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = perspective,
    };
    perf_quad_material = material;
    if (keyed) { perf_grid_texture->type = (sr_backbuffer_type_t)(perf_grid_texture->type | sr_backbuffer_type_keyed); }
    perf_run_fill(backbuffer, name, tested);
    perf_grid_texture->type = (sr_backbuffer_type_t)(perf_grid_texture->type & ~sr_backbuffer_type_keyed);
}

// The quad's depth alone (perf_quad_depth_material), with map as its diffuse map: NULL, keyed
// or alpha, whose key or texels of alpha 0 are cut out of the depth.
static void perf_fill_depth(sr_backbuffer_t* backbuffer, const char* name, const sr_backbuffer_t* map)
{
    const sr_3d_material_t plain = perf_quad_depth_material;
    perf_quad_depth_material.diffuse_map = map;
    perf_quad_depth_material.perspective = SR_3D_PERSPECTIVE_CORRECT;
    perf_run(backbuffer, name, &perf_op_fill_depth, 1);
    perf_quad_depth_material = plain;
}

// The textured fills with alpha pixmaps (sr_backbuffer_type_alpha), every texel's alpha from 1
// to 254 so that every pixel blends: a 16x16 map as the grid's, alone and with a transparency,
// then a 256x256 one beside an opaque map of that size, walked down its columns (each pixel a
// row of texels on) and minified 3 times (repeated), the 32-bit texel's worst cases for the
// cache. Then the quad's depth alone: plain, keyed, and cut out by the alpha map. The large maps
// are allocated for these and freed after.
#define PERF_ALPHA_SMALL 16
#define PERF_ALPHA_LARGE 256
static const uint16_t perf_quad_texcoords_columns[8] = { 0, 0, 65535, 0, 0, 65535, 65535, 65535 };
static sr_alpha_texel_t perf_alpha_small_texels[PERF_ALPHA_SMALL * PERF_ALPHA_SMALL];

// The colour and alpha perf_fill_alpha's maps have at a texel.
static sr_alpha_texel_t perf_alpha_texel(uint32_t x, uint32_t y)
{
    return sr_alpha_texel((uint8_t)(x * 3u), (uint8_t)(y * 5u), (uint8_t)((x + y) * 2u), (uint8_t)(1u + (x * 7u + y * 13u) % 254u));
}

static void perf_fill_alpha(sr_backbuffer_t* backbuffer)
{
    const sr_backbuffer_type_t alpha_type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external);
    for (uint32_t y = 0; y < PERF_ALPHA_SMALL; ++y)
    {
        for (uint32_t x = 0; x < PERF_ALPHA_SMALL; ++x) { perf_alpha_small_texels[y * PERF_ALPHA_SMALL + x] = perf_alpha_texel(x, y); }
    }
    sr_backbuffer_t small = { .buffer = (uint8_t*)perf_alpha_small_texels, .width = PERF_ALPHA_SMALL, .height = PERF_ALPHA_SMALL, .pitch = PERF_ALPHA_SMALL * sizeof(sr_alpha_texel_t), .type = alpha_type };
    sr_scissor_reset(&small);

    perf_fill_map = &small;
    perf_fill_textured(backbuffer, "3d fill lit textured alpha", false, SR_3D_PERSPECTIVE_AFFINE, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective alpha", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective tested alpha", false, SR_3D_PERSPECTIVE_CORRECT, false, true);
    perf_fill_textured(backbuffer, "3d fill lit textured specular perspective alpha", true, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_transparency = SR_FIXED_1 / 2;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective alpha blended", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_transparency = 0;
    perf_fill_map = NULL;

    perf_fill_depth(backbuffer, "3d fill depth", NULL);
    perf_grid_texture->type = (sr_backbuffer_type_t)(perf_grid_texture->type | sr_backbuffer_type_keyed);
    perf_fill_depth(backbuffer, "3d fill depth keyed", perf_grid_texture);
    perf_grid_texture->type = (sr_backbuffer_type_t)(perf_grid_texture->type & ~sr_backbuffer_type_keyed);
    perf_fill_depth(backbuffer, "3d fill depth alpha", &small);

    // The large maps, down their columns, then minified.
    sr_allocator_t allocator = backbuffer->display->allocator;
    sr_alpha_texel_t* texels = (sr_alpha_texel_t*)allocator.allocate(allocator.data, sizeof(sr_alpha_texel_t) * PERF_ALPHA_LARGE * PERF_ALPHA_LARGE);
    sr_backbuffer_t* opaque = sr_pixmap_create(PERF_ALPHA_LARGE, PERF_ALPHA_LARGE, NULL, allocator, allocator);
    if (texels == NULL || opaque == NULL)
    {
        if (texels != NULL) { allocator.free(allocator.data, texels); }
        sr_backbuffer_destroy(opaque);
        platform_log("3d fill 256: no memory for its maps");
        return;
    }
    for (uint32_t y = 0; y < PERF_ALPHA_LARGE; ++y)
    {
        sr_pixel_t* row = (sr_pixel_t*)sr_backbuffer_row(opaque, (int32_t)y);
        for (uint32_t x = 0; x < PERF_ALPHA_LARGE; ++x)
        {
            const sr_alpha_texel_t texel = perf_alpha_texel(x, y);
            texels[y * PERF_ALPHA_LARGE + x] = texel;
            row[x] = sr_pack_pixel((uint8_t)(x * 3u), (uint8_t)(y * 5u), (uint8_t)((x + y) * 2u));
        }
    }
    sr_backbuffer_t large = { .buffer = (uint8_t*)texels, .width = PERF_ALPHA_LARGE, .height = PERF_ALPHA_LARGE, .pitch = PERF_ALPHA_LARGE * sizeof(sr_alpha_texel_t), .type = alpha_type };
    sr_scissor_reset(&large);
    perf_quad_mesh.texcoords0 = perf_quad_texcoords_columns;
    perf_fill_map = opaque;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 columns", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_map = &large;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 columns alpha", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_quad_mesh.texcoords0 = perf_quad_texcoords;
    perf_quad_mesh.texcoords0_scale = SR_INT32_TO_FIXED(3);
    perf_fill_map = opaque;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 minified", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_map = &large;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 minified alpha", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    // The same with mipmaps, in an image of their own, so that the entries above keep theirs, then
    // minified down the columns, where they save the most of the cache, with and without.
    perf_fill_map = opaque;
    perf_fill_textured(backbuffer, "3d fill lit textured 256 minified", false, SR_3D_PERSPECTIVE_AFFINE, false, false);
    perf_quad_mesh.texcoords0 = perf_quad_texcoords_columns;
    perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 columns minified", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_quad_mesh.texcoords0 = perf_quad_texcoords;
    sr_backbuffer_t* mipmapped = sr_pixmap_create(PERF_ALPHA_LARGE, PERF_ALPHA_LARGE, NULL, allocator, allocator, .mipmapped = true);
    if (mipmapped != NULL)
    {
        memcpy(mipmapped->buffer, opaque->buffer, (size_t)opaque->pitch * opaque->height);
        sr_pixmap_update_mipmaps(mipmapped);
        perf_fill_map = mipmapped;
        perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 minified mipmapped", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
        perf_fill_textured(backbuffer, "3d fill lit textured 256 minified mipmapped", false, SR_3D_PERSPECTIVE_AFFINE, false, false);
        perf_quad_mesh.texcoords0 = perf_quad_texcoords_columns;
        perf_fill_textured(backbuffer, "3d fill lit textured perspective 256 columns minified mipmapped", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
        perf_quad_mesh.texcoords0 = perf_quad_texcoords;
        sr_backbuffer_destroy(mipmapped);
    }
    perf_quad_mesh.texcoords0_scale = 0;
    perf_fill_map = NULL;
    sr_backbuffer_destroy(opaque);
    allocator.free(allocator.data, texels);
}

static void perf_fills(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL || !perf_grid_initialize(backbuffer)) { return; }
    perf_quad_submesh.strips = perf_quad_strip;
    perf_quad_submesh.strips_count = 4;
    perf_quad_submesh.strip_lengths = perf_quad_strip_lengths;
    perf_quad_submesh.strip_lengths_count = 1;
    perf_quad_submesh.material = &perf_quad_material;
    perf_quad_mesh.positions = perf_quad_positions;
    perf_quad_mesh.vertices_count = 4;
    perf_quad_mesh.positions_range_log2 = 1;
    perf_quad_mesh.normals = perf_quad_normals;
    perf_quad_mesh.colors = perf_quad_colors;
    perf_quad_mesh.colors_count = 4;
    perf_quad_mesh.vertex_colors = perf_quad_vertex_colors;
    perf_quad_mesh.texcoords0 = perf_quad_texcoords;
    perf_quad_mesh.submeshes = &perf_quad_submesh;
    perf_quad_mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&perf_quad_mesh);
    perf_quad_depth_material = (sr_3d_material_t){ .compositing = SR_3D_COLOR_WRITE_OFF };
    perf_quad_depth_submesh = perf_quad_submesh;
    perf_quad_depth_submesh.material = &perf_quad_depth_material;
    perf_quad_depth_mesh = perf_quad_mesh;
    perf_quad_depth_mesh.submeshes = &perf_quad_depth_submesh;
    sr_3d_placement_t place = { { 0, 0, SR_FLOAT_TO_FIXED(-2.2f) }, { 0, 0, 0, 0 }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } };
    sr_3d_quaternion_rotation(&place.rotation, 0, 0, SR_FIXED_1, 0);
    sr_3d_transform_from_placement(&perf_quad_model, &place);
    perf_fill(backbuffer, "3d fill smooth", 0);
    perf_fill(backbuffer, "3d fill smooth no depth", SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF);
    perf_fill_textured(backbuffer, "3d fill lit textured", false, SR_3D_PERSPECTIVE_AFFINE, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured keyed", false, SR_3D_PERSPECTIVE_AFFINE, true, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective keyed", false, SR_3D_PERSPECTIVE_CORRECT, true, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective tested", false, SR_3D_PERSPECTIVE_CORRECT, false, true);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective tested keyed", false, SR_3D_PERSPECTIVE_CORRECT, true, true);
    perf_fill_textured(backbuffer, "3d fill lit textured specular perspective", true, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured specular perspective keyed", true, SR_3D_PERSPECTIVE_CORRECT, true, false);

    // The same, blended over the clear (half see-through, or added): beside the opaque ones,
    // the cost of reading and blending each pixel.
    perf_fill_transparency = SR_FIXED_1 / 2;
    perf_fill(backbuffer, "3d fill smooth blended", 0);
    perf_fill(backbuffer, "3d fill smooth no depth blended", SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF);
    perf_fill_textured(backbuffer, "3d fill lit textured blended", false, SR_3D_PERSPECTIVE_AFFINE, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective blended", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective keyed blended", false, SR_3D_PERSPECTIVE_CORRECT, true, false);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective tested blended", false, SR_3D_PERSPECTIVE_CORRECT, false, true);
    perf_fill_textured(backbuffer, "3d fill lit textured specular perspective blended", true, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_transparency = 0;
    perf_fill_blend = SR_3D_BLEND_ADD;
    perf_fill(backbuffer, "3d fill smooth added", 0);
    perf_fill_textured(backbuffer, "3d fill lit textured perspective added", false, SR_3D_PERSPECTIVE_CORRECT, false, false);
    perf_fill_blend = 0;
    perf_fill_alpha(backbuffer);
}

// Sprites against the mesh they stand in for: a square of PERF_SPRITE_PIXELS a side, prepared
// and drawn on this thread after a z-buffer clear, as a sprite at its image's size, as one
// scaled up 2x from a quarter of the image, and as perf_fills' quad textured with the same
// image (unlit, affine). The image is keyed by a key no pixel of it matches, so every pixel is
// drawn and tested; then the same sprite opaque, faded and as an alpha pixmap, and the same quad
// opaque. Last, a frame of which only the middle PERF_SPRITE_MIDDLE pixels a side aren't keyed out,
// whole and from a table that leaves the rest out.
#define PERF_SPRITE_PIXELS 128
#define PERF_SPRITE_MIDDLE 48
static sr_3d_sprite_t perf_sprite;
static sr_sprite_sheet_t perf_sprite_sheet;
static sr_3d_sprite_instance_t perf_sprite_instance;
static const sr_fixed_t perf_sprite_z = SR_FLOAT_TO_FIXED(-2.2f);

static void perf_op_sprite(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_sprites(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_sprite_instance, 1);
    sr_3d_draw_triangle_list(perf_grid_triangles, backbuffer, .run = &sr_run_serial);
}

// Alpha pixmaps (sr_backbuffer_type_alpha) drawn as the unkeyed pixmap is, with the same rects, to
// time the blend against an opaque copy: the pixmap's colours with an alpha that varies over
// it but never reaches 0 or 255, so every pixel blends; then every alpha 255, which copies, and
// every alpha 0, which draws nothing. Its texels are allocated for these and freed after.
static void perf_alpha_pixmaps(sr_backbuffer_t* backbuffer, const sr_backbuffer_t* pixmap)
{
    const sr_allocator_t allocator = backbuffer->display->allocator;
    const uint32_t w = pixmap->width;
    const uint32_t h = pixmap->height;
    sr_alpha_texel_t* texels = (sr_alpha_texel_t*)allocator.allocate(allocator.data, sizeof(sr_alpha_texel_t) * w * h);
    if (texels == NULL) { return; }
    sr_backbuffer_t alpha = {
        .buffer = (uint8_t*)texels, .width = (uint16_t)w, .height = (uint16_t)h, .pitch = (uint16_t)(w * sizeof(sr_alpha_texel_t)),
        .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
    };
    sr_scissor_reset(&alpha);
    static const struct { const char* suffix; uint32_t alpha; } kinds[] = { { "", 0 }, { " alpha 255", 255 }, { " alpha 0", 256 } };
    for (uint32_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); ++k)
    {
        for (uint32_t y = 0; y < h; ++y)
        {
            const sr_pixel_t* row = (const sr_pixel_t*)(pixmap->buffer + (size_t)pixmap->pitch * y);
            for (uint32_t x = 0; x < w; ++x)
            {
                uint8_t r;
                uint8_t g;
                uint8_t b;
                sr_unpack_pixel(row[x], &r, &g, &b);
                const uint32_t a = kinds[k].alpha == 0 ? 1u + (x * 7u + y * 13u) % 254u : kinds[k].alpha & 0xffu;
                texels[y * w + x] = sr_alpha_texel(r, g, b, a);
            }
        }
        ++alpha.version;
        char name[48];
        perf_image = &alpha;
        perf_seed = 21; perf_rects(backbuffer, (int16_t)w, (int16_t)h, false);
        snprintf(name, sizeof(name), "sr_draw_image alpha 1x%s", kinds[k].suffix);
        perf_run(backbuffer, name, &perf_op_draw_image, PERF_SHAPES);
        perf_seed = 24; perf_rects(backbuffer, (int16_t)(w * 2), (int16_t)(h * 2), false);
        snprintf(name, sizeof(name), "sr_draw_image alpha 2x%s", kinds[k].suffix);
        perf_run(backbuffer, name, &perf_op_draw_image, PERF_SHAPES);
        snprintf(name, sizeof(name), "sr_draw_image alpha 2x bilinear%s", kinds[k].suffix);
        perf_run(backbuffer, name, &perf_op_draw_image_bilinear, PERF_SHAPES);
    }
    perf_image = NULL;
    allocator.free(allocator.data, texels);
}

static void perf_sprites(sr_backbuffer_t* backbuffer)
{
    // perf_fills set up the quad and the camera.
    if (perf_z_buffer == NULL || perf_quad_mesh.positions == NULL) { return; }
    sr_backbuffer_t* image = sr_pixmap_create(PERF_SPRITE_PIXELS, PERF_SPRITE_PIXELS, NULL, backbuffer->display->allocator, backbuffer->display->allocator);
    if (image == NULL) { return; }
    for (int32_t y = 0; y < PERF_SPRITE_PIXELS; y += 8)
    {
        for (int32_t x = 0; x < PERF_SPRITE_PIXELS; x += 8)
        {
            sr_fill_rect(image, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, 8, 8, ((x ^ y) & 8) != 0 ? sr_pack_pixel(200, 160, 90) : sr_pack_pixel(60, 90, 140));
        }
    }
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    image->key = sr_pack_pixel(255, 0, 255);

    // World units for PERF_SPRITE_PIXELS at the quad's distance.
    const sr_fixed_t side = SR_FIXED_DIV(SR_FIXED_MUL(SR_INT32_TO_FIXED(PERF_SPRITE_PIXELS), -perf_sprite_z), SR_FIXED_MUL(perf_grid_camera.projection.y_scale, perf_grid_camera.half_height));
    perf_sprite_instance.sprite = &perf_sprite;
    perf_sprite_instance.position[2] = perf_sprite_z;
    perf_sprite_instance.position[1] = -side / 2;
    perf_sprite.sheet = &perf_sprite_sheet;
    perf_sprite.anchor = SR_3D_SPRITE_BOTTOM;

    memset(&perf_sprite_sheet, 0, sizeof(perf_sprite_sheet));
    perf_sprite_sheet.image = image;
    perf_sprite.size[0] = 0;
    perf_sprite.size[1] = 0;
    perf_run(backbuffer, "3d sprite", &perf_op_sprite, 1);
    image->type = (sr_backbuffer_type_t)(image->type & ~sr_backbuffer_type_keyed);
    perf_run(backbuffer, "3d sprite opaque", &perf_op_sprite, 1);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    // Blended: the keyed sprite faded, then the image as an alpha pixmap whose alpha never
    // reaches 0 or 255, so every pixel blends, writing depth, not writing it, and added.
    perf_sprite_instance.fade = 100;
    perf_run(backbuffer, "3d sprite faded", &perf_op_sprite, 1);
    perf_sprite_instance.fade = 0;
    const sr_allocator_t allocator = backbuffer->display->allocator;
    sr_alpha_texel_t* texels = (sr_alpha_texel_t*)allocator.allocate(allocator.data, sizeof(sr_alpha_texel_t) * PERF_SPRITE_PIXELS * PERF_SPRITE_PIXELS);
    if (texels != NULL)
    {
        for (uint32_t y = 0; y < PERF_SPRITE_PIXELS; ++y)
        {
            const sr_pixel_t* row = (const sr_pixel_t*)sr_backbuffer_row(image, (int32_t)y);
            for (uint32_t x = 0; x < PERF_SPRITE_PIXELS; ++x)
            {
                uint8_t r;
                uint8_t g;
                uint8_t b;
                sr_unpack_pixel(row[x], &r, &g, &b);
                texels[y * PERF_SPRITE_PIXELS + x] = sr_alpha_texel(r, g, b, (uint8_t)(1u + (x * 7u + y * 13u) % 254u));
            }
        }
        sr_backbuffer_t alpha = {
            .buffer = (uint8_t*)texels, .width = PERF_SPRITE_PIXELS, .height = PERF_SPRITE_PIXELS, .pitch = PERF_SPRITE_PIXELS * sizeof(sr_alpha_texel_t),
            .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),
        };
        sr_scissor_reset(&alpha);
        perf_sprite_sheet.image = &alpha;
        perf_run(backbuffer, "3d sprite alpha", &perf_op_sprite, 1);
        perf_sprite.compositing = SR_3D_DEPTH_WRITE_OFF;
        perf_run(backbuffer, "3d sprite alpha tested", &perf_op_sprite, 1);
        perf_sprite.compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD;
        perf_run(backbuffer, "3d sprite alpha additive", &perf_op_sprite, 1);
        perf_sprite.compositing = 0;
        perf_sprite_sheet.image = image;
        allocator.free(allocator.data, texels);
    }

    perf_sprite_sheet.w = PERF_SPRITE_PIXELS / 2;
    perf_sprite_sheet.h = PERF_SPRITE_PIXELS / 2;
    perf_sprite.size[0] = side;
    perf_sprite.size[1] = side;
    perf_run(backbuffer, "3d sprite scaled 2x", &perf_op_sprite, 1);

    // The quad is 3 by 2 units.
    sr_3d_material_t material = {
        .diffuse_map = image,
        .texture_blend = SR_3D_TEXTURE_REPLACE,
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
        .perspective = SR_3D_PERSPECTIVE_AFFINE,
    };
    perf_quad_material = material;
    sr_3d_placement_t place = { { 0, 0, perf_sprite_z }, { 0, 0, 0, 0 }, { side / 3, side / 2, SR_FIXED_1 } };
    sr_3d_quaternion_rotation(&place.rotation, 0, 0, SR_FIXED_1, 0);
    sr_3d_transform_from_placement(&perf_quad_model, &place);
    perf_run(backbuffer, "3d sprite as a textured quad", &perf_op_fill, 1);
    image->type = (sr_backbuffer_type_t)(image->type & ~sr_backbuffer_type_keyed);
    perf_run(backbuffer, "3d sprite as a textured quad opaque", &perf_op_fill, 1);
    perf_run_fill(backbuffer, "3d sprite as a textured quad opaque tested", true);
    image->type = (sr_backbuffer_type_t)(image->type | sr_backbuffer_type_keyed);
    perf_run_fill(backbuffer, "3d sprite as a textured quad tested keyed", true);

    const int16_t edge = (PERF_SPRITE_PIXELS - PERF_SPRITE_MIDDLE) / 2;
    const int16_t far_edge = edge + PERF_SPRITE_MIDDLE;
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 0, 0, PERF_SPRITE_PIXELS, (uint16_t)edge, image->key);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 0, far_edge, PERF_SPRITE_PIXELS, (uint16_t)edge, image->key);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, 0, edge, (uint16_t)edge, PERF_SPRITE_MIDDLE, image->key);
    sr_fill_rect(image, SR_CLIP_CHECKED_NONE, far_edge, edge, (uint16_t)edge, PERF_SPRITE_MIDDLE, image->key);
    const sr_sprite_frame_t middle = { edge, edge, PERF_SPRITE_MIDDLE, PERF_SPRITE_MIDDLE, edge, edge };
    perf_sprite_sheet.w = PERF_SPRITE_PIXELS;
    perf_sprite_sheet.h = PERF_SPRITE_PIXELS;
    perf_run(backbuffer, "3d sprite empty edges", &perf_op_sprite, 1);
    perf_sprite_sheet.frames = &middle;
    perf_run(backbuffer, "3d sprite empty edges table", &perf_op_sprite, 1);
    perf_sprite_sheet.frames = NULL;

    sr_backbuffer_destroy(image);
}

// Where a 3D scene's time goes (SR_3D_PROFILE builds): each stage of sr_3d_draw_mesh in
// turn, the scene's z-buffer clear and 2D drawing included in every one, and the pixels
// the depth stage passes. And what one frame of it draws (SR_3D_PROFILE_COUNTERS builds).
static void perf_3d_breakdown(sr_backbuffer_t* backbuffer, const char* name, void (*op)(sr_backbuffer_t*, uint16_t))
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(name);
    SR_UNUSED(op);
#if SR_3D_PROFILE
    static const struct { sr_3d_profile_stage_t stage; const char* name; } stages[] = {
        { sr_3d_profile_transform, "to transform" },
        { sr_3d_profile_assemble, "to cull+light" },
        { sr_3d_profile_rasterize, "to rasterize" },
        { sr_3d_profile_depth, "to depth test" },
        { sr_3d_profile_full, "to write pixels" },
    };
    char label[96];
    for (uint32_t i = 0; i < sizeof(stages) / sizeof(stages[0]); ++i)
    {
        sr_3d_profile_stage = stages[i].stage;
        snprintf(label, sizeof(label), "%s %s", name, stages[i].name);
        perf_run(backbuffer, label, op, 1);
    }

    sr_3d_profile_written = 0;
    sr_3d_profile_stage = sr_3d_profile_depth;
    op(backbuffer, 0);
    perf_replay_bands();
    sr_3d_profile_stage = sr_3d_profile_full;
    perf_log("perf: %s written: %d pixels (passed depth, or had no depth test)\n", name, (int)sr_3d_profile_written);
#endif

#if SR_3D_PROFILE_COUNTERS
    sr_3d_profile_counters_reset();
    op(backbuffer, 0);
    perf_replay_bands();
    const sr_3d_profile_counters_t* c = &sr_3d_profile_counters;
    perf_log("perf: %s counts: %d meshes (%d culled by their boxes, %d in view), %d triangles (%d facing, %d clipped, %d flat; %d drawn small, %d big), %d vertices (%d lit, %d specular)\n",
        name, (int)c->meshes, (int)c->meshes_culled, (int)c->meshes_in_view, (int)c->triangles, (int)c->facing, (int)c->clipped, (int)c->flat_triangles, (int)c->small_triangles, (int)c->big_triangles,
        (int)c->vertices, (int)c->lit_vertices, (int)c->specular_vertices);
    perf_log("perf: %s pixel counts: %d spans, %d pixels (%d textured, %d with no depth test, %d in untouched z segments), %d z segments cleared\n",
        name, (int)c->spans, (int)c->pixels, (int)c->textured, (int)c->untested, (int)c->untouched, (int)c->segments_cleared);

    // Pixels by scanline function, the ones used only.
    static const char* const kinds[] = { "zrgb", "zrgbuv", "zuv", "zrgb_flat", "zrgbuv_flat", "zrgbsuv", "zrgbsuv_flat", "z" };
    _Static_assert(sizeof(kinds) / sizeof(kinds[0]) == SR_3D_SCANLINE_KINDS, "a name for every scanline kind");
    static const char* const modes[4] = { "", " no_test", " no_write", " no_depth" };
    char line[256];
    int length = snprintf(line, sizeof(line), "perf: %s pixels by scanline:", name);
    for (int32_t kind = 0; kind < SR_3D_SCANLINE_KINDS; ++kind)
    {
        for (int32_t mode = 0; mode < 4; ++mode)
        {
            const uint32_t pixels = c->scanline_pixels[kind][mode];
            if (pixels != 0 && length >= 0 && length < (int)sizeof(line))
            {
                length += snprintf(line + length, sizeof(line) - (size_t)length, " %s%s %d,", kinds[kind], modes[mode], (int)pixels);
            }
        }
    }
    if (length > 0 && length < (int)sizeof(line) && line[length - 1] == ',') { line[length - 1] = '\0'; }
    perf_log("%s\n", line);
#endif
}

static void perf_op_frame(sr_backbuffer_t* backbuffer, uint16_t i)
{
    // What the app renders each frame (without Nuklear and the fps counter).
    sr_clear(backbuffer, sr_pack_pixel(50, 60, 60));
    perf_op_shapes(backbuffer, i);
    perf_op_bitmap(backbuffer, i);
    perf_op_pixmap(backbuffer, i);
    perf_op_text(backbuffer, i);
    perf_op_tris(backbuffer, i);
    perf_op_arcs(backbuffer, i);
    perf_op_interpolation(backbuffer, i);
    perf_op_rect_multi_color(backbuffer, i);
    perf_op_lines(backbuffer, i);
    perf_op_3d(backbuffer, i);
}

// Presenting a frame until it has been sent (sr_display_present can return before).
static void perf_op_present(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_display_present(perf_display);
    sr_display_wait(perf_display);
}

// Presenting a frame with test_3d_scene's next frame prepared while it is sent, as the app
// does: the longer of the two where present returns before the frame has been sent.
static void perf_op_present_overlapped(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_display_present(perf_display);
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, 1, &sr_run_serial);
    sr_display_wait(perf_display);
}

// A whole frame of test_3d_scene as the app draws it: prepared while the last frame is still
// being sent, then drawn and presented. Run over and over, it times a frame in the steady state.
// For the ops below: the bands test_3d_scene is drawn in and the jobs' runner (NULL: in turn,
// on this thread).
static uint16_t perf_bands = 1;
static sr_run_parallel_t perf_run_parallel = &sr_run_serial;

static void perf_op_present_overlapped_threads(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_display_present(perf_display);
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, perf_bands, perf_run_parallel);
    sr_display_wait(perf_display);
}

static void perf_op_3d_scene_prepare_banded(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, perf_bands, perf_run_parallel);
}

// test_3d_scene drawn in perf_bands bands, run by perf_run_parallel.
static void perf_op_3d_scene_bands(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, perf_bands, perf_run_parallel);
    test_3d_scene_draw(backbuffer, perf_run_parallel);
}

static void perf_op_frame_3d_scene(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_prepare(backbuffer, perf_sina, perf_cosa, 0, 0, perf_bands, perf_run_parallel);
    sr_display_wait(perf_display);
    test_3d_scene_draw(backbuffer, perf_run_parallel);
    sr_display_present(perf_display);
}

// A whole frame of test_3d_scene drawn a mesh at a time with sr_3d_draw_mesh, as an app that
// builds no triangle list draws it, then presented.
static void perf_op_frame_3d_scene_meshes(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_display_wait(perf_display);
    test_3d_scene_meshes(backbuffer, perf_sina, perf_cosa, 0, 0, perf_run_parallel, false, false);
    sr_display_present(perf_display);
}

// The same with the meshes drawn before sr_display_wait, which prepares them while the last
// frame is sent, as an app that clears with sr_3d_clear draws them.
static void perf_op_frame_3d_scene_meshes_waited(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_meshes(backbuffer, perf_sina, perf_cosa, 0, 0, perf_run_parallel, false, false);
    sr_display_wait(perf_display);
    sr_display_present(perf_display);
}

// The same with a depth pre-pass (SR_3D_COLOR_WRITE_OFF) of the meshes that write depth.
static void perf_op_frame_3d_scene_meshes_prepass(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_meshes(backbuffer, perf_sina, perf_cosa, 0, 0, perf_run_parallel, false, true);
    sr_display_wait(perf_display);
    sr_display_present(perf_display);
}

// The same led by sr_3d_clear, as such an app draws them: the clear is drawn with the meshes.
static void perf_op_frame_3d_scene_meshes_cleared(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_3d_scene_meshes(backbuffer, perf_sina, perf_cosa, 0, 0, perf_run_parallel, true, false);
    sr_display_wait(perf_display);
    sr_display_present(perf_display);
}

// A frame of test_3d_scene_staged before the wait, presented: everything drawn every frame, or
// staged (once, before the timing, in the first run) and the character alone drawn. The character
// turns 7 degrees a frame, as frames that didn't change would skip a banded display's bands.
static void perf_frame_3d_scene_staged(sr_backbuffer_t* backbuffer, bool staged)
{
    static uint32_t frame = 0;
    frame = (frame + 7u) % 360u;
    sr_fixed_t sina, cosa;
    sr_maths_trig(SR_INT32_TO_FIXED((int32_t)frame), &sina, &cosa);
    test_3d_scene_staged(backbuffer, sina, cosa, staged, perf_run_parallel);
    sr_display_wait(perf_display);
    sr_display_present(perf_display);
}

static void perf_op_frame_3d_scene_dense(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    perf_frame_3d_scene_staged(backbuffer, false);
}

static void perf_op_frame_3d_scene_staged(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    perf_frame_3d_scene_staged(backbuffer, true);
}

// test_3d_scene drawn in bands on all the platform's threads, with a few band counts, then
// its prepare with the app's bands (two per thread) and a presented frame of it drawn as the
// app draws it.
static void perf_3d_scene_threads(sr_backbuffer_t* backbuffer)
{
    const uint32_t threads = platform_thread_count();
    static const uint16_t per_thread[] = { 1, 2, 4, 8 };
    for (uint32_t k = 0; k < sizeof(per_thread) / sizeof(per_thread[0]); ++k)
    {
        perf_bands = (uint16_t)(threads * per_thread[k]);
        perf_run_parallel = &platform_run_parallel;
        char name[64];
        snprintf(name, sizeof(name), "scene test_3d_scene, %u bands on %u threads", (unsigned)perf_bands, (unsigned)threads);
        perf_run(backbuffer, name, &perf_op_3d_scene_bands, 1);
    }
    perf_bands = (uint16_t)(threads * 2);
    perf_run(backbuffer, "scene test_3d_scene prepare, on all threads", &perf_op_3d_scene_prepare_banded, 1);
    perf_run_presented(backbuffer, "sr_display_present + 3d scene prepare, on all threads", &perf_op_present_overlapped_threads, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene, presented, on all threads", &perf_op_frame_3d_scene, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene a mesh at a time, presented, on all threads", &perf_op_frame_3d_scene_meshes, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene a mesh at a time before the wait, presented, on all threads", &perf_op_frame_3d_scene_meshes_waited, 1);
    perf_run_presented(backbuffer, "frame sr_3d_clear + test_3d_scene a mesh at a time before the wait, presented, on all threads", &perf_op_frame_3d_scene_meshes_cleared, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene a mesh at a time with a depth pre-pass before the wait, presented, on all threads", &perf_op_frame_3d_scene_meshes_prepass, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene_staged drawn whole, presented, on all threads", &perf_op_frame_3d_scene_dense, 1);
    // Staged before the timing: its first frame stages, the ones timed don't.
    perf_frame_3d_scene_staged(backbuffer, true);
    perf_run_presented(backbuffer, "frame test_3d_scene_staged, presented, on all threads", &perf_op_frame_3d_scene_staged, 1);
    sr_display_wait(perf_display);
    perf_bands = 1;
    perf_run_parallel = &sr_run_serial;
}

// Many instances, most of them out of view: PERF_CRATES x PERF_CRATES cubes on a grid around
// the grid's camera (at the origin, looking down -z), which sees about a quarter of them, so
// that rejecting meshes whole shows. Prepared with sr_3d_prepare_meshes, on one thread or all.
#define PERF_CRATES 8
#define PERF_CRATE_SPACING SR_INT32_TO_FIXED(3)
static sr_3d_mesh_instance_t* perf_crates;
static sr_3d_triangle_list_t* perf_crates_triangles;          // One band, for one thread.
static sr_3d_triangle_list_t* perf_crates_triangles_threads;  // Two bands for each thread.
static sr_run_parallel_t perf_crates_run = &sr_run_serial;

static bool perf_crates_initialize(sr_backbuffer_t* backbuffer)
{
    if (perf_crates != NULL) { return true; }
    sr_allocator_t allocator = backbuffer->display->allocator;
    perf_crates_triangles = sr_3d_triangle_list_create(allocator, 1);
    perf_crates_triangles_threads = sr_3d_triangle_list_create(allocator, (uint16_t)(platform_thread_count() * 2));
    if (perf_crates_triangles == NULL || perf_crates_triangles_threads == NULL) { return false; }
    perf_crates = (sr_3d_mesh_instance_t*)allocator.allocate(allocator.data, sizeof(sr_3d_mesh_instance_t) * PERF_CRATES * PERF_CRATES);
    if (perf_crates == NULL) { return false; }
    for (int32_t row = 0; row < PERF_CRATES; ++row)
    {
        for (int32_t column = 0; column < PERF_CRATES; ++column)
        {
            sr_3d_mesh_instance_t* instance = &perf_crates[row * PERF_CRATES + column];
            instance->mesh = &cube_mesh;
            instance->material = NULL;
            instance->fog = NULL;
            instance->fade = 0;
            instance->submeshes = 0;
            instance->lighting = NULL;
            sr_3d_transform_identity(&instance->model);
            sr_3d_transform_translate(&instance->model, (column * 2 - (PERF_CRATES - 1)) * (PERF_CRATE_SPACING / 2), SR_FLOAT_TO_FIXED(-1.5f),
                (row * 2 - (PERF_CRATES - 1)) * (PERF_CRATE_SPACING / 2));
        }
    }
    return true;
}

static void perf_op_crates_prepare(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_triangle_list_t* list = perf_crates_run != &sr_run_serial ? perf_crates_triangles_threads : perf_crates_triangles;
    sr_3d_triangle_list_clear(list);
    sr_3d_prepare_meshes(list, backbuffer, perf_z_buffer, &perf_grid_camera, &perf_grid_lighting, perf_crates, PERF_CRATES * PERF_CRATES, .run = perf_crates_run);
}

static void perf_op_crates(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_clear(backbuffer, SR_PIXEL_BLACK);
    sr_3d_z_buffer_clear(perf_z_buffer);
    perf_op_crates_prepare(backbuffer, i);
    sr_3d_draw_triangle_list(perf_crates_run != &sr_run_serial ? perf_crates_triangles_threads : perf_crates_triangles, backbuffer, .run = perf_crates_run);
}

static void perf_crates_suite(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL || !perf_grid_initialize(backbuffer) || !perf_crates_initialize(backbuffer)) { return; }
    perf_crates_run = &sr_run_serial;
    perf_run(backbuffer, "scene crates 64", &perf_op_crates, 1);
    perf_run(backbuffer, "scene crates 64 prepare", &perf_op_crates_prepare, 1);
    // The same with the texture scaled and offset, whose vertices take sr_3d_uv_moved.
    static sr_3d_material_t moved;
    moved = *cube_mesh.submeshes[0].material;
    moved.texture_wrap = SR_3D_TEXTURE_REPEAT_U | SR_3D_TEXTURE_REPEAT_V;
    moved.texcoord_scale[0] = moved.texcoord_scale[1] = 2 * SR_FIXED_1;
    moved.texcoord_offset[0] = SR_FIXED_1 / 4;
    for (uint32_t i = 0; i < PERF_CRATES * PERF_CRATES; ++i) { perf_crates[i].material = &moved; }
    perf_run(backbuffer, "scene crates 64 texture moved prepare", &perf_op_crates_prepare, 1);
    for (uint32_t i = 0; i < PERF_CRATES * PERF_CRATES; ++i) { perf_crates[i].material = NULL; }
    perf_3d_breakdown(backbuffer, "crates 64", &perf_op_crates);
    perf_crates_run = &platform_run_parallel;
    perf_run(backbuffer, "scene crates 64, on all threads", &perf_op_crates, 1);
    perf_run(backbuffer, "scene crates 64 prepare, on all threads", &perf_op_crates_prepare, 1);
    perf_crates_run = &sr_run_serial;
}

// Particles (sr_3d_particles_t): a system of PERF_PARTICLES moved on by a frame of 1/60 s, then drawn
// where it is, small and added. The pixels are perf_sprites' to time: these are few.
#define PERF_PARTICLES 150
static sr_3d_particles_t* perf_particles;

static void perf_op_particles_advance(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_3d_particles_advance(perf_particles, SR_FIXED_1 / 60);
}

// The same, held by a node of a world, which works out where it is first.
static sr_3d_world_t* perf_particles_world;

static void perf_op_particles_node_advance(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_3d_world_advance(perf_particles_world, SR_FIXED_1 / 60);
}

static void perf_op_particles_draw(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_z_buffer_clear(perf_z_buffer);
    sr_3d_triangle_list_clear(perf_grid_triangles);
    sr_3d_prepare_sprites(perf_grid_triangles, backbuffer, perf_z_buffer, &perf_grid_camera, perf_particles->sprites, perf_particles->count);
    sr_3d_draw_triangle_list(perf_grid_triangles, backbuffer, .run = &sr_run_serial);
}

static void perf_particles_suite(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL) { return; }
    const sr_allocator_t allocator = backbuffer->display->allocator;
    sr_backbuffer_t* image = sr_pixmap_create(8, 8, NULL, allocator, allocator);
    if (image == NULL) { return; }
    sr_clear(image, sr_pack_pixel(60, 40, 20));
    const sr_sprite_sheet_t sheet = { .image = image };
    const sr_3d_sprite_t sprite = { .sheet = &sheet, .size = { SR_FIXED_1 / 8, SR_FIXED_1 / 8 }, .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
    // Twice the births that would keep it full, so that it stays so.
    const sr_3d_particles_emitter_t emitter = {
        .sprite = &sprite, .rate = SR_INT32_TO_FIXED(PERF_PARTICLES), .lifetime = SR_INT32_TO_FIXED(2), .lifetime_variation = SR_FIXED_1 / 2,
        .velocity = { 0, 2 * SR_FIXED_1, 0 }, .velocity_variation = { SR_FIXED_1, SR_FIXED_1 / 2, SR_FIXED_1 },
        .acceleration = { 0, -2 * SR_FIXED_1, 0 }, .scale_birth = SR_FIXED_1, .scale_death = SR_FIXED_1 / 2, .scale_variation = SR_FIXED_1 / 4, .fade_death = 255,
    };
    perf_particles = sr_3d_particles_create(&emitter, PERF_PARTICLES, 1, allocator);
    if (perf_particles != NULL)
    {
        perf_particles->transform.t[1] = -SR_FIXED_1;
        perf_particles->transform.t[2] = SR_INT32_TO_FIXED(-5);
        sr_3d_particles_advance(perf_particles, SR_INT32_TO_FIXED(3));
        char name[48];
        // Drawn first: how often the other runs, and so where it leaves them, varies.
        perf_replay = perf_replay_each;
        snprintf(name, sizeof(name), "particles draw %u", (unsigned)perf_particles->count);
        perf_run(backbuffer, name, &perf_op_particles_draw, 1);
        perf_replay = perf_replay_batch;
        snprintf(name, sizeof(name), "particles advance %u", (unsigned)perf_particles->count);
        perf_run(backbuffer, name, &perf_op_particles_advance, 1);
        sr_3d_particles_destroy(perf_particles);
        perf_particles = NULL;
    }
    perf_particles_world = sr_3d_world_create(NULL, allocator);
    if (perf_particles_world != NULL)
    {
        const sr_3d_node_particles_t held = { .emitter = emitter, .capacity = PERF_PARTICLES };
        if (sr_3d_world_node_add(perf_particles_world, SR_3D_NODE_KIND_PARTICLES, &held, perf_particles_world->root) != SR_3D_WORLD_NODE_NONE)
        {
            sr_3d_world_advance(perf_particles_world, SR_INT32_TO_FIXED(3));
            char name[48];
            snprintf(name, sizeof(name), "particles node advance %u", (unsigned)PERF_PARTICLES);
            perf_run(backbuffer, name, &perf_op_particles_node_advance, 1);
        }
        sr_3d_world_destroy(perf_particles_world);
        perf_particles_world = NULL;
    }
    sr_backbuffer_destroy(image);
}

// The scene graph (sr_3d_scene.h): what a world costs over the draws it makes. Each is drawn by
// sr_3d_world_draw() and by hand, with the same sr_3d calls in the same order from transforms
// worked out beforehand, so that the difference is the graph's. On a banded display it is all in
// the recording, as preparing and drawing the meshes are in the replay.
//
// The worlds are sized after the M3G corpus's files, the 75th percentile of them
// (105 nodes, 64 of them groups, 36 meshes) and the 90th (365, 208 and 100): clusters of
// PERF_GRAPH_CLUSTER crates, each crate three nodes, scattered at random before the camera.
//   root - camera, sun, cluster - instance - pivot (animated) - crate
// A crate is two submeshes of three faces. Blended, one of them is glass, so that each crate is
// drawn in two parts. The opaque ones are sorted front to back and the glass ones back to front, each
// from a random order. A draw keeps no order from the one before, so every frame costs what a camera cut does.
#define PERF_GRAPH_CLUSTER 8
#define PERF_GRAPH_MAX_CRATES 112

// A draw by hand.
typedef struct
{
    sr_3d_transform_t model;
    uint32_t submeshes;
    sr_fixed_t depth;       // Along the camera's +z axis: less is further away.
} perf_graph_draw_t;

static sr_3d_submesh_t perf_graph_submeshes[2];
static sr_3d_mesh_t perf_graph_crate;
static sr_3d_world_t* perf_graph_world;
static sr_3d_world_node_handle_t perf_graph_crates[PERF_GRAPH_MAX_CRATES]; // The instances.
static uint32_t perf_graph_crates_count;
static perf_graph_draw_t* perf_graph_draws;
static uint32_t perf_graph_draws_count;

static const sr_3d_material_t perf_graph_glass = { .emissive = { SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f) },
    .diffuse = { SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(0.7f), SR_FLOAT_TO_FIXED(0.7f) }, .transparency = SR_FIXED_1 / 2, .compositing = SR_3D_DEPTH_WRITE_OFF };

enum { PERF_GRAPH_INSTANCE, PERF_GRAPH_PIVOT, PERF_GRAPH_CRATE, PERF_GRAPH_CRATE_NODES };
static const sr_3d_node_t perf_graph_crate_nodes[PERF_GRAPH_CRATE_NODES] =
{
    [PERF_GRAPH_PIVOT] = { .parent = PERF_GRAPH_INSTANCE, .kind = SR_3D_NODE_KIND_GROUP },
    [PERF_GRAPH_CRATE] = { .parent = PERF_GRAPH_PIVOT, .kind = SR_3D_NODE_KIND_MESH },
};
// The pivot bobs up and turns a quarter, then comes back: 7 values a key frame.
static const sr_3d_node_channel_t perf_graph_channels[2] =
{
    { .node = PERF_GRAPH_PIVOT, .property = SR_3D_NODE_CHANNEL_TRANSLATION },
    { .node = PERF_GRAPH_PIVOT, .property = SR_3D_NODE_CHANNEL_ROTATION },
};
static const int32_t perf_graph_frames[2 * 7] =
{
    0, 0, 0, 0, 0, 0, SR_3D_QUATERNION_ONE,
    0, SR_FIXED_1 / 4, 0, 0, (int32_t)(0.382683 * SR_3D_QUATERNION_ONE), 0, (int32_t)(0.923880 * SR_3D_QUATERNION_ONE),
};
static const int32_t perf_graph_translations[2 * 3] = { 0, 0, 0, 0, SR_FIXED_1 / 4, 0 };
static const int32_t perf_graph_rotations[2 * 4] =
{
    0, 0, 0, SR_3D_QUATERNION_ONE,
    0, (int32_t)(0.382683 * SR_3D_QUATERNION_ONE), 0, (int32_t)(0.923880 * SR_3D_QUATERNION_ONE),
};
static const sr_3d_animation_clip_t perf_graph_clips[1] = { { .frames_per_second = 2 * SR_FIXED_1, .first_frame = 0, .frames_count = 2, .loops = true } };
static const sr_3d_prefab_animation_t perf_graph_animations[1] = { { .channels = perf_graph_channels, .frames = perf_graph_frames, .clips = perf_graph_clips,
    .channels_count = 2, .values_count = 7, .frames_count = 2, .clips_count = 1, .node = PERF_GRAPH_PIVOT } };
// The same, each channel an animation of its own, both played on the pivot.
static const sr_3d_prefab_animation_t perf_graph_split_animations[2] =
{
    { .channels = &perf_graph_channels[0], .frames = perf_graph_translations, .clips = perf_graph_clips, .channels_count = 1, .values_count = 3, .frames_count = 2, .clips_count = 1, .node = PERF_GRAPH_PIVOT },
    { .channels = &perf_graph_channels[1], .frames = perf_graph_rotations, .clips = perf_graph_clips, .channels_count = 1, .values_count = 4, .frames_count = 2, .clips_count = 1, .node = PERF_GRAPH_PIVOT },
};
static const sr_3d_mesh_t* const perf_graph_meshes[1] = { &perf_graph_crate };
static const sr_3d_prefab_t perf_graph_crate_prefab = { .nodes = perf_graph_crate_nodes, .meshes = perf_graph_meshes, .animations = perf_graph_animations,
    .nodes_count = PERF_GRAPH_CRATE_NODES, .meshes_count = 1, .animations_count = 1 };
static const sr_3d_prefab_t perf_graph_split_crate_prefab = { .nodes = perf_graph_crate_nodes, .meshes = perf_graph_meshes, .animations = perf_graph_split_animations,
    .nodes_count = PERF_GRAPH_CRATE_NODES, .meshes_count = 1, .animations_count = 2 };
static const sr_3d_node_camera_t perf_graph_camera = { .fovy = SR_INT32_TO_FIXED(50), .near = SR_FLOAT_TO_FIXED(0.3f), .far = SR_INT32_TO_FIXED(30), .scope = SR_3D_NODE_SCOPE_ALL };
static const sr_3d_node_light_t perf_graph_sun = { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .scope = SR_3D_NODE_SCOPE_ALL, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };

static void perf_graph_destroy(sr_allocator_t allocator)
{
    sr_3d_world_destroy(perf_graph_world);
    perf_graph_world = NULL;
    if (perf_graph_draws != NULL) { allocator.free(allocator.data, perf_graph_draws); }
    perf_graph_draws = NULL;
}

// Makes a world of clusters of crates, each an instance of a prefab. Returns false, with nothing kept, if there is no memory.
static bool perf_graph_create(sr_allocator_t allocator, uint32_t clusters_count, const sr_3d_prefab_t* prefab)
{
    perf_graph_crates_count = clusters_count * PERF_GRAPH_CLUSTER;
    assert(perf_graph_crates_count <= PERF_GRAPH_MAX_CRATES);
    const sr_3d_mesh_t* cube = &cube_mesh;
    perf_graph_crate = *cube;
    perf_graph_crate.submeshes = perf_graph_submeshes;
    perf_graph_crate.submeshes_count = 2;
    // A face is a strip of 4.
    for (uint32_t i = 0; i < 2; ++i)
    {
        perf_graph_submeshes[i] = cube->submeshes[0];
        perf_graph_submeshes[i].strips += i * 12;
        perf_graph_submeshes[i].strips_count = 12;
        perf_graph_submeshes[i].strip_lengths += i * 3;
        perf_graph_submeshes[i].strip_lengths_count = 3;
    }

    perf_graph_draws = (perf_graph_draw_t*)allocator.allocate(allocator.data, sizeof(perf_graph_draw_t) * perf_graph_crates_count * 2);
    perf_graph_world = sr_3d_world_create(NULL, allocator);
    bool made = perf_graph_draws != NULL && perf_graph_world != NULL;
    if (made)
    {
        sr_3d_world_t* world = perf_graph_world;
        world->clear = SR_3D_SCENE_CLEAR_COLOR;
        world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &perf_graph_camera, world->root);
        const sr_3d_world_node_handle_t sun = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &perf_graph_sun, world->root);
        made = world->camera != SR_3D_WORLD_NODE_NONE && sun != SR_3D_WORLD_NODE_NONE;
        if (made) { sr_3d_quaternion_rotation(&sr_3d_world_node(world, sun)->placement.rotation, SR_INT32_TO_FIXED(-50), SR_FIXED_1, 0, 0); }
        sr_3d_world_node_handle_t cluster = SR_3D_WORLD_NODE_NONE;
        perf_seed = 50;
        for (uint32_t i = 0; made && i < perf_graph_crates_count; ++i)
        {
            if (i % PERF_GRAPH_CLUSTER == 0)
            {
                cluster = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root);
                if (cluster == SR_3D_WORLD_NODE_NONE) { made = false; break; }
                sr_3d_world_node(world, cluster)->placement.position[1] = SR_FLOAT_TO_FIXED(-0.5f);
            }
            perf_graph_crates[i] = sr_3d_world_instantiate(world, prefab, cluster);
            if (perf_graph_crates[i] == SR_3D_WORLD_NODE_NONE) { made = false; break; }
            sr_3d_placement_t* placement = &sr_3d_world_node(world, perf_graph_crates[i])->placement;
            const int32_t away = perf_range(SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(16));
            placement->position[0] = perf_range(-away / 2, away / 2);
            placement->position[1] = perf_range(-away / 4, away / 4);
            placement->position[2] = -away;
            sr_3d_quaternion_rotation(&placement->rotation, SR_INT32_TO_FIXED(perf_range(0, 359)), 0, SR_FIXED_1, 0);
            for (uint32_t k = 0; k < 3; ++k) { placement->scale[k] = SR_FLOAT_TO_FIXED(0.3f); }
            // In turn, its mesh is where the pivot is, moved, moved and turned, and scaled too.
            const sr_3d_world_node_handle_t crate = sr_3d_world_instance_node(world, perf_graph_crates[i], PERF_GRAPH_CRATE);
            placement = &sr_3d_world_node(world, crate)->placement;
            if (i % 4 >= 1) { placement->position[1] = SR_FIXED_1 / 8; }
            if (i % 4 >= 2) { sr_3d_quaternion_rotation(&placement->rotation, SR_INT32_TO_FIXED(30), SR_FIXED_1, 0, 0); }
            if (i % 4 == 3) { placement->scale[1] = SR_FLOAT_TO_FIXED(0.75f); }
        }
    }
    if (!made) { perf_graph_destroy(allocator); }
    return made;
}

static void perf_op_graph(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    sr_3d_world_draw(perf_graph_world, backbuffer, perf_z_buffer);
}

static void perf_op_graph_by_hand(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    const sr_3d_world_t* world = perf_graph_world;
    sr_3d_clear(backbuffer, perf_z_buffer, SR_PIXEL_BLACK);
    static const sr_fixed_t origin[3] = { 0, 0, 0 };
    sr_3d_lighting_t lighting;
    sr_3d_world_lighting(world, origin, 0, SR_3D_NODE_SCOPE_ALL, &lighting);
    for (uint32_t k = 0; k < perf_graph_draws_count; ++k)
    {
        const perf_graph_draw_t* draw = &perf_graph_draws[k];
        sr_3d_draw_mesh(backbuffer, perf_z_buffer, &world->drawn_camera, &lighting, &perf_graph_crate, NULL, &draw->model, .submeshes = draw->submeshes);
    }
}

// Presented, the camera a little higher every other frame: a banded display skips the bands of a
// frame like the last.
static void perf_graph_present(sr_backbuffer_t* backbuffer, perf_op_t op, sr_fixed_t* height)
{
    *height = *height == 0 ? SR_FIXED_1 / 64 : 0;
    op(backbuffer, 0);
    sr_display_wait(perf_display);
    sr_display_present(perf_display);
}

static void perf_op_frame_graph(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    perf_graph_present(backbuffer, &perf_op_graph, &sr_3d_world_node(perf_graph_world, perf_graph_world->camera)->placement.position[1]);
}

static void perf_op_frame_graph_by_hand(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    perf_graph_present(backbuffer, &perf_op_graph_by_hand, &perf_graph_world->drawn_camera.transform.t[1]);
}

static void perf_op_graph_advance(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_3d_world_advance(perf_graph_world, SR_FIXED_1 / 60);
}

// Every crate moving: its animator plays. The draws by hand stay where they were listed, as
// recording one costs the same wherever it is.
static void perf_op_graph_moving(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_op_graph_advance(backbuffer, i);
    perf_op_graph(backbuffer, i);
}

static void perf_op_graph_moving_by_hand(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_op_graph_advance(backbuffer, i);
    perf_op_graph_by_hand(backbuffer, i);
}

// Lists the draws that a world makes, in its order, by drawing it once.
static void perf_graph_list_draws(sr_backbuffer_t* backbuffer, bool blended)
{
    perf_op_graph(backbuffer, 0);
    perf_replay_bands();
    const sr_3d_world_t* world = perf_graph_world;
    const sr_3d_transform_t* camera = &world->drawn_camera.transform;
    perf_graph_draws_count = 0;
    for (uint32_t i = 0; i < perf_graph_crates_count; ++i)
    {
        perf_graph_draw_t* draw = &perf_graph_draws[perf_graph_draws_count++];
        draw->model = sr_3d_world_node(world, sr_3d_world_instance_node(world, perf_graph_crates[i], PERF_GRAPH_CRATE))->world;
        draw->submeshes = blended ? 1u : 0u;
        draw->depth = 0;
        for (uint32_t k = 0; k < 3; ++k) { draw->depth += SR_FIXED_MUL(draw->model.t[k] - camera->t[k], camera->m[k][2]); }
        // What is opaque goes the nearest first.
        const perf_graph_draw_t opaque = *draw;
        uint32_t at = i;
        for (; at > 0 && perf_graph_draws[at - 1].depth < opaque.depth; --at) { perf_graph_draws[at] = perf_graph_draws[at - 1]; }
        perf_graph_draws[at] = opaque;
    }
    if (!blended) { return; }
    // The glass after all that is opaque, the furthest first.
    for (uint32_t i = 0; i < perf_graph_crates_count; ++i)
    {
        perf_graph_draw_t glass = perf_graph_draws[i];
        glass.submeshes = 2;
        uint32_t at = perf_graph_draws_count++;
        for (; at > perf_graph_crates_count && perf_graph_draws[at - 1].depth > glass.depth; --at) { perf_graph_draws[at] = perf_graph_draws[at - 1]; }
        perf_graph_draws[at] = glass;
    }
}

static void perf_graph_suite(sr_backbuffer_t* backbuffer)
{
    if (perf_z_buffer == NULL) { return; }
    const sr_allocator_t allocator = backbuffer->display->allocator;
    static const uint8_t clusters[] = { 4, 14 };
    char name[72];
    for (uint32_t size = 0; size < sizeof(clusters) / sizeof(clusters[0]); ++size)
    {
        if (!perf_graph_create(allocator, clusters[size], &perf_graph_crate_prefab)) { return; }
        sr_3d_world_t* world = perf_graph_world;
        // The root, the camera and the sun, and each crate's instance, pivot and mesh.
        const unsigned nodes = 3u + clusters[size] + (unsigned)perf_graph_crates_count * PERF_GRAPH_CRATE_NODES;
        for (int32_t blended = 0; blended < 2; ++blended)
        {
            const char* kind = blended ? "blended" : "opaque";
            perf_graph_submeshes[1].material = blended ? &perf_graph_glass : perf_graph_submeshes[0].material;
            perf_graph_list_draws(backbuffer, blended != 0);
            snprintf(name, sizeof(name), "scene graph %u nodes %s", nodes, kind);
            perf_run(backbuffer, name, &perf_op_graph, 1);
            snprintf(name, sizeof(name), "scene graph %u nodes %s by hand", nodes, kind);
            perf_run(backbuffer, name, &perf_op_graph_by_hand, 1);
            snprintf(name, sizeof(name), "frame scene graph %u nodes %s, presented", nodes, kind);
            perf_run_presented(backbuffer, name, &perf_op_frame_graph, 1);
            snprintf(name, sizeof(name), "frame scene graph %u nodes %s by hand, presented", nodes, kind);
            perf_run_presented(backbuffer, name, &perf_op_frame_graph_by_hand, 1);
            sr_display_wait(perf_display);
            if (!blended)
            {
                snprintf(name, sizeof(name), "scene graph %u nodes moving", nodes);
                perf_run(backbuffer, name, &perf_op_graph_moving, 1);
                snprintf(name, sizeof(name), "scene graph %u nodes moving by hand", nodes);
                perf_run(backbuffer, name, &perf_op_graph_moving_by_hand, 1);
            }
        }

        // Lamps among the crates, which each crate chooses its lights from.
        static const sr_3d_node_light_t lamp = { .color = { SR_FIXED_1, SR_FIXED_1 / 2, 0 }, .attenuation = { SR_FIXED_1, 0, SR_INT32_TO_FIXED(4) }, .type = SR_3D_NODE_LIGHT_OMNI };
        sr_3d_world_node_handle_t lamps[8];
        uint32_t lamps_count = 0;
        for (; lamps_count < 8; ++lamps_count)
        {
            lamps[lamps_count] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &lamp, perf_graph_crates[lamps_count * perf_graph_crates_count / 8]);
            if (lamps[lamps_count] == SR_3D_WORLD_NODE_NONE) { break; }
        }
        snprintf(name, sizeof(name), "scene graph %u nodes %u lamps", nodes, (unsigned)lamps_count);
        perf_run(backbuffer, name, &perf_op_graph, 1);
        while (lamps_count > 0) { sr_3d_world_node_remove(world, lamps[--lamps_count]); }

        // Hidden but pickable, every node is placed and none drawn: the transform pass. Neither, none
        // is placed, which leaves what a draw costs besides.
        sr_3d_world_node_t* root = sr_3d_world_node(world, world->root);
        world->clear = SR_3D_SCENE_CLEAR_NONE;
        root->visible = false;
        snprintf(name, sizeof(name), "scene graph %u nodes placed", nodes);
        perf_run(backbuffer, name, &perf_op_graph, 1);
        root->pickable = false;
        snprintf(name, sizeof(name), "scene graph %u nodes off", nodes);
        perf_run(backbuffer, name, &perf_op_graph, 1);

        // An animator for each crate, of two channels, all playing, then all finished, then paused.
        static const char* const states[3] = { "playing", "finished", "paused" };
        for (uint32_t state = 0; state < 3; ++state)
        {
            for (uint32_t i = 0; i < perf_graph_crates_count && state != 0; ++i)
            {
                const sr_3d_world_node_handle_t pivot = sr_3d_world_instance_node(world, perf_graph_crates[i], PERF_GRAPH_PIVOT);
                if (state == 1) { sr_3d_world_node_play(world, pivot, 0, 0, SR_3D_PLAY_ONCE); }
                else { sr_3d_world_node_animator(world, pivot)->paused = true; }
            }
            if (state == 1) { sr_3d_world_advance(world, SR_INT32_TO_FIXED(2)); }
            snprintf(name, sizeof(name), "scene graph advance %u %s", (unsigned)perf_graph_crates_count, states[state]);
            perf_run(backbuffer, name, &perf_op_graph_advance, 1);
        }
        perf_graph_destroy(allocator);

        // Playing, each crate's two channels two animations that share an animator.
        if (!perf_graph_create(allocator, clusters[size], &perf_graph_split_crate_prefab)) { return; }
        world = perf_graph_world;
        snprintf(name, sizeof(name), "scene graph advance %u split", (unsigned)perf_graph_crates_count);
        perf_run(backbuffer, name, &perf_op_graph_advance, 1);

        // Each crate with its own copy of one of its materials, which draws copy in turn. Opaque.
        uint32_t copies = 0;
        for (; copies < perf_graph_crates_count; ++copies)
        {
            if (sr_3d_world_node_unshare_material(world, sr_3d_world_instance_node(world, perf_graph_crates[copies], PERF_GRAPH_CRATE), 0) == NULL) { break; }
        }
        snprintf(name, sizeof(name), "scene graph %u nodes %u own materials", nodes, (unsigned)copies);
        perf_run(backbuffer, name, &perf_op_graph, 1);
        // Half of each crate glass: two parts, the opaque one with the crate's own copy.
        perf_graph_submeshes[1].material = &perf_graph_glass;
        snprintf(name, sizeof(name), "scene graph %u nodes %u own materials blended", nodes, (unsigned)copies);
        perf_run(backbuffer, name, &perf_op_graph, 1);
        perf_graph_destroy(allocator);
    }
}

// test_3d_teapot, one big lit mesh, averaged over its animation: each call draws one of
// PERF_TEAPOT_POSES poses spread over its first 30 seconds, so the time per call is the mean
// over them.
#define PERF_TEAPOT_POSES 24
static bool perf_teapot_half;
static uint16_t perf_teapot_bands = 1;
static sr_run_parallel_t perf_teapot_run = &sr_run_serial;

static uint32_t perf_teapot_ms(uint16_t i)
{
    return (uint32_t)i * (30000u / PERF_TEAPOT_POSES);
}

static void perf_op_teapot(sr_backbuffer_t* backbuffer, uint16_t i)
{
    test_3d_teapot_prepare(backbuffer, perf_teapot_ms(i), NULL, perf_teapot_half, 0, 0, perf_teapot_bands, perf_teapot_run);
    test_3d_teapot_draw(backbuffer, perf_teapot_run);
}

static void perf_op_teapot_prepare(sr_backbuffer_t* backbuffer, uint16_t i)
{
    test_3d_teapot_prepare(backbuffer, perf_teapot_ms(i), NULL, perf_teapot_half, 0, 0, perf_teapot_bands, perf_teapot_run);
}

// A presented frame, as the app would draw it: prepared while the last one is sent.
static void perf_op_frame_teapot(sr_backbuffer_t* backbuffer, uint16_t i)
{
    test_3d_teapot_prepare(backbuffer, perf_teapot_ms(i), NULL, perf_teapot_half, 0, 0, perf_teapot_bands, perf_teapot_run);
    sr_display_wait(perf_display);
    test_3d_teapot_draw(backbuffer, perf_teapot_run);
    sr_display_present(perf_display);
}

static void perf_teapot(sr_backbuffer_t* backbuffer)
{
    const uint32_t threads = platform_thread_count();
    static const uint16_t per_thread[] = { 1, 2, 4, 8 };
    char name[80];
    perf_replay = perf_replay_each;
    for (int32_t half = 1; half >= 0; --half)
    {
        perf_teapot_half = half != 0;
        const char* size = half ? "half 240x160" : "full 480x320";

        perf_teapot_bands = 1;
        perf_teapot_run = &sr_run_serial;
        snprintf(name, sizeof(name), "scene test_3d_teapot %s", size);
        perf_run(backbuffer, name, &perf_op_teapot, PERF_TEAPOT_POSES);
        snprintf(name, sizeof(name), "scene test_3d_teapot %s prepare", size);
        perf_run(backbuffer, name, &perf_op_teapot_prepare, PERF_TEAPOT_POSES);
        snprintf(name, sizeof(name), "scene test_3d_teapot %s", size);
        perf_3d_breakdown(backbuffer, name, &perf_op_teapot);

        perf_teapot_run = &platform_run_parallel;
        for (uint32_t k = 0; k < sizeof(per_thread) / sizeof(per_thread[0]); ++k)
        {
            perf_teapot_bands = (uint16_t)(threads * per_thread[k]);
            snprintf(name, sizeof(name), "scene test_3d_teapot %s, %u bands on %u threads", size, (unsigned)perf_teapot_bands, (unsigned)threads);
            perf_run(backbuffer, name, &perf_op_teapot, PERF_TEAPOT_POSES);
        }
        perf_teapot_bands = (uint16_t)(threads * 2);
        snprintf(name, sizeof(name), "scene test_3d_teapot %s prepare, on all threads", size);
        perf_run(backbuffer, name, &perf_op_teapot_prepare, PERF_TEAPOT_POSES);
        snprintf(name, sizeof(name), "frame test_3d_teapot %s, presented, on all threads", size);
        perf_run_presented(backbuffer, name, &perf_op_frame_teapot, PERF_TEAPOT_POSES);
        sr_display_wait(perf_display);
    }
    perf_teapot_bands = 1;
    perf_teapot_run = &sr_run_serial;
    perf_replay = perf_replay_batch;
}

// test_3d_shading: all three teapots, then each alone (centred, on the same geometry), so
// that matte, glossy (specular) and flat can be compared, averaged over PERF_SHADING_ANGLES
// angles of a turn.
#define PERF_SHADING_ANGLES 24
static uint32_t perf_shading_teapots = TEST_3D_SHADING_ALL;
static uint16_t perf_shading_bands = 1;
static sr_run_parallel_t perf_shading_run = &sr_run_serial;

static void perf_shading_prepare(sr_backbuffer_t* backbuffer, uint16_t i)
{
    sr_fixed_t s, c;
    sr_maths_trig(SR_INT32_TO_FIXED((int32_t)i * (360 / PERF_SHADING_ANGLES)), &s, &c);
    test_3d_shading_prepare(backbuffer, s, c, 0, 0, perf_shading_teapots, perf_shading_bands, perf_shading_run);
}

static void perf_op_shading(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_shading_prepare(backbuffer, i);
    test_3d_shading_draw(backbuffer, perf_shading_run);
}

static void perf_op_shading_prepare(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_shading_prepare(backbuffer, i);
}

// A presented frame, as the app would draw it: prepared while the last one is sent.
static void perf_op_frame_shading(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_shading_prepare(backbuffer, i);
    sr_display_wait(perf_display);
    test_3d_shading_draw(backbuffer, perf_shading_run);
    sr_display_present(perf_display);
}

static void perf_shading(sr_backbuffer_t* backbuffer)
{
    static const struct { uint32_t teapots; const char* name; } sets[] = {
        { TEST_3D_SHADING_ALL, "all" },
        { TEST_3D_SHADING_MATTE, "matte" },
        { TEST_3D_SHADING_GLOSSY, "glossy" },
        { TEST_3D_SHADING_FLAT, "flat" },
    };
    char name[80];
    perf_shading_bands = 1;
    perf_shading_run = &sr_run_serial;
    perf_replay = perf_replay_each;
    for (size_t k = 0; k < sizeof(sets) / sizeof(sets[0]); ++k)
    {
        perf_shading_teapots = sets[k].teapots;
        snprintf(name, sizeof(name), "scene test_3d_shading %s", sets[k].name);
        perf_run(backbuffer, name, &perf_op_shading, PERF_SHADING_ANGLES);
        snprintf(name, sizeof(name), "scene test_3d_shading %s prepare", sets[k].name);
        perf_run(backbuffer, name, &perf_op_shading_prepare, PERF_SHADING_ANGLES);
        snprintf(name, sizeof(name), "scene test_3d_shading %s", sets[k].name);
        perf_3d_breakdown(backbuffer, name, &perf_op_shading);
    }

    // All three as the app draws them: two bands per thread.
    perf_shading_teapots = TEST_3D_SHADING_ALL;
    perf_shading_run = &platform_run_parallel;
    perf_shading_bands = (uint16_t)(platform_thread_count() * 2);
    perf_run(backbuffer, "scene test_3d_shading all, on all threads", &perf_op_shading, PERF_SHADING_ANGLES);
    perf_run(backbuffer, "scene test_3d_shading all prepare, on all threads", &perf_op_shading_prepare, PERF_SHADING_ANGLES);
    perf_run_presented(backbuffer, "frame test_3d_shading all, presented, on all threads", &perf_op_frame_shading, PERF_SHADING_ANGLES);
    sr_display_wait(perf_display);
    perf_shading_bands = 1;
    perf_shading_run = &sr_run_serial;
    perf_replay = perf_replay_batch;
}

// Nuklear: the demo (the examples demo.c is built with on this platform) in the app's colours,
// with no input, so that each frame builds the same UI, and test_nuklear_strokes. The UI's
// build (the demo's calls into Nuklear) is timed apart from its render (nk_backbuffer_render),
// as the renderer is what changes; build + render less build is what the renderer costs.
static struct nk_context* perf_nuklear;
static struct nk_user_font perf_nuklear_font;
static sr_display_t* perf_banded;

// demo.c's entry point (tests_nuklear.h declares it too, but defines the app's Nuklear state).
void demo(struct nk_context* ctx, struct nk_colorf* bg);

static void perf_nuklear_build(void)
{
    static struct nk_colorf background = { 50 / 255.0f, 60 / 255.0f, 60 / 255.0f, 1.0f };
    nk_input_begin(perf_nuklear);
    nk_input_end(perf_nuklear);
    demo(perf_nuklear, &background);
}

static void perf_op_nuklear_build(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    perf_nuklear_build();
    nk_clear(perf_nuklear);
}

static void perf_op_nuklear(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    perf_nuklear_build();
    nk_backbuffer_render(perf_nuklear, backbuffer);
}

static void perf_op_nuklear_strokes(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(i);
    test_nuklear_strokes(backbuffer, 0, 0);
}

// The same, recorded into a banded display's backbuffer and presented: recorded, then
// replayed a band at a time and sent (perf_banded's own, made for the purpose, sends nothing).
// Every band, as though each had changed: each frame is the same as the last, which would
// otherwise draw none.
static void perf_op_banded_present(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    SR_UNUSED(i);
    sr_display_invalidate(perf_banded);
    sr_display_present(perf_banded);
    sr_display_wait(perf_banded);
}

static void perf_op_nuklear_banded(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_op_nuklear(perf_banded->backbuffer, i);
    perf_op_banded_present(backbuffer, i);
}

// The demo the same as the last frame, so recorded and its bands hashed but none drawn or sent:
// what a UI that stands still costs.
static void perf_op_nuklear_banded_unchanged(sr_backbuffer_t* backbuffer, uint16_t i)
{
    SR_UNUSED(backbuffer);
    perf_op_nuklear(perf_banded->backbuffer, i);
    sr_display_present(perf_banded);
    sr_display_wait(perf_banded);
}

static void perf_op_nuklear_strokes_banded(sr_backbuffer_t* backbuffer, uint16_t i)
{
    perf_op_nuklear_strokes(perf_banded->backbuffer, i);
    perf_op_banded_present(backbuffer, i);
}

// Logs what a frame of the demo asks the renderer to draw: commands by kind, how many have
// strokes thicker than a pixel or partly transparent colours (which the renderer draws 1 pixel
// wide and opaque), and the command buffer's size.
static void perf_nuklear_counts(void)
{
    static const char* const kinds[NK_COMMAND_CUSTOM + 1] = {
        "nop", "scissor", "line", "curve", "rect", "rect_filled", "rect_multi_color", "circle", "circle_filled",
        "arc", "arc_filled", "triangle", "triangle_filled", "polygon", "polygon_filled", "polyline", "text", "image", "custom" };
    uint32_t counts[NK_COMMAND_CUSTOM + 1] = { 0 };
    uint32_t total = 0;
    uint32_t thick = 0;
    uint32_t translucent = 0;
    uint32_t text_bytes = 0;
    uint32_t translucent_area = 0;

    perf_nuklear_build();
    const struct nk_command* cmd;
    nk_foreach(cmd, perf_nuklear)
    {
        int32_t thickness = 1;
        struct nk_color color = { 0, 0, 0, 255 };
        switch (cmd->type)
        {
            case NK_COMMAND_LINE: { const struct nk_command_line* c = (const struct nk_command_line*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_CURVE: { const struct nk_command_curve* c = (const struct nk_command_curve*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_RECT: { const struct nk_command_rect* c = (const struct nk_command_rect*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_RECT_FILLED:
            {
                const struct nk_command_rect_filled* c = (const struct nk_command_rect_filled*)cmd;
                color = c->color;
                if (c->color.a > 0 && c->color.a < 255)
                {
                    // The part on the screen, which the renderer blends when the rect isn't rounded.
                    const int32_t x0 = c->x < 0 ? 0 : c->x;
                    const int32_t y0 = c->y < 0 ? 0 : c->y;
                    const int32_t x1 = c->x + c->w > perf_display->backbuffer->width ? perf_display->backbuffer->width : c->x + c->w;
                    const int32_t y1 = c->y + c->h > perf_display->backbuffer->height ? perf_display->backbuffer->height : c->y + c->h;
                    if (x1 > x0 && y1 > y0) { translucent_area += (uint32_t)((x1 - x0) * (y1 - y0)); }
                }
                break;
            }
            case NK_COMMAND_CIRCLE: { const struct nk_command_circle* c = (const struct nk_command_circle*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_CIRCLE_FILLED: { const struct nk_command_circle_filled* c = (const struct nk_command_circle_filled*)cmd; color = c->color; break; }
            case NK_COMMAND_ARC: { const struct nk_command_arc* c = (const struct nk_command_arc*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_ARC_FILLED: { const struct nk_command_arc_filled* c = (const struct nk_command_arc_filled*)cmd; color = c->color; break; }
            case NK_COMMAND_TRIANGLE: { const struct nk_command_triangle* c = (const struct nk_command_triangle*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_TRIANGLE_FILLED: { const struct nk_command_triangle_filled* c = (const struct nk_command_triangle_filled*)cmd; color = c->color; break; }
            case NK_COMMAND_POLYGON: { const struct nk_command_polygon* c = (const struct nk_command_polygon*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_POLYGON_FILLED: { const struct nk_command_polygon_filled* c = (const struct nk_command_polygon_filled*)cmd; color = c->color; break; }
            case NK_COMMAND_POLYLINE: { const struct nk_command_polyline* c = (const struct nk_command_polyline*)cmd; thickness = c->line_thickness; color = c->color; break; }
            case NK_COMMAND_TEXT: { const struct nk_command_text* c = (const struct nk_command_text*)cmd; color = c->foreground; text_bytes += (uint32_t)c->length; break; }
            default: break;
        }
        if ((uint32_t)cmd->type <= NK_COMMAND_CUSTOM) { ++counts[cmd->type]; }
        ++total;
        if (thickness > 1) { ++thick; }
        if (color.a < 255) { ++translucent; }
    }

    perf_log("perf: nuklear demo counts: %d commands (%d thicker than 1 px, %d partly transparent, %d px of partly transparent filled rects), %d bytes of text, %d bytes of commands\n",
        (int)total, (int)thick, (int)translucent, (int)translucent_area, (int)text_bytes, (int)perf_nuklear->memory.needed);
    char line[256];
    int length = snprintf(line, sizeof(line), "perf: nuklear demo commands:");
    for (int32_t kind = 0; kind <= NK_COMMAND_CUSTOM; ++kind)
    {
        if (counts[kind] != 0 && length >= 0 && length < (int)sizeof(line))
        {
            length += snprintf(line + length, sizeof(line) - (size_t)length, " %s %d,", kinds[kind], (int)counts[kind]);
        }
    }
    if (length > 0 && length < (int)sizeof(line) && line[length - 1] == ',') { line[length - 1] = '\0'; }
    perf_log("%s\n", line);
    nk_clear(perf_nuklear);
}

// The demo and test_nuklear_strokes drawn into the backbuffer (on a banded display, recorded and
// replayed), then presented on a banded display: on a whole-frame display, one of the same size
// made for the purpose (bands of PERF_NUKLEAR_BAND_ROWS rows, its band pixmaps from the display's
// general allocator, so in PSRAM on the ESP32, unlike a real banded display's), sending nothing;
// on a banded display, itself, sent to the screen.
#define PERF_NUKLEAR_BAND_ROWS 64

static void perf_nuklear_suite(sr_backbuffer_t* backbuffer)
{
    if (perf_nuklear == NULL)
    {
        perf_nuklear = (struct nk_context*)perf_display->allocator.allocate(perf_display->allocator.data, sizeof(struct nk_context));
        assert(perf_nuklear != NULL);
        nk_backbuffer_font(&perf_nuklear_font, &proggy_clean_8pt_7b);
        const nk_bool initialised = nk_init_default(perf_nuklear, &perf_nuklear_font);
        assert(initialised);
        SR_UNUSED(initialised);
        test_nuklear_style(perf_nuklear);

        // The examples' windows are laid out for a desktop (the overview is 400x600): build a
        // frame so that they exist, then cut each one down to fit inside the backbuffer, so
        // that what is timed is drawn rather than clipped away.
        perf_nuklear_build();
        nk_clear(perf_nuklear);
        for (struct nk_window* window = perf_nuklear->begin; window != NULL; window = window->next)
        {
            struct nk_rect* b = &window->bounds;
            if (b->x < 0) { b->x = 0; }
            if (b->y < 0) { b->y = 0; }
            if (b->x + b->w > backbuffer->width) { b->w = backbuffer->width - b->x; }
            if (b->y + b->h > backbuffer->height) { b->h = backbuffer->height - b->y; }
        }
    }

    perf_log("perf: nuklear renderer %d, blend %d, antialias %d\n", (int)NK_BACKBUFFER_RENDERER, (int)NK_BACKBUFFER_BLEND, (int)NK_BACKBUFFER_ANTIALIAS);
    perf_nuklear_counts();
    perf_run(backbuffer, "nuklear demo build", &perf_op_nuklear_build, 1);
    perf_run(backbuffer, "nuklear demo", &perf_op_nuklear, 1);
    perf_run(backbuffer, "scene test_nuklear_strokes", &perf_op_nuklear_strokes, 1);

    if (sr_backbuffer_is_recording(backbuffer))
    {
        perf_banded = perf_display;
        perf_run_presented(backbuffer, "sr_display_present banded, nothing drawn", &perf_op_banded_present, 1);
        perf_run_presented(backbuffer, "nuklear demo, banded, presented", &perf_op_nuklear_banded, 1);
        perf_run_presented(backbuffer, "nuklear demo, banded, presented, unchanged", &perf_op_nuklear_banded_unchanged, 1);
        perf_run_presented(backbuffer, "test_nuklear_strokes, banded, presented", &perf_op_nuklear_strokes_banded, 1);
        perf_banded = NULL;
        return;
    }

    perf_banded = sr_display_create(backbuffer->width, backbuffer->height, PERF_NUKLEAR_BAND_ROWS, perf_display->allocator, NULL, &perf_send_nothing, NULL, perf_display->allocator);
    if (perf_banded == NULL)
    {
        perf_log("perf: nuklear banded: no memory for a banded display\n");
        return;
    }
    sr_scissor(perf_banded->backbuffer, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1));
    char name[80];
    snprintf(name, sizeof(name), "sr_display_present %d-row bands, nothing drawn", PERF_NUKLEAR_BAND_ROWS);
    perf_run_presented(backbuffer, name, &perf_op_banded_present, 1);
    snprintf(name, sizeof(name), "nuklear demo, %d-row bands", PERF_NUKLEAR_BAND_ROWS);
    perf_run_presented(backbuffer, name, &perf_op_nuklear_banded, 1);
    snprintf(name, sizeof(name), "nuklear demo, %d-row bands, unchanged", PERF_NUKLEAR_BAND_ROWS);
    perf_run_presented(backbuffer, name, &perf_op_nuklear_banded_unchanged, 1);
    snprintf(name, sizeof(name), "test_nuklear_strokes, %d-row bands", PERF_NUKLEAR_BAND_ROWS);
    perf_run_presented(backbuffer, name, &perf_op_nuklear_strokes_banded, 1);
    sr_display_destroy(perf_banded);
    perf_banded = NULL;
}

void test_perf(sr_display_t* display, sr_backbuffer_t* bitmap, sr_backbuffer_t* pixmap)
{
    assert(display != NULL && display->backbuffer != NULL);
    assert(bitmap != NULL);
    assert(pixmap != NULL);

    sr_backbuffer_t* backbuffer = display->backbuffer;
    perf_display = display;
    ++perf_pass;
    perf_bitmap = bitmap;
    perf_pixmap = pixmap;
    sr_maths_trig(SR_INT32_TO_FIXED(30), &perf_sina, &perf_cosa);

    // The scenes change the image scissors; give the stress tests the whole image.
    sr_scissor_reset(bitmap);
    sr_scissor_reset(pixmap);

    char frame[32] = "whole frame";
    if (display->band_rows != 0) { snprintf(frame, sizeof(frame), "%d-row bands", (int)display->band_rows); }
    perf_log("perf: begin %dx%d %s, scissor %d,%d-%d,%d\n",
        (int)backbuffer->width, (int)backbuffer->height, frame,
        (int)backbuffer->scissor_x0, (int)backbuffer->scissor_y0, (int)backbuffer->scissor_x1, (int)backbuffer->scissor_y1);

    perf_run(backbuffer, "sr_clear", &perf_op_clear, 1);

    perf_seed = 1; perf_rects(backbuffer, 96, 64, false);
    perf_run(backbuffer, "sr_fill_rect 96x64", &perf_op_fill_rect, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_rect_rounded 96x64", &perf_op_fill_rect_rounded, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_rect_rounded aa 96x64", &perf_op_fill_rect_rounded_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_rect_rounded 96x64", &perf_op_draw_rect_rounded, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_rect_rounded thick 4 96x64", &perf_op_draw_rect_rounded_thick, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_rect_rounded aa thick 4 96x64", &perf_op_draw_rect_rounded_thick_aa, PERF_SHAPES);
    perf_seed = 2; perf_rects(backbuffer, 64, 64, false);
    perf_run(backbuffer, "sr_fill_circle 64", &perf_op_fill_circle, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_circle aa 64", &perf_op_fill_circle_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle 64", &perf_op_draw_circle, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle aa 64", &perf_op_draw_circle_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle thick 4 64", &perf_op_draw_circle_thick, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle aa thick 4 64", &perf_op_draw_circle_thick_aa, PERF_SHAPES);
    // Taller than a band, so that a banded display draws each in several.
    perf_seed = 3; perf_rects(backbuffer, 96, 224, false);
    perf_run(backbuffer, "sr_fill_rect_rounded 96x224", &perf_op_fill_rect_rounded, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_rect_rounded 96x224", &perf_op_draw_rect_rounded, PERF_SHAPES);
    perf_seed = 4; perf_rects(backbuffer, 224, 224, false);
    perf_run(backbuffer, "sr_fill_circle 224", &perf_op_fill_circle, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle 224", &perf_op_draw_circle, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_circle thick 4 224", &perf_op_draw_circle_thick, PERF_SHAPES);

    static const struct { const char* flat; const char* rgb; int16_t size; bool clipped; } triangles[] = {
        { "sr_fill_triangle 8", "sr_interp_triangle rgb 8", 8, false },
        { "sr_fill_triangle 32", "sr_interp_triangle rgb 32", 32, false },
        { "sr_fill_triangle 96", "sr_interp_triangle rgb 96", 96, false },
        { "sr_fill_triangle clip", "sr_interp_triangle rgb clip", 400, true },
    };
    for (uint32_t t = 0; t < sizeof(triangles) / sizeof(triangles[0]); ++t)
    {
        perf_seed = 10u + t; perf_triangles(backbuffer, triangles[t].size, triangles[t].clipped);
        perf_run(backbuffer, triangles[t].flat, &perf_op_fill_triangle, PERF_SHAPES);
        perf_run(backbuffer, triangles[t].rgb, &perf_op_interpolate_triangle_rgb, PERF_SHAPES);
    }
    // The same triangles as sr_fill_triangle 8, 32 and 96 (their seeds), antialiased.
    static const struct { const char* name; int16_t size; } aa_triangles[] = {
        { "sr_fill_triangle aa 8", 8 }, { "sr_fill_triangle aa 32", 32 }, { "sr_fill_triangle aa 96", 96 },
    };
    for (uint32_t t = 0; t < sizeof(aa_triangles) / sizeof(aa_triangles[0]); ++t)
    {
        perf_seed = 10u + t; perf_triangles(backbuffer, aa_triangles[t].size, false);
        perf_run(backbuffer, aa_triangles[t].name, &perf_op_fill_triangle_aa, PERF_SHAPES);
    }

    static const uint16_t raster_n[] = { 2, 5, 8 };
    static const int16_t raster_height[] = { 1, 16, 64 };
    for (uint32_t k = 0; k < sizeof(raster_n) / sizeof(raster_n[0]); ++k)
    {
        for (uint32_t h = 0; h < sizeof(raster_height) / sizeof(raster_height[0]); ++h)
        {
            for (int32_t clipped = 0; clipped < 2; ++clipped)
            {
                char name[40];
                snprintf(name, sizeof(name), "raster %d attr %d rows%s", raster_n[k] - 2, raster_height[h], clipped ? " clip" : "");
                perf_raster_triangle(backbuffer, raster_n[k], raster_height[h], clipped != 0);
                perf_run(backbuffer, name, &perf_op_raster, 1);
            }
        }
    }

    perf_image = pixmap;
    perf_seed = 20; perf_rects(backbuffer, 32, 32, false);
    perf_run(backbuffer, "sr_draw_image pixmap 32", &perf_op_draw_image, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_image pixmap 32 bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    perf_seed = 21; perf_rects(backbuffer, pixmap->width, pixmap->height, false);
    perf_run(backbuffer, "sr_draw_image pixmap 1x", &perf_op_draw_image, PERF_SHAPES);
    perf_seed = 22; perf_rects(backbuffer, (int16_t)(pixmap->width * 2), (int16_t)(pixmap->height * 2), true);
    perf_run(backbuffer, "sr_draw_image pixmap clip", &perf_op_draw_image, PERF_SHAPES);
    perf_seed = 24; perf_rects(backbuffer, (int16_t)(pixmap->width * 2), (int16_t)(pixmap->height * 2), false);
    perf_run(backbuffer, "sr_draw_image pixmap 2x", &perf_op_draw_image, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_image pixmap 2x bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    // The same with a key the image doesn't have, so that every pixel is drawn, still tested.
    const sr_pixel_t key = pixmap->key;
    pixmap->key = sr_pack_pixel(40, 80, 120);
    perf_seed = 21; perf_rects(backbuffer, pixmap->width, pixmap->height, false);
    perf_run(backbuffer, "sr_draw_image pixmap 1x opaque", &perf_op_draw_image, PERF_SHAPES);
    perf_seed = 24; perf_rects(backbuffer, (int16_t)(pixmap->width * 2), (int16_t)(pixmap->height * 2), false);
    perf_run(backbuffer, "sr_draw_image pixmap 2x opaque", &perf_op_draw_image, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_image pixmap 2x opaque bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    // Half its columns at 2x, the same rows: with the line above, parts a row's cost from a
    // pixel's and a new pair's.
    const sr_backbuffer_t whole = *pixmap;
    for (uint32_t i = 0; i < PERF_SHAPES; ++i) { perf_rect[i][2] = (int16_t)(perf_rect[i][2] / 2); }
    sr_scissor(pixmap, whole.scissor_x0, whole.scissor_y0, (int16_t)((whole.scissor_x1 - whole.scissor_x0 + 1) / 2), (int16_t)(whole.scissor_y1 - whole.scissor_y0 + 1));
    perf_run(backbuffer, "sr_draw_image pixmap 2x half opaque bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    for (uint32_t i = 0; i < PERF_SHAPES; ++i) { perf_rect[i][2] = (int16_t)(perf_rect[i][2] * 2); }
    // A quarter of it each way, at the same size: magnified 8 times.
    sr_scissor(pixmap, 39, 39, 26, 26);
    perf_run(backbuffer, "sr_draw_image pixmap 8x opaque", &perf_op_draw_image, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_image pixmap 8x opaque bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    sr_scissor(pixmap, whole.scissor_x0, whole.scissor_y0, (int16_t)(whole.scissor_x1 - whole.scissor_x0 + 1), (int16_t)(whole.scissor_y1 - whole.scissor_y0 + 1));
    pixmap->key = key;
    // Opaque: at 1x each row copied whole, scaled with no key to test.
    pixmap->type = (sr_backbuffer_type_t)(pixmap->type & ~sr_backbuffer_type_keyed);
    perf_seed = 21; perf_rects(backbuffer, pixmap->width, pixmap->height, false);
    perf_run(backbuffer, "sr_draw_image pixmap 1x unkeyed", &perf_op_draw_image, PERF_SHAPES);
    perf_seed = 24; perf_rects(backbuffer, (int16_t)(pixmap->width * 2), (int16_t)(pixmap->height * 2), false);
    perf_run(backbuffer, "sr_draw_image pixmap 2x unkeyed", &perf_op_draw_image, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_image pixmap 2x unkeyed bilinear", &perf_op_draw_image_bilinear, PERF_SHAPES);
    perf_alpha_pixmaps(backbuffer, pixmap);
    pixmap->type = (sr_backbuffer_type_t)(pixmap->type | sr_backbuffer_type_keyed);
    perf_image = bitmap;
    perf_seed = 23; perf_rects(backbuffer, bitmap->width, bitmap->height, false);
    perf_run(backbuffer, "sr_draw_image bitmap 1x", &perf_op_draw_image, PERF_SHAPES);
    memset(&perf_sprite_frames, 0, sizeof(perf_sprite_frames));
    perf_sprite_frames.image = pixmap;
    perf_sprite_frames.w = PERF_SPRITE_FRAME_PIXELS;
    perf_sprite_frames.h = PERF_SPRITE_FRAME_PIXELS;
    perf_sprite_frames.columns = (uint16_t)(pixmap->width / PERF_SPRITE_FRAME_PIXELS);
    perf_sprite_frames.count = (uint16_t)(perf_sprite_frames.columns * (pixmap->height / PERF_SPRITE_FRAME_PIXELS));
    perf_seed = 25; perf_rects(backbuffer, PERF_SPRITE_FRAME_PIXELS, PERF_SPRITE_FRAME_PIXELS, false);
    perf_run(backbuffer, "sr_draw_sprite pixmap 16", &perf_op_draw_sprite, PERF_SHAPES);
    for (uint32_t i = 0; i < PERF_SPRITE_TABLE_FRAMES; ++i)
    {
        const sr_sprite_frame_t rect = sr_sprite_sheet_frame(&perf_sprite_frames, i % perf_sprite_frames.count);
        perf_sprite_table[i] = rect;
        perf_sprite_table[i].offset_x = PERF_SPRITE_TABLE_BORDER;
        perf_sprite_table[i].offset_y = PERF_SPRITE_TABLE_BORDER;
    }
    perf_sprite_frames.w = PERF_SPRITE_FRAME_PIXELS + 2 * PERF_SPRITE_TABLE_BORDER;
    perf_sprite_frames.h = PERF_SPRITE_FRAME_PIXELS + 2 * PERF_SPRITE_TABLE_BORDER;
    perf_sprite_frames.count = PERF_SPRITE_TABLE_FRAMES;
    perf_sprite_frames.frames = perf_sprite_table;
    perf_seed = 25; perf_rects(backbuffer, perf_sprite_frames.w, perf_sprite_frames.h, false);
    perf_run(backbuffer, "sr_draw_sprite table 16", &perf_op_draw_sprite, PERF_SHAPES);
    perf_seed = 25; perf_rects(backbuffer, 2 * perf_sprite_frames.w, 2 * perf_sprite_frames.h, false);
    perf_run(backbuffer, "sr_draw_sprite table 32", &perf_op_draw_sprite_scaled, PERF_SHAPES);

    perf_seed = 30; perf_rects(backbuffer, 96, 64, false); perf_corner_colors(true, 0xff);
    perf_run(backbuffer, "sr_fill_rect_multi planar", &perf_op_fill_rect_multi_color, PERF_SHAPES);
    perf_corner_colors(true, 0x80);
    perf_run(backbuffer, "sr_fill_rect_multi alpha", &perf_op_fill_rect_multi_color, PERF_SHAPES);
    perf_corner_colors(false, 0xff);
    perf_run(backbuffer, "sr_fill_rect_multi 4-color", &perf_op_fill_rect_multi_color, PERF_SHAPES);
    // Planar gradients to white, which take channels past the top that dithering can reach
    // unclamped.
    perf_corner_colors(true, 0xff);
    for (uint32_t i = 0; i < PERF_SHAPES; ++i)
    {
        perf_argb[i][1] = 0xffffffffu;
        perf_argb[i][3] = 0xffffffffu;
    }
    perf_run(backbuffer, "sr_fill_rect_multi to white", &perf_op_fill_rect_multi_color, PERF_SHAPES);

    perf_seed = 40; perf_polygons(backbuffer, 5, 2, 40, false);
    perf_run(backbuffer, "sr_fill_polygon star 40", &perf_op_fill_polygon, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_polygon aa star 40", &perf_op_fill_polygon_aa, PERF_SHAPES);
    perf_seed = 41; perf_polygons(backbuffer, 16, 1, 40, false);
    perf_run(backbuffer, "sr_fill_polygon 16-gon 40", &perf_op_fill_polygon, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_polygon aa 16-gon 40", &perf_op_fill_polygon_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_polygon 16-gon 40", &perf_op_draw_polygon, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_polygon aa 16-gon 40", &perf_op_draw_polygon_aa, PERF_SHAPES);
    perf_seed = 42; perf_polygons(backbuffer, 16, 1, 80, true);
    perf_run(backbuffer, "sr_fill_polygon 16-gon clip", &perf_op_fill_polygon, PERF_SHAPES);
    perf_seed = 43; perf_arcs(backbuffer, 48, 240, false);
    perf_run(backbuffer, "sr_fill_arc 48 240deg", &perf_op_fill_arc, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_arc aa 48 240deg", &perf_op_fill_arc_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_arc 48 240deg", &perf_op_draw_arc, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_arc thick 4 48 240deg", &perf_op_draw_arc_thick, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_arc aa thick 4 48 240deg", &perf_op_draw_arc_thick_aa, PERF_SHAPES);
    perf_run(backbuffer, "sr_draw_arc_closed 48 240deg", &perf_op_draw_arc_closed, PERF_SHAPES);
    perf_seed = 46; perf_arcs(backbuffer, 111, 240, false);
    perf_run(backbuffer, "sr_fill_arc 111 240deg", &perf_op_fill_arc, PERF_SHAPES);
    // Small arcs, as test_aa_shapes draws them.
    perf_seed = 44; perf_arcs(backbuffer, 24, 200, false);
    perf_run(backbuffer, "sr_draw_arc 24 200deg", &perf_op_draw_arc, PERF_SHAPES);
    perf_seed = 45; perf_arcs(backbuffer, 8, 90, false);
    perf_run(backbuffer, "sr_draw_arc 8 90deg", &perf_op_draw_arc, PERF_SHAPES);
    perf_run(backbuffer, "sr_fill_arc 8 90deg", &perf_op_fill_arc, PERF_SHAPES);

    perf_run(backbuffer, "scene test_shapes", &perf_op_shapes, 1);
    perf_run(backbuffer, "scene test_bitmap", &perf_op_bitmap, 1);
    perf_run(backbuffer, "scene test_pixmap", &perf_op_pixmap, 1);
    perf_run(backbuffer, "scene test_text x3", &perf_op_text, 1);
    perf_run(backbuffer, "scene test_tris", &perf_op_tris, 1);
    perf_run(backbuffer, "scene test_arcs", &perf_op_arcs, 1);
    perf_run(backbuffer, "scene test_aa_shapes", &perf_op_aa_shapes, 1);
    perf_run(backbuffer, "scene test_interpolation", &perf_op_interpolation, 1);
    perf_run(backbuffer, "scene test_rect_multi", &perf_op_rect_multi_color, 1);
    perf_run(backbuffer, "scene test_lines", &perf_op_lines, 1);
    perf_run(backbuffer, "scene test_3d", &perf_op_3d, 1);
    perf_run(backbuffer, "scene test_3d scissored", &perf_op_3d_scissored, 1);
    perf_z_buffer_clear(backbuffer);
    perf_geometries(backbuffer);
    perf_fills(backbuffer);
    perf_sprites(backbuffer);
    perf_3d_breakdown(backbuffer, "test_3d", &perf_op_3d);
    perf_run(backbuffer, "scene test_3d_scene", &perf_op_3d_scene, 1);
    perf_run(backbuffer, "scene test_3d_scene prepare", &perf_op_3d_scene_prepare, 1);
    perf_3d_breakdown(backbuffer, "test_3d_scene", &perf_op_3d_scene);
    perf_picking(backbuffer);
    perf_crates_suite(backbuffer);
    perf_graph_suite(backbuffer);
    perf_particles_suite(backbuffer);
    perf_run(backbuffer, "frame (all scenes)", &perf_op_frame, 1);
    perf_run_presented(backbuffer, "sr_display_present", &perf_op_present, 1);
    perf_run_presented(backbuffer, "sr_display_present + 3d scene prepare", &perf_op_present_overlapped, 1);
    perf_run_presented(backbuffer, "frame test_3d_scene, presented", &perf_op_frame_3d_scene, 1);
    sr_display_wait(perf_display);
    perf_3d_scene_threads(backbuffer);
    perf_teapot(backbuffer);
    perf_shading(backbuffer);
    perf_nuklear_suite(backbuffer);
    perf_log_memory();

    perf_log("perf: end\n");
}
