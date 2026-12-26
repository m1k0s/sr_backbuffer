// The examples' check driver, for regression.sh: the platform an example in apps/ (one named in
// examples.txt) runs on without a window. Linked with the example's sources into an executable
// named after it, it calls app_configure, app_init, then app_frame for each frame, with the
// clock fixed at 0 and moved on a 60th of a second a frame (desktop_clock_fix) and the same
// input in every run, then app_cleanup; and hashes the screen after each frame (64-bit FNV-1a
// over its pixels). A frame that sends nothing hashes as the one before it. Run it from the
// folder holding the apps/ it was built from. It reads the app's resources from the copy that
// the build put beside it, as a desktop build does, with their manifest.txt.
//
// The input is the example's script, scripts/<example>.txt, which the build copies beside the
// executable as script.txt: the desktops' --script commands (docs/scripting.md), and the run
// ends where the script does. An example without one runs for EXAMPLE_FRAMES with fixed keys
// (press_keys).
//
//   <example> --hashes        prints a line per second: the example, the second, its frames'
//                             hashes folded
//   <example> --frames        prints a line per frame: <example>/<second>s/<frame>, its hash
//   <example> --dump DIR ID   writes frames, named as --frames prints them, to DIR as PPM files
//
// What the app logs goes to stdout among them, so that a log line fails the check too.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "platform.h"
#include "platform_desktop.h"
#include "sr_backbuffer.h"

// How many frames an example without a script draws: 6 seconds.
#define EXAMPLE_FRAMES (6 * 60)

static struct
{
    char name[64];              // the example's: the executable's name
    uint32_t width;             // the screen's size, the display's
    uint32_t height;
    sr_pixel_t* screen;         // what the display sent, kept as a panel keeps it
    bool sent;                  // the frame sent something
    bool quitting;              // the app called platform_quit
    uint32_t frame;             // the frame being drawn, from 0
    sr_display_rotation_t rotation;
} example;

static void send(sr_display_t* display, const sr_pixel_t* pixels, int32_t pitch, int16_t x, int16_t y, uint16_t w, uint16_t h)
{
    SR_UNUSED(display);
    assert(x >= 0 && y >= 0 && (uint32_t)(x + w) <= example.width && (uint32_t)(y + h) <= example.height);
    example.sent = true;
    for (int32_t row = 0; row < h; ++row)
    {
        memcpy(&example.screen[(uint32_t)(y + row) * example.width + (uint32_t)x], (const uint8_t*)pixels + row * pitch, w * sizeof(sr_pixel_t));
    }
}

static uint64_t fnv(uint64_t hash, const void* data, size_t size)
{
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < size; ++i)
    {
        hash = (hash ^ bytes[i]) * 0x100000001b3ull;
    }
    return hash;
}

// The keys pressed before frame f of an example without a script: from the second second on,
// space tapped at the start of each second (to start a game, fire, jump), and an arrow held for
// a third of a second at a time, left then right in even seconds, up then down in odd ones (to
// move, turn, orbit).
static void press_keys(uint32_t f)
{
    if (f < 60)
    {
        return;
    }
    const uint32_t p = f % 60;
    const bool even = (f / 60) % 2 == 0;
    static const struct { uint32_t frame; bool even; bool odd; app_key_t key; bool down; } keys[] =
    {
        { 0, true, true, APP_KEY_SPACE, true },
        { 2, true, true, APP_KEY_SPACE, false },
        { 10, true, false, APP_KEY_LEFT, true },
        { 30, true, false, APP_KEY_LEFT, false },
        { 35, true, false, APP_KEY_RIGHT, true },
        { 55, true, false, APP_KEY_RIGHT, false },
        { 10, false, true, APP_KEY_UP, true },
        { 30, false, true, APP_KEY_UP, false },
        { 35, false, true, APP_KEY_DOWN, true },
        { 55, false, true, APP_KEY_DOWN, false },
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i)
    {
        if (keys[i].frame == p && (even ? keys[i].even : keys[i].odd))
        {
            desktop_event(&(app_event_t){ .key = { keys[i].down ? APP_EVENT_KEY_DOWN : APP_EVENT_KEY_UP, keys[i].key, false } });
        }
    }
}

// Writes the screen to DIR/<id>.ppm, the id's slashes as dashes.
static bool dump(const char* dir, const char* id)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, id);
    for (char* c = path + strlen(dir) + 1; *c != '\0'; ++c)
    {
        if (*c == '/')
        {
            *c = '-';
        }
    }
    FILE* file = fopen(path, "wb");
    if (file == NULL)
    {
        fprintf(stderr, "can't write %s\n", path);
        return false;
    }
    fprintf(file, "P6\n%u %u\n255\n", (unsigned)example.width, (unsigned)example.height);
    for (uint32_t i = 0; i < example.width * example.height; ++i)
    {
        uint8_t rgb[3];
        sr_unpack_pixel(example.screen[i], &rgb[0], &rgb[1], &rgb[2]);
        fwrite(rgb, 1, 3, file);
    }
    fclose(file);
    return true;
}

// Prints a widget that has no name for a script, of those that app_config_t::list_targets lists.
static void print_unnamed(const char* text)
{
    if (strstr(text, "(no name)") != NULL) { printf("script: frame %u: %s", (unsigned)example.frame, text); }
}

void platform_quit(void)
{
    example.quitting = true;
}

void platform_screen(platform_screen_t* screen)
{
    screen->scale = 1.0f;
    screen->inset_left = 0;
    screen->inset_top = 0;
    screen->inset_right = 0;
    screen->inset_bottom = 0;
    screen->rotation = example.rotation;
}

