#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/*
 * What an app provides a platform (platforms/<platform>/src/main_<platform>.*), which the
 * platform calls from its entry point, all on one thread: app_configure, then app_init with
 * the display the platform made from the configuration, then app_frame for every frame
 * (input between them), then app_cleanup, after which the platform destroys the display.
 * What a platform provides an app is in platform.h.
 */

/** What resizing a desktop's window does to the backbuffer. */
typedef enum
{
    APP_RESIZE_FIXED,       ///< It keeps its size, shown at the largest whole number of screen pixels per pixel that fits the window.
    APP_RESIZE_FOLLOW       ///< It takes the window's size divided by the pixel size (sr_display_resize, between frames).
} app_resize_t;

/**
 *  How the app wants its display, which app_configure fills in. The platform sets every
 *  field to its default first, and uses what it can: a board's display is its panel, so it
 *  takes only the rotation and the allocator.
 */
typedef struct
{
    const char* title;              ///< The window's title (desktop).
    uint16_t width;                 ///< The backbuffer's width before the rotation (desktop; with APP_RESIZE_FOLLOW, at the start).
    uint16_t height;                ///< Its height.
    sr_display_rotation_t rotation; ///< The display's rotation: 90 and 270 exchange the width and height.
    uint16_t band_rows;             ///< 0 for a whole-frame display; otherwise banded, with bands of this many rows (desktop: a board's driver picks its own).
    uint32_t pixel_size;            ///< How many screen pixels across each backbuffer pixel takes (desktop).
    app_resize_t resize;            ///< What resizing the window does (desktop).
    bool vsync;                     ///< true to draw a frame per refresh of the screen; false to draw them as fast as they can be drawn (desktop).
    sr_allocator_t allocator;       ///< The allocator the display comes from.
} app_config_t;

/**
 *  Say how the app wants its display. Called first, with every field set to the platform's
 *  default; nothing of the platform's (platform.h) can be called yet.
 *  @param config   the configuration, to change.
 */
void app_configure(app_config_t* config);

/**
 *  Set up the app. Called once, after app_configure.
 *  @param display  the display the platform made from the configuration, which the app draws
 *                  into and presents until app_cleanup. Its backbuffer's size can change
 *                  between frames (APP_RESIZE_FOLLOW), so lay out from it every frame.
 */
void app_init(sr_display_t* display);

/**
 *  Draw a frame and present it.
 */
void app_frame(void);

/**
 *  Release everything app_init created. The platform destroys the display afterwards.
 */
void app_cleanup(void);

/*
 * Input from a desktop's keyboard and mouse, which the platform passes on as it gets it
 * (between calls to app_frame, on the thread that calls it); the app takes what it needs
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
