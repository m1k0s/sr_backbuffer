// What the desktop platforms share: see platform_desktop.h.
#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"
#include "report_input.h"

void platform_log(const char* text)
{
    fputs(text, stdout);
    fflush(stdout);
}

// A desktop has no motion sensors an app can read.
bool platform_motion(platform_motion_t* motion)
{
    assert(motion != NULL);
    SR_UNUSED(motion);
    return false;
}

// A desktop's brightness is the system's: a laptop's built-in screen at most.
bool platform_set_brightness(int32_t level)
{
    SR_UNUSED(level);
    return false;
}

void desktop_app_name(const char* path, char* name, uint32_t size)
{
    const char* start = path;
    for (const char* c = path; *c != '\0'; ++c)
    {
        if (*c == '/' || *c == '\\') { start = c + 1; }
    }
    uint32_t length = (uint32_t)strlen(start);
    const char* exe = ".exe";
    if (length > 4)
    {
        bool matches = true;
        for (uint32_t i = 0; i < 4; ++i)
        {
            const uint32_t c = (uint8_t)start[length - 4 + i];
            matches = matches && (c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) == (uint8_t)exe[i];
        }
        if (matches) { length -= 4; }
    }
    if (length == 0)
    {
        start = "app";
        length = 3;
    }
    if (length > size - 1) { length = size - 1; }
    memcpy(name, start, length);
    name[length] = '\0';
}

void desktop_config_init(app_config_t* config, const char* title, uint16_t width, uint16_t height, uint32_t pixel_size)
{
    config->title = title;
    config->width = width;
    config->height = height;
    config->rotation = sr_display_rotation_0;
    config->orientation = APP_ORIENTATION_ANY;
    config->rotatable = false;
    config->band_rows = 0;
    config->pixel_size = pixel_size;
    config->resize = APP_RESIZE_FIXED;
    config->vsync = true;
    config->motion_rate = 0;
    config->allocator = desktop_allocator();
}

void desktop_config_size(const app_config_t* config, uint32_t* width, uint32_t* height)
{
    bool exchanged = config->rotation == sr_display_rotation_90 || config->rotation == sr_display_rotation_270;
    const uint32_t turned_width = exchanged ? config->height : config->width;
    const uint32_t turned_height = exchanged ? config->width : config->height;
    // A window has no shape of its own, so the other orientation exchanges the size alone.
    if ((config->orientation == APP_ORIENTATION_PORTRAIT && turned_width > turned_height) ||
        (config->orientation == APP_ORIENTATION_LANDSCAPE && turned_height > turned_width))
    {
        exchanged = !exchanged;
    }
    *width = exchanged ? config->height : config->width;
    *height = exchanged ? config->width : config->height;
}

bool desktop_rotation_exchanges(sr_display_rotation_t from, sr_display_rotation_t to)
{
    return ((((uint32_t)from / 90) ^ ((uint32_t)to / 90)) & 1) != 0;
}

uint32_t desktop_pixel_size(uint32_t chosen, float display_scale)
{
    if (chosen != 0) { return chosen; }
    return display_scale > 1.0f ? (uint32_t)(display_scale + 0.5f) : 1;
}

void desktop_window_size(uint32_t width, uint32_t height, uint32_t pixel_size, uint32_t screen_width, uint32_t screen_height, uint32_t* window_width, uint32_t* window_height)
{
    uint32_t size = pixel_size;
    while (size > 1 && (width * size > screen_width || height * size > screen_height)) { --size; }
    *window_width = width * size;
    *window_height = height * size;
    if (*window_width > screen_width || *window_height > screen_height)
    {
        const double fit_width = (double)screen_width / width;
        const double fit_height = (double)screen_height / height;
        const double fit = (fit_width < fit_height ? fit_width : fit_height) * 0.9;
        *window_width = (uint32_t)(width * fit);
        *window_height = (uint32_t)(height * fit);
    }
}

// The largest backbuffer a desktop makes, each way: a pitch of 32-bit pixels that fits an
// int16_t, as sr_display_resize asks; and the smallest.
#define DESKTOP_SIZE_MAX ((uint32_t)((1u << 15) / sizeof(uint32_t) - 1))
#define DESKTOP_SIZE_MIN 16u

