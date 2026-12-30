// desktop_convert and desktop_convert_row: see platform_desktop.h. Separate from
// platform_desktop.c, so that the check driver can link it.
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include "platform.h"
#include "platform_desktop.h"

// The vector instructions that 565 pixels are converted with: NEON on 64-bit ARM and SSE2 on x86,
// which every 64-bit processor of each has. Compilers make vectors of the C below too, but of
// 32-bit lanes, which take 2.5 to 4 times as long. CONVERT_VECTOR_PIXELS is how many pixels
// convert_vector converts at once, 0 without one.
#if defined(SR_PIXEL_XRGB8888)
#define CONVERT_VECTOR_PIXELS 0
#elif defined(__ARM_NEON) && defined(__aarch64__) && !defined(__ARM_BIG_ENDIAN)
#include <arm_neon.h>
#define CONVERT_VECTOR_PIXELS 16

// 8-bit lanes, a vector a channel: each channel at the top of its lane, then its top bits
// inserted below it.
static SR_ALWAYS_INLINE void convert_vector(uint32_t* out, const sr_pixel_t* in, uint32_t alpha)
{
    uint16x8_t p0 = vld1q_u16(in);
    uint16x8_t p1 = vld1q_u16(in + 8);
#if defined(SR_PIXEL_RGB565_SWAPPED)
    p0 = vreinterpretq_u16_u8(vrev16q_u8(vreinterpretq_u8_u16(p0)));
    p1 = vreinterpretq_u16_u8(vrev16q_u8(vreinterpretq_u8_u16(p1)));
#endif
    const uint8x16_t r = vshrn_high_n_u16(vshrn_n_u16(p0, 8), p1, 8);
    const uint8x16_t g = vshrn_high_n_u16(vshrn_n_u16(p0, 3), p1, 3);
    const uint8x16_t b = vmovn_high_u16(vmovn_u16(vshlq_n_u16(p0, 3)), vshlq_n_u16(p1, 3));
    uint8x16x4_t bgra;
    bgra.val[0] = vsriq_n_u8(b, b, 5);
    bgra.val[1] = vsriq_n_u8(g, g, 6);
    bgra.val[2] = vsriq_n_u8(r, r, 5);
    bgra.val[3] = vdupq_n_u8((uint8_t)alpha);
    vst4q_u8((uint8_t*)out, bgra);
}
#elif defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define CONVERT_VECTOR_PIXELS 8

// 16-bit lanes: alpha and red in one vector, green and blue in another, then interleaved. A 5-bit
// channel at the top of its lane is widened to 8 bits by one multiply: v << 11 times 0x108, less
// the 16 bits that mulhi drops, is v << 3 | v >> 2.
static SR_ALWAYS_INLINE void convert_vector(uint32_t* out, const sr_pixel_t* in, uint32_t alpha)
{
    const __m128i widen5 = _mm_set1_epi16(0x108);
    __m128i p = _mm_loadu_si128((const __m128i*)(const void*)in);
#if defined(SR_PIXEL_RGB565_SWAPPED)
    p = _mm_or_si128(_mm_slli_epi16(p, 8), _mm_srli_epi16(p, 8));
#endif
    // The masks are 0xf800, 0xfc00 and 0x0300.
    const __m128i r = _mm_mulhi_epu16(_mm_and_si128(p, _mm_set1_epi16(-0x800)), widen5);
    const __m128i g = _mm_or_si128(_mm_and_si128(_mm_slli_epi16(p, 5), _mm_set1_epi16(-0x400)), _mm_and_si128(_mm_srli_epi16(p, 1), _mm_set1_epi16(0x300)));
    const __m128i b = _mm_mulhi_epu16(_mm_slli_epi16(p, 11), widen5);
    const __m128i ar = _mm_or_si128(_mm_slli_epi16(_mm_set1_epi16((int16_t)alpha), 8), r);
    const __m128i gb = _mm_or_si128(g, b);
    _mm_storeu_si128((__m128i*)(void*)out, _mm_unpacklo_epi16(gb, ar));
    _mm_storeu_si128((__m128i*)(void*)(out + 4), _mm_unpackhi_epi16(gb, ar));
}
#else
#define CONVERT_VECTOR_PIXELS 0
#endif

void desktop_convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha)
{
    const uint32_t a = alpha << 24;
    uint32_t i = 0;
#if CONVERT_VECTOR_PIXELS
    for (; i + CONVERT_VECTOR_PIXELS <= width; i += CONVERT_VECTOR_PIXELS)
    {
        convert_vector(out + i, in + i, alpha);
    }
#endif
    // The pixels left, or all of them.
    for (; i < width; ++i)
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
#define CONVERT_JOB_PIXELS 65536

// The most jobs: more finish little sooner, as memory is the limit, and cost more processor time.
// On an M3 Pro, in pack_viewer at 2380x1546, 2 jobs take a third longer than 4, and 6 take 8% less
// for 22% more time summed over the threads. Time it in an app: in a program that did nothing else,
// 2 were as fast as 4.
#define CONVERT_JOBS_MAX 4

void desktop_convert(uint8_t* out, size_t stride, const sr_pixel_t* in, int32_t pitch, uint32_t width, uint32_t height, uint32_t alpha, bool swap)
{
    // Every row starts on a whole pixel, which is all that convert_vector's loads and stores need.
    // Not on a vector's 16 bytes: a display's rows are as far apart as its width takes. Those off
    // them take as long on an M3 Pro, and 7% longer on a Ryzen 7 5700G where it is out's that are.
    assert((uintptr_t)out % sizeof(uint32_t) == 0 && stride % sizeof(uint32_t) == 0);
    assert((uintptr_t)in % sizeof(sr_pixel_t) == 0 && pitch % (int32_t)sizeof(sr_pixel_t) == 0);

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
