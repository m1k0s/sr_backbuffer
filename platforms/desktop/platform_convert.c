// desktop_convert and desktop_convert_row: see platform_desktop.h. Separate from
// platform_desktop.c, so that the check driver can link it.
#include <stddef.h>
#include <stdint.h>
#include "platform.h"
#include "platform_desktop.h"

void desktop_convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha)
{
    const uint32_t a = alpha << 24;
    for (uint32_t i = 0; i < width; ++i)
    {
#if defined(SR_PIXEL_XRGB8888)
        out[i] = a | (in[i] & 0xffffffu);
#else
        const uint32_t p = SR_PIXEL_FIX_BYTE_ORDER(in[i]);
        const uint32_t r = (p >> 11) & 0x1f;
        const uint32_t g = (p >> 5) & 0x3f;
        const uint32_t b = p & 0x1f;
        out[i] = a | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#endif
    }
}

// What desktop_convert's jobs share: job i converts rows height * i / jobs on to the next's.
typedef struct
{
    uint8_t* out;
    size_t stride;
    const sr_pixel_t* in;
    int32_t pitch;
    uint32_t width;
    uint32_t height;
    uint32_t alpha;
    bool swap;
    uint32_t jobs;
} convert_t;

static void convert_job(void* data, uint32_t index)
{
    SR_PROBE_BEGIN(convert_job);
    const convert_t* c = (const convert_t*)data;
    const uint32_t first_row = (uint32_t)((uint64_t)c->height * index / c->jobs);
    const uint32_t end_row = (uint32_t)((uint64_t)c->height * (index + 1) / c->jobs);
    for (uint32_t row = first_row; row < end_row; ++row)
    {
        uint32_t* out = (uint32_t*)(c->out + c->stride * row);
        desktop_convert_row(out, (const sr_pixel_t*)((const uint8_t*)c->in + (ptrdiff_t)c->pitch * (int32_t)row), c->width, c->alpha);
        if (c->swap)
        {
            for (uint32_t i = 0; i < c->width; ++i)
            {
                const uint32_t p = out[i];
                out[i] = (p >> 24) | ((p >> 8) & 0xff00u) | ((p << 8) & 0xff0000u) | (p << 24);
            }
        }
    }
    SR_PROBE_END(convert_job);
}

// The fewest pixels worth a job of their own: waking a thread costs about as much as
// converting this many.
#define CONVERT_JOB_PIXELS 16384

// The most jobs: more finish no sooner and cost more processor time. On an M3 Pro, 12 took as long
// as 4 at 1920x1200, for 1.7 times the time summed over the threads.
#define CONVERT_JOBS_MAX 4

void desktop_convert(uint8_t* out, size_t stride, const sr_pixel_t* in, int32_t pitch, uint32_t width, uint32_t height, uint32_t alpha, bool swap)
{
    const uint32_t threads = platform_thread_count();
    const uint32_t most = width * height / CONVERT_JOB_PIXELS;
    uint32_t jobs = threads < most ? threads : most;
    if (jobs > CONVERT_JOBS_MAX) { jobs = CONVERT_JOBS_MAX; }
    if (jobs > height) { jobs = height; }
    if (jobs == 0) { jobs = 1; }
    convert_t c = { out, stride, in, pitch, width, height, alpha, swap, jobs };
    if (jobs == 1)
    {
        convert_job(&c, 0);
    }
    else
    {
        platform_run_parallel(&convert_job, &c, jobs);
    }
}
