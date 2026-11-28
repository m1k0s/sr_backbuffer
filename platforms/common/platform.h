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
    sr_display_rotation_t rotation; ///< The display's rotation now: the configuration's, or on a phone, which way it is held.
} platform_screen_t;

/**
 *  Get the screen the display is shown on: its scale, safe area and rotation. They can change
 *  between frames (a window resized, a phone turned), so ask when they are needed.
 *  @param[out] screen  the screen.
 */
void platform_screen(platform_screen_t* screen);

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

#ifdef  __cplusplus
}
#endif
