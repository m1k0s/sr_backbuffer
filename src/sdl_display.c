#include <SDL2/SDL.h>
#include "display.h"
#include "backbuffer.h"
#include "config.h"

typedef struct {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
} sdl_display_t;

static void sdl_display_destroy(display_t* display)
{
    assert(display != NULL);

    backbuffer_destroy(display->backbuffer);
    display->backbuffer = NULL;

    sdl_display_t* sdl_display = (sdl_display_t*)display->data;
    assert(sdl_display != NULL);

    assert(sdl_display->texture != NULL);
    SDL_DestroyTexture(sdl_display->texture);
    assert(sdl_display->renderer != NULL);
    SDL_DestroyRenderer(sdl_display->renderer);
    assert(sdl_display->window != NULL);
    SDL_DestroyWindow(sdl_display->window);

    SDL_Quit();

    free(sdl_display);
    display->data = NULL;
}

static void sdl_display_present(display_t* display)
{
    assert(display != NULL);

    backbuffer_t* backbuffer = display->backbuffer;
    assert(backbuffer != NULL);

    sdl_display_t* sdl_display = (sdl_display_t*)display->data;
    assert(sdl_display != NULL);

    assert(sdl_display->renderer != NULL);
    // SDL_RenderClear(sdl_display->renderer);
    SDL_UpdateTexture(sdl_display->texture, NULL, backbuffer->buffer, backbuffer->pitch);
    assert(sdl_display->renderer != NULL);
    SDL_RenderCopy(sdl_display->renderer, sdl_display->texture, NULL, NULL);
    SDL_RenderPresent(sdl_display->renderer);
}

display_t* sdl_display_create(display_rotation_t rotation)
{
    uint16_t width;
    uint16_t height;
    
    switch (rotation)
    {
    case display_rotation_90:
    case display_rotation_270:
        width = SCREEN_HEIGHT;
        height = SCREEN_WIDTH;
        break;
    default:
        width = SCREEN_WIDTH;
        height = SCREEN_HEIGHT;
        break;
    }
    
    sdl_display_t* sdl_display = (sdl_display_t*)malloc(sizeof(sdl_display_t));
    assert(sdl_display != NULL);

    SDL_Init(SDL_INIT_EVERYTHING);

    sdl_display->window = SDL_CreateWindow(SCREEN_NAME, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, width, height, SDL_WINDOW_RESIZABLE);
    assert(sdl_display->window != NULL);
    SDL_SetWindowMinimumSize(sdl_display->window, width, height);
    
    sdl_display->renderer = SDL_CreateRenderer(sdl_display->window, -1, SDL_RENDERER_ACCELERATED);
    assert(sdl_display->renderer != NULL);
    SDL_RenderSetLogicalSize(sdl_display->renderer, width, height);
    SDL_RenderSetIntegerScale(sdl_display->renderer, 1);
    
    sdl_display->texture = SDL_CreateTexture(sdl_display->renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, width, height);
    assert(sdl_display->texture != NULL);

    display_t* display = display_alloc(&sdl_display_destroy, &sdl_display_present);
    assert(display != NULL);

    display->backbuffer = backbuffer_pixmap_create(width, height, NULL);
    assert(display->backbuffer != NULL);
    
    display->data = sdl_display;
    display->rotation = rotation;

    return display;
}

bool sdl_event_pump(void)
{
    SDL_PumpEvents();
    if (SDL_HasEvent(SDL_QUIT))
    {
        return true;
    }
    return false;
}
