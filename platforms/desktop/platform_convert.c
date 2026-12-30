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
//
// A large frame's time is its memory's, not the arithmetic's: more pixels a turn (or AVX2) gain
// nothing. What does is storing without reading what was there into the cache first, which
// convert_vector does where stream says so: it takes a third off a send on an M3 Pro, in pack_viewer
// at 2380x1546, and 45% on a Ryzen 7 5700G at 3024x1898.
#if defined(SR_PIXEL_XRGB8888)
#define CONVERT_VECTOR_PIXELS 0
#elif defined(__ARM_NEON) && defined(__aarch64__) && !defined(__ARM_BIG_ENDIAN)
#include <arm_neon.h>
#define CONVERT_VECTOR_PIXELS 16
#define CONVERT_STREAM_ALIGNMENT 4

// Stores two vectors with STNP, a hint not to keep them in the cache, which has no intrinsic in gcc.
static SR_ALWAYS_INLINE void store_pair(uint32_t* out, uint16x8_t v0, uint16x8_t v1)
{
    __asm__("stnp %q1, %q2, %0" : "=Q"(*(uint8_t(*)[32])(void*)out) : "w"(v0), "w"(v1));
}

// 8-bit lanes, a vector a channel: each channel at the top of its lane, then its top bits
// inserted below it. The four are interleaved here rather than by vst4q_u8, as STNP stores them.
// It is no slower for a small frame, so it stores them whatever stream is.
static SR_ALWAYS_INLINE void convert_vector(uint32_t* out, const sr_pixel_t* in, uint32_t alpha, bool stream)
{
    SR_UNUSED(stream);
    uint16x8_t p0 = vld1q_u16(in);
    uint16x8_t p1 = vld1q_u16(in + 8);
#if defined(SR_PIXEL_RGB565_SWAPPED)
    p0 = vreinterpretq_u16_u8(vrev16q_u8(vreinterpretq_u8_u16(p0)));
    p1 = vreinterpretq_u16_u8(vrev16q_u8(vreinterpretq_u8_u16(p1)));
#endif
    const uint8x16_t r5 = vshrn_high_n_u16(vshrn_n_u16(p0, 8), p1, 8);
    const uint8x16_t g6 = vshrn_high_n_u16(vshrn_n_u16(p0, 3), p1, 3);
    const uint8x16_t b5 = vmovn_high_u16(vmovn_u16(vshlq_n_u16(p0, 3)), vshlq_n_u16(p1, 3));
    const uint8x16_t r = vsriq_n_u8(r5, r5, 5);
    const uint8x16_t g = vsriq_n_u8(g6, g6, 6);
    const uint8x16_t b = vsriq_n_u8(b5, b5, 5);
    const uint8x16_t a = vdupq_n_u8((uint8_t)alpha);
    const uint16x8_t gb0 = vreinterpretq_u16_u8(vzip1q_u8(b, g));
    const uint16x8_t gb1 = vreinterpretq_u16_u8(vzip2q_u8(b, g));
    const uint16x8_t ar0 = vreinterpretq_u16_u8(vzip1q_u8(r, a));
    const uint16x8_t ar1 = vreinterpretq_u16_u8(vzip2q_u8(r, a));
    store_pair(out, vzip1q_u16(gb0, ar0), vzip2q_u16(gb0, ar0));
    store_pair(out + 8, vzip1q_u16(gb1, ar1), vzip2q_u16(gb1, ar1));
}
#elif defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define CONVERT_VECTOR_PIXELS 16
#define CONVERT_STREAM_ALIGNMENT 16

// 8 pixels, in 16-bit lanes: alpha and red in one vector, green and blue in another, then
// interleaved. A 5-bit channel at the top of its lane is widened to 8 bits by one multiply: v << 11
// times 0x108, less the 16 bits that mulhi drops, is v << 3 | v >> 2.
static SR_ALWAYS_INLINE void convert_half(uint32_t* out, const sr_pixel_t* in, uint32_t alpha, bool stream)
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
    __m128i* o = (__m128i*)(void*)out;
    if (stream)
    {
        _mm_stream_si128(o, _mm_unpacklo_epi16(gb, ar));
        _mm_stream_si128(o + 1, _mm_unpackhi_epi16(gb, ar));
    }
    else
    {
        _mm_storeu_si128(o, _mm_unpacklo_epi16(gb, ar));
        _mm_storeu_si128(o + 1, _mm_unpackhi_epi16(gb, ar));
    }
}

// A cache line of out. To stream, out is on a multiple of 16 bytes.
static SR_ALWAYS_INLINE void convert_vector(uint32_t* out, const sr_pixel_t* in, uint32_t alpha, bool stream)
{
    convert_half(out, in, alpha, stream);
    convert_half(out + 8, in + 8, alpha, stream);
}
#else
#define CONVERT_VECTOR_PIXELS 0
#endif

