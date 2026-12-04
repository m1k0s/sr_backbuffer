// A fixed shooter in the manner of the arcade classics, the same on every platform: a formation
// of aliens marches across the screen and down towards a cannon, faster as it thins, dropping
// bombs. Four shields wear away under fire from either side, and a saucer crosses the top now and
// then for bonus points. Build it with an app name after the configuration, such as
// platforms/macos/run.sh release alien_march (see AGENTS.md). The game itself, its rules and
// controls, is game.h's, which apps/alien_march_3d plays too: this file draws it.
//
// The field is scaled to fill the screen's safe area, keeping its shape, and centred in it, so it
// fits any board's panel either way round: a resize changes only the scale and where the field
// is. Each thing is drawn from where its left and top edges land to where its right and bottom
// edges do, so at a scale that isn't whole things still meet as they do in the field. Text keeps
// its size.
//
// Every sprite is a 1-bit bitmap, made at the start from game.h's ASCII art and drawn scaled with
// sr_draw_image() in its colour. Each shield is a bitmap over the game's bits for it, which shots,
// bombs and aliens clear: when they change, the app adds 1 to the bitmap's version, as a banded
// display tells a changed image by its version.

#include "sr_backbuffer.h"
#include "minogram_6x10.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "font8x8_basic.h"
#include "app.h"
#include "platform.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

// The sprites as ASCII art, '#' set, each row the sprite's width (game.h has the sizes).
#define SPRITE_MAX_ROWS 8

static const char* const sprite_art[SPRITE_COUNT][SPRITE_MAX_ROWS] = {
    { ".....##.....",
      "....####....",
      "...##..##...",
      "..###..###..",
      "..########..",
      "....#..#....",
      "...#.##.#...",
      "..#......#.." },
    { ".....##.....",
      "....####....",
      "...##..##...",
      "..###..###..",
      "..########..",
      "....#..#....",
      "....#..#....",
      "...#....#..." },
    { ".#........#.",
      "..#.####.#..",
      "..########..",
      ".###.##.###.",
      "############",
      "#.########.#",
      "#.#......#.#",
      "...##..##..." },
    { ".#........#.",
      "#.#.####.#.#",
      "#.########.#",
      "####.##.####",
      ".##########.",
      "..########..",
      "..#......#..",
      ".#........#." },
    { "....####....",
      "..########..",
      ".##.####.##.",
      ".##########.",
      "...##..##...",
      "..##.##.##..",
      ".##......##.",
      "..#......#.." },
    { "....####....",
      "..########..",
      ".##.####.##.",
      ".##########.",
      "...##..##...",
      "..#.#..#.#..",
      "..#..##..#..",
      "...#....#..." },
    { "......#......",
      ".....###.....",
      "....##.##....",
      "..#.#####.#..",
      ".###########.",
      "#############",
      "##.##...##.##",
      "#...........#" },
    { "....#........",
      ".#......#..#.",
      "....#.#......",
      "..#.###.#....",
      ".#####.###...",
      "#######.####.",
      "##.###.#####.",
      "#..#.#..##..#" },
    { "#.....#....#.",
      "...#......#..",
      "..#..#.#.....",
      ".....#.#..#..",
      ".#..####.#...",
      "..########...",
      ".##.#####.##.",
      "#.##.#.##.#.#" },
    { ".....######.....",
      "...##########...",
      "..############..",
      ".##.##.##.##.##.",
      "################",
      "...###....###...",
      "....#......#...." },
    { ".#..#..#..#.",
      "..#..##..#..",
      "#..#....#..#",
      ".#........#.",
      "..#......#..",
      "#..#....#..#",
      "..#..##..#..",
      ".#..#..#..#." },
    { "#..#...#",
      "..#..#..",
      ".######.",
      "########",
      ".######.",
      "..#..#..",
      "#...#..#",
      "...#...." },
    { ".#.",
      "#..",
      ".#.",
      "..#",
      ".#.",
      "#.." },
    { ".#.",
      "..#",
      ".#.",
      "#..",
      ".#.",
      "..#" },
};

