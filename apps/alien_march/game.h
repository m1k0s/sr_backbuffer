// The game alien_march plays, shared by its 2D app (app.c) and its 3D one
// (apps/alien_march_3d): the rules, the state and the input, with nothing drawn. An app shows
// the state and passes it the time and the events; how a screen position maps into the field is
// the app's.
//
// It plays in a field of FIELD_WIDTH by FIELD_HEIGHT pixels of its own, seen from above: x
// across, y down the screen, the formation at the top and the cannon at the bottom. It moves at
// TICKS_PER_SECOND ticks a second whatever the frame rate, with whole numbers only. Everything
// collides as the boxes of its sprite's size; the shields wear away bit by bit. How each looks is
// the app's: the 2D app has the sprites' pixel art, the 3D app meshes.
//
// Include it with "../alien_march/game.h" and, in exactly one file, define
// ALIEN_MARCH_GAME_IMPLEMENTATION first.
//
// Controls (game_event):
// - A desktop: the left and right arrow keys move, space or the up arrow fires.
// - A board's buttons: button 1 moves left and button 2 right, firing as they're held; hold
//   both to fire standing still.
// - A touch screen, or a desktop's mouse: the cannon follows the finger and fires while it's
//   down.
// Any of them starts a game.

#ifndef ALIEN_MARCH_GAME_H_
#define ALIEN_MARCH_GAME_H_

#include "app.h"
#include <stdbool.h>
#include <stdint.h>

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
// The sprites: what the game shows, each the size of its box in the field. The 2D app draws
// them as pixel art; the game uses only their sizes, for where things stand and what they hit.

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
    SPRITE_COUNT
};

typedef struct
{
    uint8_t width;
    uint8_t height;
} sprite_size_t;

extern const sprite_size_t sprite_sizes[SPRITE_COUNT];

static inline int32_t sprite_width(int32_t sprite)
{
    return sprite_sizes[sprite].width;
}

static inline int32_t sprite_height(int32_t sprite)
{
    return sprite_sizes[sprite].height;
}

// The colours, as 0xRRGGBB: the formation's rows are tinted by band, as on the arcade cabinets'
// overlays.
enum
{
    PALETTE_BACKGROUND,
    PALETTE_DRONE,
    PALETTE_BEETLE,
    PALETTE_JELLY,
    PALETTE_CANNON,
    PALETTE_SHIELD,
    PALETTE_SAUCER,
    PALETTE_SHOT,
    PALETTE_BOMB,
    PALETTE_TEXT,
    PALETTE_SCORE,
    PALETTE_COUNT
};
extern const uint32_t palette[PALETTE_COUNT];

// Each row of the formation's sprite (its first frame; the second follows it) and colour.
extern const int32_t row_sprite[FORMATION_ROWS];
extern const int32_t row_palette[FORMATION_ROWS];

// ---------------------------------------------------------------------------------------------
// The state.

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
    int32_t color;      // a palette entry
} blast_t;

typedef struct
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
    int32_t march_interval;     // ticks from the last step to the next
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
} game_t;

extern game_t game;

// The shields: each one's bits, SHIELD_PITCH bytes a row with bit 0 leftmost (as
// sr_bitmap_create() takes them), its left column, and a count of the changes to its bits.
#define SHIELD_WIDTH 22
#define SHIELD_HEIGHT 16
#define SHIELD_PITCH ((SHIELD_WIDTH + 7) / 8)
extern uint8_t shield_bits[SHIELD_COUNT][SHIELD_PITCH * SHIELD_HEIGHT];
extern int32_t shield_x[SHIELD_COUNT];
extern uint32_t shield_versions[SHIELD_COUNT];

static inline bool shield_pixel(int32_t shield, int32_t x, int32_t y)
{
    return (shield_bits[shield][y * SHIELD_PITCH + x / 8] >> (x % 8)) & 1;
}

// An alien's top-left pixel. Its sprite sits in the middle of its column.
int32_t alien_x(int32_t column);
int32_t alien_y(int32_t row);

// ---------------------------------------------------------------------------------------------
// Playing.

// Sets up the title screen. Call it once, before the rest.
void game_init(void);

// Plays the ticks that have come due since the last call (at most MAX_TICKS_PER_FRAME). Call it
// once a frame.
void game_advance(void);

