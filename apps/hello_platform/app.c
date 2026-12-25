// What a platform gives an app (platform.h) and tells it (app_event), the same on every
// platform, shown as text: the last few events, the clock, the screen, the motion sensors, the
// threads, memory, the data's file system and the power once a second, a resource file and a
// count of launches kept in a data file, and keys that call the platform. A battery in the top
// right corner shows the power too. Build it with an app name after
// the configuration, such as platforms/macos/run.sh release hello_platform (see AGENTS.md).
//
// R (or a board's first button) turns the display, B (or its second) steps the brightness, K
// keeps the screen on or lets it go, C copies a line to the clipboard, V pastes what it holds
// and Esc quits. A frame draws only when something has changed: otherwise it
// presents nothing and the screen keeps the last frame.

#include <stdio.h>
#include <string.h>
#include "sr_backbuffer.h"
#include "proggy_clean_8pt_7b.h"
#include "app.h"
#include "platform.h"

static sr_display_t* display;
static const sr_font_t* const font = &proggy_clean_8pt_7b;
static bool redraw;                 // Something shown has changed since the last frame drawn.

static sr_allocator_t allocator;    // The platform's default, for the files read.

// The platform's state, read about once a second, but for the files' line, read once.
#define STATUS_LINES 12
#define STATUS_FILES 8
#define LINE_SIZE 64
static char status[STATUS_LINES][LINE_SIZE];
static uint32_t status_millis;
static platform_screen_t screen;
static bool power_known;            // power holds what platform_power said
static platform_power_t power;

// The last few events, newest last, in a ring, timed from app_init.
#define LOG_LINES 16
static uint32_t start_millis;
static char log_lines[LOG_LINES][LINE_SIZE];
static uint32_t log_count;
static uint32_t log_next;
static app_event_type_t log_last_type;

// The parallel job: each job fills a row of a small image and sums it.
#define JOB_ROWS 32
#define JOB_COLUMNS 128
static uint16_t job_pixels[JOB_ROWS][JOB_COLUMNS];

typedef struct
{
    uint32_t seed;
    uint32_t sums[JOB_ROWS];
} job_t;

static void fill_row(void* data, uint32_t index)
{
    job_t* job = (job_t*)data;
    uint32_t x = job->seed ^ (index * 0x9E3779B9u) ^ 1u;
    uint32_t sum = 0;
    for (uint32_t column = 0; column < JOB_COLUMNS; column++)
    {
        // xorshift32, a different sequence for every row and every second.
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        job_pixels[index][column] = (uint16_t)x;
        sum += (uint16_t)x;
    }
    job->sums[index] = sum;
}

