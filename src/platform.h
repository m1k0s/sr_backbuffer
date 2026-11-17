#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

struct nk_context;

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
 *  Get whether a button is currently held down.
 *  @param button   the button index, 0 to PLATFORM_BUTTON_COUNT - 1. Buttons 0 and 1 move
 *                  left/right (and together cycle the rotation mode), 2 and 3 move up/down,
 *                  4 toggles. A platform without a button returns false for it.
 *  @return true if the button is held down.
 */
bool platform_button_pressed(uint8_t button);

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

/**
 *  Get the Nuklear context the app's Nuklear test uses, so the platform can feed it input.
 *  @return the Nuklear context, or NULL if the Nuklear test is disabled.
 */
struct nk_context* app_nuklear_context(void);

#ifdef  __cplusplus
}
#endif