// The sprites, the shields over the game's bits and the changes to each shown so far, and the
// palette as pixels.
#define SPRITE_MAX_BYTES (2 * SPRITE_MAX_ROWS)  // 16 columns a row at most
static uint8_t sprite_bits[SPRITE_COUNT][SPRITE_MAX_BYTES];
static sr_backbuffer_t* sprites[SPRITE_COUNT];
static sr_backbuffer_t* shields[SHIELD_COUNT];
static uint32_t shield_versions_shown[SHIELD_COUNT];
static sr_pixel_t colors[PALETTE_COUNT];

// ---------------------------------------------------------------------------------------------
// The layout, from the backbuffer's size and the safe area: the field's scale and its
// top-left pixel, and the text's font.

#define SCALE_ONE 256               // the scale's unit: screen pixels a field pixel, in 256ths

static sr_display_t* display;
static int32_t scale;               // in SCALE_ONEs
static int32_t field_left;
static int32_t field_top;
static const sr_font_t* font;
static const sr_font_t* title_font;

static void layout(const sr_backbuffer_t* backbuffer)
{
    platform_screen_t screen;
    platform_screen(&screen);
    const int32_t width = backbuffer->width - screen.inset_left - screen.inset_right;
    const int32_t height = backbuffer->height - screen.inset_top - screen.inset_bottom;
    // The largest scale at which the field fits both ways, rounded down so that it fits.
    const int32_t scale_x = width * SCALE_ONE / FIELD_WIDTH;
    const int32_t scale_y = height * SCALE_ONE / FIELD_HEIGHT;
    scale = scale_x < scale_y ? scale_x : scale_y;
    scale = scale < SCALE_ONE / 4 ? SCALE_ONE / 4 : scale;
    field_left = screen.inset_left + (width - FIELD_WIDTH * scale / SCALE_ONE) / 2;
    field_top = screen.inset_top + (height - FIELD_HEIGHT * scale / SCALE_ONE) / 2;
    font = scale >= 2 * SCALE_ONE ? noto_sans_mono_regular_13pt_7b() : minogram_6x10();
}

// A distance in the field, in screen pixels: rounded down, also left of the field (the saucer
// flying in).
static int32_t scaled(int32_t distance)
{
    const int32_t product = distance * scale;
    return product >= 0 ? product / SCALE_ONE : -((-product + SCALE_ONE - 1) / SCALE_ONE);
}

static int16_t screen_x(int32_t x)
{
    return (int16_t)(field_left + scaled(x));
}

static int16_t screen_y(int32_t y)
{
    return (int16_t)(field_top + scaled(y));
}

// A length in the field from a column or row, in screen pixels: at least one, so that nothing
// thin vanishes at a scale below 1.
static int16_t screen_length(int32_t start, int32_t length)
{
    const int32_t pixels = scaled(start + length) - scaled(start);
    return (int16_t)(pixels > 1 ? pixels : 1);
}

// ---------------------------------------------------------------------------------------------
// Drawing.

static void draw_sprite(sr_backbuffer_t* backbuffer, int32_t sprite, int32_t x, int32_t y, sr_pixel_t color)
{
    sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, screen_x(x), screen_y(y), screen_length(x, sprite_width(sprite)), screen_length(y, sprite_height(sprite)), sprites[sprite], color);
}

static void fill_rect(sr_backbuffer_t* backbuffer, int32_t x, int32_t y, int32_t w, int32_t h, sr_pixel_t color)
{
    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, screen_x(x), screen_y(y), screen_length(x, w), screen_length(y, h), color);
}

// Text with its layout box's top at a row of the field: x is the box's left column, or if
// centred, its middle; right aligned, its right edge.
typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } align_t;

static void draw_text(sr_backbuffer_t* backbuffer, const sr_font_t* text_font, const char* text, int32_t x, int32_t y, align_t align, sr_pixel_t color)
{
    const uint32_t length = (uint32_t)strlen(text);
    int16_t w;
    int16_t h;
    sr_font_text_size(text_font, length, text, &w, &h);
    int32_t left = screen_x(x);
    left -= align == ALIGN_CENTER ? w / 2 : align == ALIGN_RIGHT ? w : 0;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, (int16_t)left, (int16_t)(screen_y(y) + text_font->baseline), 0, 0, text_font, color);
}