// Where a screen position falls across the field, in its pixels: the app's mapping, for touches
// and the mouse.
typedef int32_t (*game_field_x_t)(int32_t x, int32_t y);

// Takes an event's input: keys, buttons, touches and the mouse, and focus and the app being
// hidden. Call it from app_event with every event.
void game_event(const app_event_t* event, game_field_x_t field_x);

#endif // ALIEN_MARCH_GAME_H_

// ---------------------------------------------------------------------------------------------
// The implementation.

#if defined(ALIEN_MARCH_GAME_IMPLEMENTATION) && !defined(ALIEN_MARCH_GAME_IMPLEMENTED_)
#define ALIEN_MARCH_GAME_IMPLEMENTED_

#include "platform.h"
#include <assert.h>
#include <string.h>

const sprite_size_t sprite_sizes[SPRITE_COUNT] = {
    { 12, 8 },
    { 12, 8 },
    { 12, 8 },
    { 12, 8 },
    { 12, 8 },
    { 12, 8 },
    { 13, 8 },
    { 13, 8 },
    { 13, 8 },
    { 16, 7 },
    { 12, 8 },
    { 8, 8 },
    { 3, 6 },
    { 3, 6 },
};

// Each shield's bits as it starts: '#' is set.
static const char* const shield_shape[SHIELD_HEIGHT] = {
    "....##############....",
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
    "#######........#######",
};


const uint32_t palette[PALETTE_COUNT] = {
    0x05060c,   // background
    0xff5ac8,   // drone
    0x50dcff,   // beetle
    0x8cff78,   // jelly
    0x50ff8c,   // cannon
    0x3cdc5a,   // shield
    0xff4040,   // saucer
    0xffffff,   // shot
    0xffe8b0,   // bomb
    0xffffff,   // text
    0xffd040,   // score
};

const int32_t row_sprite[FORMATION_ROWS] = { SPRITE_DRONE_0, SPRITE_BEETLE_0, SPRITE_BEETLE_0, SPRITE_JELLY_0, SPRITE_JELLY_0 };
static const int32_t row_points[FORMATION_ROWS] = { 30, 20, 20, 10, 10 };
static const int32_t saucer_points[] = { 50, 100, 150, 300 };
const int32_t row_palette[FORMATION_ROWS] = { PALETTE_DRONE, PALETTE_BEETLE, PALETTE_BEETLE, PALETTE_JELLY, PALETTE_JELLY };

game_t game;
uint8_t shield_bits[SHIELD_COUNT][SHIELD_PITCH * SHIELD_HEIGHT];
int32_t shield_x[SHIELD_COUNT];
uint32_t shield_versions[SHIELD_COUNT];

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

static bool rects_overlap(int32_t ax, int32_t ay, int32_t aw, int32_t ah, int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

int32_t alien_x(int32_t column)
{
    return game.formation_x + column * COLUMN_SPACING + (COLUMN_SPACING - sprite_width(SPRITE_DRONE_0)) / 2;
}

int32_t alien_y(int32_t row)
{
    return game.formation_y + row * ROW_SPACING;
}

static void blast_add(int32_t x, int32_t y, int32_t sprite, int32_t color, int32_t ticks)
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
        memset(shield_bits[i], 0, sizeof(shield_bits[i]));
        for (int32_t y = 0; y < SHIELD_HEIGHT; ++y)
        {
            for (int32_t x = 0; x < SHIELD_WIDTH; ++x)
            {
                if (shield_shape[y][x] == '#')
                {
                    shield_bits[i][y * SHIELD_PITCH + x / 8] |= (uint8_t)(1u << (x % 8));
                }
            }
        }
        shield_x[i] = (i + 1) * FIELD_WIDTH / (SHIELD_COUNT + 1) - SHIELD_WIDTH / 2;
        ++shield_versions[i];
    }
}

// The shield at a pixel of the field, or -1 if none is solid there.
static int32_t shield_at(int32_t x, int32_t y)
{
    const int32_t sy = y - SHIELD_Y;
    if (sy < 0 || sy >= SHIELD_HEIGHT)
    {
        return -1;
    }
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        const int32_t sx = x - shield_x[i];
        if (sx >= 0 && sx < SHIELD_WIDTH)
        {
            return shield_pixel(i, sx, sy) ? i : -1;
        }
    }
    return -1;
}

