// A user's ESP-IDF program, for tools/check/esp_idf.sh, which reads what it prints: it draws text
// in a font of the component's, checks resource packs (resources.c) and runs standalone.c, which
// draws the rest and prints its pixels' hash.
#include <stdio.h>
#include <esp_system.h>
#include "sr_backbuffer.h"
#include "noto_sans_regular_8pt_7b.h"

enum { WIDTH = 32, HEIGHT = 16 };

int resources_failures(void);
int standalone_main(void);

static int text_pixels(void)
{
    static sr_pixel_t pixels[HEIGHT][WIDTH];
    sr_backbuffer_t view =
    {
        .buffer = (uint8_t*)pixels, .width = WIDTH, .height = HEIGHT,
        .pitch = WIDTH * sizeof(sr_pixel_t),
        .type = sr_backbuffer_type_pixmap,
    };
    sr_scissor_reset(&view);
    sr_draw_text(&view, SR_CLIP_CHECKED_NONE, 2, "Hi", 2, 12, 0, 0, &noto_sans_regular_8pt_7b, SR_PIXEL_WHITE);
    int white = 0;
    for (int32_t y = 0; y < HEIGHT; ++y)
    {
        for (int32_t x = 0; x < WIDTH; ++x) { white += pixels[y][x] == SR_PIXEL_WHITE; }
    }
    return white;
}

void app_main(void)
{
    printf("text: %d pixels\n", text_pixels());
    printf("resources: %d\n", resources_failures());
    printf("standalone: %d\n", standalone_main());
    fflush(stdout);
    esp_restart();      // The emulator then ends.
}
