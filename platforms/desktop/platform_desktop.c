// What the desktop platforms share: see platform_desktop.h.
#include <assert.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"
#include "platform_desktop.h"
// A script names keys as the report does.
#define REPORT_INPUT_KEYS REPORT_SNAPSHOT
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
    config->find_target = NULL;
    config->list_targets = NULL;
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
    SR_PROBE_BEGIN(convert_job);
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

// Scripts (desktop_snapshot's --script): the file is read and compiled into actions before the
// first frame, so that a mistake in it stops the app before anything runs, and
// desktop_frame_end then carries them out. The last frame sent is kept as snapshot.scanlines,
// ready for a snap.
typedef enum
{
    SCRIPT_FRAMES,                      // let count frames run
    SCRIPT_EVENT,                       // give the app the event
    SCRIPT_SNAP,                        // write the last frame sent to text
    SCRIPT_FIND,                        // find the target called text, for the events after it
    SCRIPT_TARGETS,                     // list the app's targets
    SCRIPT_QUIT
} script_action_type_t;

typedef struct
{
    script_action_type_t type;
    uint32_t line;                      // the script's line it comes from, from 1
    uint32_t count;
    const char* text;                   // in script.text: a path or a target's name
    const char* window;                 // the window the target is in, or NULL for any
    bool from_target;                   // the event's position is from the last target found
    app_event_t event;
} script_action_t;

static struct
{
    bool running;                       // from before app_init on: the window's own input is ignored
    bool sending;                       // desktop_event is being given the script's own event
    sr_display_t* display;
    sr_display_send_t send;             // the display's own
    char* text;                         // the file, its lines ended with nuls
    script_action_t* actions;
    uint32_t count;
    uint32_t capacity;
    uint32_t next;                      // the action to carry out next
    uint32_t waiting;                   // frames still to run before it
    uint32_t frames;                    // app_frame calls so far
    desktop_clicks_t clicks;
    bool (*find_target)(const char* name, const char* window, app_target_t* target); // the app's
    uint32_t (*list_targets)(void (*write)(const char* text));
    int32_t target_x;                   // the last target found
    int32_t target_y;
} script;

// Two presses of a button this close, in milliseconds of the app's clock and pixels, count as a
// double click.
#define SCRIPT_CLICK_MS 399
#define SCRIPT_CLICK_NEAR 3

// The largest number a script can hold, either side of 0.
#define SCRIPT_NUMBER_MAX 1000000

// What a line can start with, other than a key's name.
typedef enum
{
    SCRIPT_COMMAND_FRAMES,
    SCRIPT_COMMAND_WAIT,
    SCRIPT_COMMAND_SNAP,
    SCRIPT_COMMAND_QUIT,
    SCRIPT_COMMAND_TOUCH,
    SCRIPT_COMMAND_DRAG,
    SCRIPT_COMMAND_MOVE,
    SCRIPT_COMMAND_CLICK,
    SCRIPT_COMMAND_PRESS,
    SCRIPT_COMMAND_RELEASE,
    SCRIPT_COMMAND_SCROLL,
    SCRIPT_COMMAND_COMMAND,
    SCRIPT_COMMAND_TARGETS,
    SCRIPT_COMMAND_KEY                  // KEY MS: the first word is the key's name
} script_command_t;

