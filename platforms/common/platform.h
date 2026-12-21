#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file platform.h
 *  Describes the functions each platform provides to an app, which the app calls. Each
 *  platform's implementation is in its `main_<platform>` file under `platforms/<platform>/src/`.
 *  The functions an app provides to a platform, which it calls from its entry point, are
 *  described in app.h.
 *
 *  - **Time and the log:** platform_millis(), platform_micros(), platform_micros64() and
 *    platform_log(); platform_quit() ends the app.
 *  - **The screen:** its scale, safe area and rotation (platform_screen()), turning the display
 *    (platform_set_rotation()), keeping it on and its brightness.
 *  - **Motion sensors:** platform_motion().
 *  - **The clipboard:** platform_clipboard_set(), platform_clipboard_get().
 *  - **Files:** reading a whole file in place, writing one, and the space left on the file
 *    system, in the app's resources, data and cache folders.
 *  - **Threads:** platform_run_parallel() runs jobs on the platform's threads; platform_stack()
 *    reports how much of their stacks they use.
 *  - **Memory and power:** platform_memory(), platform_power().
 */

/**
 *  Get the time since startup.
 *  @return the elapsed time in milliseconds.
 */
uint32_t platform_millis(void);

/**
 *  Get a microsecond clock, for timing (it wraps around every 71 minutes or so).
 *  @return the elapsed time in microseconds.
 */
uint32_t platform_micros(void);

/**
 *  Get a 64-bit microsecond clock, which doesn't wrap around (for half a million years).
 *  @return the elapsed time in microseconds.
 */
uint64_t platform_micros64(void);

/**
 *  Write text to the platform's log: stdout, or a board's serial port.
 *  @param text the text (a nul terminated string), with any newlines it needs.
 */
void platform_log(const char* text);

/**
 *  End the app after this frame: the platform calls app_cleanup, destroys the display and
 *  exits. Ignored where an app can't end itself (a board).
 */
void platform_quit(void);

/** The screen the display is shown on, as platform_screen reports it. */
typedef struct
{
    float scale;                    ///< How many screen pixels across each backbuffer pixel is shown as now: 1 on a board, a whole number on a desktop (less than 1 if even one doesn't fit).
    int16_t inset_left;             ///< The safe area: how far in from the backbuffer's left edge, in its pixels, the app's content should keep (out from under rounded corners, a notch): 0 on a desktop.
    int16_t inset_top;              ///< From its top edge.
    int16_t inset_right;            ///< From its right edge.
    int16_t inset_bottom;           ///< From its bottom edge.
    sr_display_rotation_t rotation; ///< The display's rotation now: the configuration's, platform_set_rotation's, or on a phone, which way it is held.
} platform_screen_t;

/**
 *  Get the screen the display is shown on: its scale, safe area and rotation. They can change
 *  between frames (a window resized, a phone turned), so ask when they are needed.
 *  @param[out] screen  the screen.
 */
void platform_screen(platform_screen_t* screen);

/**
 *  Turn the display: 90 and 270 exchange its backbuffer's width and height, and on a desktop
 *  the window's. Call it from app_event or in app_frame before drawing, not between drawing
 *  and presenting. When the size changes, the app gets an APP_EVENT_RESIZED before this
 *  returns, with platform_screen giving the new rotation.
 *  @param rotation  the rotation, or the nearest the screen gives (platform_screen says which).
 *  @return false if the display couldn't take it, which leaves it as it was: a board's display
 *  can run out of memory for a larger shape unless app_config_t::rotatable is set.
 */
bool platform_set_rotation(sr_display_rotation_t rotation);

/**
 *  Keep the screen on while the app needs it without user input, such as during video playback or
 *  a benchmark. Platforms normally turn off or dim the screen after a period without input,
 *  according to the system setting on desktops and phones. Boards time out after five minutes and
 *  then send APP_EVENT_SUSPENDED until a button is pressed. Setting on to true prevents the
 *  timeout; setting it back to false restarts the idle timer. It is false by default. Platforms
 *  that cannot control the screen ignore this call.
 *  @param on   true to keep the screen on; false to let it turn off again.
 */
void platform_keep_screen_on(bool on);

/**
 *  platform_set_brightness's level for the screen's own brightness: the system's setting, or
 *  a board's panel's default.
 */
#define PLATFORM_BRIGHTNESS_SYSTEM (-1)

