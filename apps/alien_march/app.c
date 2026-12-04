// A fixed shooter in the manner of the arcade classics, the same on every platform: a formation
// of aliens marches across the screen and down towards a cannon, faster as it thins, dropping
// bombs. Four shields wear away under fire from either side, and a saucer crosses the top now and
// then for bonus points. Build it with an app name after the configuration, such as
// platforms/macos/run.sh release alien_march (see AGENTS.md).
//
// The game plays in a field of FIELD_WIDTH by FIELD_HEIGHT pixels of its own, at 60 ticks a
// second whatever the frame rate, with whole numbers only. The field is scaled to fill the
// screen's safe area, keeping its shape, and centred in it, so it fits any board's panel either
// way round: a resize changes only the scale and where the field is. Each thing is drawn from
// where its left and top edges land to where its right and bottom edges do, so at a scale that
// isn't whole things still meet as they do in the field. Text keeps its size.
//
// Every sprite is a 1-bit bitmap, made at the start from the ASCII art below and drawn scaled
// with sr_draw_image() in its colour. Each shield is a bitmap of its own whose bits the shots,
// bombs and aliens clear: the code adds 1 to its version when it does, as a banded display tells
// a changed image by its version.
//
// Controls:
// - A desktop: the left and right arrow keys move, space or the up arrow fires.
// - A board's buttons: button 1 moves left and button 2 right, firing as they're held; hold
//   both to fire standing still.
// - A touch screen, or a desktop's mouse: the cannon follows the finger and fires while it's
//   down.
// Any of them starts a game.

#include "sr_backbuffer.h"
#include "minogram_6x10.h"
#include "noto_sans_mono_regular_13pt_7b.h"
#include "font8x8_basic.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------------------------
// The field, in its own pixels, from the top: the score, the saucer's lane, the formation, the
// shields, the cannon, the ground and the lives.

#define FIELD_WIDTH 208
#define FIELD_HEIGHT 200
#define TICKS_PER_SECOND 60
#define MAX_TICKS_PER_FRAME 6       // more than this behind (a slow frame, a pause) is dropped

#define SAUCER_Y 14
#define FORMATION_TOP 28
#define FORMATION_COLUMNS 11
#define FORMATION_ROWS 5
#define COLUMN_SPACING 16
#define ROW_SPACING 14
#define MARCH_STEP 2                // across, each step
#define MARCH_DROP 8                // down, at each edge
#define WAVE_DROP 8                 // how much lower each wave starts, up to WAVE_DROP_MAX
#define WAVE_DROP_MAX 32
#define SHIELD_COUNT 4
#define SHIELD_Y 150
#define CANNON_Y 176
#define GROUND_Y 187
#define LIVES_Y 190

#define CANNON_SPEED 1              // pixels a tick
#define SHOT_SPEED 4
#define SHOT_HEIGHT 4
#define BOMB_COUNT 3
#define BLAST_COUNT 4
#define START_LIVES 3
#define EXTRA_LIFE_SCORE 1500
#define SAUCER_INTERVAL (25 * TICKS_PER_SECOND)

// ---------------------------------------------------------------------------------------------
// The sprites, as ASCII art: '#' is set. Each row is the sprite's width.

enum
{
    SPRITE_DRONE_0,     // the top row, 30 points
    SPRITE_DRONE_1,
    SPRITE_BEETLE_0,    // the next two rows, 20 points
    SPRITE_BEETLE_1,
    SPRITE_JELLY_0,     // the bottom two rows, 10 points
    SPRITE_JELLY_1,
    SPRITE_CANNON,
    SPRITE_CANNON_HIT_0,
    SPRITE_CANNON_HIT_1,
    SPRITE_SAUCER,
    SPRITE_BURST,       // an alien or the saucer hit
    SPRITE_SPARK,       // a shot or bomb spent at the top or on the ground
    SPRITE_BOMB_0,
    SPRITE_BOMB_1,
    SPRITE_SHIELD,      // each shield's bits start as these
    SPRITE_COUNT
};

#define SPRITE_MAX_ROWS 16
#define SPRITE_MAX_BYTES (3 * SPRITE_MAX_ROWS)  // 24 columns a row at most

typedef struct
{
    uint8_t width;
    uint8_t height;
    const char* rows[SPRITE_MAX_ROWS];
} sprite_art_t;