static const struct
{
    const char* name;
    uint32_t numbers;                   // how many follow it
    bool button;                        // a mouse button's name can follow them
    const char* usage;
    const char* target_usage;           // with a target's name for its position, or NULL if it takes none
} script_commands[] = {
    { "frames", 1, false, "frames N", NULL },
    { "wait", 1, false, "wait MS", NULL },
    { "snap", 0, false, "snap FILE", NULL },
    { "quit", 0, false, "quit", NULL },
    { "touch", 3, false, "touch X Y MS", NULL },
    { "drag", 5, true, "drag X0 Y0 X1 Y1 MS [left|middle|right]", "drag \"NAME\" [in \"WINDOW\"] DX DY MS [left|middle|right]" },
    { "move", 2, false, "move X Y", "move \"NAME\" [in \"WINDOW\"]" },
    { "click", 2, true, "click X Y [left|middle|right]", "click \"NAME\" [in \"WINDOW\"] [left|middle|right]" },
    { "press", 2, true, "press X Y [left|middle|right]", NULL },
    { "release", 2, true, "release X Y [left|middle|right]", NULL },
    { "scroll", 2, false, "scroll DX DY", NULL },
    { "command", 0, false, "command TEXT", NULL },
    { "targets", 0, false, "targets", NULL },
    { "KEY", 1, false, "KEY MS", NULL },
};

static void script_add(const script_action_t* action)
{
    if (script.count == script.capacity)
    {
        const uint32_t capacity = script.capacity == 0 ? 64 : script.capacity * 2;
        script_action_t* actions = (script_action_t*)realloc(script.actions, capacity * sizeof(script_action_t));
        if (actions == NULL)
        {
            platform_log("script: no memory for its commands\n");
            abort();
        }
        script.actions = actions;
        script.capacity = capacity;
    }
    script.actions[script.count++] = *action;
}

static void script_add_frames(uint32_t line, uint32_t count)
{
    script_add(&(script_action_t){ .type = SCRIPT_FRAMES, .line = line, .count = count });
}

static void script_add_event(uint32_t line, const app_event_t* event)
{
    script_add(&(script_action_t){ .type = SCRIPT_EVENT, .line = line, .event = *event });
}

static void script_add_move(uint32_t line, int32_t x, int32_t y)
{
    script_add_event(line, &(app_event_t){ .mouse_move = { APP_EVENT_MOUSE_MOVE, x, y } });
}

// A button going down or up. script_event counts its clicks, by the clock when it is sent.
static void script_add_button(uint32_t line, app_event_type_t type, int32_t x, int32_t y, app_mouse_button_t button)
{
    script_add_event(line, &(app_event_t){ .mouse_button = { type, x, y, button, 1 } });
}

static void script_add_touch(uint32_t line, app_event_type_t type, int32_t x, int32_t y)
{
    script_add_event(line, &(app_event_t){ .touch = { type, 0, x, y } });
}

// The frames that last at least ms milliseconds.
static uint32_t script_ms_frames(int32_t ms)
{
    return ((uint32_t)ms * RECORD_FPS + 999) / 1000;
}

// A whole number, or with hundredths, one with up to two digits after a point, times 100: false
// if text isn't one, or is past SCRIPT_NUMBER_MAX.
static bool script_number(const char* text, bool hundredths, int32_t* value)
{
    const bool negative = *text == '-';
    const char* c = negative ? text + 1 : text;
    int32_t n = 0;
    uint32_t digits = 0;
    for (; *c >= '0' && *c <= '9'; ++c, ++digits)
    {
        n = n * 10 + (*c - '0');
        if (n > SCRIPT_NUMBER_MAX) { return false; }
    }
    if (hundredths)
    {
        n *= 100;
        if (*c == '.')
        {
            ++c;
            for (int32_t place = 10; place > 0 && *c >= '0' && *c <= '9'; place /= 10, ++c, ++digits)
            {
                n += (*c - '0') * place;
            }
        }
    }
    *value = negative ? -n : n;
    return digits > 0 && *c == '\0';
}

static bool script_key(const char* name, app_key_t* key)
{
    for (int32_t i = 0; i < APP_KEY_COUNT; ++i)
    {
        char key_name[16];
        report_input_key((app_key_t)i, key_name, sizeof(key_name));
        if (strcmp(name, key_name) == 0)
        {
            *key = (app_key_t)i;
            return true;
        }
    }
    return false;
}