// The text a frame draws: a banded display draws it when the frame is presented, so it can't
// be on the stack.
static char score_text[24];
static char high_score_text[24];
static char lives_text[8];
static char banner_text[24];
static char saucer_score_text[8];

static void draw_hud(sr_backbuffer_t* backbuffer)
{
    snprintf(score_text, sizeof(score_text), "SCORE %05u", (unsigned)game.score);
    snprintf(high_score_text, sizeof(high_score_text), "HI %05u", (unsigned)game.high_score);
    draw_text(backbuffer, font, score_text, 0, 0, ALIGN_LEFT, colors[PALETTE_TEXT]);
    draw_text(backbuffer, font, high_score_text, FIELD_WIDTH, 0, ALIGN_RIGHT, colors[PALETTE_TEXT]);
}

static void draw_ground_and_lives(sr_backbuffer_t* backbuffer)
{
    fill_rect(backbuffer, 0, GROUND_Y, FIELD_WIDTH, 1, colors[PALETTE_CANNON]);
    snprintf(lives_text, sizeof(lives_text), "%d", (int)game.lives);
    draw_text(backbuffer, font, lives_text, 0, LIVES_Y, ALIGN_LEFT, colors[PALETTE_TEXT]);
    // The lives in reserve, as cannons after the count: text keeps its size at any scale, so
    // they start past its width in the field's pixels.
    int16_t text_width;
    int16_t text_height;
    sr_font_text_size(font, (uint32_t)strlen(lives_text), lives_text, &text_width, &text_height);
    const int32_t first = text_width * SCALE_ONE / scale + 6;
    for (int32_t i = 0; i < game.lives - 1 && i < 6; ++i)
    {
        draw_sprite(backbuffer, SPRITE_CANNON, first + i * (sprite_width(SPRITE_CANNON) + 3), LIVES_Y + 1, colors[PALETTE_CANNON]);
    }
}

static void draw_formation(sr_backbuffer_t* backbuffer)
{
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        const sr_pixel_t color = colors[row_palette[row]];
        const int32_t sprite = row_sprite[row] + game.march_frame;
        for (int32_t column = 0; column < FORMATION_COLUMNS; ++column)
        {
            if (game.alive[row] & (1u << column))
            {
                draw_sprite(backbuffer, sprite, alien_x(column), alien_y(row), color);
            }
        }
    }
}