/**
 *  Set the screen's brightness while the app runs, such as from a settings screen. It lasts
 *  until changed: across the screen turning off and on, but not after the app ends, when the
 *  system's brightness comes back. On a board it takes effect before the next frame.
 *  @param level    0, the darkest the screen goes (it may be off), to 255, the brightest; or
 *                  PLATFORM_BRIGHTNESS_SYSTEM.
 *  @return false if the platform can't set it (the desktops): the screen is left as it is.
 */
bool platform_set_brightness(int32_t level);

/** The motion sensors a platform has: bits of platform_motion_t::sensors. */
typedef enum
{
    PLATFORM_MOTION_ACCELEROMETER = 1 << 0,    ///< platform_motion_t::acceleration holds readings.
    PLATFORM_MOTION_GYROSCOPE     = 1 << 1     ///< platform_motion_t::rotation_rate holds readings.
} platform_motion_sensor_t;

/**
 *  A vector along the backbuffer's axes as they appear on screen: x points right, y points down
 *  and z points into the screen, away from the viewer.
 *  @code
 *      +--------> x
 *      |  screen
 *      |  (z goes into it)
 *      v
 *      y
 *  @endcode
 */
typedef struct
{
    sr_fixed_t x;   ///< Along the backbuffer's columns, positive to the right.
    sr_fixed_t y;   ///< Along its rows, positive down.
    sr_fixed_t z;   ///< Through the screen, positive away from the viewer.
} platform_axes_t;

/** The motion sensors' readings, as platform_motion reports them. */
typedef struct
{
    uint32_t sensors;               ///< Which readings below there are: platform_motion_sensor_t bits.
    platform_axes_t acceleration;   ///< In g. At rest it points down with magnitude 1: a screen held upright reads 0, 1, 0, and one lying face up reads 0, 0, 1. Movement contributes acceleration in the opposite direction.
    platform_axes_t rotation_rate;  ///< In degrees per second about each axis, positive clockwise looking along it: positive z turns the picture clockwise as the viewer sees it.
    uint64_t micros;                ///< When the newest sample was taken, on platform_micros64's clock.
    uint32_t sample_count;          ///< How many samples the readings are the mean of: those taken since the last call. 0 if none were, and the readings are the last call's again.
} platform_motion_t;

/**
 *  Get the mean of the motion-sensor samples taken since the last call, along the backbuffer's
 *  axes as rotated by the display. Call this once per frame: a platform may retain only the most
 *  recent samples between calls, representing a fraction of a second. Multiplying the mean
 *  rotation rate by the time between the previous and current micros values gives the angle
 *  turned, so integration loses no samples. The platform removes the gyroscope's resting bias;
 *  it may need to keep the sensor still for a second to measure it. Sensors run only when
 *  app_config_t::motion_rate is non-zero. The first samples may take a few frames to arrive; until
 *  then, the readings are 0 and sample_count is 0.
 *  @param[out] motion  the readings.
 *  @return false if the platform has no motion sensors or motion_rate is 0, and motion is left
 *          alone.
 */
bool platform_motion(platform_motion_t* motion);

/**
 *  Put text on the system clipboard, for an app's copy and cut.
 *  A platform without a clipboard ignores it.
 *  @param text     the text, UTF-8, not nul terminated.
 *  @param length   the text's length in bytes.
 */
void platform_clipboard_set(const char* text, uint32_t length);

/**
 *  Get the system clipboard's text, for an app's paste.
 *  @param[out] length  its length in bytes.
 *  @return the text, UTF-8 (not nul terminated), valid until the app_frame it was asked for
 *          in returns; NULL if the clipboard holds no text or the platform has no clipboard.
 */
const char* platform_clipboard_get(uint32_t* length);

/**
 *  Where a file is: the folder platform_file_open and platform_file_write find it in. Each
 *  platform puts them where its own rules say.
 *  @code
 *                  macOS                       Linux                   Windows
 *  RESOURCES       Contents/Resources/         <app>_resources/        <app>_resources\
 *                  resources/ in the app       beside the executable   beside the executable
 *  DATA            ~/Library/Application       $XDG_DATA_HOME/<app>    %APPDATA%\<app>
 *                  Support/<bundle id>
 *  CACHE           ~/Library/Caches/           $XDG_CACHE_HOME/<app>   %LOCALAPPDATA%\<app>
 *                  <bundle id>
 *  @endcode
 *  A sandboxed Mac app's Library is in its container. A board's resources are in its flash, and
 *  its data and cache are folders in a small file system there (384 KB), never backed up.
 */
