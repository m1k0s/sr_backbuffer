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
 *  Write text to the platform's log: stdout, or the serial port on the ESP32.
 *  @param text the text (a nul terminated string), with any newlines it needs.
 */
void platform_log(const char* text);

/**
 *  End the app after this frame: the platform calls app_cleanup, destroys the display and
 *  exits. Ignored where an app can't end itself (a board).
 */
void platform_quit(void);

/**
 *  Put text on the system clipboard (the Nuklear demo's copy and cut).
 *  @param text     the text, UTF-8 (not nul terminated),
 *  @param length   and its length in bytes. A platform without a clipboard ignores it.
 */
void platform_clipboard_set(const char* text, uint32_t length);

/**
 *  Get the system clipboard's text (the Nuklear demo's paste).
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
 *  Run jobs on the platform's threads (an sr_run_parallel_t): job(data, index) for every
 *  index in [0, count), as many at once as there are threads, the calling one included,
 *  returning once all have run. Each thread takes the next index when it finishes a job, so
 *  jobs of uneven cost even out. Call it from one thread at a time (the app's); the threads
 *  are started on the first call.
 *  @param job      the job.
 *  @param data     passed to every job.
 *  @param count    how many jobs to run.
 */
void platform_run_parallel(sr_job_t job, void* data, uint32_t count);

#ifdef  __cplusplus
}
#endif