static bool script_button(const char* name, app_mouse_button_t* button)
{
    static const char* const names[] = { "left", "middle", "right" };
    for (uint32_t i = 0; i < 3; ++i)
    {
        if (strcmp(name, names[i]) == 0)
        {
            *button = (app_mouse_button_t)i;
            return true;
        }
    }
    return false;
}

static bool script_space(char c)
{
    return c == ' ' || c == '\t';
}

// Logs what is wrong with a line, starting with its number.
static void script_error(uint32_t line, const char* what, const char* detail)
{
    char text[DESKTOP_PATH_SIZE + 128];
    snprintf(text, sizeof(text), "script: line %u: %s%s\n", (unsigned)line, what, detail);
    platform_log(text);
}

// Cuts "TEXT" from the start of text, and the spaces after it: NULL if it isn't there or is empty.
static char* script_quoted(char** text)
{
    char* start = *text;
    char* end = *start == '"' ? strchr(start + 1, '"') : NULL;
    if (end == NULL || end == start + 1 || (end[1] != '\0' && !script_space(end[1]))) { return NULL; }
    *end++ = '\0';
    while (script_space(*end)) { ++end; }
    *text = end;
    return start + 1;
}

// Cuts "NAME" [in "WINDOW"] from the start of text: false if it isn't that.
static bool script_target(char** text, script_action_t* find)
{
    find->text = script_quoted(text);
    if (find->text == NULL) { return false; }
    char* in = *text;
    if (strncmp(in, "in", 2) != 0 || !script_space(in[2])) { return true; }
    in += 2;
    while (script_space(*in)) { ++in; }
    find->window = script_quoted(&in);
    *text = in;
    return find->window != NULL;
}