static void draw_play(sr_backbuffer_t* backbuffer)
{
    draw_hud(backbuffer);
    // The saucer flies in from outside the field: clip to it.
    sr_scissor(backbuffer, screen_x(0), screen_y(0), screen_length(0, FIELD_WIDTH), screen_length(0, FIELD_HEIGHT));
    if (game.saucer_active)
    {
        draw_sprite(backbuffer, SPRITE_SAUCER, game.saucer_x, SAUCER_Y, colors[PALETTE_SAUCER]);
    }
    sr_scissor_reset(backbuffer);
    if (game.saucer_score_ticks > 0)
    {
        snprintf(saucer_score_text, sizeof(saucer_score_text), "%u", (unsigned)game.saucer_score);
        draw_text(backbuffer, minogram_6x10(), saucer_score_text, game.saucer_score_x + sprite_width(SPRITE_SAUCER) / 2, SAUCER_Y - 1, ALIGN_CENTER, colors[PALETTE_SAUCER]);
    }

    draw_formation(backbuffer);
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, screen_x(shield_x[i]), screen_y(SHIELD_Y), screen_length(shield_x[i], SHIELD_WIDTH), screen_length(SHIELD_Y, SHIELD_HEIGHT), shields[i], colors[PALETTE_SHIELD]);
    }
    for (int32_t i = 0; i < BLAST_COUNT; ++i)
    {
        const blast_t* blast = &game.blasts[i];
        if (blast->ticks > 0)
        {
            draw_sprite(backbuffer, blast->sprite, blast->x, blast->y, colors[blast->color]);
        }
    }

    if (game.shot.active)
    {
        fill_rect(backbuffer, game.shot.x, game.shot.y, 1, SHOT_HEIGHT, colors[PALETTE_SHOT]);
    }
    for (int32_t i = 0; i < BOMB_COUNT; ++i)
    {
        if (game.bombs[i].active)
        {
            draw_sprite(backbuffer, SPRITE_BOMB_0 + (int32_t)((game.tick / 4 + (uint32_t)i) & 1), game.bombs[i].x, game.bombs[i].y, colors[PALETTE_BOMB]);
        }
    }

    if (game.state == STATE_CANNON_HIT)
    {
        draw_sprite(backbuffer, SPRITE_CANNON_HIT_0 + (int32_t)((game.tick / 6) & 1), game.cannon_x, CANNON_Y, colors[PALETTE_CANNON]);
    }
    else if (game.state != STATE_GAME_OVER)
    {
        draw_sprite(backbuffer, SPRITE_CANNON, game.cannon_x, CANNON_Y, colors[PALETTE_CANNON]);
    }
    draw_ground_and_lives(backbuffer);

    if (game.state == STATE_WAVE_CLEAR)
    {
        snprintf(banner_text, sizeof(banner_text), "WAVE %d", (int)(game.wave + 1));
        draw_text(backbuffer, font, banner_text, FIELD_WIDTH / 2, 90, ALIGN_CENTER, colors[PALETTE_SCORE]);
    }
    else if (game.state == STATE_GAME_OVER)
    {
        fill_rect(backbuffer, FIELD_WIDTH / 2 - 50, 80, 100, 32, colors[PALETTE_BACKGROUND]);
        draw_text(backbuffer, title_font, "GAME OVER", FIELD_WIDTH / 2, 86, ALIGN_CENTER, colors[PALETTE_TEXT]);
        if (game.state_ticks >= TICKS_PER_SECOND)
        {
            draw_text(backbuffer, minogram_6x10(), "PRESS TO PLAY", FIELD_WIDTH / 2, 98, ALIGN_CENTER, colors[PALETTE_TEXT]);
        }
    }
}

static void draw_title(sr_backbuffer_t* backbuffer)
{
    draw_hud(backbuffer);
    draw_text(backbuffer, title_font, "A L I E N   M A R C H", FIELD_WIDTH / 2, 32, ALIGN_CENTER, colors[PALETTE_TEXT]);

    // The score table, the aliens marching on the spot.
    static const int32_t table_sprites[] = { SPRITE_SAUCER, SPRITE_DRONE_0, SPRITE_BEETLE_0, SPRITE_JELLY_0 };
    static const int32_t table_colors[] = { PALETTE_SAUCER, PALETTE_DRONE, PALETTE_BEETLE, PALETTE_JELLY };
    static const char* const table_points[] = { "= ? MYSTERY", "= 30 POINTS", "= 20 POINTS", "= 10 POINTS" };
    const int32_t frame = (int32_t)((game.tick / 30) & 1);
    for (int32_t i = 0; i < 4; ++i)
    {
        const int32_t y = 62 + i * 18;
        const int32_t sprite = table_sprites[i] + (i == 0 ? 0 : frame);
        draw_sprite(backbuffer, sprite, 62 - sprite_width(sprite) / 2, y, colors[table_colors[i]]);
        draw_text(backbuffer, minogram_6x10(), table_points[i], 76, y - 1, ALIGN_LEFT, colors[table_colors[i]]);
    }

    // The prompt blinks.
    if ((game.tick / 30) % 3 != 0)
    {
        draw_text(backbuffer, minogram_6x10(), "PRESS A BUTTON OR TAP", FIELD_WIDTH / 2, 150, ALIGN_CENTER, colors[PALETTE_SCORE]);
    }
    draw_text(backbuffer, minogram_6x10(), "KEYS: ARROWS MOVE, SPACE FIRES", FIELD_WIDTH / 2, 164, ALIGN_CENTER, colors[PALETTE_TEXT]);
    draw_text(backbuffer, minogram_6x10(), "BUTTONS: 1 LEFT, 2 RIGHT, FIRING", FIELD_WIDTH / 2, 174, ALIGN_CENTER, colors[PALETTE_TEXT]);
    draw_text(backbuffer, minogram_6x10(), "TOUCH: DRAG TO MOVE AND FIRE", FIELD_WIDTH / 2, 184, ALIGN_CENTER, colors[PALETTE_TEXT]);
}

