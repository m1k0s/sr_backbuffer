#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "nuklear_backbuffer.h"
#include "sdl_display.h"
#include "platform.h"
#include "config.h"

/* SDL entry point and platform layer for the test app (src/app.cpp). */

static sr_display_t* display = NULL;

void platform_init(void)
{
}

sr_display_t* platform_display_create(sr_display_rotation_t rotation, sr_allocator_t allocator)
{
    display = sdl_display_create(SCREEN_NAME, SCREEN_WIDTH, SCREEN_HEIGHT, rotation, SCREEN_VSYNC != 0, SCREEN_BAND_ROWS, allocator);
    return display;
}

uint32_t platform_millis(void)
{
    return SDL_GetTicks();
}

uint32_t platform_micros(void)
{
    static double scale = 0.0;
    if (scale == 0.0)
    {
        scale = 1000000.0 / (double)SDL_GetPerformanceFrequency();
    }
    return (uint32_t)(uint64_t)((double)SDL_GetPerformanceCounter() * scale);
}

void platform_log(const char* text)
{
    fputs(text, stdout);
    fflush(stdout);
}

// The threads platform_run_parallel runs jobs on besides the calling one, one per CPU core
// after the first, started on its first call. Each waits on start, takes job indices from
// next until none are left, then posts done. The semaphores order the job's fields before
// the workers read them and the workers' writes before platform_run_parallel returns.
#define PLATFORM_MAX_WORKERS 63
static struct
{
    SDL_Thread* threads[PLATFORM_MAX_WORKERS];
    int32_t workers;                    // -1 until started
    SDL_sem* start;
    SDL_sem* done;
    SDL_atomic_t quit;
    sr_job_t job;
    void* data;
    uint32_t count;
    SDL_atomic_t next;
} pool = { .workers = -1 };

static void pool_work(void)
{
    for (;;)
    {
        const uint32_t index = (uint32_t)SDL_AtomicAdd(&pool.next, 1);
        if (index >= pool.count) { break; }
        pool.job(pool.data, index);
    }
}

static int pool_worker(void* data)
{
    SR_UNUSED(data);
    for (;;)
    {
        SDL_SemWait(pool.start);
        if (SDL_AtomicGet(&pool.quit)) { break; }
        pool_work();
        SDL_SemPost(pool.done);
    }
    return 0;
}

static void pool_start(void)
{
    if (pool.workers >= 0) { return; }
    pool.workers = 0;
    pool.start = SDL_CreateSemaphore(0);
    pool.done = SDL_CreateSemaphore(0);
    if (pool.start == NULL || pool.done == NULL) { return; }
    int32_t workers = SDL_GetCPUCount() - 1;
    if (workers > PLATFORM_MAX_WORKERS) { workers = PLATFORM_MAX_WORKERS; }
    for (int32_t i = 0; i < workers; ++i)
    {
        pool.threads[i] = SDL_CreateThread(&pool_worker, "sr_worker", NULL);
        if (pool.threads[i] == NULL) { break; }
        ++pool.workers;
    }
}

static void pool_stop(void)
{
    if (pool.workers <= 0) { return; }
    SDL_AtomicSet(&pool.quit, 1);
    for (int32_t i = 0; i < pool.workers; ++i) { SDL_SemPost(pool.start); }
    for (int32_t i = 0; i < pool.workers; ++i) { SDL_WaitThread(pool.threads[i], NULL); }
    pool.workers = 0;
}

uint32_t platform_thread_count(void)
{
    pool_start();
    return (uint32_t)pool.workers + 1;
}

void platform_run_parallel(sr_job_t job, void* data, uint32_t count)
{
    pool_start();
    pool.job = job;
    pool.data = data;
    pool.count = count;
    SDL_AtomicSet(&pool.next, 0);
    // Wake no more workers than there are jobs for, beside this thread's.
    const int32_t woken = count > 1 ? ((uint32_t)pool.workers < count - 1 ? pool.workers : (int32_t)(count - 1)) : 0;
    for (int32_t i = 0; i < woken; ++i) { SDL_SemPost(pool.start); }
    pool_work();
    for (int32_t i = 0; i < woken; ++i) { SDL_SemWait(pool.done); }
}

bool platform_button_pressed(uint8_t button)
{
    static const SDL_Scancode scancodes[PLATFORM_BUTTON_COUNT] =
    {
        SDL_SCANCODE_LEFT,
        SDL_SCANCODE_RIGHT,
        SDL_SCANCODE_UP,
        SDL_SCANCODE_DOWN,
        SDL_SCANCODE_SPACE,
    };

    assert(button < PLATFORM_BUTTON_COUNT);
    return SDL_GetKeyboardState(NULL)[scancodes[button]] != 0;
}