// Adds a line's actions, cutting it into words: false, having said why, if it isn't a command.
static bool script_compile_line(char* text, uint32_t line)
{
    char* end = text + strlen(text);
    while (end > text && (script_space(end[-1]) || end[-1] == '\r')) { --end; }
    *end = '\0';
    while (script_space(*text)) { ++text; }
    if (*text == '\0' || *text == '#')
    {
        return true;
    }

    const char* name = text;
    while (*text != '\0' && !script_space(*text)) { ++text; }
    if (*text != '\0') { *text++ = '\0'; }
    while (script_space(*text)) { ++text; }

    uint32_t command = 0;
    app_key_t key = APP_KEY_SHIFT;
    while (command < SCRIPT_COMMAND_KEY && strcmp(name, script_commands[command].name) != 0) { ++command; }
    if (command == SCRIPT_COMMAND_KEY && !script_key(name, &key))
    {
        script_error(line, "no command or key is called ", name);
        for (uint32_t i = 0; i <= SCRIPT_COMMAND_KEY; ++i)
        {
            platform_log(i == 0 ? "script: the commands are " : ", ");
            platform_log(script_commands[i].usage);
            if (script_commands[i].target_usage != NULL)
            {
                platform_log(", ");
                platform_log(script_commands[i].target_usage);
            }
        }
        platform_log("\n");
        return false;
    }
    if (command == SCRIPT_COMMAND_SNAP || command == SCRIPT_COMMAND_COMMAND)
    {
        // The rest of the line, spaces and all.
        if (*text == '\0')
        {
            script_error(line, "expected ", script_commands[command].usage);
            return false;
        }
        if (command == SCRIPT_COMMAND_SNAP)
        {
            script_add(&(script_action_t){ .type = SCRIPT_SNAP, .line = line, .text = text });
            return true;
        }
        // A frame before the next command, so that an app that quits at a mistake in its own does so
        // before a snap.
        script_add_event(line, &(app_event_t){ .command = { APP_EVENT_COMMAND, text } });
        script_add_frames(line, 1);
        return true;
    }

    // A target's name stands for the first two numbers, which are then from its middle: 0, 0.
    const bool targeted = *text == '"' && script_commands[command].target_usage != NULL;
    const char* usage = targeted ? script_commands[command].target_usage : script_commands[command].usage;
    if (targeted)
    {
        script_action_t find = { .type = SCRIPT_FIND, .line = line };
        if (!script_target(&text, &find))
        {
            script_error(line, "expected ", usage);
            return false;
        }
        script_add(&find);
    }
    const uint32_t first = script.count;

    int32_t n[5] = { 0, 0, 0, 0, 0 };
    uint32_t numbers = targeted ? 2 : 0;
    app_mouse_button_t button = APP_MOUSE_LEFT;
    bool button_given = false;
    bool valid = true;
    while (valid && *text != '\0')
    {
        const char* word = text;
        while (*text != '\0' && !script_space(*text)) { ++text; }
        if (*text != '\0') { *text++ = '\0'; }
        while (script_space(*text)) { ++text; }
        if (numbers < script_commands[command].numbers)
        {
            valid = script_number(word, command == SCRIPT_COMMAND_SCROLL, &n[numbers++]);
        }
        else
        {
            valid = script_commands[command].button && !button_given && script_button(word, &button);
            button_given = true;
        }
    }
    // A count or a time is the last number of the commands that have one.
    const bool counted = command == SCRIPT_COMMAND_FRAMES || command == SCRIPT_COMMAND_WAIT || command == SCRIPT_COMMAND_TOUCH ||
        command == SCRIPT_COMMAND_DRAG || command == SCRIPT_COMMAND_KEY;
    if (!valid || numbers != script_commands[command].numbers || (counted && n[numbers - 1] < 0))
    {
        script_error(line, "expected ", usage);
        return false;
    }

    // How long a key, a finger or a button is held: a frame at least, for the app to see it.
    const uint32_t frames = counted ? script_ms_frames(n[numbers - 1]) : 0;
    const uint32_t held = frames > 0 ? frames : 1;
    switch ((script_command_t)command)
    {
    case SCRIPT_COMMAND_FRAMES: script_add_frames(line, (uint32_t)n[0]); break;
    case SCRIPT_COMMAND_WAIT: script_add_frames(line, frames); break;
    case SCRIPT_COMMAND_QUIT: script_add(&(script_action_t){ .type = SCRIPT_QUIT, .line = line }); break;
    case SCRIPT_COMMAND_TOUCH:
        script_add_touch(line, APP_EVENT_TOUCH_DOWN, n[0], n[1]);
        script_add_frames(line, held);
        script_add_touch(line, APP_EVENT_TOUCH_UP, n[0], n[1]);
        break;
    case SCRIPT_COMMAND_DRAG:
        if (button_given)
        {
            script_add_move(line, n[0], n[1]);
            script_add_frames(line, 1);
            script_add_button(line, APP_EVENT_MOUSE_DOWN, n[0], n[1], button);
        }
        else
        {
            script_add_touch(line, APP_EVENT_TOUCH_DOWN, n[0], n[1]);
        }
        for (uint32_t i = 1; i <= held; ++i)
        {
            const int32_t x = n[0] + (int32_t)((int64_t)(n[2] - n[0]) * i / held);
            const int32_t y = n[1] + (int32_t)((int64_t)(n[3] - n[1]) * i / held);
            script_add_frames(line, 1);
            if (button_given) { script_add_move(line, x, y); } else { script_add_touch(line, APP_EVENT_TOUCH_MOVE, x, y); }
        }
        // A frame at the end before letting go.
        script_add_frames(line, 1);
        if (button_given) { script_add_button(line, APP_EVENT_MOUSE_UP, n[2], n[3], button); } else { script_add_touch(line, APP_EVENT_TOUCH_UP, n[2], n[3]); }
        break;
    case SCRIPT_COMMAND_MOVE: script_add_move(line, n[0], n[1]); break;
    case SCRIPT_COMMAND_CLICK:
        // A frame with the pointer there first, as a hand's click has.
        script_add_move(line, n[0], n[1]);
        script_add_frames(line, 1);
        script_add_button(line, APP_EVENT_MOUSE_DOWN, n[0], n[1], button);
        script_add_frames(line, 1);
        script_add_button(line, APP_EVENT_MOUSE_UP, n[0], n[1], button);
        break;
    case SCRIPT_COMMAND_PRESS:
    case SCRIPT_COMMAND_RELEASE:
        script_add_move(line, n[0], n[1]);
        script_add_button(line, command == SCRIPT_COMMAND_PRESS ? APP_EVENT_MOUSE_DOWN : APP_EVENT_MOUSE_UP, n[0], n[1], button);
        break;
    case SCRIPT_COMMAND_SCROLL:
        script_add_event(line, &(app_event_t){ .scroll = { APP_EVENT_SCROLL, (float)n[0] / 100.0f, (float)n[1] / 100.0f } });
        break;
    case SCRIPT_COMMAND_KEY:
        script_add_event(line, &(app_event_t){ .key = { APP_EVENT_KEY_DOWN, key, false } });
        script_add_frames(line, held);
        script_add_event(line, &(app_event_t){ .key = { APP_EVENT_KEY_UP, key, false } });
        break;
    case SCRIPT_COMMAND_TARGETS: script_add(&(script_action_t){ .type = SCRIPT_TARGETS, .line = line }); break;
    case SCRIPT_COMMAND_SNAP:
    case SCRIPT_COMMAND_COMMAND: break; // above
    }
    for (uint32_t i = first; i < script.count; ++i) { script.actions[i].from_target = targeted; }
    return true;
}