static const sprite_art_t sprite_art[SPRITE_COUNT] = {
    { 12, 8, { ".....##.....",
               "....####....",
               "...##..##...",
               "..###..###..",
               "..########..",
               "....#..#....",
               "...#.##.#...",
               "..#......#.." } },
    { 12, 8, { ".....##.....",
               "....####....",
               "...##..##...",
               "..###..###..",
               "..########..",
               "....#..#....",
               "....#..#....",
               "...#....#..." } },
    { 12, 8, { ".#........#.",
               "..#.####.#..",
               "..########..",
               ".###.##.###.",
               "############",
               "#.########.#",
               "#.#......#.#",
               "...##..##..." } },
    { 12, 8, { ".#........#.",
               "#.#.####.#.#",
               "#.########.#",
               "####.##.####",
               ".##########.",
               "..########..",
               "..#......#..",
               ".#........#." } },
    { 12, 8, { "....####....",
               "..########..",
               ".##.####.##.",
               ".##########.",
               "...##..##...",
               "..##.##.##..",
               ".##......##.",
               "..#......#.." } },
    { 12, 8, { "....####....",
               "..########..",
               ".##.####.##.",
               ".##########.",
               "...##..##...",
               "..#.#..#.#..",
               "..#..##..#..",
               "...#....#..." } },
    { 13, 8, { "......#......",
               ".....###.....",
               "....##.##....",
               "..#.#####.#..",
               ".###########.",
               "#############",
               "##.##...##.##",
               "#...........#" } },
    { 13, 8, { "....#........",
               ".#......#..#.",
               "....#.#......",
               "..#.###.#....",
               ".#####.###...",
               "#######.####.",
               "##.###.#####.",
               "#..#.#..##..#" } },
    { 13, 8, { "#.....#....#.",
               "...#......#..",
               "..#..#.#.....",
               ".....#.#..#..",
               ".#..####.#...",
               "..########...",
               ".##.#####.##.",
               "#.##.#.##.#.#" } },
    { 16, 7, { ".....######.....",
               "...##########...",
               "..############..",
               ".##.##.##.##.##.",
               "################",
               "...###....###...",
               "....#......#...." } },
    { 12, 8, { ".#..#..#..#.",
               "..#..##..#..",
               "#..#....#..#",
               ".#........#.",
               "..#......#..",
               "#..#....#..#",
               "..#..##..#..",
               ".#..#..#..#." } },
    { 8, 8, { "#..#...#",
              "..#..#..",
              ".######.",
              "########",
              ".######.",
              "..#..#..",
              "#...#..#",
              "...#...." } },
    { 3, 6, { ".#.",
              "#..",
              ".#.",
              "..#",
              ".#.",
              "#.." } },
    { 3, 6, { ".#.",
              "..#",
              ".#.",
              "#..",
              ".#.",
              "..#" } },
    { 22, 16, { "....##############....",
                "...################...",
                "..##################..",
                ".####################.",
                "######################",
                "######################",
                "######################",
                "######################",
                "######################",
                "######################",
                "######################",
                "######################",
                "########......########",
                "#######........#######",
                "#######........#######",
                "#######........#######" } },
};

static uint8_t sprite_bits[SPRITE_COUNT][SPRITE_MAX_BYTES];
static sr_backbuffer_t* sprites[SPRITE_COUNT];

// Each shield's bits, which wear away, and the bitmap they are drawn from.
static uint8_t shield_bits[SHIELD_COUNT][SPRITE_MAX_BYTES];
static sr_backbuffer_t* shields[SHIELD_COUNT];
static int32_t shield_x[SHIELD_COUNT];

// The colours: the formation's rows are tinted by band, as on the arcade cabinets' overlays.
#define COLOR_BACKGROUND sr_pixel(0xff05060c)
#define COLOR_DRONE sr_pixel(0xffff5ac8)
#define COLOR_BEETLE sr_pixel(0xff50dcff)
#define COLOR_JELLY sr_pixel(0xff8cff78)
#define COLOR_CANNON sr_pixel(0xff50ff8c)
#define COLOR_SHIELD sr_pixel(0xff3cdc5a)
#define COLOR_SAUCER sr_pixel(0xffff4040)
#define COLOR_SHOT SR_PIXEL_WHITE
#define COLOR_BOMB sr_pixel(0xffffe8b0)
#define COLOR_TEXT SR_PIXEL_WHITE
#define COLOR_SCORE sr_pixel(0xffffd040)

static const int32_t row_sprite[FORMATION_ROWS] = { SPRITE_DRONE_0, SPRITE_BEETLE_0, SPRITE_BEETLE_0, SPRITE_JELLY_0, SPRITE_JELLY_0 };
static const int32_t row_points[FORMATION_ROWS] = { 30, 20, 20, 10, 10 };
static const int32_t saucer_points[] = { 50, 100, 150, 300 };

// ---------------------------------------------------------------------------------------------
// The game.

typedef enum
{
    STATE_TITLE,
    STATE_PLAYING,
    STATE_CANNON_HIT,   // the cannon explodes, then the next life or the end
    STATE_WAVE_CLEAR,   // a pause before the next wave
    STATE_GAME_OVER
} game_state_t;

typedef struct
{
    bool active;
    int32_t x;          // the left column
    int32_t y;          // the top row
    int32_t speed;      // rows a tick
} missile_t;

typedef struct
{
    int32_t ticks;      // how long it shows yet; 0 when it doesn't
    int32_t x;
    int32_t y;
    int32_t sprite;
    sr_pixel_t color;
} blast_t;

static struct
{
    game_state_t state;
    int32_t state_ticks;        // ticks in the state so far
    uint32_t tick;              // ticks since the start, for animation
    uint32_t score;
    uint32_t high_score;
    int32_t lives;
    bool extra_life_given;
    int32_t wave;               // from 1

    // The formation: its top-left alien's cell, which way it marches and which aliens live.
    uint16_t alive[FORMATION_ROWS];   // a bit a column
    int32_t alive_count;
    int32_t formation_x;
    int32_t formation_y;
    int32_t march_direction;    // 1 or -1
    int32_t march_ticks;        // to the next step
    int32_t march_frame;        // 0 or 1, which way the aliens' legs are