void desktop_layout(desktop_layout_t* layout, uint32_t window_width, uint32_t window_height, uint32_t width, uint32_t height, uint32_t pixel_size, bool follow, uint32_t scale_limit)
{
    if (window_width == 0 || window_height == 0)
    {
        return;
    }
    if (follow)
    {
        const uint32_t w = window_width / pixel_size;
        const uint32_t h = window_height / pixel_size;
        layout->target_width = w < DESKTOP_SIZE_MIN ? DESKTOP_SIZE_MIN : w > DESKTOP_SIZE_MAX ? DESKTOP_SIZE_MAX : w;
        layout->target_height = h < DESKTOP_SIZE_MIN ? DESKTOP_SIZE_MIN : h > DESKTOP_SIZE_MAX ? DESKTOP_SIZE_MAX : h;
        layout->scale = (float)pixel_size;
    }
    else
    {
        const float fit_width = (float)window_width / (float)width;
        const float fit_height = (float)window_height / (float)height;
        const float fit = fit_width < fit_height ? fit_width : fit_height;
        layout->target_width = width;
        layout->target_height = height;
        layout->scale = fit >= 1.0f ? (float)(uint32_t)fit : fit;
        if (scale_limit != 0 && layout->scale > (float)scale_limit)
        {
            layout->scale = (float)scale_limit;
        }
    }
    layout->shown_width = (uint32_t)((float)layout->target_width * layout->scale + 0.5f);
    layout->shown_height = (uint32_t)((float)layout->target_height * layout->scale + 0.5f);
    if (layout->shown_width < 1) { layout->shown_width = 1; }
    if (layout->shown_height < 1) { layout->shown_height = 1; }
    layout->shown_x = ((int32_t)window_width - (int32_t)layout->shown_width) / 2;
    layout->shown_y = ((int32_t)window_height - (int32_t)layout->shown_height) / 2;
}

// v rounded down, as floor does, without libm.
static int32_t floor_whole(float v)
{
    const int32_t i = (int32_t)v;
    return v < (float)i ? i - 1 : i;
}

void desktop_layout_point(const desktop_layout_t* layout, float window_x, float window_y, int32_t* x, int32_t* y)
{
    *x = floor_whole((window_x - (float)layout->shown_x) / layout->scale);
    *y = floor_whole((window_y - (float)layout->shown_y) / layout->scale);
}

uint32_t desktop_grow(uint32_t size, uint32_t capacity)
{
    return size > capacity ? (size + 255) & ~255u : capacity;
}

// Converts a row of the backbuffer's pixels as desktop_convert does, without the swap.
static void convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha)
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
    const convert_t* c = (const convert_t*)data;
    const uint32_t first_row = (uint32_t)((uint64_t)c->height * index / c->jobs);
    const uint32_t end_row = (uint32_t)((uint64_t)c->height * (index + 1) / c->jobs);
    for (uint32_t row = first_row; row < end_row; ++row)
    {
        uint32_t* out = (uint32_t*)(c->out + c->stride * row);
        convert_row(out, (const sr_pixel_t*)((const uint8_t*)c->in + (ptrdiff_t)c->pitch * (int32_t)row), c->width, c->alpha);
        if (c->swap)
        {
            for (uint32_t i = 0; i < c->width; ++i)
            {
                const uint32_t p = out[i];
                out[i] = (p >> 24) | ((p >> 8) & 0xff00u) | ((p << 8) & 0xff0000u) | (p << 24);
            }
        }
    }
}

// The fewest pixels worth a job of their own: waking a thread costs about as much as
// converting this many.
#define CONVERT_JOB_PIXELS 16384