// Reads the whole of a script, "-" for stdin, into script.text: false, having said why, if it
// can't.
static bool script_read(const char* path)
{
    const bool from_stdin = strcmp(path, "-") == 0;
    FILE* file = from_stdin ? stdin : fopen(path, "rb");
    size_t size = 0;
    size_t capacity = 4096;
    char* text = file != NULL ? (char*)malloc(capacity) : NULL;
    while (text != NULL)
    {
        const size_t count = fread(text + size, 1, capacity - 1 - size, file);
        size += count;
        if (count == 0)
        {
            text[size] = '\0';
            break;
        }
        if (size == capacity - 1)
        {
            capacity *= 2;
            char* grown = (char*)realloc(text, capacity);
            if (grown == NULL) { free(text); }
            text = grown;
        }
    }
    const bool failed = file == NULL || text == NULL || ferror(file) != 0;
    if (file != NULL && !from_stdin) { fclose(file); }
    if (failed)
    {
        free(text);
        platform_log("script: couldn't read the file\n");
        return false;
    }
    script.text = text;
    return true;
}

// Reads and compiles a script: false if it has a mistake, after a line about each.
static bool script_load(const char* path)
{
    if (!script_read(path))
    {
        return false;
    }
    bool valid = true;
    uint32_t line = 1;
    // Windows' editors and PowerShell's pipes may start UTF-8 text with a byte order mark.
    const uint32_t mark = strncmp(script.text, "\xef\xbb\xbf", 3) == 0 ? 3 : 0;
    for (char* text = script.text + mark; text != NULL; ++line)
    {
        char* next = strchr(text, '\n');
        if (next != NULL) { *next++ = '\0'; }
        valid = script_compile_line(text, line) && valid;
        text = next;
    }
    return valid;
}

// Keeps what is sent in snapshot.scanlines. A banded display may leave out bands that haven't
// changed, whose rows then stay as they were.
static void script_send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    script.send(display, pixels, pitch, x, y, w, h);
    const uint32_t width = (uint32_t)display->backbuffer->width;
    const uint32_t height = (uint32_t)display->backbuffer->height;
    if (snapshot.scanlines == NULL || width != snapshot.width || height != snapshot.height)
    {
        free(snapshot.scanlines);
        snapshot.scanlines = (uint8_t*)calloc(height, 1 + (size_t)width * 3);
        snapshot.width = width;
        snapshot.height = height;
        if (snapshot.scanlines == NULL)
        {
            return;
        }
    }
    assert((uint32_t)x + w <= width && (uint32_t)y + h <= height);
    for (uint32_t row = 0; row < h; ++row)
    {
        const sr_pixel_t* in = (const sr_pixel_t*)((const uint8_t*)pixels + (int32_t)row * pitch);
        rgb_row(snapshot.scanlines + ((size_t)y + row) * (1 + (size_t)width * 3) + 1 + (size_t)x * 3, in, w);
    }
}