static SR_ALWAYS_INLINE uint32_t convert_pixel(sr_pixel_t pixel, uint32_t alpha)
{
#if defined(SR_PIXEL_XRGB8888)
    return alpha << 24 | (pixel & 0xffffffu);
#else
    const uint32_t p = SR_PIXEL_FIX_BYTE_ORDER(pixel);
    const uint32_t r = (p >> 11) & 0x1f;
    const uint32_t g = (p >> 5) & 0x3f;
    const uint32_t b = p & 0x1f;
    return alpha << 24 | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
#endif
}

static SR_ALWAYS_INLINE void convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha, bool stream)
{
    uint32_t i = 0;
#if CONVERT_VECTOR_PIXELS
    // The pixels before the first that can be streamed.
    for (; stream && i < width && (uintptr_t)(out + i) % CONVERT_STREAM_ALIGNMENT != 0; ++i)
    {
        out[i] = convert_pixel(in[i], alpha);
    }
    for (; i + CONVERT_VECTOR_PIXELS <= width; i += CONVERT_VECTOR_PIXELS)
    {
        convert_vector(out + i, in + i, alpha, stream);
    }
#else
    SR_UNUSED(stream);
#endif
    // The pixels left, or all of them.
    for (; i < width; ++i)
    {
        out[i] = convert_pixel(in[i], alpha);
    }
}

void desktop_convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha)
{
    convert_row(out, in, width, alpha, false);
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
    bool stream;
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
        const sr_pixel_t* in = (const sr_pixel_t*)((const uint8_t*)c->in + (ptrdiff_t)c->pitch * (int32_t)row);
        if (c->stream)
        {
            convert_row(out, in, c->width, c->alpha, true);
        }
        else
        {
            convert_row(out, in, c->width, c->alpha, false);
        }
        if (c->swap)
        {
            for (uint32_t i = 0; i < c->width; ++i)
            {
                const uint32_t p = out[i];
                out[i] = (p >> 24) | ((p >> 8) & 0xff00u) | ((p << 8) & 0xff0000u) | (p << 24);
            }
        }
    }
#if CONVERT_VECTOR_PIXELS && (defined(__SSE2__) || defined(_M_X64))
    // Streamed stores aren't in order with those that tell the other threads that the job is done.
    if (c->stream) { _mm_sfence(); }
#endif
    SR_PROBE_END(convert_job);
}

// The fewest pixels worth a job of their own: waking a thread costs about as much as
// converting this many.
#define CONVERT_JOB_PIXELS 65536

// The fewest pixels to stream on x86. Whatever shows the frame then reads it from memory, so that a
// smaller one, still in the cache otherwise, costs more in all: on a Ryzen 7 5700G (16 MB of L3),
// a quarter more at 1280x720, but a tenth less at 1920x1080 and a fifth less at 2560x1440.
#define CONVERT_STREAM_PIXELS (1920 * 1080)

// The most jobs: more finish little sooner, as memory is the limit, and cost more processor time.
// On an M3 Pro, in pack_viewer at 2380x1546, 3 send a frame as soon as 4, but the slowest 1% of
// their jobs take 30% longer, and 6 take 30% more time summed over the threads. Time it in an app,
// a version a frame: a loop that does nothing else keeps the memory faster than an app finds it.
#define CONVERT_JOBS_MAX 4

void desktop_convert(uint8_t* out, size_t stride, const sr_pixel_t* in, int32_t pitch, uint32_t width, uint32_t height, uint32_t alpha, bool swap)
{
    // Every row starts on a whole pixel, which is all that convert_row needs: it streams from the
    // first pixel that can be. Not on a vector's 16 bytes: a display's rows are as far apart as its
    // width takes.
    assert((uintptr_t)out % sizeof(uint32_t) == 0 && stride % sizeof(uint32_t) == 0);
    assert((uintptr_t)in % sizeof(sr_pixel_t) == 0 && pitch % (int32_t)sizeof(sr_pixel_t) == 0);

    const uint32_t threads = platform_thread_count();
    const uint32_t most = width * height / CONVERT_JOB_PIXELS;
    uint32_t jobs = threads < most ? threads : most;
    if (jobs > CONVERT_JOBS_MAX) { jobs = CONVERT_JOBS_MAX; }
    if (jobs > height) { jobs = height; }
    if (jobs == 0) { jobs = 1; }
    // The swap reads what was stored.
    const bool stream = !swap && width * height >= CONVERT_STREAM_PIXELS;
    convert_t c = { out, stride, in, pitch, width, height, alpha, swap, stream, jobs };
    if (jobs == 1)
    {
        convert_job(&c, 0);
    }
    else
    {
        platform_run_parallel(&convert_job, &c, jobs);
    }
}