// A fixed-point value with two decimals, as "-1.25".
static void format_fixed(char* text, uint32_t size, sr_fixed_t value)
{
    const char* sign = value < 0 ? "-" : "";
    const uint32_t magnitude = (uint32_t)(value < 0 ? -value : value);
    const uint32_t hundredths = (uint32_t)(((uint64_t)magnitude * 100 + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT);
    snprintf(text, size, "%s%u.%02u", sign, (unsigned)(hundredths / 100), (unsigned)(hundredths % 100));
}

// A size in bytes as KB or MB, or "-" for the 0 a platform gives when it can't tell.
static void format_size(char* text, uint32_t size, uint64_t bytes)
{
    if (bytes == 0)
    {
        snprintf(text, size, "-");
    }
    else if (bytes < 10u * 1024 * 1024)
    {
        snprintf(text, size, "%u KB", (unsigned)(bytes >> 10));
    }
    else
    {
        snprintf(text, size, "%u MB", (unsigned)(bytes >> 20));
    }
}

static void refresh_status(void)
{
    status_millis = platform_millis();
    platform_screen(&screen);

    char scale[16];
    format_fixed(scale, sizeof(scale), SR_FLOAT_TO_FIXED(screen.scale));
    snprintf(status[0], LINE_SIZE, "millis %u, threads %u", (unsigned)status_millis, (unsigned)platform_thread_count());
    snprintf(status[1], LINE_SIZE, "screen: scale %s, rotation %d", scale, (int)screen.rotation);
    snprintf(status[2], LINE_SIZE, "insets: left %d, top %d, right %d, bottom %d", (int)screen.inset_left, (int)screen.inset_top, (int)screen.inset_right, (int)screen.inset_bottom);

    platform_memory_t memory;
    if (platform_memory(&memory))
    {
        char used[16];
        char resident[16];
        char available[16];
        char total[16];
        format_size(used, sizeof(used), memory.used);
        format_size(resident, sizeof(resident), memory.resident);
        format_size(available, sizeof(available), memory.system_free);
        format_size(total, sizeof(total), memory.system_total);
        snprintf(status[3], LINE_SIZE, "app memory: %s used, %s resident", used, resident);
        snprintf(status[4], LINE_SIZE, "system memory: %s free of %s", available, total);
    }
    else
    {
        snprintf(status[3], LINE_SIZE, "app memory: unknown");
        snprintf(status[4], LINE_SIZE, "system memory: unknown");
    }

    // Every row at once, on as many threads as the platform has.
    job_t job;
    job.seed = status_millis;
    const uint32_t start = platform_micros();
    platform_run_parallel(fill_row, &job, JOB_ROWS);
    const uint32_t micros = platform_micros() - start;
    uint32_t sum = 0;
    for (uint32_t row = 0; row < JOB_ROWS; row++)
    {
        sum += job.sums[row];
    }
    snprintf(status[5], LINE_SIZE, "parallel: %u rows in %u us, sum %08x", (unsigned)JOB_ROWS, (unsigned)micros, (unsigned)sum);
    // The mean of the motion sensors' samples since the last second, or as many of them as the
    // platform keeps.
    platform_motion_t motion;
    if (platform_motion(&motion))
    {
        // Up to "-524287.99", the most a fixed-point value holds.
        char x[12];
        char y[12];
        char z[12];
        format_fixed(x, sizeof(x), motion.acceleration.x);
        format_fixed(y, sizeof(y), motion.acceleration.y);
        format_fixed(z, sizeof(z), motion.acceleration.z);
        snprintf(status[6], LINE_SIZE, "acceleration: %s %s %s g", x, y, z);
        format_fixed(x, sizeof(x), motion.rotation_rate.x);
        format_fixed(y, sizeof(y), motion.rotation_rate.y);
        format_fixed(z, sizeof(z), motion.rotation_rate.z);
        snprintf(status[7], LINE_SIZE, "rotation rate: %s %s %s deg/s", x, y, z);
    }
    else
    {
        snprintf(status[6], LINE_SIZE, "motion: no sensors");
        status[7][0] = '\0';
    }
    // The file system the app's data is on.
    platform_filesystem_t filesystem;
    if (platform_filesystem(PLATFORM_FILES_DATA, &filesystem))
    {
        char available[16];
        char total[16];
        format_size(available, sizeof(available), filesystem.available);
        format_size(total, sizeof(total), filesystem.total);
        snprintf(status[9], LINE_SIZE, "data disk: %s available of %s", available, total);
    }
    else
    {
        snprintf(status[9], LINE_SIZE, "data disk: unknown");
    }
    // Where the power comes from, then what the platform knows of the battery.
    power_known = platform_power(&power);
    if (power_known)
    {
        static const char* const sources[] = { "unknown", "battery", "charging", "external" };
        const int used = snprintf(status[10], LINE_SIZE, "power: %s", sources[power.source]);
        if (power.battery_percent >= 0)
        {
            const uint32_t hundredths = ((uint32_t)power.battery_millivolts + 5) / 10;
            if (power.battery_millivolts > 0)
            {
                snprintf(status[10] + used, LINE_SIZE - (uint32_t)used, ", %d%%, %u.%02u V", (int)power.battery_percent, (unsigned)(hundredths / 100), (unsigned)(hundredths % 100));
            }
            else
            {
                snprintf(status[10] + used, LINE_SIZE - (uint32_t)used, ", %d%%", (int)power.battery_percent);
            }
        }
        else
        {
            snprintf(status[10] + used, LINE_SIZE - (uint32_t)used, ", no battery known");
        }
    }
    else
    {
        snprintf(status[10], LINE_SIZE, "power: unknown");
    }
    snprintf(status[STATUS_LINES - 1], LINE_SIZE, "R rotate, C copy, V paste, Esc quit");
    redraw = true;
}

// The power at x, y (its top left), 30 by 12 pixels: a battery filled to its charge, green, yellow
// under 50% and red under 20%, with a bolt to its left while charging; a plug on external power
// with no battery known. Unclipped: it must fit, with 7 pixels to its left for the bolt.
static void draw_power(sr_backbuffer_t* backbuffer, int32_t x, int32_t y)
{
    const sr_pixel_t white = SR_PIXEL_WHITE;
    if (power.battery_percent < 0)
    {
        if (power.source == PLATFORM_POWER_EXTERNAL)
        {
            // Two prongs, the plug, its cord.
            const int32_t px = x + 23;
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 1), (int16_t)y, 1, 3, white);
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 5), (int16_t)y, 1, 3, white);
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)px, (int16_t)(y + 3), 7, 5, white);
            sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(px + 3), (int16_t)(y + 8), 1, 4, white);
        }
        return;
    }
    // The body, 24 by 12, its nub on the right, and the charge inside, up to 20 by 8.
    const int32_t bx = x + 4;
    sr_draw_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)bx, (int16_t)y, 24, 12, white);
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bx + 24), (int16_t)(y + 3), 2, 6, white);
    const int32_t percent = power.battery_percent;
    const sr_pixel_t color = percent < 20 ? sr_pack_pixel(230, 60, 50) : (percent < 50 ? sr_pack_pixel(240, 200, 40) : sr_pack_pixel(70, 200, 90));
    const int32_t filled = (20 * percent + 50) / 100;
    if (filled > 0)
    {
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(bx + 2), (int16_t)(y + 2), (int16_t)filled, 8, color);
    }
    if (power.source == PLATFORM_POWER_CHARGING)
    {
        // A bolt, as two triangles, top right to bottom left.
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - 2), (int16_t)y, (int16_t)(x - 7), (int16_t)(y + 7), (int16_t)(x - 3), (int16_t)(y + 7), SR_PIXEL_YELLOW);
        sr_fill_triangle(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(x - 5), (int16_t)(y + 5), (int16_t)(x - 1), (int16_t)(y + 5), (int16_t)(x - 6), (int16_t)(y + 12), SR_PIXEL_YELLOW);
    }
}