    int32_t cannon_x;
    missile_t shot;
    uint32_t shots_fired;
    missile_t bombs[BOMB_COUNT];
    int32_t bomb_ticks;         // to the next bomb

    bool saucer_active;
    int32_t saucer_x;
    int32_t saucer_direction;
    int32_t saucer_ticks;       // to the next saucer
    int32_t saucer_score_ticks; // how long its points show yet
    int32_t saucer_score_x;
    uint32_t saucer_score;

    blast_t blasts[BLAST_COUNT];
    uint32_t random;
} game;

// The input, from every kind of control.
static struct
{
    bool key_left;          // arrow keys
    bool key_right;
    bool key_fire;
    bool button_left;       // a board's buttons
    bool button_right;
    bool pointer_down;      // a finger or the mouse
    int32_t pointer_finger; // the finger that steers, or -1 for the mouse
    int32_t pointer_x;      // in the field's pixels
    bool start;             // anything pressed since the last tick
} input;

static uint32_t random_next(void)
{
    // xorshift32: never 0 once seeded with anything else.
    uint32_t x = game.random;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    game.random = x;
    return x;
}

static int32_t random_below(int32_t n)
{
    return (int32_t)(random_next() % (uint32_t)n);
}

static int32_t sprite_width(int32_t sprite)
{
    return sprite_art[sprite].width;
}

static int32_t sprite_height(int32_t sprite)
{
    return sprite_art[sprite].height;
}

static bool rects_overlap(int32_t ax, int32_t ay, int32_t aw, int32_t ah, int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

// An alien's top-left pixel. Its sprite sits in the middle of its column.
static int32_t alien_x(int32_t column)
{
    return game.formation_x + column * COLUMN_SPACING + (COLUMN_SPACING - sprite_width(SPRITE_DRONE_0)) / 2;
}

static int32_t alien_y(int32_t row)
{
    return game.formation_y + row * ROW_SPACING;
}

static void blast_add(int32_t x, int32_t y, int32_t sprite, sr_pixel_t color, int32_t ticks)
{
    // The slot that would end soonest makes room.
    blast_t* blast = &game.blasts[0];
    for (int32_t i = 1; i < BLAST_COUNT; ++i)
    {
        if (game.blasts[i].ticks < blast->ticks)
        {
            blast = &game.blasts[i];
        }
    }
    blast->ticks = ticks;
    blast->x = x;
    blast->y = y;
    blast->sprite = sprite;
    blast->color = color;
}

// ---------------------------------------------------------------------------------------------
// The shields.

static void shields_reset(void)
{
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        memcpy(shield_bits[i], sprite_bits[SPRITE_SHIELD], sizeof(shield_bits[i]));
        shield_x[i] = (i + 1) * FIELD_WIDTH / (SHIELD_COUNT + 1) - sprite_width(SPRITE_SHIELD) / 2;
        ++shields[i]->version;
    }
}

// The shield at a pixel of the field, or -1 if none is solid there.
static int32_t shield_at(int32_t x, int32_t y)
{
    const int32_t sy = y - SHIELD_Y;
    if (sy < 0 || sy >= sprite_height(SPRITE_SHIELD))
    {
        return -1;
    }
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        const int32_t sx = x - shield_x[i];
        if (sx >= 0 && sx < sprite_width(SPRITE_SHIELD))
        {
            const sr_backbuffer_t* shield = shields[i];
            return (shield->buffer[sy * shield->pitch + sx / 8] >> (sx % 8)) & 1 ? i : -1;
        }
    }
    return -1;
}

static void shield_clear(int32_t shield, int32_t x, int32_t y)
{
    const int32_t sx = x - shield_x[shield];
    const int32_t sy = y - SHIELD_Y;
    if (sx >= 0 && sx < sprite_width(SPRITE_SHIELD) && sy >= 0 && sy < sprite_height(SPRITE_SHIELD))
    {
        sr_backbuffer_t* bits = shields[shield];
        bits->buffer[sy * bits->pitch + sx / 8] &= (uint8_t)~(1u << (sx % 8));
    }
}

// Blows a ragged hole round a pixel: the middle always, the edges at random.
static void shield_blast(int32_t shield, int32_t x, int32_t y)
{
    for (int32_t dy = -2; dy <= 2; ++dy)
    {
        for (int32_t dx = -2; dx <= 2; ++dx)
        {
            const int32_t distance = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
            if (distance <= 1 || (distance <= 3 && (random_next() & 1)))
            {
                shield_clear(shield, x + dx, y + dy);
            }
        }
    }
    ++shields[shield]->version;
}

