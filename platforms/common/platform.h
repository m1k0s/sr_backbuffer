#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/*
 * What each platform (platforms/<platform>/src/main_<platform>.*) provides an app, which
 * the app calls. What an app provides the platform, which the platform calls from its entry
 * point, is in app.h.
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

/** The motion sensors a platform has: bits of platform_motion_t::sensors. */
typedef enum
{
    PLATFORM_MOTION_ACCELEROMETER = 1 << 0,    ///< platform_motion_t::acceleration holds readings.
    PLATFORM_MOTION_GYROSCOPE     = 1 << 1     ///< platform_motion_t::rotation_rate holds readings.
} platform_motion_sensor_t;

/**
 *  A vector along the backbuffer's axes, as the screen shows it now: x to its right, y down it
 *  and z into the screen, away from the viewer.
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
    sr_fixed_t x;   ///< Along the backbuffer's rows, positive to the right.
    sr_fixed_t y;   ///< Along its columns, positive down.
    sr_fixed_t z;   ///< Through the screen, positive away from the viewer.
} platform_axes_t;

/** The motion sensors' readings, as platform_motion reports them. */
typedef struct
{
    uint32_t sensors;               ///< Which readings below there are: platform_motion_sensor_t bits.
    platform_axes_t acceleration;   ///< In g. At rest it points down and is 1 long: a screen held upright reads 0, 1, 0, and one lying face up 0, 0, 1. Moving adds the opposite of the movement's acceleration.
    platform_axes_t rotation_rate;  ///< In degrees per second about each axis, positive clockwise looking along it: positive z turns the picture clockwise as the viewer sees it.
    uint64_t micros;                ///< When the newest sample was taken, on platform_micros64's clock.
    uint32_t sample_count;          ///< How many samples the readings are the mean of: those taken since the last call. 0 if none were, and the readings are the last call's again.
} platform_motion_t;

/**
 *  Get the motion sensors' readings: the mean of the samples taken since the last call, along
 *  the backbuffer's axes as the display's rotation turns them. Call it once a frame: a
 *  platform can keep only the latest samples, a fraction of a second's, between calls further
 *  apart. The mean rotation rate times the time from the last call's micros to this one's is
 *  the angle turned between them, so integrating it loses no samples. The rotation rate has
 *  the gyroscope's bias at rest taken out, which a platform can need the sensor kept still for
 *  a second to learn. The sensors run only while app_config_t::motion_rate isn't 0, and the
 *  first samples can take a few frames to come: until then the readings are 0, with a
 *  sample_count of 0.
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
 *  thread can ask about any thread.
 *  @param thread       the thread, less than platform_thread_count().
 *  @param[out] stack   its stack.
 *  @return false if the platform can't tell (the desktops), and stack is left alone.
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

#ifdef  __cplusplus
}
#endif
