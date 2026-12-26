#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sr_backbuffer.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file app.h
 *  Describes the functions an app provides to a platform (in its
 *  `main_<platform>` file under `platforms/<platform>/src/`). The platform calls them from its
 *  entry point, all on one thread: first app_configure(), then app_init() with the configured
 *  display, then app_frame() for each frame with app_event() between frames, and finally
 *  app_cleanup(). The platform destroys the display after cleanup. The functions a platform
 *  provides to an app are described in platform.h.
 *
 *  An app is a folder under apps/ that implements these functions. Each platform's build links
 *  it with the platform's entry point. Apps work only within this repository's build.
 */

/** What resizing a desktop's window does to the backbuffer. */
typedef enum
{
    APP_RESIZE_FIXED,   ///< It keeps its size, shown at the largest whole number of screen pixels per pixel that fits the window.
    APP_RESIZE_FOLLOW   ///< It takes the window's size divided by the pixel size (sr_display_resize, between frames).
} app_resize_t;

/** The shape an app wants its display, whatever the screen's own: app_config_t::orientation. */
typedef enum
{
    APP_ORIENTATION_ANY,        ///< The shape the rotation gives.
    APP_ORIENTATION_PORTRAIT,   ///< Taller than wide, or square.
    APP_ORIENTATION_LANDSCAPE   ///< Wider than tall, or square.
} app_orientation_t;

/** Where something that a desktop's script names is, as app_config_t::find_target gives it. */
typedef struct
{
    int32_t x;          ///< The position to click: its column, in the backbuffer's pixels.
    int32_t y;          ///< Its row.
    char error[256];    ///< Why there is none, when find_target returns false. Null-terminated.
} app_target_t;

/**
 *  How the app wants its display and motion sensors, and what a script can name in it, which
 *  app_configure fills in. The platform sets every field to its default first and uses what it can: a board's display is
 *  its panel, so of the display's fields it takes only the rotation, orientation, rotatable,
 *  vsync and the allocator.
 */
typedef struct
{
    const char* title;              ///< The window's title (desktop: the executable's name by default).
    uint16_t width;                 ///< The backbuffer's width before the rotation (desktop; with APP_RESIZE_FOLLOW, at the start).
    uint16_t height;                ///< Its height.
    sr_display_rotation_t rotation; ///< The display's rotation at the start: 90 and 270 exchange the width and height.
    app_orientation_t orientation;  ///< The shape at the start: where the rotation gives the other, a board turns its display 90 degrees further and a desktop exchanges its width and height. APP_ORIENTATION_ANY by default.
    bool rotatable;                 ///< true if the app turns the display while it runs (platform_set_rotation): a board's display then takes the memory its largest shape needs from the start. false by default.
    uint16_t band_rows;             ///< 0 for a whole-frame display; otherwise banded, with bands of this many rows (desktop: a board's driver picks its own).
    uint32_t pixel_size;            ///< How many screen pixels across each backbuffer pixel takes (desktop). 0, the default, takes the scale of the display the window is on, rounded to a whole number: 2 on a Retina display, 1 on one of ordinary density. On macOS and Windows it changes when the window moves to a display of another scale.
    app_resize_t resize;            ///< What resizing the window does (desktop).
    bool vsync;                     ///< true to draw a frame per refresh of the screen at most (a board: 30 a second by default), the core idling between; false to draw them as fast as they can be drawn. true by default.
    uint16_t motion_rate;           ///< How many samples a second the motion sensors take (platform_motion), or the nearest rate they have: 0, the default, leaves them off.
    sr_allocator_t allocator;       ///< The allocator the display comes from.
    bool (*find_target)(const char* name, const char* window, app_target_t* target); ///< Finds what a desktop's script names in a click, move or drag (docs/scripting.md). Called between frames. window is NULL if the script names none. Returns false with target's error set if there is no such target. NULL, the default, for an app whose scripts can only use positions.
    uint32_t (*list_targets)(void (*write)(const char* text)); ///< Calls write, unless it is NULL, with a line for each thing in view that a script can name, and returns how many of those wholly in view have no name. NULL, the default, for none.
} app_config_t;

/**
 *  Say how the app wants its display and motion sensors. Called first, with every field set
 *  to the platform's default; nothing of the platform's (platform.h) can be called yet.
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
 *  Draw and present a frame. If the screen already shows the content that would be drawn, the app
 *  may present nothing; the last frame remains visible while a window is exposed or laid out
 *  again. Draw a new frame after the backbuffer's size changes.
 */