// An alien walking through a shield takes away what it covers.
static void shields_trample(int32_t x, int32_t y, int32_t w, int32_t h)
{
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        if (rects_overlap(x, y, w, h, shield_x[i], SHIELD_Y, sprite_width(SPRITE_SHIELD), sprite_height(SPRITE_SHIELD)))
        {
            for (int32_t py = y; py < y + h; ++py)
            {
                for (int32_t px = x; px < x + w; ++px)
                {
                    shield_clear(i, px, py);
                }
            }
            ++shields[i]->version;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Starting, and the formation.

static void formation_reset(void)
{
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        game.alive[row] = (uint16_t)((1u << FORMATION_COLUMNS) - 1);
    }
    game.alive_count = FORMATION_ROWS * FORMATION_COLUMNS;
    game.formation_x = (FIELD_WIDTH - FORMATION_COLUMNS * COLUMN_SPACING) / 2;
    const int32_t drop = (game.wave - 1) * WAVE_DROP;
    game.formation_y = FORMATION_TOP + (drop < WAVE_DROP_MAX ? drop : WAVE_DROP_MAX);
    game.march_direction = 1;
    game.march_ticks = 0;
    game.march_frame = 0;
}

// The cannon in the middle, with the shot and bombs gone.
static void cannon_reset(void)
{
    game.cannon_x = (FIELD_WIDTH - sprite_width(SPRITE_CANNON)) / 2;
    game.shot.active = false;
    for (int32_t i = 0; i < BOMB_COUNT; ++i)
    {
        game.bombs[i].active = false;
    }
    game.bomb_ticks = TICKS_PER_SECOND;
}

static void state_set(game_state_t state)
{
    game.state = state;
    game.state_ticks = 0;
}

static void wave_start(void)
{
    formation_reset();
    shields_reset();
    cannon_reset();
    game.saucer_active = false;
    game.saucer_ticks = SAUCER_INTERVAL;
    state_set(STATE_PLAYING);
}

static void game_start(void)
{
    game.random ^= platform_micros();
    game.random = game.random != 0 ? game.random : 0x9e3779b9u;
    game.score = 0;
    game.lives = START_LIVES;
    game.extra_life_given = false;
    game.wave = 1;
    game.shots_fired = 0;
    game.saucer_score_ticks = 0;
    for (int32_t i = 0; i < BLAST_COUNT; ++i)
    {
        game.blasts[i].ticks = 0;
    }
    wave_start();
}

static void score_add(uint32_t points)
{
    game.score += points;
    if (game.score > game.high_score)
    {
        game.high_score = game.score;
    }
    if (!game.extra_life_given && game.score >= EXTRA_LIFE_SCORE)
    {
        game.extra_life_given = true;
        ++game.lives;
    }
}

// The leftmost and rightmost columns with an alien in: there must be one.
static void formation_columns(int32_t* first_column, int32_t* last_column)
{
    uint32_t columns = 0;
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        columns |= game.alive[row];
    }
    *first_column = (int32_t)SR_CTZ32(columns);
    *last_column = 31 - (int32_t)SR_CLZ32(columns);
}

// The lowest row with an alien in a column, or -1 if it's empty.
static int32_t formation_lowest_row(int32_t column)
{
    for (int32_t row = FORMATION_ROWS - 1; row >= 0; --row)
    {
        if (game.alive[row] & (1u << column))
        {
            return row;
        }
    }
    return -1;
}

// One step of the march: across, or down and back at an edge. The fewer aliens, the more often.
static void formation_march(void)
{
    if (--game.march_ticks > 0)
    {
        return;
    }
    game.march_ticks = 1 + game.alive_count * 29 / (FORMATION_ROWS * FORMATION_COLUMNS);
    game.march_frame ^= 1;

    int32_t first_column;
    int32_t last_column;
    formation_columns(&first_column, &last_column);
    const int32_t left = alien_x(first_column) + game.march_direction * MARCH_STEP;
    const int32_t right = alien_x(last_column) + sprite_width(SPRITE_DRONE_0) + game.march_direction * MARCH_STEP;
    if (left < 0 || right > FIELD_WIDTH)
    {
        game.formation_y += MARCH_DROP;
        game.march_direction = -game.march_direction;
    }
    else
    {
        game.formation_x += game.march_direction * MARCH_STEP;
    }

    // The aliens trample the shields, and reaching the cannon's row ends the game.
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        for (int32_t column = first_column; column <= last_column; ++column)
        {
            if (game.alive[row] & (1u << column))
            {
                const int32_t x = alien_x(column);
                const int32_t y = alien_y(row);
                shields_trample(x, y, sprite_width(SPRITE_DRONE_0), sprite_height(SPRITE_DRONE_0));
                if (y + sprite_height(SPRITE_DRONE_0) >= CANNON_Y)
                {
                    game.lives = 0;
                    state_set(STATE_CANNON_HIT);
                }
            }
        }
    }
}

// The alien at a pixel, as its row and column; false if there's none.
static bool alien_at(int32_t x, int32_t y, int32_t* hit_row, int32_t* hit_column)
{
    const int32_t row = (y - game.formation_y) / ROW_SPACING;
    const int32_t column = (x - game.formation_x) / COLUMN_SPACING;
    if (y < game.formation_y || x < game.formation_x || row >= FORMATION_ROWS || column >= FORMATION_COLUMNS)
    {
        return false;
    }
    if (!(game.alive[row] & (1u << column)))
    {
        return false;
    }
    const int32_t sx = x - alien_x(column);
    const int32_t sy = y - alien_y(row);
    if (sx < 0 || sx >= sprite_width(SPRITE_DRONE_0) || sy >= sprite_height(SPRITE_DRONE_0))
    {
        return false;
    }
    *hit_row = row;
    *hit_column = column;
    return true;
}

// ---------------------------------------------------------------------------------------------
// A tick of play.