// ---------------------------------------------------------------------------------------------
// The app.

static sr_backbuffer_t* sprite_create(int32_t sprite, uint8_t* bits, sr_allocator_t allocator)
{
    const int32_t width = sprite_width(sprite);
    const int32_t height = sprite_height(sprite);
    const int32_t pitch = (width + 7) / 8;
    assert(pitch * height <= SPRITE_MAX_BYTES && height <= SPRITE_MAX_ROWS);
    memset(bits, 0, SPRITE_MAX_BYTES);
    for (int32_t y = 0; y < height; ++y)
    {
        const char* row = sprite_art[sprite][y];
        assert(strlen(row) == (size_t)width);
        for (int32_t x = 0; x < width; ++x)
        {
            if (row[x] == '#')
            {
                bits[y * pitch + x / 8] |= (uint8_t)(1u << (x % 8));
            }
        }
    }
    return sr_bitmap_create((uint16_t)width, (uint16_t)height, bits, allocator, allocator);
}

void app_configure(app_config_t* config)
{
    // A desktop's window: the field at 1, shown at the largest whole scale that fits the
    // window. A board's display is its panel, which the field is scaled to fill.
    config->width = FIELD_WIDTH;
    config->height = FIELD_HEIGHT;
    config->resize = APP_RESIZE_FIXED;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    const sr_allocator_t allocator = display->backbuffer->allocator;
    for (int32_t i = 0; i < SPRITE_COUNT; ++i)
    {
        sprites[i] = sprite_create(i, sprite_bits[i], allocator);
        assert(sprites[i] != NULL);
    }
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        shields[i] = sr_bitmap_create(SHIELD_WIDTH, SHIELD_HEIGHT, shield_bits[i], allocator, allocator);
        assert(shields[i] != NULL);
    }
    for (int32_t i = 0; i < PALETTE_COUNT; ++i)
    {
        colors[i] = sr_pixel(0xff000000u | palette[i]);
    }
    title_font = font8x8_basic();
    game_init();
    layout(display->backbuffer);
}

void app_frame(void)
{
    // Wait until the last frame has been sent, as the shields' bits it drew from change here.
    sr_display_wait(display);
    game_advance();
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        if (shield_versions[i] != shield_versions_shown[i])
        {
            shield_versions_shown[i] = shield_versions[i];
            ++shields[i]->version;
        }
    }

    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_clear(backbuffer, colors[PALETTE_BACKGROUND]);
    if (game.state == STATE_TITLE)
    {
        draw_title(backbuffer);
    }
    else
    {
        draw_play(backbuffer);
    }
    sr_display_present(display);
}

void app_cleanup(void)
{
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        sr_backbuffer_destroy(shields[i]);
    }
    for (int32_t i = 0; i < SPRITE_COUNT; ++i)
    {
        sr_backbuffer_destroy(sprites[i]);
    }
}

// Where a screen position falls across the field, for game_event.
static int32_t field_x(int32_t x, int32_t y)
{
    SR_UNUSED(y);
    return (x - field_left) * SCALE_ONE / scale;
}

void app_event(const app_event_t* event)
{
    game_event(event, field_x);
    switch (event->type)
    {
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        layout(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
        platform_quit();
        break;
    default:
        break;
    }
}

// The single headers' code: compiled once, in this file, after the app so that its own code
// can't lean on what the implementations include.
#define ALIEN_MARCH_GAME_IMPLEMENTATION
#include "game.h"
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"
#define NOTO_SANS_MONO_REGULAR_13PT_7B_IMPLEMENTATION
#include "noto_sans_mono_regular_13pt_7b.h"
#define FONT8X8_BASIC_IMPLEMENTATION
#include "font8x8_basic.h"
