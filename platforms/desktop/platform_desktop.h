// What the desktop platforms (macOS, Linux, Windows) share, none of it tied to a windowing
// system: the app's default configuration, the size of the window to open, where the frame is
// shown in the window as it is resized, the frame's pixels as 32-bit ones, click counts, and
// the REPORT_* switches' snapshots and reports. platform_desktop.c also gives them platform_log,
// and platform_files.c platform_file_open, platform_file_close, platform_file_write and
// platform_filesystem. The clock, threads and file system calls aren't here: they are an
// operating system's (platforms/posix, platforms/windows/src/platform_windows.c), the threads on
// thread_pool.h's pool.
#ifndef PLATFORM_DESKTOP_H
#define PLATFORM_DESKTOP_H

#include <stdio.h>
#include "app.h"
#include "platform.h"

#ifdef __cplusplus
extern "C" {
#endif

// The app's name, from the path its executable was started by (argv[0], say): the file's name,
// without the directories before it or a ".exe" after it, cut to fit in size bytes with its
// nul; "app" if that leaves nothing. The default title, and what the windowing system knows the
// app by (X's WM_CLASS, a Win32 window class, the Mac's Quit menu item), whatever its title.
void desktop_app_name(const char* path, char* name, uint32_t size);

// The clock a platform paces itself by, in microseconds: the monotonic clock, which
// desktop_clock_fix doesn't stop. The operating system's file gives it, with platform.h's clock.
uint64_t desktop_clock_us(void);

// The same kind of clock in nanoseconds, for timing (desktop_trace.c). Its zero may differ from
// desktop_clock_us's.
uint64_t desktop_clock_ns(void);

// Stops the app's clock (platform_millis, platform_micros, platform_micros64) at us
// microseconds until the next call, for a recording (desktop_snapshot); DESKTOP_CLOCK_FREE lets
// it run with desktop_clock_us again. Call it on the app's thread.
void desktop_clock_fix(uint64_t us);

// desktop_clock_fix's value for a clock that runs.
#define DESKTOP_CLOCK_FREE UINT64_MAX

// The desktops' default allocator: malloc and free, counting the bytes of its blocks for its
// usage (used and peak; size and largest are 0, as malloc gets more from the system as it needs
// to). The operating system's file gives it (platforms/posix, platform_windows.c), where malloc
// can tell a block's size.
sr_allocator_t desktop_allocator(void);

// The folders platform_file_open and platform_file_write use (platform_files.c), set before
// app_init: each a path in UTF-8 without a separator after it, or NULL for none (the calls then
// fail). The paths are copied; a folder that doesn't exist yet is made when a file is written.
// A path that doesn't fit DESKTOP_PATH_SIZE with a file's name is taken as none.
void desktop_files_init(const char* resources, const char* data, const char* cache);

// The longest path a file can have, in bytes with its nul.
#define DESKTOP_PATH_SIZE 1024

// The smallest file platform_file_open maps: smaller ones it reads, as a read costs less than
// making a mapping, taking its page faults and removing it.
#define DESKTOP_FILE_MAP_MIN (64 * 1024)

// What platform_files.c needs of the operating system (platforms/posix, platform_windows.c):
// paths are UTF-8, with / or the system's separator between folders.
// Opens a file as fopen does.
FILE* desktop_file_open(const char* path, const char* mode);
// Maps the first size bytes of a file open for reading, read only: NULL if it can't. The
// mapping outlives the FILE, until desktop_file_unmap.
const void* desktop_file_map(FILE* file, uint32_t size);
// Unmaps what desktop_file_map mapped.
void desktop_file_unmap(const void* data, uint32_t size);
// Writes a file's buffers through to the disk, after fflush.
void desktop_file_sync(FILE* file);
// Replaces to with from, in one step where the file system can, as rename does on POSIX.
bool desktop_file_replace(const char* from, const char* to);
// Makes a folder; true if it exists already.
bool desktop_folder_make(const char* path);
// The file system an existing file or folder is on, with available what the user may write:
// false if it can't tell.
bool desktop_filesystem(const char* path, platform_filesystem_t* filesystem);

// Fills in a config with a desktop's defaults: whole-frame, unrotated, APP_RESIZE_FIXED,
// vsync, desktop_allocator, and the title (the app's name), size and pixel size (0 for
// automatic: desktop_pixel_size) given.
void desktop_config_init(app_config_t* config, const char* title, uint16_t width, uint16_t height, uint32_t pixel_size);

// The backbuffer's size for a config: its size, exchanged by a rotation of 90 or 270, and
// exchanged again if that isn't the orientation's shape.
void desktop_config_size(const app_config_t* config, uint32_t* width, uint32_t* height);

// Whether turning from one rotation to another exchanges the backbuffer's width and height
// (platform_set_rotation): by 90 or 270 degrees.
bool desktop_rotation_exchanges(sr_display_rotation_t from, sr_display_rotation_t to);

// The largest pixel size the keys choose (Command-1 to 4 on macOS, Ctrl-1 to 4 elsewhere; 0
// chooses the automatic one).
#define DESKTOP_PIXEL_SIZE_MAX 4

// The screen pixels across each backbuffer pixel takes, for the pixel size the config or the
// keys chose: that, or if it is 0 (automatic), the scale of the display the window is on (screen
// pixels per logical pixel), rounded to a whole number and at least 1.
uint32_t desktop_pixel_size(uint32_t chosen, float display_scale);

// The size to open a window at (its content, in screen pixels) for a backbuffer of this size,
// on a screen (the room for the content) of this size: at the pixel size, or the largest
// whole number of pixels below it that fits; or if even 1 doesn't, 0.9 of the size that fits.
void desktop_window_size(uint32_t width, uint32_t height, uint32_t pixel_size, uint32_t screen_width, uint32_t screen_height, uint32_t* window_width, uint32_t* window_height);

// Where the frame is shown in a window, worked out by desktop_layout.
typedef struct
{
    uint32_t target_width;              // the backbuffer's size: with APP_RESIZE_FOLLOW, the size it should have
    uint32_t target_height;
    float scale;                        // window pixels per backbuffer pixel
    int32_t shown_x;                    // where it's shown, centred in the window, in window pixels
    int32_t shown_y;
    uint32_t shown_width;
    uint32_t shown_height;
} desktop_layout_t;

// Lays the frame out in a window of this size (in screen pixels), for a backbuffer of this
// size. APP_RESIZE_FIXED (follow false): the backbuffer at the largest whole number of window
// pixels per pixel that fits, no more than scale_limit if it isn't 0, or if 1 doesn't fit, as
// large as fits. APP_RESIZE_FOLLOW: the backbuffer the size that fits the window at the pixel
// size (at least 16 pixels each way, and with a pitch of 32-bit pixels that fits an int16_t, as
// sr_display_resize asks), at the pixel size. Either way centred, on whole pixels. A window
// with no width or height leaves the layout as it was.
void desktop_layout(desktop_layout_t* layout, uint32_t window_width, uint32_t window_height, uint32_t width, uint32_t height, uint32_t pixel_size, bool follow, uint32_t scale_limit);

// Where a point in the window (in screen pixels) falls in the backbuffer, rounded down: also
// left of or above the frame, where it's negative.
void desktop_layout_point(const desktop_layout_t* layout, float window_x, float window_y, int32_t* x, int32_t* y);

// The size a buffer that only grows (the frame a backbuffer is sent into) takes for a size
// along one axis: as it is if that fits, or else the next multiple of 256 pixels, so that
// dragging a window's edge only makes a new one now and then.
uint32_t desktop_grow(uint32_t size, uint32_t capacity);

// Converts what a display's send is given (height rows of width pixels, pitch bytes apart) to
// 0xAARRGGBB, its alpha the one given (0 or 0xff), into a frame of 32-bit pixels whose rows are
// stride bytes apart, from out on. 565 channels are widened by repeating their top bits, so
// that white stays white. swap reverses each pixel's bytes, for a server of the other byte
// order. Rows start on whole pixels (asserted) and need no more alignment than that. They are
// shared among the platform's threads (platform_run_parallel), so call it from the app's thread.
void desktop_convert(uint8_t* out, size_t stride, const sr_pixel_t* in, int32_t pitch, uint32_t width, uint32_t height, uint32_t alpha, bool swap);

// Converts one row of width pixels as desktop_convert does, without the swap. in and out can have
// any alignment that their types allow.
void desktop_convert_row(uint32_t* out, const sr_pixel_t* in, uint32_t width, uint32_t alpha);

// Click counts, for a windowing system that doesn't count them (X), or only to two (Windows).
typedef struct
{
    uint32_t button;                    // the last press's button, time (in ms) and position
    uint32_t time;
    int32_t x;
    int32_t y;
    uint32_t count;                     // its click count
} desktop_clicks_t;

// A press's click count: the next click if it is the same button as the last, at most interval
// ms after it, and at most near_x and near_y pixels from it; otherwise 1.
uint32_t desktop_click(desktop_clicks_t* clicks, uint32_t button, uint32_t time, int32_t x, int32_t y, uint32_t interval, int32_t near_x, int32_t near_y);

// 1 to build in snapshots (desktop_snapshot), as on the ESP32 (main_esp32.cpp): build with
// -DREPORT_SNAPSHOT=1.
#ifndef REPORT_SNAPSHOT
#define REPORT_SNAPSHOT 0
#endif

// Snapshots and recordings from the command line, for a script or an agent to see the app
// without the window server's screenshots and their permissions: the backbuffer's pixels as
// they were sent.
//
//     --snap FILE         write a frame to FILE as a PNG, then quit (platform_quit)
//     --snap-frame N      the frame: the Nth the display sends, from 1 (1 by default)
//     --record FILE       write every frame to FILE as raw 24-bit RGB, top row first, then quit
//     --record-seconds N  how long a recording is, at 60 frames a second (10 by default)
//     --script FILE       run the commands in FILE (- for stdin), then quit: see docs/scripting.md
//     --snap-size WxH     the backbuffer's size, from 16 to 8191 each way (desktop_snapshot_size)
//
// A snapshot or a recording fixes the app's clock (desktop_clock_fix) at 0 and moves it on a 60th
// of a second with each frame sent, so that a video plays at the app's speed however long the
// frames took, and an app that animates by the clock or seeds from it makes the same frames every
// run. Once written, a recording logs the ffmpeg command line that makes a video of it. The
// frame's size must stay the same: a recording stops at a frame of another size. An app that
// sends nothing in 600 calls of app_frame, such as one that draws only when something changes,
// ends a snapshot without its file, saying so, and a recording with the frames it has.
//
// A script gives the app input and writes frames, as many as wanted in one run: docs/scripting.md
// lists its commands, a line each (script_commands in platform_desktop.c). The steps that
// tools/board.py --input has are the same here. An app draws a frame before the first command,
// and then only as the commands take time: a key, a finger and a button are held for a frame at
// least, and a click takes two frames. The clock moves on a 60th of a second with each app_frame,
// whether or not it sends anything, and the window's own keys, mouse, touches and changes of
// focus are ignored: a script makes the same frames every run. All of it is read before the first
// frame, and if a line isn't a command, the app says which and quits without running any.
//
// Call once the display is made, with the app's config, before the first frame. Without --snap, --record or --script it
// changes nothing; with one, it takes over the display's send, passing every frame on. Other arguments
// are left for the platform. A path is relative to the working directory, which for a Mac app
// started with open is /. What went wrong (no file name, a file it can't read or write, two
// of these options at once, a mistake in a script, a size it can't make, a build without REPORT_SNAPSHOT) goes to platform_log, and the app quits
// all the same.
//
// Returns whether it takes a snapshot or a recording or runs a script. A platform whose wait for the screen or
// for a hidden window may never end, as on a Mac whose screen is asleep, then runs frames without
// it: the fixed clock makes the same frames however fast they run.
bool desktop_snapshot(sr_display_t* display, const app_config_t* config, int argc, const char* const argv[]);

// With --snap-size WxH, makes the backbuffer W by H as the app starts and keeps it so, whatever
// the window and the display it is on: the config's size, and APP_RESIZE_FIXED. Pass it whenever
// snapshots or recordings are compared, as an app that follows the window otherwise takes a size
// that depends on the display's scale. An orientation that wants the other shape makes it H by W,
// as does a rotation the app asks for. Call after app_configure, before the config is read.
// Without the option, or with a value desktop_snapshot refuses, it changes nothing.
void desktop_snapshot_size(app_config_t* config, int argc, const char* const argv[]);

// Reports to platform_log every 2 seconds, as on the ESP32 (main_esp32.cpp), each built in with
// -D<name>=1, for a script or an agent to grep:
//
//     REPORT_FPS      "fps: N.N", app_frame calls a second since the last report
//     REPORT_MEMORY   "memory: app resident N used N, system free N of N" (bytes, platform_memory)
//     REPORT_STACK    "stack: thread T used N of N bytes, ..." (platform_stack), or once that the
//                     platform can't tell
//     REPORT_INPUT    "input: ..." for every event the app is given, as it is given it
//                     (desktop_event; the lines are in report_input.h)
#ifndef REPORT_FPS
#define REPORT_FPS 0
#endif
#ifndef REPORT_MEMORY
#define REPORT_MEMORY 0
#endif
#ifndef REPORT_STACK
#define REPORT_STACK 0
#endif
#ifndef REPORT_INPUT
#define REPORT_INPUT 0
#endif

// Gives the app an event (app_event): every event a desktop sends goes through it, so that
// REPORT_INPUT can print it first. While a script runs (desktop_snapshot), the window's own input
// and changes of focus stop here.
void desktop_event(const app_event_t* event);

// Call after every app_frame. Marks the frame's end for the profiler built in
// (desktop_profiler_frame). Makes the reports built in (REPORT_FPS, REPORT_MEMORY, REPORT_STACK)
// that are due. With --snap or --record (desktop_snapshot) it makes a banded
// display's next frame send every band, as one that skips the bands it leaves unchanged
// (sr_display_present) would leave them out of the file.
void desktop_frame_end(void);

// 1 in builds with build.sh's --trace, which defines it: desktop_trace.c then records the probes
// and the default allocator's blocks (desktop_trace).
#ifndef DESKTOP_TRACE
#define DESKTOP_TRACE 0
#endif
// 1 in builds with build.sh's --tracy, which defines it: desktop_tracy.c then sends the probes and
// the default allocator's blocks to Tracy.
#ifndef DESKTOP_TRACY
#define DESKTOP_TRACY 0
#endif
#if DESKTOP_TRACE && DESKTOP_TRACY
#error "DESKTOP_TRACE and DESKTOP_TRACY both define the probes' hooks: build with one"
#endif

// Records a timeline of the probes (SR_PROBE_BEGIN) on every thread and of the default allocator's
// blocks, from the command line, as tools/board.py's --trace does on a board:
//
//     --trace FILE        write a recording to FILE, as JSON that https://ui.perfetto.dev opens,
//                         then quit (platform_quit)
//     --trace-after N     the seconds from the first frame to the recording (2 by default)
//     --trace-seconds N   the longest it can be (2 by default)
//
// The recording has whole frames only, and stops early once a thread has TRACE_EVENTS events. The
// seconds are the app's clock's (platform_micros64), which a script, a snapshot or a video fixes
// (desktop_snapshot): a scripted run then records the same frames every time. The times in the file
// are real ones. With --script, --snap or --record, those quit the app and the trace doesn't. An app
// that quits earlier writes the whole frames recorded so far.
//
// Call straight after desktop_snapshot. Without --trace it changes nothing. A build without
// DESKTOP_TRACE, or options that are wrong, log so and quit.
void desktop_trace(int argc, const char* const argv[]);

// Call once the main loop ends, before app_cleanup: writes a trace still being recorded.
void desktop_loop_end(void);

// What the platforms tell the profiler built in, desktop_trace.c or desktop_tracy.c. The calls do
// nothing in builds with neither.
#if DESKTOP_TRACE || DESKTOP_TRACY
// Marks the end of a frame. Call it on the app's thread, outside every probe.
void desktop_profiler_frame(void);
// Says which thread the calling one is: 0 for the app's, then the pool's workers, as
// platform_stack numbers them.
void desktop_profiler_thread(uint32_t thread);
// Tell of a block of the default allocator's, with its size in bytes: once it is allocated, and
// before it is freed, as another thread could be given the same address straight after.
void desktop_profiler_allocated(const void* block, size_t size);
void desktop_profiler_freed(const void* block, size_t size);
#else
static inline void desktop_profiler_frame(void) {}
static inline void desktop_profiler_thread(uint32_t thread) { SR_UNUSED(thread); }
static inline void desktop_profiler_allocated(const void* block, size_t size) { SR_UNUSED(block); SR_UNUSED(size); }
static inline void desktop_profiler_freed(const void* block, size_t size) { SR_UNUSED(block); SR_UNUSED(size); }
#endif

#ifdef __cplusplus
}
#endif

#endif