static void cannon_update(void)
{
    int32_t move = 0;
    if (input.pointer_down)
    {
        const int32_t target = input.pointer_x - sprite_width(SPRITE_CANNON) / 2;
        move = target < game.cannon_x ? -1 : target > game.cannon_x ? 1 : 0;
    }
    else
    {
        move = ((input.key_right || input.button_right) ? 1 : 0) - ((input.key_left || input.button_left) ? 1 : 0);
    }
    game.cannon_x += move * CANNON_SPEED;
    const int32_t max_x = FIELD_WIDTH - sprite_width(SPRITE_CANNON);
    game.cannon_x = game.cannon_x < 0 ? 0 : game.cannon_x > max_x ? max_x : game.cannon_x;

    const bool fire = input.key_fire || input.button_left || input.button_right || input.pointer_down;
    if (fire && !game.shot.active)
    {
        game.shot.active = true;
        game.shot.x = game.cannon_x + sprite_width(SPRITE_CANNON) / 2;
        game.shot.y = CANNON_Y - SHOT_HEIGHT;
        ++game.shots_fired;
    }
}

// The shot climbs a pixel at a time, so that it can't pass through anything.
static void shot_update(void)
{
    if (!game.shot.active)
    {
        return;
    }
    for (int32_t step = 0; step < SHOT_SPEED && game.shot.active; ++step)
    {
        const int32_t x = game.shot.x;
        const int32_t y = --game.shot.y;
        int32_t row;
        int32_t column;
        int32_t shield;
        if (y < SAUCER_Y - 4)
        {
            game.shot.active = false;
            blast_add(x - 4, y, SPRITE_SPARK, COLOR_SHOT, 8);
        }
        else if (alien_at(x, y, &row, &column))
        {
            game.shot.active = false;
            game.alive[row] &= (uint16_t)~(1u << column);
            --game.alive_count;
            score_add((uint32_t)row_points[row]);
            blast_add(alien_x(column), alien_y(row), SPRITE_BURST, row == 0 ? COLOR_DRONE : row < 3 ? COLOR_BEETLE : COLOR_JELLY, 12);
            if (game.alive_count == 0)
            {
                state_set(STATE_WAVE_CLEAR);
            }
        }
        else if (game.saucer_active && rects_overlap(x, y, 1, 1, game.saucer_x, SAUCER_Y, sprite_width(SPRITE_SAUCER), sprite_height(SPRITE_SAUCER)))
        {
            game.shot.active = false;
            game.saucer_active = false;
            game.saucer_score = (uint32_t)saucer_points[random_below((int32_t)(sizeof(saucer_points) / sizeof(saucer_points[0])))];
            score_add(game.saucer_score);
            game.saucer_score_ticks = TICKS_PER_SECOND;
            game.saucer_score_x = game.saucer_x;
            blast_add(game.saucer_x + 2, SAUCER_Y, SPRITE_BURST, COLOR_SAUCER, 20);
        }
        else if ((shield = shield_at(x, y)) >= 0)
        {
            game.shot.active = false;
            shield_blast(shield, x, y);
        }
        else
        {
            // A shot meeting a bomb takes it out too.
            for (int32_t i = 0; i < BOMB_COUNT; ++i)
            {
                const missile_t* bomb = &game.bombs[i];
                if (bomb->active && rects_overlap(x, y, 1, SHOT_HEIGHT, bomb->x, bomb->y, sprite_width(SPRITE_BOMB_0), sprite_height(SPRITE_BOMB_0)))
                {
                    game.bombs[i].active = false;
                    game.shot.active = false;
                    blast_add(x - 4, y, SPRITE_SPARK, COLOR_SHOT, 8);
                    break;
                }
            }
        }
    }
}

static void bombs_drop(void)
{
    if (--game.bomb_ticks > 0)
    {
        return;
    }
    // Faster each wave, to a limit.
    const int32_t wave_haste = (game.wave - 1) * 4 < 24 ? (game.wave - 1) * 4 : 24;
    game.bomb_ticks = 30 - wave_haste + random_below(40);

    missile_t* bomb = NULL;
    for (int32_t i = 0; i < BOMB_COUNT && bomb == NULL; ++i)
    {
        bomb = game.bombs[i].active ? NULL : &game.bombs[i];
    }
    if (bomb == NULL)
    {
        return;
    }

    // Half the time from the column over the cannon, if any alien is in it; otherwise any.
    int32_t column = (game.cannon_x + sprite_width(SPRITE_CANNON) / 2 - game.formation_x) / COLUMN_SPACING;
    if ((random_next() & 1) || column < 0 || column >= FORMATION_COLUMNS || formation_lowest_row(column) < 0)
    {
        do
        {
            column = random_below(FORMATION_COLUMNS);
        } while (formation_lowest_row(column) < 0);
    }
    const int32_t row = formation_lowest_row(column);
    bomb->active = true;
    bomb->x = alien_x(column) + (sprite_width(SPRITE_DRONE_0) - sprite_width(SPRITE_BOMB_0)) / 2;
    bomb->y = alien_y(row) + sprite_height(SPRITE_DRONE_0);
    bomb->speed = game.wave > 2 && (random_next() & 1) ? 2 : 1;
}