static bool nk_sdl_handle_event(struct nk_context* ctx, SDL_Window* window, SDL_Event *evt)
{
    /* optional grabbing behavior */
    if (ctx->input.mouse.grab) {
        SDL_SetRelativeMouseMode(SDL_TRUE);
        ctx->input.mouse.grab = 0;
    } else if (ctx->input.mouse.ungrab) {
        int32_t x = (int32_t)ctx->input.mouse.prev.x, y = (int32_t)ctx->input.mouse.prev.y;
        SDL_SetRelativeMouseMode(SDL_FALSE);
        SDL_WarpMouseInWindow(window, x, y);
        ctx->input.mouse.ungrab = 0;
    }
    if (evt->type == SDL_KEYUP || evt->type == SDL_KEYDOWN) {
        /* key events */
        nk_bool down = evt->type == SDL_KEYDOWN;
        const Uint8* state = SDL_GetKeyboardState(0);
        SDL_Keycode sym = evt->key.keysym.sym;
        if (sym == SDLK_RSHIFT || sym == SDLK_LSHIFT)
            nk_input_key(ctx, NK_KEY_SHIFT, down);
        else if (sym == SDLK_DELETE)
            nk_input_key(ctx, NK_KEY_DEL, down);
        else if (sym == SDLK_RETURN)
            nk_input_key(ctx, NK_KEY_ENTER, down);
        else if (sym == SDLK_TAB)
            nk_input_key(ctx, NK_KEY_TAB, down);
        else if (sym == SDLK_BACKSPACE)
            nk_input_key(ctx, NK_KEY_BACKSPACE, down);
        else if (sym == SDLK_HOME) {
            nk_input_key(ctx, NK_KEY_TEXT_START, down);
            nk_input_key(ctx, NK_KEY_SCROLL_START, down);
        } else if (sym == SDLK_END) {
            nk_input_key(ctx, NK_KEY_TEXT_END, down);
            nk_input_key(ctx, NK_KEY_SCROLL_END, down);
        } else if (sym == SDLK_PAGEDOWN) {
            nk_input_key(ctx, NK_KEY_SCROLL_DOWN, down);
        } else if (sym == SDLK_PAGEUP) {
            nk_input_key(ctx, NK_KEY_SCROLL_UP, down);
        } else if (sym == SDLK_z)
            nk_input_key(ctx, NK_KEY_TEXT_UNDO, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_r)
            nk_input_key(ctx, NK_KEY_TEXT_REDO, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_c)
            nk_input_key(ctx, NK_KEY_COPY, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_v)
            nk_input_key(ctx, NK_KEY_PASTE, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_x)
            nk_input_key(ctx, NK_KEY_CUT, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_b)
            nk_input_key(ctx, NK_KEY_TEXT_LINE_START, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_e)
            nk_input_key(ctx, NK_KEY_TEXT_LINE_END, down && state[SDL_SCANCODE_LCTRL]);
        else if (sym == SDLK_UP)
            nk_input_key(ctx, NK_KEY_UP, down);
        else if (sym == SDLK_DOWN)
            nk_input_key(ctx, NK_KEY_DOWN, down);
        else if (sym == SDLK_LEFT) {
            if (state[SDL_SCANCODE_LCTRL])
                nk_input_key(ctx, NK_KEY_TEXT_WORD_LEFT, down);
            else nk_input_key(ctx, NK_KEY_LEFT, down);
        } else if (sym == SDLK_RIGHT) {
            if (state[SDL_SCANCODE_LCTRL])
                nk_input_key(ctx, NK_KEY_TEXT_WORD_RIGHT, down);
            else nk_input_key(ctx, NK_KEY_RIGHT, down);
        } else return false;
        return true;
    } else if (evt->type == SDL_MOUSEBUTTONDOWN || evt->type == SDL_MOUSEBUTTONUP) {
        /* mouse button */
        nk_bool down = evt->type == SDL_MOUSEBUTTONDOWN;
        const int32_t x = evt->button.x, y = evt->button.y;
        if (evt->button.button == SDL_BUTTON_LEFT) {
            if (evt->button.clicks > 1)
                nk_input_button(ctx, NK_BUTTON_DOUBLE, x, y, down);
            nk_input_button(ctx, NK_BUTTON_LEFT, x, y, down);
        } else if (evt->button.button == SDL_BUTTON_MIDDLE)
            nk_input_button(ctx, NK_BUTTON_MIDDLE, x, y, down);
        else if (evt->button.button == SDL_BUTTON_RIGHT)
            nk_input_button(ctx, NK_BUTTON_RIGHT, x, y, down);
        return true;
    } else if (evt->type == SDL_MOUSEMOTION) {
        /* mouse motion */
        if (ctx->input.mouse.grabbed) {
            int32_t x = (int32_t)ctx->input.mouse.prev.x, y = (int32_t)ctx->input.mouse.prev.y;
            nk_input_motion(ctx, x + evt->motion.xrel, y + evt->motion.yrel);
        } else nk_input_motion(ctx, evt->motion.x, evt->motion.y);
        return true;
    } else if (evt->type == SDL_TEXTINPUT) {
        /* text input */
        nk_glyph glyph;
        memcpy(glyph, evt->text.text, NK_UTF_SIZE);
        nk_input_glyph(ctx, glyph);
        return true;
    } else if (evt->type == SDL_MOUSEWHEEL) {
        /* mouse wheel */
        nk_input_scroll(ctx,nk_vec2((float)evt->wheel.x,(float)evt->wheel.y));
        return true;
    }
    return false;
}

/* Feed this frame's SDL events to Nuklear. Returns true when the app should quit. */
static bool nk_sdl_event_pump(struct nk_context* ctx, SDL_Window* window)
{
    SDL_Event evt;
    nk_input_begin(ctx);
    while (SDL_PollEvent(&evt))
    {
        if (evt.type == SDL_QUIT)
        {
            return true;
        }
        nk_sdl_handle_event(ctx, window, &evt);
    }
    nk_input_end(ctx);
    return false;
}

int main(int argc, char* args[])
{
    SR_UNUSED(argc);
    SR_UNUSED(args);

    app_setup();

    struct nk_context* ctx = app_nuklear_context();
    for (;;)
    {
        bool quit = ctx != NULL ? nk_sdl_event_pump(ctx, sdl_display_window(display)) : sdl_event_pump();
        if (quit)
        {
            break;
        }

        app_loop();
    }

    app_teardown();
    pool_stop();

    return 0;
}