static void shield_clear(int32_t shield, int32_t x, int32_t y)
{
    const int32_t sx = x - shield_x[shield];
    const int32_t sy = y - SHIELD_Y;
    if (sx >= 0 && sx < SHIELD_WIDTH && sy >= 0 && sy < SHIELD_HEIGHT)
    {
        shield_bits[shield][sy * SHIELD_PITCH + sx / 8] &= (uint8_t)~(1u << (sx % 8));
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
    ++shield_versions[shield];
}

// An alien walking through a shield takes away what it covers.
static void shields_trample(int32_t x, int32_t y, int32_t w, int32_t h)
{
    for (int32_t i = 0; i < SHIELD_COUNT; ++i)
    {
        if (rects_overlap(x, y, w, h, shield_x[i], SHIELD_Y, SHIELD_WIDTH, SHIELD_HEIGHT))
        {
            for (int32_t py = y; py < y + h; ++py)
            {
                for (int32_t px = x; px < x + w; ++px)
                {
                    shield_clear(i, px, py);
                }
            }
            ++shield_versions[i];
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
    game.march_interval = game.march_ticks;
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
            blast_add(x - 4, y, SPRITE_SPARK, PALETTE_SHOT, 8);
        }
        else if (alien_at(x, y, &row, &column))
        {
            game.shot.active = false;
            game.alive[row] &= (uint16_t)~(1u << column);
            --game.alive_count;
            score_add((uint32_t)row_points[row]);
            blast_add(alien_x(column), alien_y(row), SPRITE_BURST, row == 0 ? PALETTE_DRONE : row < 3 ? PALETTE_BEETLE : PALETTE_JELLY, 12);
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
            blast_add(game.saucer_x + 2, SAUCER_Y, SPRITE_BURST, PALETTE_SAUCER, 20);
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
                    blast_add(x - 4, y, SPRITE_SPARK, PALETTE_SHOT, 8);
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
                blast_add(bomb->x - 2, GROUND_Y - 8, SPRITE_SPARK, PALETTE_BOMB, 8);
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


// The time played, in ticks: each call runs the ticks that have come due since the last.
static uint32_t last_millis;
static uint32_t tick_remainder;    // in thousandths of a tick

void game_init(void)
{
    assert(SHIELD_WIDTH == SHIELD_WIDTH && SHIELD_HEIGHT == SHIELD_HEIGHT);
    game.random = 0x9e3779b9u;
    input.pointer_finger = -1;
    shields_reset();
    formation_reset();
    state_set(STATE_TITLE);
    last_millis = platform_millis();
}

void game_advance(void)
{
    // The ticks due since the last call, with what's left of one carried over.
    const uint32_t now = platform_millis();
    const uint32_t elapsed = now - last_millis;
    tick_remainder += (elapsed < 1000 ? elapsed : 1000) * TICKS_PER_SECOND;
    last_millis = now;
    uint32_t ticks = tick_remainder / 1000;
    tick_remainder %= 1000;
    ticks = ticks < MAX_TICKS_PER_FRAME ? ticks : MAX_TICKS_PER_FRAME;
    for (uint32_t i = 0; i < ticks; ++i)
    {
        game_tick();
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

void game_event(const app_event_t* event, game_field_x_t field_x)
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
            input.pointer_x = field_x(event->touch.x, event->touch.y);
            input.start = true;
        }
        break;
    case APP_EVENT_TOUCH_MOVE:
        if (input.pointer_down && input.pointer_finger == (int32_t)event->touch.finger)
        {
            input.pointer_x = field_x(event->touch.x, event->touch.y);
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
            input.pointer_x = field_x(event->mouse_button.x, event->mouse_button.y);
            input.start = true;
        }
        break;
    case APP_EVENT_MOUSE_MOVE:
        if (input.pointer_down && input.pointer_finger < 0)
        {
            input.pointer_x = field_x(event->mouse_move.x, event->mouse_move.y);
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
    default:
        break;
    }
}

#endif // ALIEN_MARCH_GAME_IMPLEMENTATION