static void bombs_update(void)
{
    for (int32_t i = 0; i < BOMB_COUNT; ++i)
    {
        missile_t* bomb = &game.bombs[i];
        for (int32_t step = 0; step < bomb->speed && bomb->active; ++step)
        {
            ++bomb->y;
            const int32_t w = sprite_width(SPRITE_BOMB_0);
            const int32_t h = sprite_height(SPRITE_BOMB_0);
            const int32_t tip_x = bomb->x + w / 2;
            const int32_t tip_y = bomb->y + h - 1;
            int32_t shield;
            if (tip_y >= GROUND_Y)
            {
                bomb->active = false;
                blast_add(bomb->x - 2, GROUND_Y - 8, SPRITE_SPARK, COLOR_BOMB, 8);
            }
            else if ((shield = shield_at(tip_x, tip_y)) >= 0)
            {
                bomb->active = false;
                shield_blast(shield, tip_x, tip_y);
            }
            else if (game.state == STATE_PLAYING && rects_overlap(bomb->x, bomb->y, w, h, game.cannon_x, CANNON_Y + 2, sprite_width(SPRITE_CANNON), sprite_height(SPRITE_CANNON) - 2))
            {
                bomb->active = false;
                --game.lives;
                state_set(STATE_CANNON_HIT);
            }
        }
    }
}

static void saucer_update(void)
{
    if (game.saucer_score_ticks > 0)
    {
        --game.saucer_score_ticks;
    }
    if (!game.saucer_active)
    {
        // It comes only while there are enough aliens left to keep it company.
        if (--game.saucer_ticks <= 0 && game.alive_count >= 8)
        {
            game.saucer_active = true;
            game.saucer_direction = (game.shots_fired & 1) ? 1 : -1;
            game.saucer_x = game.saucer_direction > 0 ? -sprite_width(SPRITE_SAUCER) : FIELD_WIDTH;
        }
        return;
    }
    game.saucer_x += game.saucer_direction;
    if (game.saucer_x < -sprite_width(SPRITE_SAUCER) || game.saucer_x > FIELD_WIDTH)
    {
        game.saucer_active = false;
        game.saucer_ticks = SAUCER_INTERVAL;
    }
}

static void game_tick(void)
{
    ++game.tick;
    ++game.state_ticks;
    for (int32_t i = 0; i < BLAST_COUNT; ++i)
    {
        if (game.blasts[i].ticks > 0)
        {
            --game.blasts[i].ticks;
        }
    }
    const bool start = input.start;
    input.start = false;

    switch (game.state)
    {
    case STATE_TITLE:
        if (start)
        {
            game_start();
        }
        break;
    case STATE_PLAYING:
        cannon_update();
        shot_update();
        if (game.state != STATE_PLAYING)
        {
            break;
        }
        formation_march();
        if (game.state != STATE_PLAYING)
        {
            break;
        }
        bombs_drop();
        bombs_update();
        saucer_update();
        break;
    case STATE_CANNON_HIT:
        // Everything waits while the cannon explodes.
        if (game.state_ticks >= 2 * TICKS_PER_SECOND)
        {
            if (game.lives <= 0)
            {
                state_set(STATE_GAME_OVER);
            }
            else
            {
                cannon_reset();
                state_set(STATE_PLAYING);
            }
        }
        break;
    case STATE_WAVE_CLEAR:
        saucer_update();
        if (game.state_ticks >= 2 * TICKS_PER_SECOND)
        {
            ++game.wave;
            wave_start();
        }
        break;
    case STATE_GAME_OVER:
        // A moment to take it in before a press starts again.
        if (start && game.state_ticks >= TICKS_PER_SECOND)
        {
            game_start();
        }
        break;
    }
}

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
    draw_text(backbuffer, font, score_text, 0, 0, ALIGN_LEFT, COLOR_TEXT);
    draw_text(backbuffer, font, high_score_text, FIELD_WIDTH, 0, ALIGN_RIGHT, COLOR_TEXT);
}

static void draw_ground_and_lives(sr_backbuffer_t* backbuffer)
{
    fill_rect(backbuffer, 0, GROUND_Y, FIELD_WIDTH, 1, COLOR_CANNON);
    snprintf(lives_text, sizeof(lives_text), "%d", (int)game.lives);
    draw_text(backbuffer, font, lives_text, 0, LIVES_Y, ALIGN_LEFT, COLOR_TEXT);
    // The lives in reserve, as cannons after the count: text keeps its size at any scale, so
    // they start past its width in the field's pixels.
    int16_t text_width;
    int16_t text_height;
    sr_font_text_size(font, (uint32_t)strlen(lives_text), lives_text, &text_width, &text_height);
    const int32_t first = text_width * SCALE_ONE / scale + 6;
    for (int32_t i = 0; i < game.lives - 1 && i < 6; ++i)
    {
        draw_sprite(backbuffer, SPRITE_CANNON, first + i * (sprite_width(SPRITE_CANNON) + 3), LIVES_Y + 1, COLOR_CANNON);
    }
}