typedef enum
{
    PLATFORM_FILES_RESOURCES,   ///< Read-only. The files shipped with the app, copied from `apps/<app>/resources/`. The build adds manifest.txt, which lists them because an app cannot list a folder. It has one name per line, in byte order, as platform_file_open() takes it. An app's own resources must not include a manifest.txt.
    PLATFORM_FILES_DATA,        ///< The app's own files, which it can't make again, such as settings and saves: kept between runs and backed up where the platform backs up, so keep them small.
    PLATFORM_FILES_CACHE        ///< Files the app can make or download again: never backed up, and the system may delete them while the app isn't running.
} platform_files_t;

/** An open file, as platform_file_open gives it: its bytes, read only, until platform_file_close. */
typedef struct
{
    const void* data;           ///< The file's bytes, read only: not NULL while it is open, even when size is 0. Nothing follows them, so parse text by size, not to a 0 byte.
    uint32_t size;              ///< How many bytes.
    uint32_t kind;              ///< The platform's own: how it got the bytes.
    sr_allocator_t allocator;   ///< The platform's own: the allocator a block it read into came from.
} platform_file_t;

/**
 *  Open a whole file and expose its bytes until platform_file_close. Where possible, the
 *  platform maps the file, so its bytes use no heap memory. The system may discard mapped pages
 *  when memory is short and reload them when they are accessed; that can require disk I/O. Load
 *  data needed for a frame before drawing, not during it. Small files and files that cannot be
 *  mapped are read into a block from the allocator. Call this from the app's thread, from
 *  app_init until app_cleanup returns.
 *  @param where        the folder the file is in.
 *  @param name         the file's name in it: UTF-8, with / between folders, not starting with
 *                      / and without .. or \ in it.
 *  @param allocator    the allocator used for a block that holds the file's bytes when it cannot
 *                      be mapped.
 *  @param[out] file    the open file. On failure its data is NULL and its size 0, and closing
 *                      it does nothing.
 *  @return false if there is no such file, it can't be read, its block can't be allocated or
 *          the platform has no files. In PLATFORM_FILES_CACHE a missing file is normal.
 */
bool platform_file_open(platform_files_t where, const char* name, sr_allocator_t allocator, platform_file_t* file);

/**
 *  Close a file platform_file_open opened, after which its bytes can't be read. It sets its data
 *  to NULL and its size to 0, so closing it again does nothing.
 *  @param file the file.
 */
void platform_file_close(platform_file_t* file);

/**
 *  Write a whole file, creating it or replacing its previous contents, and creating any
 *  directories in its path. The file is updated atomically: after a crash or failure, it contains
 *  either the old data or the new data, never a partial write. Close the file first if it is open;
 *  some platforms cannot replace an open file. On a board, a write stops both cores for tens of
 *  milliseconds, so write between frames. Call this from the app's thread, from app_init until
 *  app_cleanup returns.
 *  @param where    PLATFORM_FILES_DATA or PLATFORM_FILES_CACHE.
 *  @param name     the file's name in it, as platform_file_open takes.
 *  @param data     the bytes to write. It can be NULL when size is 0.
 *  @param size     how many bytes.
 *  @return false if it wasn't written: where is PLATFORM_FILES_RESOURCES, the disk is full, or
 *          the platform has no files.
 */
bool platform_file_write(platform_files_t where, const char* name, const void* data, uint32_t size);

/** The file system a folder of files is on, as platform_filesystem gives it: in bytes. */
typedef struct
{
    uint64_t total;             ///< Its size.
    uint64_t free;              ///< Of it, what no file holds.
    uint64_t available;         ///< Of that, what the app may write: less than free where the system keeps some for itself, and 0 for PLATFORM_FILES_RESOURCES.
} platform_filesystem_t;

/**
 *  Get the size of the file system a folder of files is on, so that an app can tell whether a
 *  write will fit and show it. A file takes whole blocks, and others' files change what is free
 *  at any time, so a write that fits can still fail. A desktop asks the system each time: ask
 *  when about to write or about once a second to show it, not every frame. Call it from the
 *  app's thread, from app_init until app_cleanup returns.
 *  @param where            the folder.
 *  @param[out] filesystem  its file system.
 *  @return false if the platform can't tell or has no files, and filesystem is left alone.
 */
