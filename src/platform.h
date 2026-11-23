#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/*
 * The interface between the platform independent test app (app.cpp) and each platform
 * (platforms/<platform>/src/main_<platform>.*). The platform provides the platform_*
 * functions and calls the app_* functions from its entry point.
 */

/** Number of buttons platform_button_pressed() can be asked about. */
#define PLATFORM_BUTTON_COUNT 5

/**
 *  Initialise the platform (e.g. the button pins). Called once, before anything else.
 */
void platform_init(void);

/**
 *  Create the display the app renders to.
 *  @param rotation     the display rotation.
 *  @param allocator    the allocator to use.
 *  @return the newly allocated display container, or NULL if it could not be created.
 */
sr_display_t* platform_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator);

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
 *  Get whether a button is currently held down.
 *  @param button   the button index, 0 to PLATFORM_BUTTON_COUNT - 1. Buttons 0 and 1 move
 *                  left/right (and together cycle the rotation mode), 2 and 3 move up/down,
 *                  4 toggles. A platform without a button returns false for it.
 *  @return true if the button is held down.
 */
bool platform_button_pressed(uint8_t button);

/**
 *  Put text on the system clipboard (the Nuklear demo's copy and cut).
 *  @param text     the text, UTF-8 (not nul terminated),
 *  @param length   and its length in bytes. A platform without a clipboard ignores it.
 */
void platform_clipboard_set(const char* text, uint32_t length);

/**
 *  Get the system clipboard's text (the Nuklear demo's paste).
 *  @param[out] length  its length in bytes.
 *  @return the text, UTF-8 (not nul terminated), valid until the app_loop it was asked for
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

/**
 *  Set up the app: create the display and the test resources.
 */
void app_setup(void);

/**
 *  Run one iteration of the app: fixed-timestep update(s), then render and present a frame.
 */
void app_loop(void);

/**
 *  Release everything app_setup() created.
 */
void app_teardown(void);

/*
 * Input from a desktop's keyboard and mouse, which the platform passes on as it gets it
 * (between calls to app_loop, on the thread that calls it); the app takes what it needs
 * (the Nuklear demo, when TEST_NUKLEAR is on). A platform without a keyboard or mouse calls
 * none of them. platform_button_pressed stays the platform's: it reads the buttons, or on a
 * desktop the keys that stand in for them, whatever these calls are given.
 */

/** A key app_input_key() reports, by what it does rather than where it is. */
typedef enum
{
    APP_KEY_SHIFT,          ///< Either shift key.
    APP_KEY_CONTROL,        ///< The key shortcuts are held with: Command on macOS, Ctrl elsewhere.
    APP_KEY_ENTER,          ///< Return or Enter.
    APP_KEY_TAB,
    APP_KEY_BACKSPACE,      ///< Deletes backwards (Delete on a Mac keyboard).
    APP_KEY_DELETE,         ///< Deletes forwards (Fn-Delete on a Mac keyboard).
    APP_KEY_LEFT,
    APP_KEY_RIGHT,
    APP_KEY_UP,
    APP_KEY_DOWN,
    APP_KEY_HOME,
    APP_KEY_END,
    APP_KEY_PAGE_UP,
    APP_KEY_PAGE_DOWN,
    APP_KEY_A,              ///< A letter key, APP_KEY_A + 0 to 25 for A to Z, by the letter the
                            ///< keyboard layout gives it (for shortcuts; typing is app_input_text).
    APP_KEY_Z = APP_KEY_A + 25,
    APP_KEY_COUNT
} app_key_t;

/** A mouse button app_input_mouse_button() reports. */
typedef enum
{
    APP_MOUSE_LEFT,
    APP_MOUSE_MIDDLE,
    APP_MOUSE_RIGHT
} app_mouse_button_t;

/**
 *  A key went down or up.
 *  @param key  the key.
 *  @param down true when it went down (again for each auto-repeat), false when it went up.
 */
void app_input_key(app_key_t key, bool down);

/**
 *  A character was typed (with the shortcut key up).
 *  @param codepoint    its Unicode code point; never a control character.
 */
void app_input_text(uint32_t codepoint);

/**
 *  The mouse moved over the display.
 *  @param x    where it is, in backbuffer pixels (it can be outside the backbuffer),
 *  @param y    and its row.
 */
void app_input_mouse_move(int32_t x, int32_t y);

/**
 *  A mouse button went down or up.
 *  @param button       the button.
 *  @param x            where the mouse is, in backbuffer pixels,
 *  @param y            and its row.
 *  @param down         true when it went down, false when it went up.
 *  @param double_click true when it went down as the second click of a double click.
 */
void app_input_mouse_button(app_mouse_button_t button, int32_t x, int32_t y, bool down, bool double_click);

/**
 *  The mouse wheel or trackpad scrolled.
 *  @param dx   how far, in lines, across (positive to the right),
 *  @param dy   and down the page (positive to move the content down, as a wheel turned away
 *              from the user does).
 */
void app_input_scroll(float dx, float dy);

#ifdef  __cplusplus
}
#endif