// No window to turn: only rotations that keep the size.
bool platform_set_rotation(sr_display_rotation_t rotation)
{
    if (desktop_rotation_exchanges(example.rotation, rotation))
    {
        return false;
    }
    example.rotation = rotation;
    return true;
}

void platform_keep_screen_on(bool on)
{
    SR_UNUSED(on);
}

void platform_clipboard_set(const char* text, uint32_t length)
{
    SR_UNUSED(text);
    SR_UNUSED(length);
}

const char* platform_clipboard_get(uint32_t* length)
{
    *length = 0;
    return NULL;
}

bool platform_power(platform_power_t* power)
{
    SR_UNUSED(power);
    return false;
}

int main(int argc, char* argv[])
{
    const bool print_hashes = argc > 1 && strcmp(argv[1], "--hashes") == 0;
    const bool print_frames = argc > 1 && strcmp(argv[1], "--frames") == 0;
    const bool dumping = argc > 2 && strcmp(argv[1], "--dump") == 0;
    if (!print_hashes && !print_frames && !dumping)
    {
        fprintf(stderr, "usage: %s --hashes | --frames | --dump DIR ID...\n", argv[0]);
        return 2;
    }
    desktop_app_name(argv[0], example.name, sizeof(example.name));
    // The app's own resources, which the build copied beside it with their manifest.txt from the
    // tree it was built from; no folder to write to, so that what a run saves (a best score)
    // can't change the next.
    char resources[DESKTOP_PATH_SIZE];
    const char* slash = strrchr(argv[0], '/');
    const char* backslash = strrchr(argv[0], '\\');
    if (slash == NULL || (backslash != NULL && backslash > slash)) { slash = backslash; }
    const int folder_length = slash != NULL ? (int)(slash - argv[0]) : 1;
    const char* folder = slash != NULL ? argv[0] : ".";
    snprintf(resources, sizeof(resources), "%.*s/resources", folder_length, folder);
    desktop_files_init(resources, NULL, NULL);

    app_config_t config;
    desktop_config_init(&config, example.name, 536, 240, 1);
    app_configure(&config);
    desktop_config_size(&config, &example.width, &example.height);
    example.rotation = config.rotation;
    example.screen = (sr_pixel_t*)calloc(example.width * example.height, sizeof(sr_pixel_t));
    sr_display_t* display = sr_display_create((uint16_t)example.width, (uint16_t)example.height, config.band_rows, config.allocator, NULL, &send, NULL, config.allocator);
    if (example.screen == NULL || display == NULL)
    {
        fprintf(stderr, "%s: can't make the display\n", example.name);
        return 1;
    }
    display->run = &platform_run_parallel;
    display->run_threads = platform_thread_count();
    display->rotation = config.rotation;

    char script[DESKTOP_PATH_SIZE];
    snprintf(script, sizeof(script), "%.*s/script.txt", folder_length, folder);
    FILE* script_file = fopen(script, "rb");
    const bool scripted = script_file != NULL;
    if (scripted)
    {
        fclose(script_file);
        const char* const options[] = { argv[0], "--script", script };
        if (!desktop_snapshot(display, &config, 3, options))
        {
            fprintf(stderr, "%s: a mistake in tools/check/scripts/%s.txt (the lines are in the output)\n", example.name, example.name);
            return 1;
        }
    }

    desktop_clock_fix(0);
    app_init(display);
    uint64_t hash = 0;
    const uint64_t fold_start = 0xcbf29ce484222325ull;
    uint64_t folded = fold_start;           // the hashes of the second's frames so far
    uint32_t frames = 0;
    // A script quits (platform_quit) at its end.
    for (; (scripted || frames < EXAMPLE_FRAMES) && !example.quitting; ++frames)
    {
        if (!scripted)
        {
            desktop_clock_fix((uint64_t)frames * 1000000u / 60u);
            press_keys(frames);
        }
        example.sent = false;
        example.frame = frames;
        app_frame();
        // Every widget that the script shows needs a name, so that a script can use it.
        if (scripted && config.list_targets != NULL && config.list_targets(NULL) != 0)
        {
            printf("script: widgets without a name: name them, or say that they aren't clicked (nk_backbuffer_name_widget)\n");
            config.list_targets(&print_unnamed);
            return 1;
        }
        // The script's: moves the clock on and gives the next frame's input.
        desktop_frame_end();
        if (example.sent)
        {
            hash = fnv(0xcbf29ce484222325ull, example.screen, example.width * example.height * sizeof(sr_pixel_t));
        }
        folded = fnv(folded, &hash, sizeof(hash));
        if (print_hashes && frames % 60 == 59)
        {
            printf("%s %us %016llx\n", example.name, (unsigned)(frames / 60), (unsigned long long)folded);
            folded = fold_start;
        }
        char id[96];
        snprintf(id, sizeof(id), "%s/%us/%u", example.name, (unsigned)(frames / 60), (unsigned)frames);
        if (print_frames)
        {
            printf("%s %016llx\n", id, (unsigned long long)hash);
        }
        for (int i = 3; dumping && i < argc; ++i)
        {
            if (strcmp(argv[i], id) == 0 && !dump(argv[2], id))
            {
                return 1;
            }
        }
    }
    app_cleanup();
    sr_display_destroy(display);
    free(example.screen);

    // A last second cut short.
    if (print_hashes && frames % 60 != 0)
    {
        printf("%s %us %016llx\n", example.name, (unsigned)(frames / 60), (unsigned long long)folded);
    }
    return 0;
}