static void draw_formation(sr_backbuffer_t* backbuffer)
{
    for (int32_t row = 0; row < FORMATION_ROWS; ++row)
    {
        const sr_pixel_t color = row == 0 ? COLOR_DRONE : row < 3 ? COLOR_BEETLE : COLOR_JELLY;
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
        draw_sprite(backbuffer, SPRITE_SAUCER, game.saucer_x, SAUCER_Y, COLOR_SAUCER);
    }
    sr_scissor_reset(backbuffer);
    if (game.saucer_score_ticks > 0)
    {
        snprintf(saucer_score_text, sizeof(saucer_score_text), "%u", (unsigned)game.saucer_score);
        draw_text(backbuffer, minogram_6x10(), saucer_score_text, game.saucer_score_x + sprite_width(SPRITE_SAUCER) / 2, SAUCER_Y - 1, ALIGN_CENTER, COLOR_SAUCER);
    }

    draw_formation(backbuffer);
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        sr_draw_image(backbuffer, SR_CLIP_CHECKED_NONE, screen_x(shield_x[i]), screen_y(SHIELD_Y), screen_length(shield_x[i], sprite_width(SPRITE_SHIELD)), screen_length(SHIELD_Y, sprite_height(SPRITE_SHIELD)), shields[i], COLOR_SHIELD);
    }
    for (int32_t i = 0; i < BLAST_COUNT; ++i)
    {
        const blast_t* blast = &game.blasts[i];
        if (blast->ticks > 0)
        {
            draw_sprite(backbuffer, blast->sprite, blast->x, blast->y, blast->color);
        }
    }

    if (game.shot.active)
    {
        fill_rect(backbuffer, game.shot.x, game.shot.y, 1, SHOT_HEIGHT, COLOR_SHOT);
    }
    for (int32_t i = 0; i < BOMB_COUNT; ++i)
    {
        if (game.bombs[i].active)
        {
            draw_sprite(backbuffer, SPRITE_BOMB_0 + (int32_t)((game.tick / 4 + (uint32_t)i) & 1), game.bombs[i].x, game.bombs[i].y, COLOR_BOMB);
        }
    }

    if (game.state == STATE_CANNON_HIT)
    {
        draw_sprite(backbuffer, SPRITE_CANNON_HIT_0 + (int32_t)((game.tick / 6) & 1), game.cannon_x, CANNON_Y, COLOR_CANNON);
    }
    else if (game.state != STATE_GAME_OVER)
    {
        draw_sprite(backbuffer, SPRITE_CANNON, game.cannon_x, CANNON_Y, COLOR_CANNON);
    }
    draw_ground_and_lives(backbuffer);

    if (game.state == STATE_WAVE_CLEAR)
    {
        snprintf(banner_text, sizeof(banner_text), "WAVE %d", (int)(game.wave + 1));
        draw_text(backbuffer, font, banner_text, FIELD_WIDTH / 2, 90, ALIGN_CENTER, COLOR_SCORE);
    }
    else if (game.state == STATE_GAME_OVER)
    {
        fill_rect(backbuffer, FIELD_WIDTH / 2 - 50, 80, 100, 32, COLOR_BACKGROUND);
        draw_text(backbuffer, title_font, "GAME OVER", FIELD_WIDTH / 2, 86, ALIGN_CENTER, COLOR_TEXT);
        if (game.state_ticks >= TICKS_PER_SECOND)
        {
            draw_text(backbuffer, minogram_6x10(), "PRESS TO PLAY", FIELD_WIDTH / 2, 98, ALIGN_CENTER, COLOR_TEXT);
        }
    }
}

static void draw_title(sr_backbuffer_t* backbuffer)
{
    draw_hud(backbuffer);
    draw_text(backbuffer, title_font, "A L I E N   M A R C H", FIELD_WIDTH / 2, 32, ALIGN_CENTER, COLOR_TEXT);

    // The score table, the aliens marching on the spot.
    static const int32_t table_sprites[] = { SPRITE_SAUCER, SPRITE_DRONE_0, SPRITE_BEETLE_0, SPRITE_JELLY_0 };
    static const sr_pixel_t table_colors[] = { COLOR_SAUCER, COLOR_DRONE, COLOR_BEETLE, COLOR_JELLY };
    static const char* const table_points[] = { "= ? MYSTERY", "= 30 POINTS", "= 20 POINTS", "= 10 POINTS" };
    const int32_t frame = (int32_t)((game.tick / 30) & 1);
    for (int32_t i = 0; i < 4; ++i)
    {
        const int32_t y = 62 + i * 18;
        const int32_t sprite = table_sprites[i] + (i == 0 ? 0 : frame);
        draw_sprite(backbuffer, sprite, 62 - sprite_width(sprite) / 2, y, table_colors[i]);
        draw_text(backbuffer, minogram_6x10(), table_points[i], 76, y - 1, ALIGN_LEFT, table_colors[i]);
    }

    // The prompt blinks.
    if ((game.tick / 30) % 3 != 0)
    {
        draw_text(backbuffer, minogram_6x10(), "PRESS A BUTTON OR TAP", FIELD_WIDTH / 2, 150, ALIGN_CENTER, COLOR_SCORE);
    }
    draw_text(backbuffer, minogram_6x10(), "KEYS: ARROWS MOVE, SPACE FIRES", FIELD_WIDTH / 2, 164, ALIGN_CENTER, COLOR_TEXT);
    draw_text(backbuffer, minogram_6x10(), "BUTTONS: 1 LEFT, 2 RIGHT, FIRING", FIELD_WIDTH / 2, 174, ALIGN_CENTER, COLOR_TEXT);
    draw_text(backbuffer, minogram_6x10(), "TOUCH: DRAG TO MOVE AND FIRE", FIELD_WIDTH / 2, 184, ALIGN_CENTER, COLOR_TEXT);
}

// ---------------------------------------------------------------------------------------------
// The app.