// Gives the app an action's event: false, having said why, if it is a touch off the screen.
static bool script_event(const script_action_t* action)
{
    app_event_t event = action->event;
    if (action->from_target)
    {
        int32_t* x = &event.mouse_move.x;
        int32_t* y = &event.mouse_move.y;
        if (event.type == APP_EVENT_MOUSE_DOWN || event.type == APP_EVENT_MOUSE_UP)
        {
            x = &event.mouse_button.x;
            y = &event.mouse_button.y;
        }
        else if (event.type != APP_EVENT_MOUSE_MOVE)
        {
            x = &event.touch.x;
            y = &event.touch.y;
        }
        *x += script.target_x;
        *y += script.target_y;
    }
    if (event.type == APP_EVENT_TOUCH_DOWN || event.type == APP_EVENT_TOUCH_MOVE)
    {
        const sr_backbuffer_t* backbuffer = script.display->backbuffer;
        if (event.touch.x < 0 || event.touch.y < 0 || event.touch.x >= (int32_t)backbuffer->width || event.touch.y >= (int32_t)backbuffer->height)
        {
            char size[48];
            snprintf(size, sizeof(size), "%ux%u", (unsigned)backbuffer->width, (unsigned)backbuffer->height);
            script_error(action->line, "a touch outside the backbuffer, which is ", size);
            return false;
        }
    }
    else if (event.type == APP_EVENT_MOUSE_DOWN)
    {
        event.mouse_button.clicks = desktop_click(&script.clicks, (uint32_t)event.mouse_button.button, platform_millis(), event.mouse_button.x, event.mouse_button.y, SCRIPT_CLICK_MS, SCRIPT_CLICK_NEAR, SCRIPT_CLICK_NEAR);
    }
    else if (event.type == APP_EVENT_MOUSE_UP)
    {
        event.mouse_button.clicks = script.clicks.count > 0 ? script.clicks.count : 1;
    }
    script.sending = true;
    desktop_event(&event);
    script.sending = false;
    return true;
}

// Writes the last frame sent: false, having said why, if it can't.
static bool script_snap(const script_action_t* action)
{
    if (snapshot.scanlines == NULL)
    {
        script_error(action->line, "no frame to write: the app has sent none", "");
        return false;
    }
    snapshot.path = action->text;
    const bool written = snapshot_write_png();
    snapshot.path = NULL;
    if (!written)
    {
        script_error(action->line, "couldn't write ", action->text);
        return false;
    }
    char line[DESKTOP_PATH_SIZE + 128];
    snprintf(line, sizeof(line), "script: wrote frame %u, %ux%u, to %s\n", (unsigned)script.frames, (unsigned)snapshot.width, (unsigned)snapshot.height, action->text);
    platform_log(line);
    return true;
}

// Finds an action's target, for the events after it: false, having said why, if it isn't there.
static bool script_find(const script_action_t* action)
{
    if (script.find_target == NULL)
    {
        script_error(action->line, "this app has no targets to name: use a position", "");
        return false;
    }
    app_target_t target = { 0 };
    if (!script.find_target(action->text, action->window, &target))
    {
        script_error(action->line, "", target.error);
        return false;
    }
    script.target_x = target.x;
    script.target_y = target.y;
    return true;
}

