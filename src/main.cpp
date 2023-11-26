#include <SDL2/SDL.h>
#include "sdl_display.h"
#include "backbuffer.h"
#include "config.h"
#include "free_mono_12pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "tests_3d.h"

const display_rotation_t display_rotation = display_rotation_0;

static display_t* display = nullptr;
static backbuffer_t* backbuffer = nullptr;
static backbuffer_t* bitmap = nullptr;
static backbuffer_t* pixmap = nullptr;

typedef struct
{
    fixed_t a;
    float fps;
} state_t;

void state_interpolate(state_t* interpolated, const state_t* previous, const state_t* current, fixed_t f)
{
    fixed_t f1 = FIXED_1 - f;
    interpolated->a = FIXED_MUL(current->a, f) + FIXED_MUL(previous->a, f1);
    interpolated->fps = current->fps;
}

inline uint32_t millis()
{
    return SDL_GetTicks();
}

inline void delay(uint32_t ms)
{
    SDL_Delay(ms);
}

static void button_init()
{
}

void setup()
{
    button_init();

    display = sdl_display_create("backbuffer", SCREEN_WIDTH, SCREEN_HEIGHT);
    assert(display != NULL);
    backbuffer = display->backbuffer;

    backbuffer_clear(backbuffer, PIXEL_BLACK);
    backbuffer_scissor(backbuffer, 16, 16, backbuffer->width - 1 - 16, backbuffer->height - 1 - 16);

    bitmap = backbuffer_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits);

    pixmap = backbuffer_pixmap_create(gear_width + 4, gear_height + 4, NULL);
    backbuffer_clear(pixmap, PIXEL_CYAN);
    backbuffer_draw_bitmap(pixmap, 2, 2, bitmap->width, bitmap->height, bitmap, PIXEL_MAGENTA);
}

static inline bool button1_pressed()
{
    return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_LEFT] != 0;
}

static inline bool button2_pressed()
{
    return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_RIGHT] != 0;
}

void update(state_t* state, uint32_t delta_ms)
{
    enum toggle_state_t {
        toggle_state_none,
        toggle_state_pressed,
        toggle_state_released
    };
    static toggle_state_t toggle_state = toggle_state_none;
    static bool auto_rotate = true;

    bool button1 = button1_pressed();
    bool button2 = button2_pressed();

    switch (toggle_state)
    {
    case toggle_state_none:
        if (button1 && button2)
        {
            toggle_state = toggle_state_pressed;
        }
        break;
    case toggle_state_pressed:
        if (button1 && button2)
        {
            // While both buttons are down do nothing
        }
        else
        {
            toggle_state = toggle_state_released;
        }
        break;
    case toggle_state_released:
        auto_rotate = !auto_rotate;
        toggle_state = toggle_state_none;
        break;
    }

    if (auto_rotate)
    {
        state->a += FIXED_1;
    }
    else
    {
        if (button1) state->a += FIXED_1;
        if (button2) state->a -= FIXED_1;
    }
}

void render(const state_t* state, uint32_t delta_ms)
{
    fixed_t a = state->a % FIXED_360;
    if (a < 0) a += FIXED_360;

    fixed_t cosa;
    fixed_t sina;
    maths_trig(a, &sina, &cosa);

    backbuffer_clear(backbuffer, PIXEL_BLACK);

    test_shapes(backbuffer, sina, cosa);
    test_text(backbuffer, sina, cosa, &free_mono_12pt_7b);
    test_bitmap(backbuffer, sina, cosa, bitmap);
    test_pixmap(backbuffer, sina, cosa, pixmap);
    test_tris(backbuffer, sina, cosa);
    test_arcs(backbuffer, sina, cosa);
    test_interpolation(backbuffer, sina, cosa);
    test_cube(backbuffer, sina, cosa);

    {
        char buffer[5];
        snprintf(buffer, sizeof(buffer), "%4d", (int32_t)(state->fps + 0.5f));
        static uint16_t s_width = 0;
        static uint16_t s_height = 0;
        if (s_width == 0)
        {
            font_text_bounds(&free_mono_12pt_7b, 4, buffer, &s_width, &s_height);
        }
        backbuffer_draw_text(backbuffer, 4, buffer, backbuffer->scissor_x1 - s_width, backbuffer->scissor_y0 + free_mono_12pt_7b.baseline, s_width, s_height, &free_mono_12pt_7b, PIXEL_YELLOW);
    }

    display_present(display);
}

int main(int argc, char* args[])
{
    setup();

    const uint32_t UPDATE_TIME_MILLIS = 33;

    uint32_t previous_ms = millis();
    uint32_t accumulate_ms = 0;

    state_t current_state = { INT32_TO_FIXED((int32_t)display_rotation), 0 };
    state_t previous_state = current_state;

    for (;;)
    {
        SDL_PumpEvents();
        if (SDL_HasEvent(SDL_QUIT))
        {
            break;
        }
        
        uint32_t current_ms = millis();
        uint32_t frame_ms = current_ms - previous_ms;
        previous_ms = current_ms;
        
        if(frame_ms > 0)
        {
            float fps = 1000.0f / frame_ms;
            current_state.fps = current_state.fps * 0.9f + fps * 0.1f;
        }

        accumulate_ms += frame_ms;
        while (accumulate_ms >= UPDATE_TIME_MILLIS)
        {
            previous_state = current_state;
            // printf("update(%d): acc=%d dt=%d\n", millis(), accumulate_ms, UPDATE_TIME_MILLIS);
            update(&current_state, UPDATE_TIME_MILLIS);
            accumulate_ms -= UPDATE_TIME_MILLIS;
        }
        
        fixed_t f = FIXED_DIV(accumulate_ms, UPDATE_TIME_MILLIS);
        state_t state;
        state_interpolate(&state, &previous_state, &current_state, f);
        // printf("render(%d): ft=%d fps=%0.1f f=%.4f a=%.4f\n", millis(), frame_ms, state.fps, FIXED_TO_FLOAT(f), FIXED_TO_FLOAT(state.a));
        render(&current_state, frame_ms);
    }

    display_destroy(display);

    return 0;
}