// Adds a line to the log. Moves, scrolls and zooms replace the line before when it was the same kind
// of event, so that a moving mouse doesn't push everything else out.
static char* log_line(app_event_type_t type)
{
    const bool repeats = type == APP_EVENT_MOUSE_MOVE || type == APP_EVENT_TOUCH_MOVE || type == APP_EVENT_SCROLL || type == APP_EVENT_ZOOM;
    if (!(repeats && log_count > 0 && type == log_last_type))
    {
        log_next = (log_next + 1) % LOG_LINES;
        if (log_count < LOG_LINES)
        {
            log_count++;
        }
    }
    log_last_type = type;
    redraw = true;
    char* line = log_lines[log_next];
    const uint32_t millis = platform_millis() - start_millis;
    snprintf(line, LINE_SIZE, "%u.%03u ", (unsigned)(millis / 1000), (unsigned)(millis % 1000));
    return line;
}

// The rest of a line, after the time log_line wrote.
#define LOG(type, ...) do { char* line_ = log_line(type); const size_t used_ = strlen(line_); snprintf(line_ + used_, LINE_SIZE - used_, __VA_ARGS__); } while (false)

// Text the font can draw: printable ASCII, anything else as '?'.
static void copy_printable(char* text, uint32_t size, const char* from, uint32_t length)
{
    uint32_t i = 0;
    for (; i < length && i + 1 < size; i++)
    {
        const uint8_t c = (uint8_t)from[i];
        text[i] = c >= 32 && c < 127 ? (char)c : '?';
    }
    text[i] = 0;
}