void app_frame(void);

/**
 *  Release everything app_init created. The platform destroys the display afterwards.
 */
void app_cleanup(void);

/** A key a key event reports, by what it does rather than where it is. */
typedef enum
{
    APP_KEY_SHIFT,      ///< Either shift key.
    APP_KEY_CONTROL,    ///< The key shortcuts are held with: Command on macOS, Ctrl elsewhere.
    APP_KEY_ALT,        ///< Either Alt key: Option on a Mac keyboard.
    APP_KEY_ESCAPE,
    APP_KEY_ENTER,      ///< Return or Enter.
    APP_KEY_TAB,
    APP_KEY_BACKSPACE,  ///< Deletes backwards (Delete on a Mac keyboard).
    APP_KEY_DELETE,     ///< Deletes forwards (Fn-Delete on a Mac keyboard).
    APP_KEY_SPACE,
    APP_KEY_LEFT,
    APP_KEY_RIGHT,
    APP_KEY_UP,
    APP_KEY_DOWN,
    APP_KEY_HOME,
    APP_KEY_END,
    APP_KEY_PAGE_UP,
    APP_KEY_PAGE_DOWN,
    APP_KEY_A,          ///< A letter key, APP_KEY_A + 0 to 25 for A to Z, by the letter the
                        ///< keyboard layout gives it (for shortcuts; typing is APP_EVENT_TEXT).
    APP_KEY_Z = APP_KEY_A + 25,
    APP_KEY_0,          ///< A digit key on the main keyboard, APP_KEY_0 + 0 to 9, whatever the
                        ///< layout puts on it unshifted (typing is APP_EVENT_TEXT).
    APP_KEY_9 = APP_KEY_0 + 9,
    APP_KEY_F1,         ///< A function key, APP_KEY_F1 + 0 to 11 for F1 to F12.
    APP_KEY_F12 = APP_KEY_F1 + 11,
    APP_KEY_BUTTON_1,   ///< A board's buttons, APP_KEY_BUTTON_1 + 0 to 3: what they do is the app's.
    APP_KEY_BUTTON_4 = APP_KEY_BUTTON_1 + 3,
    APP_KEY_COUNT
} app_key_t;

/** A mouse button a mouse event reports. */
typedef enum
{
    APP_MOUSE_LEFT,
    APP_MOUSE_MIDDLE,
    APP_MOUSE_RIGHT
} app_mouse_button_t;

/** What happened: app_event_t's type, which says which of its members to read. */
typedef enum
{
    APP_EVENT_KEY_DOWN,         ///< key: a key went down (and again for each auto-repeat: repeat).
    APP_EVENT_KEY_UP,           ///< key: a key went up.
    APP_EVENT_TEXT,             ///< text: a typed character, reported separately from key events.
    APP_EVENT_MOUSE_MOVE,       ///< mouse_move: the mouse moved (it can be outside the backbuffer).
    APP_EVENT_MOUSE_DOWN,       ///< mouse_button: a mouse button went down.
    APP_EVENT_MOUSE_UP,         ///< mouse_button: a mouse button went up.
    APP_EVENT_SCROLL,           ///< scroll: the mouse wheel or trackpad scrolled.
    APP_EVENT_ZOOM,             ///< zoom: the user pinched on a trackpad, or turned the wheel with Ctrl held on Windows, to enlarge or shrink what they see.
    APP_EVENT_TOUCH_DOWN,       ///< touch: a finger touched the screen.
    APP_EVENT_TOUCH_MOVE,       ///< touch: a finger on the screen moved.
    APP_EVENT_TOUCH_UP,         ///< touch: a finger left the screen.
    APP_EVENT_TOUCH_CANCEL,     ///< touch: the system cancelled a touch to handle its own gesture. Undo any action started by that touch.
    APP_EVENT_RESIZED,          ///< resize: the backbuffer's size changed (it already has the new one).
    APP_EVENT_SUSPENDED,        ///< The app is hidden, such as a minimised window: no app_frame until APP_EVENT_RESUMED.
    APP_EVENT_RESUMED,          ///< The app is shown again; the time since the last frame is the time it was hidden.
    APP_EVENT_FOCUSED,          ///< Keys and text come to the app again.
    APP_EVENT_UNFOCUSED,        ///< Keys and text go elsewhere. Keys held now won't report going up, so clear their state.
    APP_EVENT_QUIT_REQUESTED,   ///< The window's close button, Command-Q and the like: call platform_quit to quit, or ignore it to carry on.
    APP_EVENT_COMMAND           ///< command: a script's line for the app (desktop: --script's command TEXT), whose meaning is the app's own.
} app_event_type_t;