void desktop_convert(uint8_t* out, size_t stride, const sr_pixel_t* in, int32_t pitch, uint32_t width, uint32_t height, uint32_t alpha, bool swap)
{
    const uint32_t threads = platform_thread_count();
    const uint32_t most = width * height / CONVERT_JOB_PIXELS;
    uint32_t jobs = threads < most ? threads : most;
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

uint32_t desktop_click(desktop_clicks_t* clicks, uint32_t button, uint32_t time, int32_t x, int32_t y, uint32_t interval, int32_t near_x, int32_t near_y)
{
    const bool again = clicks->count > 0 && button == clicks->button && time - clicks->time <= interval && abs(x - clicks->x) <= near_x && abs(y - clicks->y) <= near_y;
    clicks->count = again ? clicks->count + 1 : 1;
    clicks->button = button;
    clicks->time = time;
    clicks->x = x;
    clicks->y = y;
    return clicks->count;
}

#if REPORT_SNAPSHOT
// The display a snapshot or a recording is taken from, invalidated after every frame
// (desktop_frame_end): each frame then sends every band, so that a frame begins with row 0 and
// the file gets all of its rows. NULL without --snap or --record.
static sr_display_t* whole_frames;

// The app's clock under a snapshot or a recording: it moves on by a 60th of a second as each
// frame's last row is sent (desktop_clock_fix).
#define RECORD_FPS 60

// The app_frame calls since a row was last sent, under a snapshot or a recording. An app that
// draws only when something changes may never draw again, as its clock stands still until it
// sends a frame: after IDLE_FRAMES_MAX calls, desktop_frame_end ends the snapshot or the
// recording rather than leave a script waiting for its file.
#define IDLE_FRAMES_MAX 600
static uint32_t idle_frames;

// Snapshots (desktop_snapshot): the requested frame's rows are converted to RGB as they are
// sent, into PNG scanlines (a filter byte, 0, then the pixels), and written once the last row
// is in, uncompressed (stored deflate blocks), which needs no zlib.
static struct
{
    sr_display_send_t send;             // the display's own
    const char* path;
    uint32_t frame;                     // the frame to write, from 1
    uint32_t frames;                    // frames begun so far
    uint8_t* scanlines;                 // while that frame is being sent
    uint32_t width;
    uint32_t height;
    uint32_t crc;                       // of the chunk being written
    bool failed;                        // a write failed
} snapshot;

// A row's pixels as 24-bit RGB, 3 bytes a pixel.
static void rgb_row(uint8_t* out, const sr_pixel_t* in, uint32_t count)
{
    // A piece of the row at a time.
    for (uint32_t first = 0; first < count; first += 256)
    {
        uint32_t argb[256];
        const uint32_t length = count - first < 256 ? count - first : 256;
        convert_row(argb, in + first, length, 0);
        for (uint32_t i = 0; i < length; ++i)
        {
            out[3 * (first + i) + 0] = (uint8_t)(argb[i] >> 16);
            out[3 * (first + i) + 1] = (uint8_t)(argb[i] >> 8);
            out[3 * (first + i) + 2] = (uint8_t)argb[i];
        }
    }
}

static uint32_t snapshot_crc(uint32_t crc, const uint8_t* bytes, size_t count)
{
    crc = ~crc;
    for (size_t i = 0; i < count; ++i)
    {
        crc ^= bytes[i];
        for (uint32_t bit = 0; bit < 8; ++bit)
        {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

// Writes bytes of the chunk being written, adding them to its crc.
static void snapshot_write(FILE* file, const void* bytes, size_t count)
{
    snapshot.crc = snapshot_crc(snapshot.crc, (const uint8_t*)bytes, count);
    snapshot.failed = snapshot.failed || fwrite(bytes, 1, count, file) != count;
}

static void snapshot_write_u32(FILE* file, uint32_t value)
{
    const uint8_t bytes[4] = { (uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value };
    snapshot_write(file, bytes, 4);
}

// A chunk's length and type; its data follows, then snapshot_chunk_end.
static void snapshot_chunk_begin(FILE* file, const char* type, uint32_t length)
{
    snapshot_write_u32(file, length);
    snapshot.crc = 0;
    snapshot_write(file, type, 4);
}

static void snapshot_chunk_end(FILE* file)
{
    const uint32_t crc = snapshot.crc;
    snapshot_write_u32(file, crc);
}

static bool snapshot_write_png(void)
{
    FILE* file = fopen(snapshot.path, "wb");
    if (file == NULL)
    {
        return false;
    }
    snapshot.failed = false;
    static const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    snapshot_write(file, signature, sizeof(signature));

    snapshot_chunk_begin(file, "IHDR", 13);
    snapshot_write_u32(file, snapshot.width);
    snapshot_write_u32(file, snapshot.height);
    static const uint8_t format[5] = { 8, 2, 0, 0, 0 };     // 8-bit RGB, deflate, no interlace
    snapshot_write(file, format, sizeof(format));
    snapshot_chunk_end(file);

    // A zlib stream of stored blocks of up to 65535 bytes, each after a 5-byte header.
    const size_t size = (size_t)snapshot.height * (1 + (size_t)snapshot.width * 3);
    const size_t blocks = (size + 65534) / 65535;
    snapshot_chunk_begin(file, "IDAT", (uint32_t)(2 + size + 5 * blocks + 4));
    static const uint8_t zlib_header[2] = { 0x78, 0x01 };
    snapshot_write(file, zlib_header, sizeof(zlib_header));
    uint32_t adler_a = 1;
    uint32_t adler_b = 0;
    for (size_t at = 0; at < size; at += 65535)
    {
        const uint32_t length = (uint32_t)(size - at < 65535 ? size - at : 65535);
        const uint8_t header[5] = { (uint8_t)(at + length == size ? 1 : 0), (uint8_t)length, (uint8_t)(length >> 8), (uint8_t)~length, (uint8_t)(~length >> 8) };
        snapshot_write(file, header, sizeof(header));
        snapshot_write(file, snapshot.scanlines + at, length);
        for (uint32_t i = 0; i < length; ++i)
        {
            adler_a = (adler_a + snapshot.scanlines[at + i]) % 65521;
            adler_b = (adler_b + adler_a) % 65521;
        }
    }
    snapshot_write_u32(file, (adler_b << 16) | adler_a);
    snapshot_chunk_end(file);

    snapshot_chunk_begin(file, "IEND", 0);
    snapshot_chunk_end(file);
    const bool closed = fclose(file) == 0;
    return closed && !snapshot.failed;
}

static void snapshot_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    snapshot.send(display, pixels, pitch, x, y, w, h);
    idle_frames = 0;
    if (snapshot.path == NULL)
    {
        return;
    }
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    if (y == 0 && ++snapshot.frames == snapshot.frame)
    {
        snapshot.width = (uint32_t)backbuffer->width;
        snapshot.height = (uint32_t)backbuffer->height;
        snapshot.scanlines = (uint8_t*)calloc(snapshot.height, 1 + (size_t)snapshot.width * 3);
        if (snapshot.scanlines == NULL)
        {
            platform_log("snapshot: no memory for the frame\n");
            snapshot.path = NULL;
            platform_quit();
            return;
        }
    }
    if ((uint32_t)y + h == (uint32_t)backbuffer->height)
    {
        desktop_clock_fix((uint64_t)snapshot.frames * 1000000u / RECORD_FPS);
    }
    if (snapshot.scanlines == NULL)
    {
        return;
    }
    // Whole rows, as sr_display_present sends them.
    assert(x == 0 && w == snapshot.width && (uint32_t)y + h <= snapshot.height);
    for (uint32_t row = 0; row < h; ++row)
    {
        const sr_pixel_t* in = (const sr_pixel_t*)((const uint8_t*)pixels + (int32_t)row * pitch);
        rgb_row(snapshot.scanlines + ((size_t)y + row) * (1 + (size_t)snapshot.width * 3) + 1, in, w);
    }
    if ((uint32_t)y + h < snapshot.height)
    {
        return;
    }
    char line[512];
    if (snapshot_write_png())
    {
        snprintf(line, sizeof(line), "snapshot: wrote frame %u, %ux%u, to %s\n", (unsigned)snapshot.frame, (unsigned)snapshot.width, (unsigned)snapshot.height, snapshot.path);
    }
    else
    {
        snprintf(line, sizeof(line), "snapshot: couldn't write %s\n", snapshot.path);
    }
    platform_log(line);
    free(snapshot.scanlines);
    snapshot.scanlines = NULL;
    snapshot.path = NULL;
    platform_quit();
}

// Recordings (desktop_snapshot's --record): each row is converted to RGB and written as it is
// sent, and the app's clock moves on as each frame's last row is in.
static struct
{
    sr_display_send_t send;             // the display's own
    const char* path;
    FILE* file;                         // NULL once the recording ends
    uint32_t frames;                    // to write
    uint32_t written;                   // frames written whole
    uint32_t width;                     // the first frame's
    uint32_t height;
    bool failed;                        // a write failed
} record;

// Closes the file, says how the recording went and quits. why is what stopped it early, or NULL.
static void record_end(const char* why)
{
    const bool closed = fclose(record.file) == 0;
    record.file = NULL;
    char line[2 * DESKTOP_PATH_SIZE + 256];
    if (record.failed || !closed)
    {
        snprintf(line, sizeof(line), "record: couldn't write %s\n", record.path);
    }
    else
    {
        snprintf(line, sizeof(line), "record: wrote %u frames%s%s, %ux%u at %u fps, to %s; make a video with: ffmpeg -f rawvideo -pix_fmt rgb24 -s %ux%u -r %u -i %s -pix_fmt yuv420p video.mp4\n",
                 (unsigned)record.written, why != NULL ? ", stopped as " : "", why != NULL ? why : "", (unsigned)record.width, (unsigned)record.height, (unsigned)RECORD_FPS, record.path,
                 (unsigned)record.width, (unsigned)record.height, (unsigned)RECORD_FPS, record.path);
    }
    platform_log(line);
    platform_quit();
}

static void record_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    record.send(display, pixels, pitch, x, y, w, h);
    idle_frames = 0;
    if (record.file == NULL)
    {
        return;
    }
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    if (y == 0 && record.written == 0)
    {
        record.width = (uint32_t)backbuffer->width;
        record.height = (uint32_t)backbuffer->height;
    }
    else if (y == 0 && ((uint32_t)backbuffer->width != record.width || (uint32_t)backbuffer->height != record.height))
    {
        record_end("the frame's size changed");
        return;
    }
    // Whole rows, in order, as sr_display_present sends them.
    assert(x == 0 && w == record.width && (uint32_t)y + h <= record.height);
    for (uint32_t row = 0; row < h; ++row)
    {
        uint8_t out[3 * 256];
        const sr_pixel_t* in = (const sr_pixel_t*)((const uint8_t*)pixels + (int32_t)row * pitch);
        for (uint32_t first = 0; first < w; first += 256)
        {
            const uint32_t count = w - first < 256 ? w - first : 256u;
            rgb_row(out, in + first, count);
            record.failed = record.failed || fwrite(out, 3, count, record.file) != count;
        }
    }
    if ((uint32_t)y + h < record.height)
    {
        return;
    }
    ++record.written;
    desktop_clock_fix((uint64_t)record.written * 1000000u / RECORD_FPS);
    if (record.written == record.frames || record.failed)
    {
        record_end(NULL);
    }
}

// Ends a snapshot or a recording whose app has sent nothing in IDLE_FRAMES_MAX calls.
static void idle_end(void)
{
    if (record.file != NULL)
    {
        record_end("the app drew nothing more");
        return;
    }
    char line[256];
    snprintf(line, sizeof(line), "snapshot: frame %u never came: the app sent %u frames, then none in %u calls of app_frame, waiting on a change that the fixed clock never brings\n",
             (unsigned)snapshot.frame, (unsigned)snapshot.frames, (unsigned)IDLE_FRAMES_MAX);
    platform_log(line);
    free(snapshot.scanlines);
    snapshot.scanlines = NULL;
    snapshot.path = NULL;
    platform_quit();
}
#endif

// A count from the command line: digits only, up to a million; anything else is fallback.
static uint32_t option_count(const char* text, uint32_t fallback)
{
    uint32_t n = 0;
    for (const char* c = text; *c >= '0' && *c <= '9' && n < 1000000; ++c)
    {
        n = n * 10 + (uint32_t)(*c - '0');
    }
    return n >= 1 ? n : fallback;
}

// A size along one axis from the command line, from text on: digits only, from DESKTOP_SIZE_MIN
// to DESKTOP_SIZE_MAX, followed by end; 0 if not. text is left past end.
static uint32_t option_length(const char** text, char end)
{
    uint32_t n = 0;
    const char* c = *text;
    for (; *c >= '0' && *c <= '9' && n <= DESKTOP_SIZE_MAX; ++c)
    {
        n = n * 10 + (uint32_t)(*c - '0');
    }
    if (c == *text || *c != end || n < DESKTOP_SIZE_MIN || n > DESKTOP_SIZE_MAX)
    {
        return 0;
    }
    *text = c + 1;
    return n;
}

// The last --snap-size's value, WxH, in width and height: false if the option isn't given. Both
// are 0 if the value isn't a size from DESKTOP_SIZE_MIN to DESKTOP_SIZE_MAX each way.
static bool option_size(int argc, const char* const argv[], uint32_t* width, uint32_t* height)
{
    bool given = false;
    for (int32_t i = 1; i < (int32_t)argc; ++i)
    {
        if (strcmp(argv[i], "--snap-size") != 0)
        {
            continue;
        }
        given = true;
        const char* text = i + 1 < (int32_t)argc ? argv[++i] : "";
        *width = option_length(&text, 'x');
        *height = *width != 0 ? option_length(&text, '\0') : 0;
        if (*height == 0)
        {
            *width = 0;
        }
    }
    return given;
}

void desktop_snapshot_size(app_config_t* config, int argc, const char* const argv[])
{
    uint32_t width = 0;
    uint32_t height = 0;
    if (!option_size(argc, argv, &width, &height) || width == 0)
    {
        return;
    }
    // The size before the rotation that desktop_config_size turns into width by height, if the
    // orientation allows it.
    config->width = (uint16_t)width;
    config->height = (uint16_t)height;
    uint32_t turned_width;
    uint32_t turned_height;
    desktop_config_size(config, &turned_width, &turned_height);
    if (turned_width != width)
    {
        config->width = (uint16_t)height;
        config->height = (uint16_t)width;
    }
    config->resize = APP_RESIZE_FIXED;
}

// The options are read whatever the build, so that one built without REPORT_SNAPSHOT says so
// and quits rather than run on for a script waiting for its file.
bool desktop_snapshot(sr_display_t* display, int argc, const char* const argv[])
{
    assert(display != NULL);
    const char* path = NULL;
    uint32_t frame = 1;
    const char* record_path = NULL;
    uint32_t record_seconds = 10;
    for (int32_t i = 1; i < (int32_t)argc; ++i)
    {
        const bool has_value = i + 1 < (int32_t)argc;
        if (strcmp(argv[i], "--snap") == 0)
        {
            path = has_value ? argv[++i] : "";
        }
        else if (strcmp(argv[i], "--snap-frame") == 0 && has_value)
        {
            frame = option_count(argv[++i], 1);
        }
        else if (strcmp(argv[i], "--record") == 0)
        {
            record_path = has_value ? argv[++i] : "";
        }
        else if (strcmp(argv[i], "--record-seconds") == 0 && has_value)
        {
            record_seconds = option_count(argv[++i], 10);
        }
    }
    uint32_t width = 0;
    uint32_t height = 0;
    if (option_size(argc, argv, &width, &height) && width == 0)
    {
        char line[96];
        snprintf(line, sizeof(line), "snapshot: --snap-size needs a size WxH, each from %u to %u\n", (unsigned)DESKTOP_SIZE_MIN, (unsigned)DESKTOP_SIZE_MAX);
        platform_log(line);
        platform_quit();
        return false;
    }
    if (path == NULL && record_path == NULL)
    {
        return false;
    }
#if REPORT_SNAPSHOT
    if (path != NULL && record_path != NULL)
    {
        platform_log("snapshot: --snap and --record can't be used together\n");
        platform_quit();
        return false;
    }
    if (record_path != NULL)
    {
        record.file = record_path[0] != '\0' ? fopen(record_path, "wb") : NULL;
        if (record.file == NULL)
        {
            platform_log(record_path[0] == '\0' ? "record: --record needs a file name\n" : "record: couldn't open the file\n");
            platform_quit();
            return false;
        }
        record.path = record_path;
        record.frames = record_seconds * RECORD_FPS;
        record.send = display->send;
        display->send = &record_send;
        whole_frames = display;
        desktop_clock_fix(0);
        return true;
    }
    if (path[0] == '\0')
    {
        platform_log("snapshot: --snap needs a file name\n");
        platform_quit();
        return false;
    }
    snapshot.path = path;
    snapshot.frame = frame;
    snapshot.send = display->send;
    display->send = &snapshot_send;
    whole_frames = display;
    desktop_clock_fix(0);
    return true;
#else
    SR_UNUSED(display);
    SR_UNUSED(frame);
    SR_UNUSED(record_seconds);
    platform_log(path != NULL ? "snapshot: --snap needs a build with -DREPORT_SNAPSHOT=1\n" : "record: --record needs a build with -DREPORT_SNAPSHOT=1\n");
    platform_quit();
    return false;
#endif
}

#if REPORT_FPS
// The frames a second since the last report, every 2 seconds, from the first frame on.
static void report_fps(uint64_t now_us)
{
    static uint64_t last_us = 0;
    static uint32_t frames = 0;
    if (last_us == 0) { last_us = now_us; return; }
    ++frames;
    const uint64_t elapsed_us = now_us - last_us;
    if (elapsed_us < 2000000u) { return; }
    const uint32_t tenths = (uint32_t)(((uint64_t)frames * 10000000u + elapsed_us / 2) / elapsed_us);
    char line[32];
    snprintf(line, sizeof(line), "fps: %u.%u\n", (unsigned)(tenths / 10), (unsigned)(tenths % 10));
    platform_log(line);
    last_us = now_us;
    frames = 0;
}
#endif

#if REPORT_MEMORY
static void report_memory(void)
{
    platform_memory_t memory;
    if (!platform_memory(&memory)) { return; }
    char line[160];
    snprintf(line, sizeof(line), "memory: app resident %" PRIu64 " used %" PRIu64 ", system free %" PRIu64 " of %" PRIu64 "\n",
             memory.resident, memory.used, memory.system_free, memory.system_total);
    platform_log(line);
}
#endif

#if REPORT_STACK
// Every thread's stack use the platform can tell, on one line; once only, that it can't.
static void report_stack(void)
{
    static bool unknown_said = false;
    char line[512];
    int32_t length = snprintf(line, sizeof(line), "stack:");
    bool any = false;
    for (uint32_t thread = 0; thread < platform_thread_count() && length < (int32_t)sizeof(line); ++thread)
    {
        platform_stack_t stack;
        if (!platform_stack(thread, &stack)) { continue; }
        length += snprintf(line + length, sizeof(line) - (size_t)length, "%s thread %u used %u of %u bytes", any ? "," : "", (unsigned)thread, (unsigned)stack.used, (unsigned)stack.size);
        any = true;
    }
    if (any)
    {
        platform_log(line);
        platform_log("\n");
    }
    else if (!unknown_said)
    {
        platform_log("stack: this platform can't tell its threads' stack use\n");
        unknown_said = true;
    }
}
#endif

void desktop_frame_end(void)
{
#if REPORT_SNAPSHOT
    if (whole_frames != NULL)
    {
        sr_display_invalidate(whole_frames);
        if ((snapshot.path != NULL || record.file != NULL) && ++idle_frames == IDLE_FRAMES_MAX)
        {
            idle_end();
        }
    }
#endif
#if REPORT_FPS || REPORT_MEMORY || REPORT_STACK
    const uint64_t now_us = desktop_clock_us();
#endif
#if REPORT_FPS
    report_fps(now_us);
#endif
#if REPORT_MEMORY || REPORT_STACK
    // The others every 2 seconds, from the first frame on.
    static uint64_t last_us = 0;
    if (last_us != 0 && now_us - last_us < 2000000u) { return; }
    last_us = now_us;
#endif
#if REPORT_MEMORY
    report_memory();
#endif
#if REPORT_STACK
    report_stack();
#endif
}

void desktop_event(const app_event_t* event)
{
#if REPORT_INPUT
    report_input(event);
#endif
    app_event(event);
}