static void key_name(char* text, uint32_t size, app_key_t key)
{
    static const char* const names[] = { "shift", "control", "alt", "escape", "enter", "tab", "backspace", "delete", "space", "left", "right", "up", "down", "home", "end", "page up", "page down" };
    if ((uint32_t)key < sizeof(names) / sizeof(names[0]))
    {
        snprintf(text, size, "%s", names[key]);
    }
    else if (key >= APP_KEY_A && key <= APP_KEY_Z)
    {
        snprintf(text, size, "%c", 'A' + (int)(key - APP_KEY_A));
    }
    else if (key >= APP_KEY_0 && key <= APP_KEY_9)
    {
        snprintf(text, size, "%c", '0' + (int)(key - APP_KEY_0));
    }
    else if (key >= APP_KEY_F1 && key <= APP_KEY_F12)
    {
        snprintf(text, size, "F%d", 1 + (int)(key - APP_KEY_F1));
    }
    else if (key >= APP_KEY_BUTTON_1 && key <= APP_KEY_BUTTON_4)
    {
        snprintf(text, size, "button %d", 1 + (int)(key - APP_KEY_BUTTON_1));
    }
    else
    {
        snprintf(text, size, "key %d", (int)key);
    }
}

static void rotate(void)
{
    platform_screen(&screen);
    const sr_display_rotation_t next = (sr_display_rotation_t)(((int32_t)screen.rotation + 90) % 360);
    const bool turned = platform_set_rotation(next);
    LOG(APP_EVENT_KEY_DOWN, "rotate to %d: %s", (int)next, turned ? "done" : "refused");
    refresh_status();
}

static void step_brightness(void)
{
    static const int32_t levels[] = { PLATFORM_BRIGHTNESS_SYSTEM, 16, 128, 255 };
    static uint32_t level = 0;
    level = (level + 1) % (uint32_t)(sizeof(levels) / sizeof(levels[0]));
    const bool set = platform_set_brightness(levels[level]);
    LOG(APP_EVENT_KEY_DOWN, "brightness %d: %s", (int)levels[level], set ? "set" : "refused");
}

static void keep_screen_on(void)
{
    static bool on = false;
    on = !on;
    platform_keep_screen_on(on);
    LOG(APP_EVENT_KEY_DOWN, "keep the screen on: %s", on ? "yes" : "no");
}

static void copy(void)
{
    char text[LINE_SIZE];
    const int written = snprintf(text, sizeof(text), "hello_platform at %u ms", (unsigned)platform_millis());
    platform_clipboard_set(text, (uint32_t)written);
    LOG(APP_EVENT_KEY_DOWN, "copied \"%s\"", text);
}

static void paste(void)
{
    uint32_t length = 0;
    const char* text = platform_clipboard_get(&length);
    if (text == NULL)
    {
        LOG(APP_EVENT_KEY_DOWN, "paste: no text");
        return;
    }
    char shown[24];
    copy_printable(shown, sizeof(shown), text, length);
    LOG(APP_EVENT_KEY_DOWN, "paste %u bytes: \"%s\"", (unsigned)length, shown);
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 400;
    config->height = 300;
    config->resize = APP_RESIZE_FOLLOW;
    // R turns the display: a board then keeps memory for both shapes.
    config->rotatable = true;
    // Its motion sensors, where it has them.
    config->motion_rate = 50;
    allocator = config->allocator;
}