// Lists the app's targets: false, having said so, if it has none to list.
static bool script_targets(const script_action_t* action)
{
    if (script.list_targets == NULL)
    {
        script_error(action->line, "this app has no targets to list", "");
        return false;
    }
    char line[64];
    snprintf(line, sizeof(line), "script: targets, frame %u:\n", (unsigned)script.frames);
    platform_log(line);
    const uint32_t unnamed = script.list_targets(&platform_log);
    snprintf(line, sizeof(line), "script: %u targets without a name\n", (unsigned)unnamed);
    platform_log(line);
    return true;
}

// After every app_frame: moves the clock on, and once the frames that the script waits for have
// run, carries out its actions up to the next wait. Quits at its end or at a mistake.
static void script_frame_end(void)
{
    ++script.frames;
    desktop_clock_fix((uint64_t)script.frames * 1000000u / RECORD_FPS);
    if (script.waiting > 0) { --script.waiting; }
    bool going = true;
    while (going && script.waiting == 0 && script.next < script.count)
    {
        const script_action_t* action = &script.actions[script.next++];
        switch (action->type)
        {
        case SCRIPT_FRAMES: script.waiting = action->count; break;
        case SCRIPT_EVENT: going = script_event(action); break;
        case SCRIPT_SNAP: going = script_snap(action); break;
        case SCRIPT_FIND: going = script_find(action); break;
        case SCRIPT_TARGETS: going = script_targets(action); break;
        case SCRIPT_QUIT: going = false; break;
        }
    }
    if (!going || script.waiting == 0)
    {
        script.next = script.count;
        platform_quit();
    }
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
bool desktop_snapshot(sr_display_t* display, const app_config_t* config, int argc, const char* const argv[])
{
    assert(display != NULL && config != NULL);
    const char* path = NULL;
    uint32_t frame = 1;
    const char* record_path = NULL;
    uint32_t record_seconds = 10;
    const char* script_path = NULL;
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
        else if (strcmp(argv[i], "--script") == 0)
        {
            script_path = has_value ? argv[++i] : "";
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
    if (path == NULL && record_path == NULL && script_path == NULL)
    {
        return false;
    }
#if REPORT_SNAPSHOT
    if ((path != NULL) + (record_path != NULL) + (script_path != NULL) > 1)
    {
        platform_log("snapshot: only one of --snap, --record and --script can be used at a time\n");
        platform_quit();
        return false;
    }
    if (script_path != NULL)
    {
        if (script_path[0] == '\0')
        {
            platform_log("script: --script needs a file name, or - for stdin\n");
            platform_quit();
            return false;
        }
        if (!script_load(script_path))
        {
            platform_quit();
            return false;
        }
        script.running = true;
        script.display = display;
        script.find_target = config->find_target;
        script.list_targets = config->list_targets;
        script.send = display->send;
        display->send = &script_send;
        desktop_clock_fix(0);
        return true;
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
    SR_UNUSED(config);
    SR_UNUSED(frame);
    SR_UNUSED(record_seconds);
    platform_log(path != NULL ? "snapshot: --snap needs a build with -DREPORT_SNAPSHOT=1\n" :
                 record_path != NULL ? "record: --record needs a build with -DREPORT_SNAPSHOT=1\n" : "script: --script needs a build with -DREPORT_SNAPSHOT=1\n");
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
    desktop_profiler_frame();
#if REPORT_SNAPSHOT
    if (whole_frames != NULL)
    {
        sr_display_invalidate(whole_frames);
        if ((snapshot.path != NULL || record.file != NULL) && ++idle_frames == IDLE_FRAMES_MAX)
        {
            idle_end();
        }
    }
    if (script.running)
    {
        script_frame_end();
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
#if REPORT_SNAPSHOT
    // The pointer resting over the window, say, or another window taking the focus would make a
    // script's frames differ from run to run.
    if (script.running && !script.sending && (event->type <= APP_EVENT_TOUCH_CANCEL || event->type == APP_EVENT_FOCUSED || event->type == APP_EVENT_UNFOCUSED))
    {
        return;
    }
#endif
#if REPORT_INPUT
    report_input(event);
#endif
    app_event(event);
}
