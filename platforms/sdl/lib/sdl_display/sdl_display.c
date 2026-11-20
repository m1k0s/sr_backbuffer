#include <assert.h>
#include "sdl_display.h"

#define TEST_BIG_PIXELS 0

typedef struct {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
} sdl_display_t;

static void sdl_display_destroy(sr_display_t* display)
{
    assert(display != NULL);

    sr_backbuffer_destroy(display->backbuffer);
    display->backbuffer = NULL;

    sdl_display_t* sdl_display = (sdl_display_t*)display->data.ptr;
    assert(sdl_display != NULL);

    assert(sdl_display->texture != NULL);
    SDL_DestroyTexture(sdl_display->texture);
    assert(sdl_display->renderer != NULL);
    SDL_DestroyRenderer(sdl_display->renderer);
    assert(sdl_display->window != NULL);
    SDL_DestroyWindow(sdl_display->window);

    assert(display->allocator.free != NULL);
    display->allocator.free(display->allocator.data, sdl_display);
    display->data.ptr = NULL;

    SDL_Quit();
}

static void sdl_display_present(sr_display_t* display)
{
    assert(display != NULL);

    sr_backbuffer_t* backbuffer = display->backbuffer;
    assert(backbuffer != NULL);

    sdl_display_t* sdl_display = (sdl_display_t*)display->data.ptr;
    assert(sdl_display != NULL);

    assert(sdl_display->renderer != NULL);
    // SDL_RenderClear(sdl_display->renderer);
    SDL_UpdateTexture(sdl_display->texture, NULL, backbuffer->buffer, backbuffer->pitch);
    assert(sdl_display->renderer != NULL);
    SDL_RenderCopy(sdl_display->renderer, sdl_display->texture, NULL, NULL);
    SDL_RenderPresent(sdl_display->renderer);
}

sr_display_t* sdl_display_create(const char* name, uint16_t width, uint16_t height, sr_display_rotation_t rotation, bool vsync, sr_allocator_t allocator)
{
    switch (rotation)
    {
    case sr_display_rotation_90:
    case sr_display_rotation_270: {
        uint16_t tmp = width;
        width = height;
        height = tmp;
        break; }
    default:
        break;
    }

    assert(allocator.allocate != NULL);
    sdl_display_t* sdl_display = (sdl_display_t*)allocator.allocate(allocator.data, sizeof(sdl_display_t));
    assert(sdl_display != NULL);

    SDL_SetHint(SDL_HINT_VIDEO_HIGHDPI_DISABLED, "0");
    // Without vsync, use the OpenGL renderer unless the environment picks one
    // (SDL_RENDER_DRIVER): in this app on macOS the Metal renderer still kept presents in step
    // with the display's refresh (8.3 ms each at 120 Hz) with vsync off, where OpenGL's took
    // 1.4 ms.
    if (!vsync && SDL_GetHint(SDL_HINT_RENDER_DRIVER) == NULL)
    {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengl");
    }
    SDL_Init(SDL_INIT_VIDEO);

#if TEST_BIG_PIXELS
    width *= 2;
    height *= 2;
#endif

    sdl_display->window = SDL_CreateWindow(name, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);
    assert(sdl_display->window != NULL);
    SDL_SetWindowMinimumSize(sdl_display->window, width, height);

#if TEST_BIG_PIXELS
    width /= 2;
    height /= 2;
#endif

    sdl_display->renderer = SDL_CreateRenderer(sdl_display->window, -1, SDL_RENDERER_ACCELERATED | (vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
    assert(sdl_display->renderer != NULL);

    int render_width;
    int render_height;
    SDL_GetRendererOutputSize(sdl_display->renderer, &render_width, &render_height);
    SDL_RenderSetScale(sdl_display->renderer, (float)render_width / (float)width, (float)render_height / (float)height);

    sdl_display->texture = SDL_CreateTexture(
        sdl_display->renderer,
#if defined(SR_PIXEL_888)
        SDL_PIXELFORMAT_RGB888,
#elif defined(SR_PIXEL_565)
        SDL_PIXELFORMAT_RGB565,
#elif defined(SR_PIXEL_565_SWAP16)
#error SR_PIXEL_565_SWAP16 not supported by SDL
#else
#error Define a pixel format
#endif
        SDL_TEXTUREACCESS_STREAMING,
        width,
        height
    );
    assert(sdl_display->texture != NULL);

    sr_display_t* display = sr_display_create(&sdl_display_destroy, &sdl_display_present, allocator);
    assert(display != NULL);

    display->backbuffer = sr_pixmap_create(width, height, NULL, allocator, allocator);
    assert(display->backbuffer != NULL);

    display->data.ptr = sdl_display;
    display->rotation = rotation;

    return display;
}

SDL_Window* sdl_display_window(const sr_display_t* display)
{
    assert(display != NULL);

    const sdl_display_t* sdl_display = (const sdl_display_t*)display->data.ptr;
    assert(sdl_display != NULL);

    return sdl_display->window;
}

bool sdl_event_pump(void)
{
    // Take every event off the queue. Nothing else reads them (keys are read from the
    // keyboard state, which polling keeps up to date), and events that are left there pile
    // up until SDL's queue is full and it starts dropping new ones, SDL_QUIT included.
    bool quit = false;
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        if (event.type == SDL_QUIT)
        {
            quit = true;
        }
    }
    return quit;
}