// The files' line: the first line of a resource, and how many times the app has started, which
// it keeps as text in its data.
static void read_files(void)
{
    // A file's bytes have no 0 after them: text is read up to its size.
    char resource[24] = "none";
    platform_file_t file;
    if (platform_file_open(PLATFORM_FILES_RESOURCES, "hello.txt", allocator, &file))
    {
        const char* text = (const char*)file.data;
        const char* newline = (const char*)memchr(text, '\n', file.size);
        copy_printable(resource, sizeof(resource), text, newline != NULL ? (uint32_t)(newline - text) : file.size);
        platform_file_close(&file);
    }
    // Closed before it is written again, as some platforms can't replace an open file.
    uint32_t launches = 0;
    if (platform_file_open(PLATFORM_FILES_DATA, "launches.txt", allocator, &file))
    {
        const char* text = (const char*)file.data;
        for (uint32_t i = 0; i < file.size && text[i] >= '0' && text[i] <= '9'; ++i)
        {
            launches = launches * 10 + (uint32_t)(text[i] - '0');
        }
        platform_file_close(&file);
    }
    ++launches;
    char count[12];
    const int length = snprintf(count, sizeof(count), "%u", (unsigned)launches);
    if (platform_file_write(PLATFORM_FILES_DATA, "launches.txt", count, (uint32_t)length))
    {
        snprintf(status[STATUS_FILES], LINE_SIZE, "files: launch %u, resource \"%s\"", (unsigned)launches, resource);
    }
    else
    {
        snprintf(status[STATUS_FILES], LINE_SIZE, "files: launch not saved, resource \"%s\"", resource);
    }
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    start_millis = platform_millis();
    read_files();
    refresh_status();
}

void app_frame(void)
{
    if (platform_millis() - status_millis >= 1000)
    {
        refresh_status();
    }
    if (!redraw)
    {
        return;
    }
    redraw = false;

    // Wait until the last frame has been sent, then draw this one.
    sr_display_wait(display);
    sr_backbuffer_t* backbuffer = display->backbuffer;
    const sr_pixel_t background = sr_pack_pixel(30, 34, 46);
    sr_clear(backbuffer, background);

    // Inside the safe area, a line at a time.
    const int32_t x = screen.inset_left + 4;
    const int32_t bottom = backbuffer->height - screen.inset_bottom;
    int32_t y = screen.inset_top + 4 + font->baseline;
    for (uint32_t i = 0; i < STATUS_LINES; i++)
    {
        const sr_pixel_t color = i == STATUS_LINES - 1 ? SR_PIXEL_YELLOW : SR_PIXEL_WHITE;
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(status[i]), status[i], (int16_t)x, (int16_t)y, 0, 0, font, color);
        y += font->y_advance;
    }

    // As many of the newest events as fit below, oldest first.
    y += font->y_advance / 2;
    const int32_t room = (bottom - (y - font->baseline)) / font->y_advance;
    const uint32_t shown = room < 0 ? 0 : ((uint32_t)room < log_count ? (uint32_t)room : log_count);
    for (uint32_t i = 0; i < shown; i++)
    {
        const char* line = log_lines[(log_next + LOG_LINES - (shown - 1 - i)) % LOG_LINES];
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(line), line, (int16_t)x, (int16_t)y, 0, 0, font, sr_pack_pixel(160, 210, 255));
        y += font->y_advance;
    }

    // The power over the safe area's top right corner, on the background, as the first line
    // can reach under it.
    const int32_t power_x = backbuffer->width - screen.inset_right - 4 - 30;
    const int32_t power_y = screen.inset_top + 4;
    // Drawn unclipped: only where it fits.
    if (power_known && power_x >= 10 && power_y + 14 <= backbuffer->height)
    {
        sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, (int16_t)(power_x - 10), (int16_t)(power_y - 2), 42, 16, background);
        draw_power(backbuffer, power_x, power_y);
    }

    // Send it to the screen: it can still be being sent when this returns.
    sr_display_present(display);
}

void app_cleanup(void)
{
}

