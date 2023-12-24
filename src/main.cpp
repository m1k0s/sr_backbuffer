#include <SDL2/SDL.h>
#include "sdl_display.h"
#include "backbuffer.h"
#include "config.h"
#include "proggy_clean_8pt_7b.h"
#include "gear.xbm"
#include "tests.h"
#include "tests_3d.h"
#include "tests_nuklear.h"

const font_t* font = &proggy_clean_8pt_7b;
const display_rotation_t display_rotation = display_rotation_90;
static display_t* display = nullptr;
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

static void button_init(void)
{
}

void setup(void)
{
    button_init();

    display = sdl_display_create(SCREEN_NAME, SCREEN_WIDTH, SCREEN_HEIGHT, display_rotation);
    
    assert(display != NULL);
    backbuffer_t* backbuffer = display->backbuffer;

    backbuffer_clear(backbuffer, pack_pixel(20, 24, 24));
    backbuffer_scissor(backbuffer, 16, 16, backbuffer->width - 2 * 16, backbuffer->height - 2 * 16);

    bitmap = backbuffer_bitmap_create(gear_width, gear_height, (uint8_t*)gear_bits);

    pixmap = backbuffer_pixmap_create(gear_width + 4, gear_height + 4, NULL);
    backbuffer_clear(pixmap, PIXEL_CYAN);
    backbuffer_draw_backbuffer(pixmap, 2, 2, bitmap->width, bitmap->height, bitmap, PIXEL_MAGENTA);
    
    test_nuklear_setup(font);
}

void teardown(void)
{
    test_nuklear_teardown();
    
    backbuffer_destroy(pixmap);
    backbuffer_destroy(bitmap);
    display_destroy(display);
}

static inline uint32_t millis(void)
{
    return SDL_GetTicks();
}

static inline bool button1_pressed(void)
{
    return SDL_GetKeyboardState(NULL)[SDL_SCANCODE_LEFT] != 0;
}

static inline bool button2_pressed(void)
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

    assert(display != NULL);
    backbuffer_t* backbuffer = display->backbuffer;
    
//    static pixel_t bg = pack_pixel(50, 60, 60);
    pixel_t bg = test_nuklear_update();
    
    backbuffer_clear(backbuffer, bg);

    test_shapes(backbuffer, sina, cosa);
    test_text(backbuffer, sina, cosa, font);
    test_bitmap(backbuffer, sina, cosa, bitmap);
    test_pixmap(backbuffer, sina, cosa, pixmap);
    test_tris(backbuffer, sina, cosa);
    test_arcs(backbuffer, sina, cosa);
    test_interpolation(backbuffer, sina, cosa);
    test_cube(backbuffer, sina, cosa);
    test_rect_multi_color(backbuffer);

    test_nuklear_render(backbuffer);
    
    {
        char buffer[5];
        snprintf(buffer, sizeof(buffer), "%4d", (int32_t)(state->fps + 0.5f));
        int16_t x;
        int16_t y;
        uint16_t width;
        uint16_t height;
        font_text_bounds(font, 4, buffer, &x, &y, &width, &height);
        backbuffer_draw_text(backbuffer, 4, buffer, backbuffer->scissor_x1 - width, backbuffer->scissor_y0 + font->baseline, width, height, font, PIXEL_YELLOW);
    }

    display_present(display);
}

void loop(void)
{
    const uint32_t UPDATE_TIME_MILLIS = 33;

    static uint32_t previous_ms = millis();
    static uint32_t accumulate_ms = UPDATE_TIME_MILLIS;

    static state_t current_state = { INT32_TO_FIXED((int32_t)display_rotation), 0 };
    static state_t previous_state = current_state;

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

int main(int argc, char* args[])
{
    setup();

    for (;;)
    {
//        if (sdl_event_pump())
        if (nk_sdl_event_pump((SDL_Window*)display->data))
        {
            break;
        }
        
        loop();
    }

    teardown();

    return 0;
}