/** APP_EVENT_KEY_DOWN and APP_EVENT_KEY_UP. */
typedef struct
{
    app_event_type_t type;
    app_key_t key;
    bool repeat;    ///< KEY_DOWN: an auto-repeat of a key already down.
} app_key_event_t;

/** APP_EVENT_TEXT. */
typedef struct
{
    app_event_type_t type;
    uint32_t codepoint; ///< A Unicode code point; never a control character.
} app_text_event_t;

/** APP_EVENT_MOUSE_MOVE. */
typedef struct
{
    app_event_type_t type;
    int32_t x;  ///< The mouse's column, in backbuffer pixels.
    int32_t y;  ///< The mouse's row.
} app_mouse_move_event_t;

/** APP_EVENT_MOUSE_DOWN and APP_EVENT_MOUSE_UP. */
typedef struct
{
    app_event_type_t type;
    int32_t x;          ///< The mouse's column, in backbuffer pixels.
    int32_t y;          ///< The mouse's row.
    app_mouse_button_t button;
    uint32_t clicks;    ///< 1, 2 for a double click's second, 3 for a triple click's third and so on.
} app_mouse_button_event_t;

/** APP_EVENT_SCROLL. */
typedef struct
{
    app_event_type_t type;
    float dx;   ///< How far across, in lines: positive to the right.
    float dy;   ///< How far down the page, in lines: positive to move the content down, as a wheel turned away from the user does.
} app_scroll_event_t;

/** APP_EVENT_ZOOM. A pinch arrives as many events, whose scales multiply together. */
typedef struct
{
    app_event_type_t type;
    float scale;    ///< Multiply the size of what is shown by this: above 1 to enlarge (fingers spreading), below 1 to shrink. Always above 0.
} app_zoom_event_t;

/** The most fingers on the screen an app is told about at once: app_touch_event_t's finger is below it. */
#define APP_TOUCH_COUNT 10

/** APP_EVENT_TOUCH_DOWN, APP_EVENT_TOUCH_MOVE, APP_EVENT_TOUCH_UP and APP_EVENT_TOUCH_CANCEL. */
typedef struct
{
    app_event_type_t type;
    uint32_t finger;    ///< Which finger, 0 to APP_TOUCH_COUNT - 1: the lowest free when it touched, kept until it goes up or is cancelled.
    int32_t x;          ///< The finger's column, in backbuffer pixels, within the backbuffer.
    int32_t y;          ///< The finger's row.
} app_touch_event_t;

/** APP_EVENT_RESIZED. */
typedef struct
{
    app_event_type_t type;
    uint16_t width;     ///< The backbuffer's new width.
    uint16_t height;    ///< The backbuffer's new height.
} app_resize_event_t;

/** APP_EVENT_COMMAND. */
typedef struct
{
    app_event_type_t type;
    const char* text;   ///< The command as the script has it, without the spaces around it. It is never empty, and is valid until app_event returns.
} app_command_event_t;

/**
 *  An event (see app_event): type says which member to read (see app_event_type_t). Every
 *  member starts with the type, so it can be read whatever the event is; events that carry
 *  nothing else (suspended, focused, ...) are only it.
 */
typedef union
{
    app_event_type_t type;
    app_key_event_t key;
    app_text_event_t text;
    app_mouse_move_event_t mouse_move;
    app_mouse_button_event_t mouse_button;
    app_scroll_event_t scroll;
    app_zoom_event_t zoom;
    app_touch_event_t touch;
    app_resize_event_t resize;
    app_command_event_t command;
} app_event_t;

/**
 *  Reports input or a change to the app's state (see app_event_type_t). The platform calls this
 *  between frames, in event order, on the same thread as app_frame. Platforms send no events for
 *  input devices or lifecycle events they do not support. They do not translate between input
 *  types; for example, an app must turn a touch into a mouse click if it needs to. The exception
 *  is Windows' Ctrl+wheel, which is reported as a zoom event. Trackpad pinches are also reported
 *  as zoom events.
 *  @param event    the event, valid until this returns.
 */
void app_event(const app_event_t* event);

#ifdef  __cplusplus
}
#endif