// The time played, in ticks: each frame runs the ticks that have come due since the last.
static uint32_t last_millis;
static uint32_t tick_remainder;    // in thousandths of a tick

static sr_backbuffer_t* sprite_create(const sprite_art_t* art, uint8_t* bits, sr_allocator_t allocator)
{
    assert(art->height <= SPRITE_MAX_ROWS && (art->width + 7) / 8 * art->height <= SPRITE_MAX_BYTES);
    const int32_t pitch = (art->width + 7) / 8;
    memset(bits, 0, SPRITE_MAX_BYTES);
    for (int32_t y = 0; y < art->height; ++y)
    {
        assert(strlen(art->rows[y]) == art->width);
        for (int32_t x = 0; x < art->width; ++x)
        {
            if (art->rows[y][x] == '#')
            {
                bits[y * pitch + x / 8] |= (uint8_t)(1u << (x % 8));
            }
        }
    }
    return sr_bitmap_create(art->width, art->height, bits, allocator, allocator);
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
        sprites[i] = sprite_create(&sprite_art[i], sprite_bits[i], allocator);
        assert(sprites[i] != NULL);
    }
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        shields[i] = sr_bitmap_create(sprite_width(SPRITE_SHIELD), sprite_height(SPRITE_SHIELD), shield_bits[i], allocator, allocator);
        assert(shields[i] != NULL);
    }
    title_font = font8x8_basic();
    game.random = 0x9e3779b9u;
    input.pointer_finger = -1;
    shields_reset();
    formation_reset();
    state_set(STATE_TITLE);
    layout(display->backbuffer);
    last_millis = platform_millis();
}

void app_frame(void)
{
    // The ticks due since the last frame, with what's left of one carried over.
    const uint32_t now = platform_millis();
    const uint32_t elapsed = now - last_millis;
    tick_remainder += (elapsed < 1000 ? elapsed : 1000) * TICKS_PER_SECOND;
    last_millis = now;
    uint32_t ticks = tick_remainder / 1000;
    tick_remainder %= 1000;
    ticks = ticks < MAX_TICKS_PER_FRAME ? ticks : MAX_TICKS_PER_FRAME;

    // Wait until the last frame has been sent, as the shields' bits it drew from change here.
    sr_display_wait(display);
    for (uint32_t i = 0; i < ticks; ++i)
    {
        game_tick();
    }

    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_clear(backbuffer, COLOR_BACKGROUND);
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

static void key_changed(app_key_t key, bool down)
{
    // The buttons have no names of their own past the first.
    switch ((int32_t)key)
    {
    case APP_KEY_LEFT: input.key_left = down; break;
    case APP_KEY_RIGHT: input.key_right = down; break;
    case APP_KEY_SPACE: case APP_KEY_UP: input.key_fire = down; break;
    case APP_KEY_BUTTON_1: input.button_left = down; break;
    case APP_KEY_BUTTON_1 + 1: input.button_right = down; break;
    default: break;
    }
}

static int32_t field_x(int32_t x)
{
    return (x - field_left) * SCALE_ONE / scale;
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        key_changed(event->key.key, true);
        if (!event->key.repeat)
        {
            input.start = true;
        }
        break;
    case APP_EVENT_KEY_UP:
        key_changed(event->key.key, false);
        break;
    case APP_EVENT_TOUCH_DOWN:
        if (!input.pointer_down)
        {
            input.pointer_down = true;
            input.pointer_finger = (int32_t)event->touch.finger;
            input.pointer_x = field_x(event->touch.x);
            input.start = true;
        }
        break;
    case APP_EVENT_TOUCH_MOVE:
        if (input.pointer_down && input.pointer_finger == (int32_t)event->touch.finger)
        {
            input.pointer_x = field_x(event->touch.x);
        }
        break;
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        if (input.pointer_down && input.pointer_finger == (int32_t)event->touch.finger)
        {
            input.pointer_down = false;
        }
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT && !input.pointer_down)
        {
            input.pointer_down = true;
            input.pointer_finger = -1;
            input.pointer_x = field_x(event->mouse_button.x);
            input.start = true;
        }
        break;
    case APP_EVENT_MOUSE_MOVE:
        if (input.pointer_down && input.pointer_finger < 0)
        {
            input.pointer_x = field_x(event->mouse_move.x);
        }
        break;
    case APP_EVENT_MOUSE_UP:
        if (event->mouse_button.button == APP_MOUSE_LEFT && input.pointer_finger < 0)
        {
            input.pointer_down = false;
        }
        break;
    case APP_EVENT_UNFOCUSED:
        // Keys down now won't report going up.
        input.key_left = input.key_right = input.key_fire = false;
        input.button_left = input.button_right = false;
        input.pointer_down = false;
        break;
    case APP_EVENT_RESUMED:
        // The time it was hidden doesn't count.
        last_millis = platform_millis();
        break;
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
#define SR_BACKBUFFER_IMPLEMENTATION
#include "sr_backbuffer.h"
#define MINOGRAM_6X10_IMPLEMENTATION
#include "minogram_6x10.h"
#define NOTO_SANS_MONO_REGULAR_13PT_7B_IMPLEMENTATION
#include "noto_sans_mono_regular_13pt_7b.h"
#define FONT8X8_BASIC_IMPLEMENTATION
#include "font8x8_basic.h"
