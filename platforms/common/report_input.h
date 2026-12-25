// REPORT_INPUT's report, which every platform shares: report_input prints an app_event to
// platform_log as one line, for a script or an agent to grep ('^input:'), such as
//
//     input: key down button1                 (with "repeat" for an auto-repeat)
//     input: key up space
//     input: text U+0041
//     input: mouse down left 120 80 clicks 1  (mouse up the same; mouse move X Y)
//     input: scroll 0.00 -1.50                (dx dy in lines, to hundredths)
//     input: zoom 1.05
//     input: touch down 0 120 80              (finger, x, y; move, up and cancel the same)
//     input: resized 536 240
//     input: suspended, resumed, focused, unfocused, quit requested
//     input: command select body_3 #8         (its first 70 characters)
//
// Keys are named as tools/board.py --input names them, others as below. Include it once, in the
// platform's file that defines REPORT_INPUT, and call report_input before app_event. It is
// empty unless REPORT_INPUT is 1, but for report_input_key, the keys' names, which defining
// REPORT_INPUT_KEYS as 1 before including it gives on its own.
#ifndef REPORT_INPUT_H
#define REPORT_INPUT_H

#ifndef REPORT_INPUT_KEYS
#define REPORT_INPUT_KEYS 0
#endif

#if REPORT_INPUT || REPORT_INPUT_KEYS

#include <stdio.h>
#include "app.h"
#include "platform.h"

// key's name, written to name (at least 16 bytes).
static void report_input_key(app_key_t key, char* name, size_t size)
{
    static const char* const names[] = {
        "shift", "control", "alt", "escape", "enter", "tab", "backspace", "delete", "space",
        "left", "right", "up", "down", "home", "end", "pageup", "pagedown",
    };
    if ((uint32_t)key < sizeof(names) / sizeof(names[0])) { snprintf(name, size, "%s", names[key]); }
    else if (key >= APP_KEY_A && key <= APP_KEY_Z) { snprintf(name, size, "%c", (char)('a' + (key - APP_KEY_A))); }
    else if (key >= APP_KEY_0 && key <= APP_KEY_9) { snprintf(name, size, "%c", (char)('0' + (key - APP_KEY_0))); }
    else if (key >= APP_KEY_F1 && key <= APP_KEY_F12) { snprintf(name, size, "f%d", (int)(key - APP_KEY_F1 + 1)); }
    else if (key >= APP_KEY_BUTTON_1 && key <= APP_KEY_BUTTON_4) { snprintf(name, size, "button%d", (int)(key - APP_KEY_BUTTON_1 + 1)); }
    else { snprintf(name, size, "key%d", (int)key); }
}

#endif

#if REPORT_INPUT

// value in hundredths, signed, as "-1.50": no float formatting, which a board's printf may lack.
static void report_input_hundredths(float value, char* text, size_t size)
{
    const int32_t hundredths = (int32_t)(value * 100.0f + (value < 0 ? -0.5f : 0.5f));
    const int32_t magnitude = hundredths < 0 ? -hundredths : hundredths;
    snprintf(text, size, "%s%d.%02d", hundredths < 0 ? "-" : "", (int)(magnitude / 100), (int)(magnitude % 100));
}

static void report_input(const app_event_t* event)
{
    static const char* const touches[] = { "down", "move", "up", "cancel" };
    static const char* const buttons[] = { "left", "middle", "right" };
    char line[96];
    char a[24];
    char b[24];
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
    case APP_EVENT_KEY_UP:
        report_input_key(event->key.key, a, sizeof(a));
        snprintf(line, sizeof(line), "input: key %s %s%s\n", event->type == APP_EVENT_KEY_DOWN ? "down" : "up", a,
            event->key.repeat ? " repeat" : "");
        break;
    case APP_EVENT_TEXT:
        snprintf(line, sizeof(line), "input: text U+%04X\n", (unsigned)event->text.codepoint);
        break;
    case APP_EVENT_MOUSE_MOVE:
        snprintf(line, sizeof(line), "input: mouse move %d %d\n", (int)event->mouse_move.x, (int)event->mouse_move.y);
        break;
    case APP_EVENT_MOUSE_DOWN:
    case APP_EVENT_MOUSE_UP:
        snprintf(line, sizeof(line), "input: mouse %s %s %d %d clicks %u\n", event->type == APP_EVENT_MOUSE_DOWN ? "down" : "up",
            (uint32_t)event->mouse_button.button < 3 ? buttons[event->mouse_button.button] : "other",
            (int)event->mouse_button.x, (int)event->mouse_button.y, (unsigned)event->mouse_button.clicks);
        break;
    case APP_EVENT_SCROLL:
        report_input_hundredths(event->scroll.dx, a, sizeof(a));
        report_input_hundredths(event->scroll.dy, b, sizeof(b));
        snprintf(line, sizeof(line), "input: scroll %s %s\n", a, b);
        break;
    case APP_EVENT_ZOOM:
        report_input_hundredths(event->zoom.scale, a, sizeof(a));
        snprintf(line, sizeof(line), "input: zoom %s\n", a);
        break;
    case APP_EVENT_TOUCH_DOWN:
    case APP_EVENT_TOUCH_MOVE:
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        snprintf(line, sizeof(line), "input: touch %s %u %d %d\n", touches[event->type - APP_EVENT_TOUCH_DOWN],
            (unsigned)event->touch.finger, (int)event->touch.x, (int)event->touch.y);
        break;
    case APP_EVENT_RESIZED:
        snprintf(line, sizeof(line), "input: resized %u %u\n", (unsigned)event->resize.width, (unsigned)event->resize.height);
        break;
    case APP_EVENT_SUSPENDED: snprintf(line, sizeof(line), "input: suspended\n"); break;
    case APP_EVENT_RESUMED: snprintf(line, sizeof(line), "input: resumed\n"); break;
    case APP_EVENT_FOCUSED: snprintf(line, sizeof(line), "input: focused\n"); break;
    case APP_EVENT_UNFOCUSED: snprintf(line, sizeof(line), "input: unfocused\n"); break;
    case APP_EVENT_QUIT_REQUESTED: snprintf(line, sizeof(line), "input: quit requested\n"); break;
    case APP_EVENT_COMMAND: snprintf(line, sizeof(line), "input: command %.70s\n", event->command.text); break;
    default: snprintf(line, sizeof(line), "input: event %d\n", (int)event->type); break;
    }
    platform_log(line);
}

#endif

#endif