bool platform_filesystem(platform_files_t where, platform_filesystem_t* filesystem);

/**
 *  Get how many threads platform_run_parallel() runs jobs on, the calling one included.
 *  @return the number of threads: 1 on a platform without them.
 */
uint32_t platform_thread_count(void);

/**
 *  Run jobs on the platform's threads, as an sr_run_parallel_t: job(data, index) for every index
 *  from 0 to count - 1, as many at once as there are threads, the calling one included. It
 *  returns once they have all run. Each thread takes the next index when it finishes a job, so
 *  jobs of uneven cost even out. Call it from the app's thread only. A platform starts its
 *  threads before app_init() or on the first call. If it can't start them, it runs the jobs on
 *  the calling thread; platform_thread_count() says how many it has.
 *  @param job      the job.
 *  @param data     passed to every job.
 *  @param count    how many jobs to run.
 */
void platform_run_parallel(sr_job_t job, void* data, uint32_t count);

/** A thread's stack, as platform_stack reports it. */
typedef struct
{
    uint32_t size;  ///< Its size in bytes.
    uint32_t used;  ///< The most of it the thread has used since it started, in bytes.
} platform_stack_t;

/**
 *  Get how much of a thread's stack it has used: the most since the thread started, which
 *  never goes down. Thread 0 is the app's thread (the one app_frame() runs on); 1 to
 *  platform_thread_count() - 1 are the threads platform_run_parallel() runs jobs on. Any
 *  thread can ask about any thread. The desktops count down to the deepest page of memory the
 *  thread has touched, so they round up to a page and include what ran before the app did.
 *  That scan takes up to about 0.2 ms a thread: call it for reports, not every frame.
 *  @param thread       the thread, less than platform_thread_count().
 *  @param[out] stack   its stack.
 *  @return false if the platform can't tell, and stack is left alone.
 */
bool platform_stack(uint32_t thread, platform_stack_t* stack);

/** Memory, as platform_memory reports it: bytes, 0 where the platform can't tell. */
typedef struct
{
    uint64_t system_total;  ///< The RAM the system has.
    uint64_t system_free;   ///< Of it, what an app could have now without the system swapping or killing.
    uint64_t resident;      ///< The app's memory in RAM now: on a board, the same as used.
    uint64_t used;          ///< The memory the app has allocated and not freed: its heap in use.
} platform_memory_t;

/**
 *  Get the system's memory and the app's. A desktop asks the system for each value, reading a
 *  file on Linux, so it costs more than a frame should spend every time: ask about once a
 *  second to show it. On a board the system and the app are one, so the system's memory is the
 *  heap's (internal RAM and PSRAM together) and the app's is what of it is allocated.
 *  @param[out] memory  the memory.
 *  @return false if the platform can't tell any of it, and memory is left alone.
 */
bool platform_memory(platform_memory_t* memory);

/** Where the device's power comes from, as platform_power reports it. */
typedef enum
{
    PLATFORM_POWER_UNKNOWN,     ///< The platform can't tell: a board that reads only its battery's voltage, with no sign of external power.
    PLATFORM_POWER_BATTERY,     ///< Its battery, which is discharging.
    PLATFORM_POWER_CHARGING,    ///< External power, which is charging the battery.
    PLATFORM_POWER_EXTERNAL     ///< External power, with the battery full or not charging, or with no battery at all.
} platform_power_source_t;

/** The device's power, as platform_power reports it. */
typedef struct
{
    platform_power_source_t source; ///< Where its power comes from.
    int8_t battery_percent;         ///< The battery's charge, 0 to 100, or -1 if there is no battery or the platform can't tell. A board that reads only the battery's voltage gives a rough charge, which drops while the board works hard.
    uint16_t battery_millivolts;    ///< The battery's voltage, or 0 if the platform doesn't read it.
} platform_power_t;

/**
 *  Get the device's power: where it comes from and the battery's charge. A platform asks the
 *  system or reads a sensor, and a board reads at most once a second, so ask about once a
 *  second to show it. A desktop with no battery gives PLATFORM_POWER_EXTERNAL and a charge of
 *  -1.
 *  @param[out] power   the power.
 *  @return false if the platform can't tell any of it, and power is left alone.
 */
bool platform_power(platform_power_t* power);

#ifdef  __cplusplus
}
#endif