void app_event(const app_event_t* event)
{
    static const char* const buttons[] = { "left", "middle", "right" };
    char text[24];
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        key_name(text, sizeof(text), event->key.key);
        LOG(event->type, "key down: %s%s", text, event->key.repeat ? " (repeat)" : "");
        if (event->key.repeat)
        {
            break;
        }
        if (event->key.key == APP_KEY_A + ('R' - 'A') || event->key.key == APP_KEY_BUTTON_1)
        {
            rotate();
        }
        else if (event->key.key == APP_KEY_A + ('B' - 'A') || event->key.key == APP_KEY_BUTTON_1 + 1)
        {
            step_brightness();
        }
        else if (event->key.key == APP_KEY_A + ('K' - 'A'))
        {
            keep_screen_on();
        }
        else if (event->key.key == APP_KEY_A + ('C' - 'A'))
        {
            copy();
        }
        else if (event->key.key == APP_KEY_A + ('V' - 'A'))
        {
            paste();
        }
        else if (event->key.key == APP_KEY_ESCAPE)
        {
            // Ignored where an app can't end itself (a board).
            platform_quit();
        }
        break;
    case APP_EVENT_KEY_UP:
        key_name(text, sizeof(text), event->key.key);
        LOG(event->type, "key up: %s", text);
        break;
    case APP_EVENT_TEXT:
        if (event->text.codepoint >= 32 && event->text.codepoint < 127)
        {
            LOG(event->type, "text U+%04X '%c'", (unsigned)event->text.codepoint, (int)event->text.codepoint);
        }
        else
        {
            LOG(event->type, "text U+%04X", (unsigned)event->text.codepoint);
        }
        break;
    case APP_EVENT_MOUSE_MOVE:
        LOG(event->type, "mouse move %d, %d", (int)event->mouse_move.x, (int)event->mouse_move.y);
        break;
    case APP_EVENT_MOUSE_DOWN:
    case APP_EVENT_MOUSE_UP:
        LOG(event->type, "mouse %s %s %d, %d, clicks %u", event->type == APP_EVENT_MOUSE_DOWN ? "down" : "up", buttons[event->mouse_button.button], (int)event->mouse_button.x, (int)event->mouse_button.y, (unsigned)event->mouse_button.clicks);
        break;
    case APP_EVENT_SCROLL:
    {
        char dx[16];
        char dy[16];
        format_fixed(dx, sizeof(dx), SR_FLOAT_TO_FIXED(event->scroll.dx));
        format_fixed(dy, sizeof(dy), SR_FLOAT_TO_FIXED(event->scroll.dy));
        LOG(event->type, "scroll %s, %s lines", dx, dy);
        break;
    }
    case APP_EVENT_ZOOM:
    {
        char scale[16];
        format_fixed(scale, sizeof(scale), SR_FLOAT_TO_FIXED(event->zoom.scale));
        LOG(event->type, "zoom x%s", scale);
        break;
    }
    case APP_EVENT_TOUCH_DOWN:
    case APP_EVENT_TOUCH_MOVE:
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
    {
        static const char* const phases[] = { "down", "move", "up", "cancel" };
        LOG(event->type, "touch %s, finger %u: %d, %d", phases[event->type - APP_EVENT_TOUCH_DOWN], (unsigned)event->touch.finger, (int)event->touch.x, (int)event->touch.y);
        break;
    }
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size: the safe area can have changed with it.
        LOG(event->type, "resized to %u x %u", (unsigned)event->resize.width, (unsigned)event->resize.height);
        refresh_status();
        break;
    case APP_EVENT_SUSPENDED:
        LOG(event->type, "suspended");
        break;
    case APP_EVENT_RESUMED:
        LOG(event->type, "resumed");
        break;
    case APP_EVENT_FOCUSED:
        LOG(event->type, "focused");
        break;
    case APP_EVENT_UNFOCUSED:
        LOG(event->type, "unfocused");
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
        LOG(event->type, "quit requested");
        platform_quit();
        break;
    case APP_EVENT_COMMAND:
        LOG(event->type, "command %s", event->command.text);
        break;
    }
}

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define PROGGY_CLEAN_8PT_7B_IMPLEMENTATION
#include "proggy_clean_8pt_7b.h"
